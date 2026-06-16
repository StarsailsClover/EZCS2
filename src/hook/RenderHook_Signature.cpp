#ifdef _WIN32

#include "RenderHook_Signature.hpp"
#include <MinHook.h>
#include <iostream>
#include <vector>
#include <fstream>

namespace ezcs2 {
namespace hook {

static void LogHookError(const std::string& msg) {
    std::ofstream ofs("C:\\ezcs2_probe.log", std::ios::app);
    if(ofs.is_open()) {
        ofs << "[MinHook] " << msg << std::endl;
    }
}

RenderHook_Signature* RenderHook_Signature::instance_ = nullptr;

RenderHook_Signature::RenderHook_Signature()
    : swapChain_(nullptr), originalPresent_(nullptr) {
    instance_ = this;
}

RenderHook_Signature::~RenderHook_Signature() {
    Shutdown();
    instance_ = nullptr;
}

// 简单的模式匹配辅助函数
static uintptr_t FindPattern(HMODULE hModule, const char* pattern, const char* mask) {
    auto base = reinterpret_cast<uintptr_t>(hModule);
    auto dosHeader = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto ntHeaders = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dosHeader->e_lfanew);
    
    auto size = ntHeaders->OptionalHeader.SizeOfImage;
    auto data = reinterpret_cast<uint8_t*>(base);
    
    size_t patternLen = strlen(mask);
    for (size_t i = 0; i < size - patternLen; ++i) {
        bool found = true;
        for (size_t j = 0; j < patternLen; ++j) {
            if (mask[j] == 'x' && data[i + j] != static_cast<uint8_t>(pattern[j])) {
                found = false;
                break;
            }
        }
        if (found) return base + i;
    }
    return 0;
}

IDXGISwapChain* RenderHook_Signature::FindSwapChainBySignature() {
    HMODULE hRenderSystem = GetModuleHandleW(L"rendersystemdx11.dll");
    if (!hRenderSystem) {
        std::cerr << "rendersystemdx11.dll not loaded." << std::endl;
        return nullptr;
    }

    // 这里使用一个虚构的特征码作为演示，实际中需要根据CS2当前版本更新
    // 目标是获取到 g_pSwapChain 或者相关的对象
    // 假设我们通过特征码找到了指向 SwapChain 的指针
    const char* pattern = "\x48\x8B\x0D\x00\x00\x00\x00\x48\x8B\x01\xFF\x50\x40"; // 示例特征码
    const char* mask = "xxx????xxxxxx";
    
    uintptr_t address = FindPattern(hRenderSystem, pattern, mask);
    if (address) {
        // 计算相对地址 (RIP-relative)
        int32_t offset = *reinterpret_cast<int32_t*>(address + 3);
        uintptr_t swapChainPtrAddr = address + 7 + offset;
        
        IDXGISwapChain* pSwapChain = *reinterpret_cast<IDXGISwapChain**>(swapChainPtrAddr);
        return pSwapChain;
    }

    std::cerr << "Failed to find SwapChain signature." << std::endl;
    return nullptr;
}

bool RenderHook_Signature::Initialize(RenderCallback callback) {
    renderCallback_ = callback;

    IDXGISwapChain* pSwapChain = FindSwapChainBySignature();
    if (!pSwapChain) {
        LogHookError("FindSwapChainBySignature failed");
        return false;
    }

    swapChain_ = pSwapChain;
    void** vtable = *reinterpret_cast<void***>(pSwapChain);

    MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
        LogHookError(std::string("MH_Initialize failed: ") + MH_StatusToString(status));
    }

    status = MH_CreateHook(vtable[8], &RenderHook_Signature::HookedPresent, reinterpret_cast<void**>(&originalPresent_));
    if (status != MH_OK) {
        LogHookError(std::string("MH_CreateHook failed: ") + MH_StatusToString(status));
        return false;
    }

    status = MH_EnableHook(MH_ALL_HOOKS);
    if (status != MH_OK) {
        LogHookError(std::string("MH_EnableHook failed: ") + MH_StatusToString(status));
        return false;
    }

    return true;
}

void RenderHook_Signature::Shutdown() {
    MH_DisableHook(MH_ALL_HOOKS);
    MH_Uninitialize();
}

HRESULT __stdcall RenderHook_Signature::HookedPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags) {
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
