#pragma once

#ifdef _WIN32

#include "IRenderHook.hpp"
#include <d3d11.h>
#include <windows.h>

namespace ezcs2 {
namespace hook {

// 方案二：特征码精准Hook（扫描rendersystemdx11.dll获取真实SwapChain）
class RenderHook_Signature : public IRenderHook {
public:
    RenderHook_Signature();
    ~RenderHook_Signature() override;

    bool Initialize(RenderCallback callback) override;
    void Shutdown() override;
    IDXGISwapChain* GetSwapChain() const override { return swapChain_; }

private:
    static HRESULT __stdcall HookedPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags);
    
    IDXGISwapChain* FindSwapChainBySignature();

    static RenderHook_Signature* instance_;
    RenderCallback renderCallback_;
    IDXGISwapChain* swapChain_;
    
    // 原始函数指针
    using PresentFn = HRESULT(__stdcall*)(IDXGISwapChain*, UINT, UINT);
    PresentFn originalPresent_;
};

} // namespace hook
} // namespace ezcs2

#endif // _WIN32
