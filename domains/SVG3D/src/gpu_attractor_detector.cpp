#include "gpu_attractor_detector.h"
#include <cstdio>
#include <d3dcompiler.h>
#include <cstring>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

GPUAttractorDetector::GPUAttractorDetector()
    : max_nodes_(0), max_attractors_(0)
{
}

GPUAttractorDetector::~GPUAttractorDetector()
{
}

bool GPUAttractorDetector::init(ID3D11Device* device, ID3D11DeviceContext* context)
{
    device_ = device;
    context_ = context;
    max_nodes_ = 10000;
    max_attractors_ = 100;

    // Compile compute_signatures shader
    ComPtr<ID3DBlob> blob;
    ComPtr<ID3DBlob> error;
    HRESULT hr = D3DCompileFromFile(
        L"gpu/attractor_detection_kernel.hlsl",
        nullptr,
        nullptr,
        "compute_signatures",
        "cs_5_0",
        D3DCOMPILE_OPTIMIZATION_LEVEL3,
        0,
        &blob,
        &error
    );

    if (FAILED(hr))
    {
        printf("Failed to compile compute_signatures: %p\n", hr);
        if (error)
            printf("Error: %s\n", (const char*)error->GetBufferPointer());
        return false;
    }

    hr = device->CreateComputeShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &compute_sigs_shader_);
    if (FAILED(hr))
    {
        printf("Failed to create compute_signatures shader\n");
        return false;
    }

    // Compile update_attractors shader
    hr = D3DCompileFromFile(
        L"gpu/attractor_detection_kernel.hlsl",
        nullptr,
        nullptr,
        "update_attractors",
        "cs_5_0",
        D3DCOMPILE_OPTIMIZATION_LEVEL3,
        0,
        &blob,
        &error
    );

    if (FAILED(hr))
    {
        printf("Failed to compile update_attractors: %p\n", hr);
        return false;
    }

    hr = device->CreateComputeShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &update_attr_shader_);
    if (FAILED(hr))
    {
        printf("Failed to create update_attractors shader\n");
        return false;
    }

    // Create buffers
    D3D11_BUFFER_DESC buf_desc = {};
    buf_desc.ByteWidth = max_nodes_ * sizeof(PatternSignature);
    buf_desc.Usage = D3D11_USAGE_DEFAULT;
    buf_desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;
    buf_desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    buf_desc.StructureByteStride = sizeof(PatternSignature);

    hr = device->CreateBuffer(&buf_desc, nullptr, &pattern_sigs_buffer_);
    if (FAILED(hr)) return false;

    D3D11_UNORDERED_ACCESS_VIEW_DESC uav_desc = {};
    uav_desc.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
    uav_desc.Buffer.NumElements = max_nodes_;
    hr = device->CreateUnorderedAccessView(pattern_sigs_buffer_.Get(), &uav_desc, &pattern_sigs_uav_);
    if (FAILED(hr)) return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
    srv_desc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    srv_desc.Buffer.NumElements = max_nodes_;
    hr = device->CreateShaderResourceView(pattern_sigs_buffer_.Get(), &srv_desc, &pattern_sigs_srv_);
    if (FAILED(hr)) return false;

    // Cluster assignment buffer
    buf_desc.ByteWidth = max_nodes_ * sizeof(uint32_t);
    buf_desc.StructureByteStride = sizeof(uint32_t);
    hr = device->CreateBuffer(&buf_desc, nullptr, &cluster_assignment_buffer_);
    if (FAILED(hr)) return false;

    uav_desc.Buffer.NumElements = max_nodes_;
    hr = device->CreateUnorderedAccessView(cluster_assignment_buffer_.Get(), &uav_desc, &cluster_assignment_uav_);
    if (FAILED(hr)) return false;

    srv_desc.Buffer.NumElements = max_nodes_;
    hr = device->CreateShaderResourceView(cluster_assignment_buffer_.Get(), &srv_desc, &cluster_assignment_srv_);
    if (FAILED(hr)) return false;

    // Attractor centroids buffer
    buf_desc.ByteWidth = max_attractors_ * 3 * sizeof(float);
    buf_desc.StructureByteStride = sizeof(float);
    hr = device->CreateBuffer(&buf_desc, nullptr, &attractor_centroids_buffer_);
    if (FAILED(hr)) return false;

    uav_desc.Buffer.NumElements = max_attractors_ * 3;
    hr = device->CreateUnorderedAccessView(attractor_centroids_buffer_.Get(), &uav_desc, &attractor_centroids_uav_);
    if (FAILED(hr)) return false;

    srv_desc.Buffer.NumElements = max_attractors_ * 3;
    hr = device->CreateShaderResourceView(attractor_centroids_buffer_.Get(), &srv_desc, &attractor_centroids_srv_);
    if (FAILED(hr)) return false;

    // Constant buffer
    buf_desc.ByteWidth = 16;
    buf_desc.Usage = D3D11_USAGE_DYNAMIC;
    buf_desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    buf_desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    buf_desc.MiscFlags = 0;
    buf_desc.StructureByteStride = 0;

    hr = device->CreateBuffer(&buf_desc, nullptr, &node_config_cbuffer_);
    if (FAILED(hr)) return false;

    printf("GPU Attractor Detector initialized successfully\n");
    return true;
}

bool GPUAttractorDetector::compute_signatures(
    ID3D11ShaderResourceView* nodes_srv,
    uint32_t node_count,
    uint32_t band_count)
{
    if (node_count > max_nodes_)
        return false;

    // Update constant buffer
    D3D11_MAPPED_SUBRESOURCE mapped;
    HRESULT hr = context_->Map(node_config_cbuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr)) return false;

    uint32_t* config = (uint32_t*)mapped.pData;
    config[0] = node_count;
    config[1] = band_count;
    config[2] = max_attractors_;
    config[3] = 0;  // padding

    context_->Unmap(node_config_cbuffer_.Get(), 0);

    // Set up shader and resources
    context_->CSSetShader(compute_sigs_shader_.Get(), nullptr, 0);
    context_->CSSetConstantBuffers(0, 1, node_config_cbuffer_.GetAddressOf());
    context_->CSSetShaderResources(0, 1, &nodes_srv);

    ID3D11UnorderedAccessView* uavs[] = { pattern_sigs_uav_.Get(), cluster_assignment_uav_.Get(), attractor_centroids_uav_.Get() };
    context_->CSSetUnorderedAccessViews(0, 3, uavs, nullptr);

    // Dispatch
    uint32_t thread_groups = (node_count + 255) / 256;
    context_->Dispatch(thread_groups, 1, 1);

    // Clear bindings
    ID3D11UnorderedAccessView* null_uavs[] = { nullptr, nullptr, nullptr };
    context_->CSSetUnorderedAccessViews(0, 3, null_uavs, nullptr);

    printf("Computed signatures for %u nodes\n", node_count);
    return true;
}

bool GPUAttractorDetector::update_attractors(uint32_t attractor_count)
{
    if (attractor_count > max_attractors_)
        return false;

    // Update constant buffer
    D3D11_MAPPED_SUBRESOURCE mapped;
    HRESULT hr = context_->Map(node_config_cbuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr)) return false;

    uint32_t* config = (uint32_t*)mapped.pData;
    config[2] = attractor_count;

    context_->Unmap(node_config_cbuffer_.Get(), 0);

    // Set shader and resources
    context_->CSSetShader(update_attr_shader_.Get(), nullptr, 0);
    context_->CSSetConstantBuffers(0, 1, node_config_cbuffer_.GetAddressOf());

    ID3D11ShaderResourceView* srvs[] = { cluster_assignment_srv_.Get(), pattern_sigs_srv_.Get() };
    context_->CSSetShaderResources(0, 2, srvs);

    ID3D11UnorderedAccessView* uavs[] = { attractor_centroids_uav_.Get() };
    context_->CSSetUnorderedAccessViews(0, 1, uavs, nullptr);

    // Dispatch
    uint32_t thread_groups = (attractor_count + 255) / 256;
    context_->Dispatch(thread_groups, 1, 1);

    // Clear bindings
    ID3D11UnorderedAccessView* null_uavs[] = { nullptr };
    context_->CSSetUnorderedAccessViews(0, 1, null_uavs, nullptr);

    printf("Updated %u attractor clusters\n", attractor_count);
    return true;
}

std::vector<PatternSignature> GPUAttractorDetector::get_signatures() const
{
    // TODO: Read back from GPU buffer
    return std::vector<PatternSignature>();
}

std::vector<uint32_t> GPUAttractorDetector::get_cluster_assignments() const
{
    // TODO: Read back from GPU buffer
    return std::vector<uint32_t>();
}

std::vector<float> GPUAttractorDetector::get_attractor_centroids() const
{
    // TODO: Read back from GPU buffer
    return std::vector<float>();
}
