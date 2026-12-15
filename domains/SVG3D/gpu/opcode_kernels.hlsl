// GPU Opcode Kernels - ISA execution via separate dispatch calls
// Design: Each opcode is a separate compute shader entry point
// CPU dispatcher calls them sequentially (no dynamic loops in shader)

#define SH_L 9
#define THREAD_GROUP_SIZE 256

// Instruction structure (matches Instr32 from gpu_wave_dispatcher.h)
struct Instruction {
    uint op;
    uint flags;
    uint a, b, c;
    float f0, f1, f2, f3;
};

// GPU node state (matches GPUSHNode)
struct SHNode {
    float sh[SH_L * 2];    // phase state (cos, sin) x 9 bands
    uint neighborCount;
    uint neighbors[6];
    uint pad[2];
};

// ============================================================================
// INPUT BUFFERS
// ============================================================================

StructuredBuffer<Instruction> Program : register(t0);
StructuredBuffer<SHNode> NodesIn : register(t1);

// ============================================================================
// OUTPUT BUFFERS
// ============================================================================

RWStructuredBuffer<SHNode> NodesOut : register(u0);

// ============================================================================
// OP_INJECT KERNEL
// Each thread injects energy into its node if node == instruction.a
// ============================================================================

[numthreads(THREAD_GROUP_SIZE, 1, 1)]
void OP_INJECT_Main(uint id : SV_DispatchThreadID)
{
    // Read current state
    SHNode node = NodesIn[id];
    
    // Read instruction from constant buffer (single instruction per dispatch)
    Instruction ins = Program[0];
    
    // If this thread's node matches the target node
    if (id == ins.a)
    {
        uint band = ins.b;
        if (band < SH_L)
        {
            float amp = ins.f0;
            float phase = ins.f1;
            
            // Inject: add (amp*cos(phase), amp*sin(phase)) to band
            float c = cos(phase);
            float s = sin(phase);
            
            // Copy to local array, modify, write back
            float temp_sh[SH_L * 2];
            for (int i = 0; i < SH_L * 2; i++)
                temp_sh[i] = node.sh[i];
            
            temp_sh[band * 2 + 0] += amp * c;  // cos component
            temp_sh[band * 2 + 1] += amp * s;  // sin component
            
            for (int i = 0; i < SH_L * 2; i++)
                node.sh[i] = temp_sh[i];
        }
    }
    
    // Write state
    NodesOut[id] = node;
}

// ============================================================================
// OP_PROPAGATE KERNEL
// Wave physics: each node mixes with neighbors + applies decay + coupling
// ============================================================================

float2 rot(float2 v, float angle)
{
    float s = sin(angle);
    float c = cos(angle);
    return float2(v.x * c - v.y * s, v.x * s + v.y * c);
}

[numthreads(THREAD_GROUP_SIZE, 1, 1)]
void OP_PROPAGATE_Main(uint id : SV_DispatchThreadID)
{
    SHNode node = NodesIn[id];
    
    // Read step count from instruction.a
    Instruction ins = Program[0];
    uint steps = ins.a;
    if (steps == 0) steps = 1;
    
    // Propagate N times (bounded loop)
    [loop]
    for (uint step = 0; step < steps && step < 256; step++)
    {
        SHNode result = (SHNode)0;
        
        // Propagate each band independently
        for (uint band = 0; band < SH_L; band++)
        {
            float2 state = float2(node.sh[band * 2], node.sh[band * 2 + 1]);
            float2 mixed = state;  // No neighbor mixing (match CPU)
            
            // Cross-band coupling (match CPU)
            if (band + 1 < SH_L)
            {
                mixed.x += node.sh[(band + 1) * 2] * 0.05f;
                mixed.y += node.sh[(band + 1) * 2 + 1] * 0.05f;
            }
            
            // Phase rotation (l-dependent, match CPU)
            float angle = (band + 1) * 0.02f;
            float cos_a = cos(angle);
            float sin_a = sin(angle);
            float nx = mixed.x * cos_a - mixed.y * sin_a;
            float ny = mixed.x * sin_a + mixed.y * cos_a;
            
            // Normalize
            float len = length(float2(nx, ny));
            if (len > 1e-4f)
            {
                nx /= len;
                ny /= len;
            }
            
            // Energy injection
            nx += 0.005f;
            ny += 0.003f;
            
            // Decay
            nx *= 0.99f;
            ny *= 0.99f;
            
            result.sh[band * 2] = nx;
            result.sh[band * 2 + 1] = ny;
        }
        
        // Copy topology and update state for next iteration
        result.neighborCount = node.neighborCount;
        for (uint i = 0; i < 6; i++)
            result.neighbors[i] = node.neighbors[i];
        
        node = result;
    }
    
    NodesOut[id] = node;
}

// ============================================================================
// OP_COLLAPSE KERNEL
// Extract attractor signature (optional for now - just copy state)
// ============================================================================

[numthreads(THREAD_GROUP_SIZE, 1, 1)]
void OP_COLLAPSE_Main(uint id : SV_DispatchThreadID)
{
    // For now, just preserve state
    // In future: extract pattern signature, compute coherence, etc.
    SHNode node = NodesIn[id];
    NodesOut[id] = node;
}

// ============================================================================
// OP_NOP KERNEL (No-op for safety)
// ============================================================================

[numthreads(THREAD_GROUP_SIZE, 1, 1)]
void OP_NOP_Main(uint id : SV_DispatchThreadID)
{
    SHNode node = NodesIn[id];
    NodesOut[id] = node;
}
