// gpu/multi_dispatch_orchestrator.hlsl
// Phase 4: Multi-Dispatch Pipeline Orchestration
// Splits complex programs into separate VM/Wave/Collapse passes

// This file is more of a design document - actual multi-dispatch
// happens in C++ (gpu_multi_dispatcher.cpp), not in shaders.

// The concept:
// Instead of:
//   FOR each_instruction_in_program:
//     - GPU kernel (loop 0..MAX_INSTR, dynamic access Problem)
//
// We do:
//   PASS 1: Execute all OP_INJECT instructions (separate kernel)
//   PASS 2: Execute all OP_PROPAGATE instructions (separate kernel)
//   PASS 3: Execute all OP_ROUTE instructions (separate kernel)
//   PASS 4: Execute all OP_READ instructions (separate kernel)
//   PASS 5: Execute OP_COLLAPSE
//
// Benefits:
//   - No dynamic loops (each pass is simple)
//   - Unlimited instruction count (just more passes)
//   - Better GPU utilization
//   - Easier to debug

// Constant buffer for dispatch configuration
cbuffer DispatchConfig : register(b0)
{
    uint pass_type;              // Which instruction type to execute
    uint instruction_start;      // Start index in program buffer
    uint instruction_count;      // How many instructions of this type
    uint node_count;
};

// Instruction buffer (shared across all passes)
struct Instruction
{
    uint op;
    uint flags;
    uint a;
    uint b;
    float f0;
    float f1;
    float f2;
    float f3;
};

StructuredBuffer<Instruction> program : register(t0);

// Node buffers (swapped between passes)
StructuredBuffer<float> nodes_in : register(t1);
RWStructuredBuffer<float> nodes_out : register(u0);

// Pass 1: Execute all INJECT instructions
[numthreads(256, 1, 1)]
void pass_inject(uint id : SV_DispatchThreadID)
{
    if (id >= node_count)
        return;

    float energy = nodes_in[id];

    // Apply each INJECT instruction
    for (uint i = instruction_start; i < instruction_start + instruction_count; i++)
    {
        Instruction instr = program[i];
        if (instr.op != 1)  // OP_INJECT
            continue;

        // If this inject targets this node
        if (instr.a == id)
        {
            float amplitude = instr.f0;
            energy += amplitude;
        }
    }

    nodes_out[id] = energy;
}

// Pass 2: Execute all PROPAGATE instructions
[numthreads(256, 1, 1)]
void pass_propagate(uint id : SV_DispatchThreadID)
{
    if (id >= node_count)
        return;

    float energy = nodes_in[id];
    float neighbour_energy = 0.0f;

    // For each node, look at neighbours
    uint left = (id == 0) ? node_count - 1 : id - 1;
    uint right = (id == node_count - 1) ? 0 : id + 1;

    neighbour_energy = (nodes_in[left] + nodes_in[right]) / 2.0f;

    // Apply each PROPAGATE instruction
    for (uint i = instruction_start; i < instruction_start + instruction_count; i++)
    {
        Instruction instr = program[i];
        if (instr.op != 2)  // OP_PROPAGATE
            continue;

        uint steps = instr.a;
        float factor = 0.5f;  // Coupling factor

        for (uint step = 0; step < steps; step++)
        {
            energy = factor * neighbour_energy + (1.0f - factor) * energy;
        }
    }

    nodes_out[id] = energy;
}

// Pass 3: Execute all ROUTE instructions
[numthreads(256, 1, 1)]
void pass_route(uint id : SV_DispatchThreadID)
{
    if (id >= node_count)
        return;

    float energy = nodes_in[id];

    // Apply each ROUTE instruction
    for (uint i = instruction_start; i < instruction_start + instruction_count; i++)
    {
        Instruction instr = program[i];
        if (instr.op != 5)  // OP_ROUTE
            continue;

        if (instr.a == id)
        {
            float dir_x = instr.f0;
            float dir_y = instr.f1;

            // Directional routing would go here
            // For now, just amplitude modulation
            energy *= (1.0f + 0.1f * (dir_x + dir_y));
        }
    }

    nodes_out[id] = energy;
}

// Pass 4: Execute all READ instructions
[numthreads(256, 1, 1)]
void pass_read(uint id : SV_DispatchThreadID)
{
    if (id >= node_count)
        return;

    float energy = nodes_in[id];

    // READ is mostly a no-op for local computation
    // Could sample for coherence metric here
    nodes_out[id] = energy;
}

// Pass 5: Collapse (field reduction)
[numthreads(256, 1, 1)]
void pass_collapse(uint id : SV_DispatchThreadID)
{
    if (id >= node_count)
        return;

    float energy = nodes_in[id];

    // Decay energy towards ground state
    float decay = 0.95f;
    energy *= decay;

    // Ensure non-negative
    energy = max(energy, 0.0f);

    nodes_out[id] = energy;
}
