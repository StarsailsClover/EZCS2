#ifdef _WIN32

#include "RenderHook_Generic.hpp"
#include <MinHook.h>
#include <iostream>
#include <fstream>

#pragma comment(lib, "d3d11.lib")

namespace ezcs2 {
namespace hook {

static void LogHookError(const std::string& msg) {
    std::ofstream ofs("C:\\ezcs2_probe.log", std::ios::app);
    if(ofs.is_open()) {
        ofs << "[MinHook] " << msg << std::endl;
    }
}

RenderHook_Generic* RenderHook_Generic::instance_ = nullptr;

RenderHook_Generic::RenderHook_Generic()
    : swapChain_(nullptr), originalPresent_(nullptr) {
    instance_ = this;
}

RenderHook_Generic::~RenderHook_Generic() {
    Shutdown();
    instance_ = nullptr;
}

bool RenderHook_Generic::SetupDummyDevice() {
    WNDCLASSEXW wc = { sizeof(WNDCLASSEXW), CS_HREDRAW | CS_VREDRAW, DefWindowProc, 0, 0, GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr, L"DummyWindow", nullptr };
    RegisterClassExW(&wc);
    HWND dummyWindow = CreateWindowW(wc.lpszClassName, L"Dummy", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);

    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 1;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = dummyWindow;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    IDXGISwapChain* swapChain = nullptr;
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    D3D_FEATURE_LEVEL featureLevel;

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &sd, &swapChain, &device, &featureLevel, &context
    );

    if (FAILED(hr)) {
        DestroyWindow(dummyWindow);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return false;
    }

    void** vtable = *reinterpret_cast<void***>(swapChain);
    
    // 初始化 MinHook
    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
        LogHookError(std::string("MH_Initialize failed: ") + MH_StatusToString(status));
    }

    // Hook Present (索引 8)
    status = MH_CreateHook(vtable[8], &RenderHook_Generic::HookedPresent, reinterpret_cast<void**>(&originalPresent_));
    if (status != MH_OK) {
        LogHookError(std::string("MH_CreateHook for Present failed: ") + MH_StatusToString(status));
    }

    swapChain->Release();
    device->Release();
    context->Release();
    DestroyWindow(dummyWindow);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);

    return true;
}

bool RenderHook_Generic::Initialize(RenderCallback callback) {
    renderCallback_ = callback;

    if (!SetupDummyDevice()) {
        LogHookError("SetupDummyDevice failed");
        return false;
    }

    MH_STATUS status = MH_EnableHook(MH_ALL_HOOKS);
    if (status != MH_OK) {
        LogHookError(std::string("MH_EnableHook failed: ") + MH_StatusToString(status));
        return false;
    }

    return true;
}

void RenderHook_Generic::Shutdown() {
    MH_DisableHook(MH_ALL_HOOKS);
    MH_Uninitialize();
}

HRESULT __stdcall RenderHook_Generic::HookedPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags) {
    if (instance_) {
        if (!instance_->swapChain_) {
            instance_->swapChain_ = pSwapChain;
        }
        if (instance_->renderCallback_) {
            instance_->renderCallback_();
        }
        return instance_->originalPresent_(pSwapChain, SyncInterval, Flags);
    }
    return S_OK;
}

} // namespace hook
} // namespace ezcs2

#endif // _WIN32
