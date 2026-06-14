#include "UIManager.hpp"
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include <d3d11.h>
#include <tchar.h>
#include <vector>
#include <algorithm>
#include <chrono>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace ezcs2 {

struct UIMessage {
    std::string text;
    std::chrono::steady_clock::time_point created;
    float duration;
};

static UIManager* g_UIManager = nullptr;

class UIManager::Impl {
public:
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGISwapChain* swapChain = nullptr;
    ID3D11RenderTargetView* renderTargetView = nullptr;
    HWND hwnd = nullptr;
    HWND gameHwnd = nullptr;
    WNDCLASSEX wc = {};
    bool shouldClose = false;
    bool visible = true;
    CounterStrafeResult csResult;
    LocalPlayerData playerData;
    float currentScore = 0.0f;
    std::vector<UIMessage> messages;
    std::chrono::steady_clock::time_point lastWindowSync = std::chrono::steady_clock::time_point::min();
    RECT lastGameRect = { 0, 0, 0, 0 };

    static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        // Skip ImGui WndProc
        switch (msg) {
        case WM_SIZE:
            if (g_UIManager && g_UIManager->pImpl->device && wParam != SIZE_MINIMIZED) {
                g_UIManager->pImpl->cleanupRenderTarget();
                g_UIManager->pImpl->swapChain->ResizeBuffers(0, (UINT)LOWORD(lParam), (UINT)HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0);
                g_UIManager->pImpl->createRenderTarget();
            }
            return 0;
        case WM_SYSCOMMAND:
            if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
            break;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        }
        return DefWindowProc(hWnd, msg, wParam, lParam);
    }
    
    void createRenderTarget() {
        ID3D11Texture2D* backBuffer = nullptr;
        swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
        if (backBuffer) {
            device->CreateRenderTargetView(backBuffer, nullptr, &renderTargetView);
            backBuffer->Release();
        }
    }
    
    void cleanupRenderTarget() {
        if (renderTargetView) { renderTargetView->Release(); renderTargetView = nullptr; }
    }
    
    bool createDeviceD3D(HWND hWnd) {
        DXGI_SWAP_CHAIN_DESC sd = {};
        sd.BufferCount = 2;
        sd.BufferDesc.Width = 0;
        sd.BufferDesc.Height = 0;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferDesc.RefreshRate.Numerator = 60;
        sd.BufferDesc.RefreshRate.Denominator = 1;
        sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = hWnd;
        sd.SampleDesc.Count = 1;
        sd.SampleDesc.Quality = 0;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        
        D3D_FEATURE_LEVEL featureLevel;
        const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
        
        if (D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &swapChain, &device, &featureLevel, &context) != S_OK)
            return false;
        
        createRenderTarget();
        return true;
    }
    
    void cleanupMessages() {
        auto now = std::chrono::steady_clock::now();
        messages.erase(
            std::remove_if(messages.begin(), messages.end(),
                [now](const UIMessage& msg) {
                    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - msg.created).count();
                    return elapsed >= msg.duration;
                }),
            messages.end()
        );
    }

    bool syncOverlayWindow(bool force) {
        if (!hwnd || !gameHwnd) {
            return false;
        }

        auto now = std::chrono::steady_clock::now();
        if (!force && now - lastWindowSync < std::chrono::milliseconds(500)) {
            return false;
        }

        if (IsIconic(gameHwnd)) {
            ShowWindow(hwnd, SW_HIDE);
            lastWindowSync = now;
            return false;
        }

        RECT clientRect{};
        if (!GetClientRect(gameHwnd, &clientRect)) {
            return false;
        }

        POINT topLeft{ clientRect.left, clientRect.top };
        if (!ClientToScreen(gameHwnd, &topLeft)) {
            return false;
        }

        RECT targetRect{
            topLeft.x,
            topLeft.y,
            topLeft.x + (clientRect.right - clientRect.left),
            topLeft.y + (clientRect.bottom - clientRect.top)
        };

        lastWindowSync = now;
        if (!force && EqualRect(&targetRect, &lastGameRect)) {
            return false;
        }

        lastGameRect = targetRect;
        UINT flags = SWP_NOACTIVATE | SWP_NOOWNERZORDER;
        flags |= visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW;
        return SetWindowPos(
            hwnd,
            HWND_TOPMOST,
            targetRect.left,
            targetRect.top,
            targetRect.right - targetRect.left,
            targetRect.bottom - targetRect.top,
            flags
        ) != FALSE;
    }
    
    void drawOverlay() {
        if (!visible) return;
        
        ImGui::SetNextWindowBgAlpha(0.85f);
        ImGui::Begin("EZCS2", nullptr,
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove);
        
        ImGui::SetWindowPos(ImVec2(10, 10), ImGuiCond_Always);
        
        ImVec4 scoreColor;
        if (currentScore >= 80) scoreColor = ImVec4(0, 1, 0, 1);
        else if (currentScore >= 50) scoreColor = ImVec4(1, 1, 0, 1);
        else scoreColor = ImVec4(1, 0, 0, 1);
        
        ImGui::TextColored(scoreColor, "Score: %.1f", currentScore);
        ImGui::Separator();
        
        ImGui::Text("Counter-Strafe Training");
        
        ImVec4 qualityColor;
        const char* qualityText;
        switch (csResult.quality) {
        case CounterStrafeResult::Quality::PERFECT:
            qualityColor = ImVec4(0, 1, 0, 1); qualityText = "Perfect"; break;
        case CounterStrafeResult::Quality::GOOD:
            qualityColor = ImVec4(0.5f, 1, 0, 1); qualityText = "Good"; break;
        case CounterStrafeResult::Quality::INSUFFICIENT:
            qualityColor = ImVec4(1, 0.5f, 0, 1); qualityText = "Insufficient"; break;
        default:
            qualityColor = ImVec4(1, 0, 0, 1); qualityText = "Moving"; break;
        }
        
        ImGui::TextColored(qualityColor, "Status: %s", qualityText);
        ImGui::Text("Speed: %.1f", csResult.horizontalSpeed);
        
        if (!csResult.feedback.empty()) {
            ImGui::Text("Feedback: %s", csResult.feedback.c_str());
        }
        
        if (csResult.totalShots > 0) {
            ImGui::Text("Perfect: %d  Good: %d", csResult.perfectStops, csResult.goodStops);
            ImGui::Text("Insufficient: %d  Moving: %d", csResult.insufficientStops, csResult.movingShots);
            ImGui::Text("Accuracy: %.1f%%  Avg Speed: %.1f",
                (csResult.perfectStops * 100.0f + csResult.goodStops * 80.0f +
                 csResult.insufficientStops * 50.0f + csResult.movingShots * 20.0f) / csResult.totalShots,
                csResult.averageSpeed);
        }
        ImGui::Separator();
        
        if (playerData.isAlive) {
            ImGui::Text("Player Stats");
            ImGui::Text("Health: %d", playerData.health);
            ImGui::Text("Weapon: %s", playerData.weaponName.c_str());
            ImGui::Text("Ammo: %d/%d", playerData.ammo, playerData.reserveAmmo);
            ImGui::Text("Speed: %.1f", playerData.horizontalSpeed);
            ImGui::Separator();
        }
        
        if (!messages.empty()) {
            ImGui::Text("Messages:");
            for (auto& msg : messages) {
                ImGui::BulletText("%s", msg.text.c_str());
            }
        }
        
        if (ImGui::Button("Hide (Insert)")) {
            visible = false;
        }
        
        ImGui::End();
    }
};

UIManager::UIManager() : pImpl(new Impl()) {
    g_UIManager = this;
}

UIManager::~UIManager() {
    shutdown();
    delete pImpl;
    g_UIManager = nullptr;
}

bool UIManager::initialize(HWND gameHwnd) {
    pImpl->gameHwnd = gameHwnd;
    
    if (!pImpl->gameHwnd) {
        pImpl->gameHwnd = FindWindowA("SDL_app", nullptr);
        if (!pImpl->gameHwnd) {
            pImpl->gameHwnd = FindWindowA(nullptr, "Counter-Strike 2");
        }
    }
    
    pImpl->wc = { sizeof(WNDCLASSEX), CS_CLASSDC, Impl::WndProc, 0L, 0L,
        GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr,
        _T("EZCS2Overlay"), nullptr };
    
    if (!RegisterClassEx(&pImpl->wc)) {
        return false;
    }
    
    RECT gameRect = { 0, 0, 1920, 1080 };
    if (pImpl->gameHwnd) {
        GetClientRect(pImpl->gameHwnd, &gameRect);
    }
    int width = gameRect.right - gameRect.left;
    int height = gameRect.bottom - gameRect.top;
    
    pImpl->hwnd = CreateWindowEx(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        pImpl->wc.lpszClassName,
        _T("EZCS2"),
        WS_POPUP,
        0, 0, width, height,
        nullptr, nullptr, pImpl->wc.hInstance, nullptr);
    
    if (!pImpl->hwnd) {
        UnregisterClass(pImpl->wc.lpszClassName, pImpl->wc.hInstance);
        return false;
    }
    
    SetLayeredWindowAttributes(pImpl->hwnd, 0, 255, LWA_ALPHA);
    pImpl->syncOverlayWindow(true);
    
    if (!pImpl->createDeviceD3D(pImpl->hwnd)) {
        // Cleanup
        pImpl->cleanupRenderTarget();
        if (pImpl->swapChain) { pImpl->swapChain->Release(); pImpl->swapChain = nullptr; }
        if (pImpl->context) { pImpl->context->Release(); pImpl->context = nullptr; }
        if (pImpl->device) { pImpl->device->Release(); pImpl->device = nullptr; }
        DestroyWindow(pImpl->hwnd);
        UnregisterClass(pImpl->wc.lpszClassName, pImpl->wc.hInstance);
        return false;
    }
    
    ShowWindow(pImpl->hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(pImpl->hwnd);
    
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 8.0f;
    style.FrameRounding = 4.0f;
    style.GrabRounding = 4.0f;
    
    ImGui_ImplWin32_Init(pImpl->hwnd);
    ImGui_ImplDX11_Init(pImpl->device, pImpl->context);
    
    return true;
}

void UIManager::shutdown() {
    if (!pImpl->device) return;
    
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    
    pImpl->cleanupRenderTarget();
    if (pImpl->swapChain) { pImpl->swapChain->Release(); pImpl->swapChain = nullptr; }
    if (pImpl->context) { pImpl->context->Release(); pImpl->context = nullptr; }
    if (pImpl->device) { pImpl->device->Release(); pImpl->device = nullptr; }
    
    DestroyWindow(pImpl->hwnd);
    UnregisterClass(pImpl->wc.lpszClassName, pImpl->wc.hInstance);
    
    pImpl->hwnd = nullptr;
    pImpl->device = nullptr;
}

void UIManager::render() {
    if (!pImpl->device) return;
    
    MSG msg;
    while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
        if (msg.message == WM_QUIT) {
            pImpl->shouldClose = true;
        }
    }
    
    if (pImpl->visible) {
        pImpl->syncOverlayWindow(false);
    }
    
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    
    pImpl->cleanupMessages();
    pImpl->drawOverlay();
    
    ImGui::Render();
    
    const float clear_color[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    pImpl->context->OMSetRenderTargets(1, &pImpl->renderTargetView, nullptr);
    pImpl->context->ClearRenderTargetView(pImpl->renderTargetView, clear_color);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    
    pImpl->swapChain->Present(1, 0);
}

bool UIManager::isRunning() const {
    return !pImpl->shouldClose;
}

void UIManager::toggle() {
    pImpl->visible = !pImpl->visible;
    if (pImpl->hwnd) {
        if (pImpl->visible) {
            pImpl->syncOverlayWindow(true);
            ShowWindow(pImpl->hwnd, SW_SHOWNOACTIVATE);
        } else {
            ShowWindow(pImpl->hwnd, SW_HIDE);
        }
    }
}

void UIManager::setVisible(bool visible) {
    pImpl->visible = visible;
    if (pImpl->hwnd) {
        if (visible) {
            pImpl->syncOverlayWindow(true);
            ShowWindow(pImpl->hwnd, SW_SHOWNOACTIVATE);
        } else {
            ShowWindow(pImpl->hwnd, SW_HIDE);
        }
    }
}

bool UIManager::isVisible() const {
    return pImpl->visible;
}

void UIManager::setCounterStrafeData(const CounterStrafeResult& data) {
    pImpl->csResult = data;
}

void UIManager::setPlayerData(const LocalPlayerData& data) {
    pImpl->playerData = data;
}

void UIManager::addMessage(const std::string& message, float duration) {
    UIMessage msg;
    msg.text = message;
    msg.created = std::chrono::steady_clock::now();
    msg.duration = duration;
    pImpl->messages.push_back(msg);
}

void UIManager::setScore(float score) {
    pImpl->currentScore = score;
}

HWND UIManager::getHwnd() const {
    return pImpl->hwnd;
}

} // namespace ezcs2
