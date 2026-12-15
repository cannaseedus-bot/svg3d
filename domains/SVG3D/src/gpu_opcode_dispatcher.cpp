#include "gpu_opcode_dispatcher.h"
#include <d3dcompiler.h>
#include <stdexcept>
#include <filesystem>
#include <cstdio>

namespace fs = std::filesystem;

GPUOpcodeDispatcher::~GPUOpcodeDispatcher()
{
    opcodeShaders.clear();
}

bool GPUOpcodeDispatcher::init(ID3D11Device* device_in, ID3D11DeviceContext* context_in)
{
    device = device_in;
    context = context_in;

    // Compile opcode kernels
    const char* opcodes[] = {
        "OP_INJECT_Main",
        "OP_PROPAGATE_Main",
        "OP_COLLAPSE_Main",
        "OP_NOP_Main"
    };

    const uint8_t opcode_values[] = {
        OP_INJECT,
        OP_PROPAGATE,
        OP_COLLAPSE,
        OP_HALT
    };

    for (size_t i = 0; i < 4; i++)
    {
        ComPtr<ID3D11ComputeShader> shader;
        if (!compile_shader("gpu/opcode_kernels.hlsl", opcodes[i], &shader))
        {
            printf("Failed to compile opcode kernel: %s\n", opcodes[i]);
            return false;
        }
        opcodeShaders[opcode_values[i]] = shader;
    }

    printf("✓ GPU opcode kernels compiled successfully\n");
    return true;
}

bool GPUOpcodeDispatcher::compile_shader(const char* filename, const char* entry_point, ID3D11ComputeShader** shader)
{
    // Try multiple paths
    std::vector<std::string> paths = {
        filename,
        std::string("../") + filename,
        std::string("../../") + filename,
    };

    ID3DBlob* blob = nullptr;
    ID3DBlob* errors = nullptr;

    for (const auto& path : paths)
    {
        if (fs::exists(path))
        {
            std::wstring wpath(path.begin(), path.end());
            HRESULT hr = D3DCompileFromFile(
                wpath.c_str(),
                nullptr,
                D3D_COMPILE_STANDARD_FILE_INCLUDE,
                entry_point,
                "cs_5_0",
                D3DCOMPILE_OPTIMIZATION_LEVEL3,
                0,
                &blob,
                &errors
            );

            if (FAILED(hr))
            {
                if (errors)
                {
                    printf("Shader compilation error in %s (%s): %s\n", 
                        path.c_str(), entry_point, (char*)errors->GetBufferPointer());
                    errors->Release();
                }
                if (blob) blob->Release();
                continue;
            }

            // Create shader
            hr = device->CreateComputeShader(
                blob->GetBufferPointer(),
                blob->GetBufferSize(),
                nullptr,
                shader
            );

            blob->Release();
            return SUCCEEDED(hr);
        }
    }

    printf("Shader file not found: %s\n", filename);
    return false;
}

bool GPUOpcodeDispatcher::create_buffer(
    size_t size,
    const void* initialData,
    bool isStructured,
    bool isUAV,
    UINT structureStride,
    ID3D11Buffer** buffer,
    ID3D11ShaderResourceView** srv,
    ID3D11UnorderedAccessView** uav
)
{
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = (UINT)size;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = 0;

    if (srv)
        desc.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
    if (uav)
        desc.BindFlags |= D3D11_BIND_UNORDERED_ACCESS;

    if (isStructured)
    {
        desc.StructureByteStride = structureStride;
        desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    }

    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = initialData;

    HRESULT hr = device->CreateBuffer(&desc, initialData ? &data : nullptr, buffer);
    if (FAILED(hr))
        return false;

    if (srv)
    {
        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        srvDesc.Format = DXGI_FORMAT_UNKNOWN;
        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
        srvDesc.Buffer.FirstElement = 0;
        srvDesc.Buffer.NumElements = (UINT)(size / (isStructured ? structureStride : 1));

        hr = device->CreateShaderResourceView(*buffer, &srvDesc, srv);
        if (FAILED(hr))
            return false;
    }

    if (uav)
    {
        D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc{};
        uavDesc.Format = DXGI_FORMAT_UNKNOWN;
        uavDesc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        uavDesc.Buffer.FirstElement = 0;
        uavDesc.Buffer.NumElements = (UINT)(size / sizeof(GPUSHNode));

        hr = device->CreateUnorderedAccessView(*buffer, &uavDesc, uav);
        if (FAILED(hr))
            return false;
    }

    return true;
}

void GPUOpcodeDispatcher::upload_nodes(const std::vector<GPUSHNode>& nodes)
{
    nodeCount = (uint32_t)nodes.size();

    size_t bufferSize = nodes.size() * sizeof(GPUSHNode);

    // Create input buffer
    if (!nodeBufferIn)
    {
        if (!create_buffer(bufferSize, nodes.data(), true, false, sizeof(GPUSHNode), &nodeBufferIn, &nodeInSRV))
            throw std::runtime_error("Failed to create node input buffer");
    }

    // Create output buffer (with UAV)
    if (!nodeBufferOut)
    {
        if (!create_buffer(bufferSize, nodes.data(), true, true, sizeof(GPUSHNode), &nodeBufferOut, nullptr, &nodeOutUAV))
            throw std::runtime_error("Failed to create node output buffer");
    }

    // Create staging buffer for readback
    if (!nodeBufferStaging)
    {
        D3D11_BUFFER_DESC stagingDesc{};
        stagingDesc.ByteWidth = (UINT)bufferSize;
        stagingDesc.Usage = D3D11_USAGE_STAGING;
        stagingDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

        if (FAILED(device->CreateBuffer(&stagingDesc, nullptr, &nodeBufferStaging)))
            throw std::runtime_error("Failed to create staging buffer");
    }

    // Upload initial data
    context->UpdateSubresource(nodeBufferIn.Get(), 0, nullptr, nodes.data(), 0, 0);
}

void GPUOpcodeDispatcher::execute_program(const std::vector<Instruction>& program)
{
    for (const auto& ins : program)
    {
        if (ins.op == OP_HALT)
            break;

        execute_instruction(ins);
    }
}

void GPUOpcodeDispatcher::execute_instruction(const Instruction& ins)
{
    // Create instruction buffer if not present
    if (!instructionBuffer)
    {
        Instr32 instr32{};
        if (!create_buffer(sizeof(Instr32), &instr32, true, false, sizeof(Instr32), &instructionBuffer, &instructionSRV))
            throw std::runtime_error("Failed to create instruction buffer");
    }

    // Convert instruction to GPU format and upload
    Instr32 instr32{};
    instr32.op = ins.op;
    instr32.flags = ins.flags;
    instr32.a = ins.a;
    instr32.b = ins.b;
    instr32.c = ins.c;
    instr32.f0 = ins.f0;
    instr32.f1 = ins.f1;

    context->UpdateSubresource(instructionBuffer.Get(), 0, nullptr, &instr32, 0, 0);

    dispatch_opcode(ins.op, ins);
}

void GPUOpcodeDispatcher::dispatch_opcode(uint8_t opcode, const Instruction& ins)
{
    auto it = opcodeShaders.find(opcode);
    if (it == opcodeShaders.end())
    {
        printf("Warning: No shader for opcode %u\n", opcode);
        return;
    }

    // Set shader
    context->CSSetShader(it->second.Get(), nullptr, 0);

    // Set resources
    context->CSSetShaderResources(0, 1, instructionSRV.GetAddressOf());
    context->CSSetShaderResources(1, 1, nodeInSRV.GetAddressOf());
    context->CSSetUnorderedAccessViews(0, 1, nodeOutUAV.GetAddressOf(), nullptr);

    // Dispatch
    uint32_t groupCount = (nodeCount + 255) / 256;
    context->Dispatch(groupCount, 1, 1);

    // Barrier to ensure writes complete
    ID3D11UnorderedAccessView* nullUAV = nullptr;
    context->CSSetUnorderedAccessViews(0, 1, &nullUAV, nullptr);

    // Swap buffers for next instruction
    swap_buffers();
}

void GPUOpcodeDispatcher::swap_buffers()
{
    // Swap node buffers
    ComPtr<ID3D11Buffer> tempBuf = nodeBufferIn;
    nodeBufferIn = nodeBufferOut;
    nodeBufferOut = tempBuf;

    // Recreate SRV for new input buffer
    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = DXGI_FORMAT_UNKNOWN;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    srvDesc.Buffer.FirstElement = 0;
    srvDesc.Buffer.NumElements = nodeCount;
    
    nodeInSRV.Reset();
    device->CreateShaderResourceView(nodeBufferIn.Get(), &srvDesc, &nodeInSRV);

    // Recreate UAV for new output buffer
    D3D11_UNORDERED_ACCESS_VIEW_DESC uavDesc{};
    uavDesc.Format = DXGI_FORMAT_UNKNOWN;
    uavDesc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    uavDesc.Buffer.FirstElement = 0;
    uavDesc.Buffer.NumElements = nodeCount;

    nodeOutUAV.Reset();
    device->CreateUnorderedAccessView(nodeBufferOut.Get(), &uavDesc, &nodeOutUAV);
}

void GPUOpcodeDispatcher::download_nodes(std::vector<GPUSHNode>& nodes_out)
{
    if (nodes_out.size() != nodeCount)
        nodes_out.resize(nodeCount);

    // Copy from GPU to staging
    context->CopyResource(nodeBufferStaging.Get(), nodeBufferIn.Get());

    // Map staging buffer
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context->Map(nodeBufferStaging.Get(), 0, D3D11_MAP_READ, 0, &mapped)))
    {
        memcpy(nodes_out.data(), mapped.pData, nodeCount * sizeof(GPUSHNode));
        context->Unmap(nodeBufferStaging.Get(), 0);
    }
}
