#pragma once

// Minimal WebView2.h stub for testing/compilation
// Real WebView2 SDK not available in this environment

#ifndef WEBVIEW2_H
#define WEBVIEW2_H

#include <windows.h>

// Forward declarations only - actual implementation is in DLL at runtime
struct ICoreWebView2;
struct ICoreWebView2Controller;
struct ICoreWebView2Environment;

typedef void* PVOID;

// Callback function prototypes
typedef HRESULT (STDMETHODCALLTYPE *CreateCoreWebView2EnvironmentCompletedHandler)(
    HRESULT result,
    ICoreWebView2Environment* env);

typedef HRESULT (STDMETHODCALLTYPE *CreateCoreWebView2ControllerCompletedHandler)(
    HRESULT result,
    ICoreWebView2Controller* controller);

// COM Callback wrapper interface (minimal)
template<typename Handler>
class Callback {
public:
    Callback(Handler handler) : m_handler(handler) {}
    Handler* Get() { return (Handler*)this; }
private:
    Handler m_handler;
};

// Main API function stub
inline HRESULT CreateCoreWebView2EnvironmentWithOptions(
    PCWSTR browserExecutableFolder,
    PCWSTR userDataFolder,
    void* environmentOptions,
    void* completedHandler) {
    return E_NOTIMPL;
}

#endif // WEBVIEW2_H

