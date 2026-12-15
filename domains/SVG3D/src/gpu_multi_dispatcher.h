#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <vector>
#include "vm_instruction.h"

using Microsoft::WRL::ComPtr;

class GPUMultiDispatcher
{
public:
    GPUMultiDispatcher();
    ~GPUMultiDispatcher();

    bool init(ID3D11Device* device, ID3D11DeviceContext* context);

    // Execute program using multi-pass architecture
    bool execute_program_multipass(
        const std::vector<Instruction>& program,
        uint32_t node_count
    );

    // Get results
    std::vector<float> get_node_state() const;

private:
    enum PassType
    {
        PASS_INJECT = 1,
        PASS_PROPAGATE = 2,
        PASS_ROUTE = 5,
        PASS_READ = 3,
        PASS_COLLAPSE = 8,
    };

    struct DispatchPass
    {
        PassType type;
        std::vector<Instruction> instructions;
    };

    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;

    ComPtr<ID3D11ComputeShader> shader_inject_;
    ComPtr<ID3D11ComputeShader> shader_propagate_;
    ComPtr<ID3D11ComputeShader> shader_route_;
    ComPtr<ID3D11ComputeShader> shader_read_;
    ComPtr<ID3D11ComputeShader> shader_collapse_;

    ComPtr<ID3D11Buffer> program_buffer_;
    ComPtr<ID3D11ShaderResourceView> program_srv_;

    ComPtr<ID3D11Buffer> nodes_buffer_a_;
    ComPtr<ID3D11Buffer> nodes_buffer_b_;
    ComPtr<ID3D11UnorderedAccessView> nodes_uav_a_;
    ComPtr<ID3D11UnorderedAccessView> nodes_uav_b_;
    ComPtr<ID3D11ShaderResourceView> nodes_srv_a_;
    ComPtr<ID3D11ShaderResourceView> nodes_srv_b_;

    ComPtr<ID3D11Buffer> dispatch_config_cbuffer_;

    std::vector<DispatchPass> passes_;
    uint32_t max_nodes_;

    bool build_passes(const std::vector<Instruction>& program);
    bool execute_pass(const DispatchPass& pass, uint32_t node_count, bool& swap);
    bool load_shaders();
};
