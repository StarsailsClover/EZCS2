#pragma once

#ifdef _WIN32

#include "IRenderHook.hpp"
#include <d3d11.h>

namespace ezcs2 {
namespace hook {

// 方案一：通用内联Hook（零特征码，基于MinHook）
class RenderHook_Generic : public IRenderHook {
public:
    RenderHook_Generic();
    ~RenderHook_Generic() override;

    bool Initialize(RenderCallback callback) override;
    void Shutdown() override;
    IDXGISwapChain* GetSwapChain() const override { return swapChain_; }

private:
    static HRESULT __stdcall HookedPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags);
    
    bool SetupDummyDevice();

    static RenderHook_Generic* instance_;
    RenderCallback renderCallback_;
    IDXGISwapChain* swapChain_;
    
    // 原始函数指针
    using PresentFn = HRESULT(__stdcall*)(IDXGISwapChain*, UINT, UINT);
    PresentFn originalPresent_;
};

} // namespace hook
} // namespace ezcs2

#endif // _WIN32
