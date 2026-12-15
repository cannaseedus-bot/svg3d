#pragma once

#include <d3d11.h>
#include <vector>
#include "optical_processor.h"

class BufferManager
{
public:
    BufferManager(ID3D11Device* device);
    ~BufferManager();

    // Create structured buffer
    bool createStructuredBuffer(size_t element_count, size_t element_size,
                              const void* initial_data,
                              ID3D11Buffer** out_buffer);

    // Create staging buffer for readback
    bool createStagingBuffer(size_t size, ID3D11Buffer** out_buffer);

    // Copy buffer GPU → CPU
    bool readbackBuffer(ID3D11DeviceContext* ctx,
                       ID3D11Buffer* src, ID3D11Buffer* staging,
                       size_t size, void* out_data);

private:
    ID3D11Device* device_;
};
