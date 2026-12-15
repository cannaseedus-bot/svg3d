#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <vector>
#include <unordered_map>
#include "vm_instruction.h"

using Microsoft::WRL::ComPtr;

// GPU-compatible instruction format
#pragma pack(push, 1)
struct Instr32
{
    uint32_t op;
    uint32_t flags;
    uint32_t a, b, c;
    float f0, f1, f2, f3;
};
#pragma pack(pop)

// GPU node state
struct GPUSHNode
{
    float sh[SH_BANDS * 2];
    uint32_t neighborCount;
    uint32_t neighbors[6];
    uint32_t pad[2];
};

class GPUOpcodeDispatcher
{
public:
    GPUOpcodeDispatcher() = default;
    ~GPUOpcodeDispatcher();

    // Initialize GPU resources and compile opcode kernels
    bool init(ID3D11Device* device, ID3D11DeviceContext* context);

    // Upload node state and topology
    void upload_nodes(const std::vector<GPUSHNode>& nodes);

    // Execute instruction stream sequentially
    // Each opcode triggers a separate GPU dispatch call
    void execute_program(const std::vector<Instruction>& program);

    // Execute a single instruction
    void execute_instruction(const Instruction& ins);

    // Read results back to CPU
    void download_nodes(std::vector<GPUSHNode>& nodes_out);

    // Accessors
    uint32_t get_node_count() const { return nodeCount; }

private:
    // Device & context
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;

    // Opcode compute shaders (one per opcode type)
    std::unordered_map<uint8_t, ComPtr<ID3D11ComputeShader>> opcodeShaders;

    // Instruction upload buffer (constant, for current instruction)
    ComPtr<ID3D11Buffer> instructionBuffer;
    ComPtr<ID3D11ShaderResourceView> instructionSRV;

    // Node buffers (double-buffered)
    ComPtr<ID3D11Buffer> nodeBufferIn;
    ComPtr<ID3D11Buffer> nodeBufferOut;
    ComPtr<ID3D11Buffer> nodeBufferStaging;

    ComPtr<ID3D11ShaderResourceView> nodeInSRV;
    ComPtr<ID3D11UnorderedAccessView> nodeOutUAV;

    // State
    uint32_t nodeCount = 0;

    // Compile a single compute shader for given entry point
    bool compile_shader(const char* filename, const char* entry_point, ID3D11ComputeShader** shader);

    // Create buffers
    bool create_buffer(
        size_t size,
        const void* initialData,
        bool isStructured,
        bool isUAV,
        UINT structureStride,
        ID3D11Buffer** buffer,
        ID3D11ShaderResourceView** srv = nullptr,
        ID3D11UnorderedAccessView** uav = nullptr
    );

    // Swap buffers for next iteration
    void swap_buffers();

    // Dispatch a single opcode kernel
    void dispatch_opcode(uint8_t opcode, const Instruction& ins);
};
