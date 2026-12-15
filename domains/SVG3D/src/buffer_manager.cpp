#include "buffer_manager.h"

BufferManager::BufferManager(ID3D11Device* device)
    : device_(device)
{
}

BufferManager::~BufferManager()
{
}

bool BufferManager::createStructuredBuffer(size_t element_count, size_t element_size,
                                           const void* initial_data,
                                           ID3D11Buffer** out_buffer)
{
    D3D11_BUFFER_DESC desc = {};
    desc.ByteWidth = (UINT)(element_count * element_size);
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
    desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    desc.StructureByteStride = (UINT)element_size;

    D3D11_SUBRESOURCE_DATA init = {};
    init.pSysMem = initial_data;

    HRESULT hr = device_->CreateBuffer(&desc, initial_data ? &init : nullptr, out_buffer);
    return SUCCEEDED(hr);
}

bool BufferManager::createStagingBuffer(size_t size, ID3D11Buffer** out_buffer)
{
    D3D11_BUFFER_DESC desc = {};
    desc.ByteWidth = (UINT)size;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

    HRESULT hr = device_->CreateBuffer(&desc, nullptr, out_buffer);
    return SUCCEEDED(hr);
}

bool BufferManager::readbackBuffer(ID3D11DeviceContext* ctx,
                                   ID3D11Buffer* src, ID3D11Buffer* staging,
                                   size_t size, void* out_data)
{
    ctx->CopyResource(staging, src);

    D3D11_MAPPED_SUBRESOURCE mapped = {};
    HRESULT hr = ctx->Map(staging, 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr)) return false;

    memcpy(out_data, mapped.pData, size);
    ctx->Unmap(staging, 0);

    return true;
}
