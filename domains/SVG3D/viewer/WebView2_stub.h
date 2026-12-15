#pragma once

// Minimal WebView2.h stub for compilation
// This allows compilation without full WebView2 SDK installed

typedef void* ICoreWebView2;
typedef void* ICoreWebView2Controller;
typedef void* ICoreWebView2Environment;
typedef void* ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler;
typedef void* ICoreWebView2CreateCoreWebView2ControllerCompletedHandler;

typedef HRESULT (*CreateCoreWebView2EnvironmentCompletedHandler)(HRESULT result, ICoreWebView2Environment* env);
typedef HRESULT (*CreateCoreWebView2ControllerCompletedHandler)(HRESULT result, ICoreWebView2Controller* controller);

inline HRESULT CreateCoreWebView2EnvironmentWithOptions(
    PCWSTR browserExecutableFolder,
    PCWSTR userDataFolder,
    ICoreWebView2EnvironmentOptions* environmentOptions,
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler completedHandler) {
    return S_OK;
}
