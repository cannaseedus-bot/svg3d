#include "gpu_multi_dispatcher.h"
#include <cstdio>
#include <d3dcompiler.h>
#include <algorithm>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

GPUMultiDispatcher::GPUMultiDispatcher()
    : max_nodes_(10000)
{
}

GPUMultiDispatcher::~GPUMultiDispatcher()
{
}

bool GPUMultiDispatcher::init(ID3D11Device* device, ID3D11DeviceContext* context)
{
    device_ = device;
    context_ = context;

    printf("Multi-Dispatcher: Loading shaders...\n");

    if (!load_shaders())
        return false;

    // Create node state buffers
    D3D11_BUFFER_DESC buf_desc = {};
    buf_desc.ByteWidth = max_nodes_ * sizeof(float);
    buf_desc.Usage = D3D11_USAGE_DEFAULT;
    buf_desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
    buf_desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    buf_desc.StructureByteStride = sizeof(float);

    HRESULT hr = device->CreateBuffer(&buf_desc, nullptr, &nodes_buffer_a_);
    if (FAILED(hr)) return false;

    hr = device->CreateBuffer(&buf_desc, nullptr, &nodes_buffer_b_);
    if (FAILED(hr)) return false;

    // Create UAVs
    D3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc = {};
    uav_desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    uav_desc.Buffer.NumElements = max_nodes_;

    hr = device->CreateUnorderedAccessView(nodes_buffer_a_.Get(), &uav_desc, &nodes_uav_a_);
    if (FAILED(hr)) return false;

    hr = device->CreateUnorderedAccessView(nodes_buffer_b_.Get(), &uav_desc, &nodes_uav_b_);
    if (FAILED(hr)) return false;

    // Create SRVs
    D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
    srv_desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    srv_desc.Buffer.NumElements = max_nodes_;

    hr = device->CreateShaderResourceView(nodes_buffer_a_.Get(), &srv_desc, &nodes_srv_a_);
    if (FAILED(hr)) return false;

    hr = device->CreateShaderResourceView(nodes_buffer_b_.Get(), &srv_desc, &nodes_srv_b_);
    if (FAILED(hr)) return false;

    // Create program buffer
    buf_desc.ByteWidth = 10000 * sizeof(Instruction);
    buf_desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    buf_desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    buf_desc.StructureByteStride = sizeof(Instruction);

    hr = device->CreateBuffer(&buf_desc, nullptr, &program_buffer_);
    if (FAILED(hr)) return false;

    srv_desc.Buffer.NumElements = 10000;
    hr = device->CreateShaderResourceView(program_buffer_.Get(), &srv_desc, &program_srv_);
    if (FAILED(hr)) return false;

    // Create dispatch config constant buffer
    buf_desc.ByteWidth = 16;
    buf_desc.Usage = D3D11_USAGE_DYNAMIC;
    buf_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    buf_desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    buf_desc.MiscFlags = 0;
    buf_desc.StructureByteStride = 0;

    hr = device->CreateBuffer(&buf_desc, nullptr, &dispatch_config_cbuffer_);
    if (FAILED(hr)) return false;

    printf("Multi-Dispatcher: Initialized successfully\n");
    return true;
}

bool GPUMultiDispatcher::load_shaders()
{
    // Load and compile each pass shader
    ComPtr<ID3DBlob> blob, error;

    auto compile_shader = [this, &blob, &error](
        const char* entry_point,
        ComPtr<ID3D11ComputeShader>& out_shader) -> bool
    {
        HRESULT hr = D3DCompileFromFile(
            L"gpu/multi_dispatch_orchestrator.hlsl",
            nullptr,
            nullptr,
            entry_point,
            "cs_5_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3,
            0,
            &blob,
            &error
        );

        if (FAILED(hr))
        {
            printf("  Failed to compile %s\n", entry_point);
            if (error) printf("  Error: %s\n", (const char*)error->GetBufferPointer());
            return false;
        }

        hr = device_->CreateComputeShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &out_shader);
        if (FAILED(hr))
        {
            printf("  Failed to create shader %s\n", entry_point);
            return false;
        }

        printf("  Loaded: %s\n", entry_point);
        return true;
    };

    if (!compile_shader("pass_inject", shader_inject_)) return false;
    if (!compile_shader("pass_propagate", shader_propagate_)) return false;
    if (!compile_shader("pass_route", shader_route_)) return false;
    if (!compile_shader("pass_read", shader_read_)) return false;
    if (!compile_shader("pass_collapse", shader_collapse_)) return false;

    return true;
}

bool GPUMultiDispatcher::build_passes(const std::vector<Instruction>& program)
{
    passes_.clear();

    // Group instructions by type
    std::vector<Instruction> inject_instrs;
    std::vector<Instruction> propagate_instrs;
    std::vector<Instruction> route_instrs;
    std::vector<Instruction> read_instrs;

    for (const auto& instr : program)
    {
        switch (instr.op)
        {
        case 1:  // OP_INJECT
            inject_instrs.push_back(instr);
            break;
        case 2:  // OP_PROPAGATE
            propagate_instrs.push_back(instr);
            break;
        case 5:  // OP_ROUTE
            route_instrs.push_back(instr);
            break;
        case 3:  // OP_READ
            read_instrs.push_back(instr);
            break;
        }
    }

    // Create passes in order
    if (!inject_instrs.empty())
    {
        passes_.push_back({ PASS_INJECT, inject_instrs });
    }
    if (!propagate_instrs.empty())
    {
        passes_.push_back({ PASS_PROPAGATE, propagate_instrs });
    }
    if (!route_instrs.empty())
    {
        passes_.push_back({ PASS_ROUTE, route_instrs });
    }
    if (!read_instrs.empty())
    {
        passes_.push_back({ PASS_READ, read_instrs });
    }

    // Always end with collapse
    passes_.push_back({ PASS_COLLAPSE, {} });

    printf("Multi-Dispatcher: Built %zu passes\n", passes_.size());
    return true;
}

bool GPUMultiDispatcher::execute_pass(
    const DispatchPass& pass,
    uint32_t node_count,
    bool& swap)
{
    ID3D11ComputeShader* shader = nullptr;
    const char* pass_name = "unknown";

    switch (pass.type)
    {
    case PASS_INJECT:
        shader = shader_inject_.Get();
        pass_name = "INJECT";
        break;
    case PASS_PROPAGATE:
        shader = shader_propagate_.Get();
        pass_name = "PROPAGATE";
        break;
    case PASS_ROUTE:
        shader = shader_route_.Get();
        pass_name = "ROUTE";
        break;
    case PASS_READ:
        shader = shader_read_.Get();
        pass_name = "READ";
        break;
    case PASS_COLLAPSE:
        shader = shader_collapse_.Get();
        pass_name = "COLLAPSE";
        break;
    }

    if (!shader) return false;

    // Update config
    D3D11_MAPPED_SUBRESOURCE mapped;
    HRESULT hr = context_->Map(dispatch_config_cbuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr)) return false;

    uint32_t* config = (uint32_t*)mapped.pData;
    config[0] = (uint32_t)pass.type;
    config[1] = 0;  // instruction_start
    config[2] = (uint32_t)pass.instructions.size();
    config[3] = node_count;

    context_->Unmap(dispatch_config_cbuffer_.Get(), 0);

    // Set shader
    context_->CSSetShader(shader, nullptr, 0);
    context_->CSSetConstantBuffers(0, 1, dispatch_config_cbuffer_.GetAddressOf());

    // Set inputs (swap which buffer is input)
    if (swap)
    {
        context_->CSSetShaderResources(1, 1, nodes_srv_b_.GetAddressOf());
    }
    else
    {
        context_->CSSetShaderResources(1, 1, nodes_srv_a_.GetAddressOf());
    }

    // Set output
    ID3D11UnorderedAccessView* out_uav = swap ? nodes_uav_a_.Get() : nodes_uav_b_.Get();
    context_->CSSetUnorderedAccessViews(0, 1, &out_uav, nullptr);

    // Dispatch
    uint32_t thread_groups = (node_count + 255) / 256;
    context_->Dispatch(thread_groups, 1, 1);

    printf("  Pass: %s (%u threads)\n", pass_name, thread_groups * 256);

    // Clear UAV
    ID3D11UnorderedAccessView* null_uav = nullptr;
    context_->CSSetUnorderedAccessViews(0, 1, &null_uav, nullptr);

    swap = !swap;
    return true;
}

bool GPUMultiDispatcher::execute_program_multipass(
    const std::vector<Instruction>& program,
    uint32_t node_count)
{
    if (node_count > max_nodes_) return false;

    printf("Multi-Dispatcher: Executing program (%zu instructions, %u nodes)\n",
        program.size(), node_count);

    // Build passes
    if (!build_passes(program))
        return false;

    // Update program buffer
    D3D11_MAPPED_SUBRESOURCE mapped;
    HRESULT hr = context_->Map(program_buffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr)) return false;

    std::memcpy(mapped.pData, program.data(), program.size() * sizeof(Instruction));
    context_->Unmap(program_buffer_.Get(), 0);

    // Execute passes
    bool swap = false;
    for (const auto& pass : passes_)
    {
        if (!execute_pass(pass, node_count, swap))
            return false;
    }

    printf("Multi-Dispatcher: Execution complete\n");
    return true;
}

std::vector<float> GPUMultiDispatcher::get_node_state() const
{
    // TODO: Read back GPU buffer to CPU
    return std::vector<float>();
}
