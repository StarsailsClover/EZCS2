#ifdef _WIN32

#include "IRenderHook.hpp"
#include "RenderHook_Generic.hpp"
#include "RenderHook_Signature.hpp"

// 定义该宏可切换Hook方案
// #define USE_SIGNATURE_HOOK

namespace ezcs2 {
namespace hook {

IRenderHook* CreateRenderHook() {
#ifdef USE_SIGNATURE_HOOK
    return new RenderHook_Signature();
#else
    return new RenderHook_Generic();
#endif
}

} // namespace hook
} // namespace ezcs2

#endif // _WIN32
