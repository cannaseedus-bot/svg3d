#pragma once

#include <DirectXMath.h>
#include <d3d11.h>

using namespace DirectX;

class Runtime
{
public:
    Runtime();
    ~Runtime();

    bool init();
    void shutdown();
    bool running() const;

    // Accessors
    ID3D11Device* device() { return device_; }
    ID3D11DeviceContext* context() { return context_; }
    IDXGISwapChain* swapchain() { return swapchain_; }

    // Shader loading
    ID3D11ComputeShader* loadComputeShader(const char* filename, const char* entry);

    // Frame management
    void beginFrame();
    void endFrame();

private:
    ID3D11Device* device_;
    ID3D11DeviceContext* context_;
    IDXGISwapChain* swapchain_;
    ID3D11RenderTargetView* rtv_;

    bool running_;

    bool initD3D11();
};
