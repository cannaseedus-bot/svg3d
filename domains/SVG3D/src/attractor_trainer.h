#pragma once

#include "vm_instruction.h"
#include <d3d11.h>
#include <vector>
#include <string>
#include <cstring>

// Packed Binary Instruction Format (optimal for GPU upload)
// 16 bytes per instruction (2x smaller than 32-byte variant for bandwidth)
#pragma pack(push, 1)
struct InstructionPacked
{
    uint16_t op_flags;      // op (5 bits) + flags (11 bits)
    uint16_t a;             // arg1
    uint16_t b;             // arg2
    uint16_t c;             // arg3
    int16_t f0_int;         // float arg 0 (fixed-point int16)
    int16_t f1_int;         // float arg 1 (fixed-point int16)
};
#pragma pack(pop)

// Attractor training engine
class AttractorTrainer
{
public:
    AttractorTrainer() : prev_coherence_(0.0f), stability_threshold_(0.0001f),
                         duplicate_threshold_(0.05f), pattern_count_(0) {}
    
    // Pattern discovery
    void update(float current_coherence, const std::vector<SHNodeCPU>& field);
    void try_store_pattern(const std::vector<SHNodeCPU>& field);
    
    // Query
    const std::vector<Pattern>& get_patterns() const { return patterns_; }
    uint32_t get_pattern_count() const { return pattern_count_; }
    bool is_stable() const { return abs_delta_ < stability_threshold_; }
    
    // Tuning
    void set_stability_threshold(float t) { stability_threshold_ = t; }
    void set_duplicate_threshold(float t) { duplicate_threshold_ = t; }
    
private:
    float prev_coherence_;
    float abs_delta_;
    float stability_threshold_;
    float duplicate_threshold_;
    
    std::vector<Pattern> patterns_;
    uint32_t pattern_count_;
    
    bool is_duplicate(const Pattern& p);
    float pattern_distance_packed(const Pattern& p1, const Pattern& p2);
};

// Instruction compiler (high-level → ISA)
class InstructionCompiler
{
public:
    // Simple DSL: "INJECT 0 0 0.1 0.0"
    bool compile_line(const std::string& line, Instruction& out);
    
    // Bulk compilation from program array
    bool compile_program(const std::vector<std::string>& program,
                        std::vector<Instruction>& out);
    
    // Pack instructions for GPU
    bool pack_instructions(const std::vector<Instruction>& instructions,
                          std::vector<InstructionPacked>& packed);
};

// GPU upload helper
class GPUInstructionBuffer
{
public:
    bool create(ID3D11Device* device, size_t num_instructions);
    bool upload(ID3D11DeviceContext* ctx, const std::vector<InstructionPacked>& packed);
    ID3D11ShaderResourceView* get_srv() const { return srv_; }
    
private:
    ID3D11Buffer* buffer_;
    ID3D11ShaderResourceView* srv_;
    size_t capacity_;
};
