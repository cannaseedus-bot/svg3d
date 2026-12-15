#include "runtime.h"
#include <d3dcompiler.h>
#include <stdio.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

Runtime::Runtime()
    : device_(nullptr), context_(nullptr), swapchain_(nullptr),
      rtv_(nullptr), running_(true)
{
}

Runtime::~Runtime()
{
    shutdown();
}

bool Runtime::init()
{
    return initD3D11();
}

bool Runtime::initD3D11()
{
    // For now, we'll create a minimal DX11 setup
    // In a full implementation, create window, device, swapchain, etc.

    HRESULT hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        0,
        nullptr,
        0,
        D3D11_SDK_VERSION,
        &device_,
        nullptr,
        &context_
    );

    if (FAILED(hr))
    {
        printf("Failed to create D3D11 device: 0x%08X\n", hr);
        return false;
    }

    printf("✓ D3D11 device created\n");
    return true;
}

void Runtime::shutdown()
{
    if (rtv_) rtv_->Release();
    if (swapchain_) swapchain_->Release();
    if (context_) context_->Release();
    if (device_) device_->Release();
}

bool Runtime::running() const
{
    return running_;
}

ID3D11ComputeShader* Runtime::loadComputeShader(const char* filename, const char* entry)
{
    ID3DBlob* code = nullptr;
    ID3DBlob* error = nullptr;

    HRESULT hr = D3DCompileFromFile(
        (LPCWSTR)filename,
        nullptr,
        nullptr,
        entry,
        "cs_5_0",
        0,
        0,
        &code,
        &error
    );

    if (FAILED(hr))
    {
        if (error)
        {
            printf("Shader compile error: %s\n", (char*)error->GetBufferPointer());
            error->Release();
        }
        return nullptr;
    }

    ID3D11ComputeShader* cs = nullptr;
    hr = device_->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &cs);
    code->Release();

    if (FAILED(hr))
    {
        printf("Failed to create compute shader: 0x%08X\n", hr);
        return nullptr;
    }

    return cs;
}

void Runtime::beginFrame()
{
}

void Runtime::endFrame()
{
}
