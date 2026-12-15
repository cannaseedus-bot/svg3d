#include "attractor_trainer.h"
#include <cmath>
#include <sstream>
#include <algorithm>

// AttractorTrainer Implementation

void AttractorTrainer::update(float current_coherence, const std::vector<SHNodeCPU>& field)
{
    abs_delta_ = fabs(current_coherence - prev_coherence_);
    
    // Check for stability plateau (low delta)
    if (abs_delta_ < stability_threshold_ && prev_coherence_ > 0.5f)
    {
        try_store_pattern(field);
    }
    
    prev_coherence_ = current_coherence;
}

void AttractorTrainer::try_store_pattern(const std::vector<SHNodeCPU>& field)
{
    Pattern new_pattern;
    extract_signature(field, new_pattern);
    new_pattern.stability = prev_coherence_;
    new_pattern.discovered_frame = pattern_count_;
    
    if (!is_duplicate(new_pattern))
    {
        if (pattern_count_ < MAX_PATTERNS)
        {
            patterns_.push_back(new_pattern);
            pattern_count_++;
            printf("✓ Pattern %u stored (stability: %.6f)\n", pattern_count_ - 1, new_pattern.stability);
        }
    }
}

bool AttractorTrainer::is_duplicate(const Pattern& p)
{
    for (uint32_t i = 0; i < pattern_count_; i++)
    {
        float d = pattern_distance_packed(patterns_[i], p);
        if (d < duplicate_threshold_)
            return true;
    }
    return false;
}

float AttractorTrainer::pattern_distance_packed(const Pattern& p1, const Pattern& p2)
{
    float d = 0.0f;
    for (int i = 0; i < SH_BANDS; i++)
    {
        float diff = p1.signature[i] - p2.signature[i];
        d += diff * diff;
    }
    return sqrtf(d);
}

// InstructionCompiler Implementation

bool InstructionCompiler::compile_line(const std::string& line, Instruction& out)
{
    std::istringstream iss(line);
    std::string op_str;
    
    if (!(iss >> op_str))
        return false;
    
    // Parse opcode
    if (op_str == "INJECT")
    {
        out.op = OP_INJECT;
        iss >> out.a >> out.b >> out.f0 >> out.f1;
    }
    else if (op_str == "PROPAGATE")
    {
        out.op = OP_PROPAGATE;
        iss >> out.a;  // number of steps
    }
    else if (op_str == "COLLAPSE")
    {
        out.op = OP_COLLAPSE;
    }
    else if (op_str == "COMPARE")
    {
        out.op = OP_COMPARE;
        iss >> out.a >> out.b;  // node_id, pattern_id
    }
    else if (op_str == "ROUTE")
    {
        out.op = OP_ROUTE;
        iss >> out.a >> out.f0;  // target, threshold
    }
    else if (op_str == "HALT")
    {
        out.op = OP_HALT;
    }
    else
    {
        return false;
    }
    
    return true;
}

bool InstructionCompiler::compile_program(const std::vector<std::string>& program,
                                          std::vector<Instruction>& out)
{
    out.clear();
    
    for (const auto& line : program)
    {
        if (line.empty() || line[0] == '#')
            continue;
        
        Instruction ins;
        if (!compile_line(line, ins))
            return false;
        
        out.push_back(ins);
    }
    
    return true;
}

bool InstructionCompiler::pack_instructions(const std::vector<Instruction>& instructions,
                                            std::vector<InstructionPacked>& packed)
{
    packed.clear();
    
    for (const auto& ins : instructions)
    {
        InstructionPacked p;
        
        // Pack opcode + flags
        p.op_flags = (uint16_t(ins.op) & 0x1F) | ((ins.flags & 0x7FF) << 5);
        
        // Pack args (lossy compression for floats: fixed-point int16)
        p.a = ins.a;
        p.b = ins.b;
        p.c = ins.c;
        
        // Convert float to int16 (range -1.0 to 1.0 → -32768 to 32767)
        p.f0_int = (int16_t)(ins.f0 * 32767.0f);
        p.f1_int = (int16_t)(ins.f1 * 32767.0f);
        
        packed.push_back(p);
    }
    
    return true;
}

// GPUInstructionBuffer Implementation

bool GPUInstructionBuffer::create(ID3D11Device* device, size_t num_instructions)
{
    capacity_ = num_instructions;
    
    D3D11_BUFFER_DESC desc;
    ZeroMemory(&desc, sizeof(desc));
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.ByteWidth = num_instructions * sizeof(InstructionPacked);
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = 0;
    
    if (FAILED(device->CreateBuffer(&desc, nullptr, &buffer_)))
        return false;
    
    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc;
    ZeroMemory(&srvDesc, sizeof(srvDesc));
    srvDesc.Format = DXGI_FORMAT_R32_UINT;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    srvDesc.Buffer.ElementWidth = 1;
    
    if (FAILED(device->CreateShaderResourceView(buffer_, &srvDesc, &srv_)))
    {
        buffer_->Release();
        return false;
    }
    
    return true;
}

bool GPUInstructionBuffer::upload(ID3D11DeviceContext* ctx,
                                  const std::vector<InstructionPacked>& packed)
{
    if (packed.size() > capacity_)
        return false;
    
    ctx->UpdateSubresource(buffer_, 0, nullptr, packed.data(),
                          packed.size() * sizeof(InstructionPacked), 0);
    
    return true;
}
