#pragma once

#ifdef _WIN32

#include <d3d11.h>
#include <functional>

namespace ezcs2 {
namespace hook {

// 统一的渲染 Hook 接口
class IRenderHook {
public:
    using RenderCallback = std::function<void()>;

    virtual ~IRenderHook() = default;

    // 初始化 Hook，成功返回 true
    virtual bool Initialize(RenderCallback callback) = 0;

    // 卸载 Hook
    virtual void Shutdown() = 0;

    // 获取交换链指针，用于上层 ImGui 初始化
    virtual IDXGISwapChain* GetSwapChain() const = 0;
};

// 工厂函数，根据编译宏选择 Hook 方案
IRenderHook* CreateRenderHook();

} // namespace hook
} // namespace ezcs2

#endif // _WIN32
