// EZCS2 Internal Module - DLL Entry Point
// Features: Render Hook, ImGui Overlay, Training Modules, File Logging

#include <Windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <thread>
#include <chrono>
#include <iostream>
#include <fstream>
#include <mutex>

#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>
#include <MinHook.h>
#include <nlohmann/json.hpp>

#include "PlayerData.hpp"
#include "../utils/MemoryReader.hpp"
#include "../training/CounterStrafeTrainer.hpp"
#include "../training/PreaimTrainer.hpp"
#include "../training/BallisticVisualizer.hpp"
#include "../training/AICoach.hpp"
#include "../training/AimDiagnosis.hpp"
#include "../mcp/MCPService.hpp"
#include "../ui/UIManager.hpp"
#include "../hook/IRenderHook.hpp"
#include "../common/Logger.hpp"
#include "../common/CompatibilityChecker.hpp"

using namespace ezcs2;

// Global state
bool g_Unload = false;
ID3D11Device* g_pd3dDevice = nullptr;
ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;
ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;
HWND g_hWnd = nullptr;
WNDPROC g_OriginalWndProcHandler = nullptr;
bool g_ImGuiInitialized = false;
bool g_ShowMenu = true;
std::mutex g_InitMutex;

// Render callback globals
ID3D11Device* g_RenderDevice = nullptr;
ID3D11DeviceContext* g_RenderContext = nullptr;
IDXGISwapChain* g_RenderSwapChain = nullptr;

// Hook instance
hook::IRenderHook* g_RenderHook = nullptr;

// Game components
std::unique_ptr<PlayerDataCollector> g_DataCollector;
std::unique_ptr<CounterStrafeTrainer> g_CsTrainer;
std::unique_ptr<PreaimTrainer> g_PreaimTrainer;
std::unique_ptr<BallisticVisualizer> g_BallisticVisualizer;
std::unique_ptr<AICoach> g_AiCoach;
std::unique_ptr<MCPService> g_McpService;

// AimDiagnosis 状态（Phase 4.2 启用）
// 每 N 秒重新分析一次，避免每帧算
static constexpr int DIAGNOSIS_INTERVAL_MS = 5000;
AimDiagnosis::DiagnosisResult g_LastDiagnosis;
std::chrono::steady_clock::time_point g_LastDiagnosisTime;
bool g_HasDiagnosis = false;

IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

void RestoreGameCursorState() {
    if (GetCapture() == g_hWnd) {
        ReleaseCapture();
    }
    SetCursor(nullptr);
}

LRESULT CALLBACK hWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (uMsg == WM_KEYDOWN && wParam == VK_INSERT) {
        g_ShowMenu = !g_ShowMenu;
        if (!g_ShowMenu) {
            RestoreGameCursorState();
        }
        LOG_INFO("Menu toggled: " + std::string(g_ShowMenu ? "shown" : "hidden"));
        return true;
    }

    if (g_ImGuiInitialized && g_ShowMenu) {
        if (ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam)) {
            return true;
        }
    }

    return CallWindowProc(g_OriginalWndProcHandler, hWnd, uMsg, wParam, lParam);
}

void LogError(const std::string& msg) {
    LOG_ERROR(msg);
}

void DrawUI() {
    bool wasVisible = g_ShowMenu;
    ImGui::Begin("EZCS2 Training Menu", &g_ShowMenu, ImGuiWindowFlags_MenuBar);

    if (ImGui::BeginMenuBar()) {
        if (ImGui::BeginMenu("Training")) {
            ImGui::MenuItem("Counter Strafe", nullptr, nullptr);
            ImGui::MenuItem("Preaim", nullptr, nullptr);
            ImGui::MenuItem("Ballistic Visualizer", nullptr, nullptr);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("AI Coach")) {
            ImGui::MenuItem("Enable AI", nullptr, nullptr);
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }

    if (g_DataCollector) {
        auto data = g_DataCollector->getCurrentData();
        ImGui::Text("Speed: %.2f", data.horizontalSpeed);
        ImGui::Text("Health: %d", data.health);
        ImGui::Text("Weapon: %s", data.weaponName);
    }

    if (g_CsTrainer) {
        auto stats = g_CsTrainer->getStats();
        ImGui::Separator();
        ImGui::Text("Counter Strafe Stats:");
        ImGui::Text("Perfect stops: %d", stats.perfectStops);
        ImGui::Text("Good stops: %d", stats.goodStops);
        ImGui::Text("Moving shots: %d", stats.movingShots);
        ImGui::Text("Avg speed: %.1f", stats.averageSpeed);
    }

    if (g_PreaimTrainer) {
        auto stats = g_PreaimTrainer->getStats();
        ImGui::Separator();
        ImGui::Text("Preaim Stats (headline pitch check):");
        ImGui::Text("Total checks: %d", stats.totalChecks);
        ImGui::Text("On-target: %d", stats.onTargetCount);
        ImGui::Text("Perfect/Good/Bad/Terrible: %d/%d/%d/%d",
            stats.perfectCount, stats.goodCount, stats.badCount, stats.terribleCount);
        ImGui::Text("Avg deviation: %.2f deg", stats.averageDeviation);
    }

    if (g_HasDiagnosis) {
        ImGui::Separator();
        if (ImGui::CollapsingHeader("Aim Diagnosis")) {
            ImGui::TextWrapped("%s", g_LastDiagnosis.summary.c_str());

            if (!g_LastDiagnosis.weaknesses.empty()) {
                ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.4f, 1.0f), "Weaknesses:");
                for (const auto& w : g_LastDiagnosis.weaknesses) {
                    ImGui::BulletText("%s", w.c_str());
                }
            }
            if (!g_LastDiagnosis.strengths.empty()) {
                ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "Strengths:");
                for (const auto& s : g_LastDiagnosis.strengths) {
                    ImGui::BulletText("%s", s.c_str());
                }
            }
            if (!g_LastDiagnosis.advice.empty()) {
                ImGui::TextColored(ImVec4(0.6f, 0.8f, 1.0f, 1.0f), "Advice:");
                for (const auto& a : g_LastDiagnosis.advice) {
                    ImGui::BulletText("%s", a.c_str());
                }
            }
        }
    }

    ImGui::End();
    if (wasVisible && !g_ShowMenu) {
        RestoreGameCursorState();
    }
}

void DoTrainingUpdate() {
    if (g_CsTrainer) g_CsTrainer->update();
    if (g_PreaimTrainer) g_PreaimTrainer->update();
    if (g_BallisticVisualizer) g_BallisticVisualizer->update();

    if (g_AiCoach && g_DataCollector) {
        GameContext ctx;
        ctx.playerData = g_DataCollector->getCurrentData();
        if (g_CsTrainer) ctx.csResult = g_CsTrainer->getStats();
        if (g_PreaimTrainer) ctx.preaimResult = g_PreaimTrainer->getStats();
        ctx.roundKills = ctx.playerData.roundKills;
        g_AiCoach->update(ctx);
    }

    // Phase 4.2: 周期性跑 AimDiagnosis，把三个训练器的统计汇总成诊断结果
    auto now = std::chrono::steady_clock::now();
    bool needRecompute = !g_HasDiagnosis ||
        (std::chrono::duration_cast<std::chrono::milliseconds>(
            now - g_LastDiagnosisTime).count() >= DIAGNOSIS_INTERVAL_MS);
    if (needRecompute && (g_CsTrainer || g_PreaimTrainer)) {
        CounterStrafeResult csStats;
        if (g_CsTrainer) csStats = g_CsTrainer->getStats();
        PreaimResult preaimStats;
        if (g_PreaimTrainer) preaimStats = g_PreaimTrainer->getStats();
        // controlScore 从 BallisticVisualizer 拿（若未实现则传 0，
        // AimDiagnosis 在 controlScore <= 0 时会跳过 Spray Control 分析）
        float controlScore = 0.0f;
        if (g_BallisticVisualizer) {
            controlScore = g_BallisticVisualizer->getData().controlScore;
        }
        g_LastDiagnosis = AimDiagnosis::Analyze(csStats, preaimStats, controlScore);
        g_LastDiagnosisTime = now;
        g_HasDiagnosis = true;
    }
}

void SafeTrainingUpdate() {
    try {
        DoTrainingUpdate();
    } catch (...) {
        LogError("Exception in training update loop");
    }
}

void RenderCallback() {
    static bool presentLogged = false;
    static bool deviceFailureLogged = false;
    static bool backBufferFailureLogged = false;
    static bool renderTargetFailureLogged = false;

    if (!g_RenderSwapChain && g_RenderHook) {
        g_RenderSwapChain = g_RenderHook->GetSwapChain();
    }

    if (!g_RenderSwapChain) return;

    if (!presentLogged) {
        LOG_INFO("First hooked Present received");
        presentLogged = true;
    }

    if (!g_RenderDevice) {
        HRESULT result = g_RenderSwapChain->GetDevice(
            __uuidof(ID3D11Device),
            reinterpret_cast<void**>(&g_RenderDevice));
        if (FAILED(result)) {
            if (!deviceFailureLogged) {
                LOG_ERROR("Failed to get D3D11 device, HRESULT: " + std::to_string(static_cast<long>(result)));
                deviceFailureLogged = true;
            }
            return;
        }
    }

    if (!g_RenderContext) {
        g_RenderDevice->GetImmediateContext(&g_RenderContext);
        if (!g_RenderContext) return;
    }

    if (!g_mainRenderTargetView) {
        ID3D11Texture2D* backBuffer = nullptr;
        HRESULT result = g_RenderSwapChain->GetBuffer(
            0,
            __uuidof(ID3D11Texture2D),
            reinterpret_cast<void**>(&backBuffer));
        if (FAILED(result) || !backBuffer) {
            if (!backBufferFailureLogged) {
                LOG_ERROR("Failed to get swap chain back buffer, HRESULT: " + std::to_string(static_cast<long>(result)));
                backBufferFailureLogged = true;
            }
            return;
        }

        result = g_RenderDevice->CreateRenderTargetView(
            backBuffer,
            nullptr,
            &g_mainRenderTargetView);
        backBuffer->Release();
        if (FAILED(result)) {
            if (!renderTargetFailureLogged) {
                LOG_ERROR("Failed to create render target view, HRESULT: " + std::to_string(static_cast<long>(result)));
                renderTargetFailureLogged = true;
            }
            return;
        }

        LOG_INFO("D3D11 render resources initialized");
    }

    std::lock_guard<std::mutex> lock(g_InitMutex);

    if (!g_ImGuiInitialized) {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();

        DXGI_SWAP_CHAIN_DESC sd;
        g_RenderSwapChain->GetDesc(&sd);
        g_hWnd = sd.OutputWindow;

        g_OriginalWndProcHandler = (WNDPROC)SetWindowLongPtr(g_hWnd, GWLP_WNDPROC, (LONG_PTR)hWndProc);

        ImGui_ImplWin32_Init(g_hWnd);
        ImGui_ImplDX11_Init(g_RenderDevice, g_RenderContext);

        ImGui::StyleColorsDark();
        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowRounding = 5.0f;
        style.FrameRounding = 3.0f;

        g_pd3dDevice = g_RenderDevice;
        g_pd3dDeviceContext = g_RenderContext;
        g_ImGuiInitialized = true;

        LOG_INFO("ImGui initialized successfully");
    }

    if (g_ShowMenu) {
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        DrawUI();

        ImGui::Render();

        ID3D11RenderTargetView* backupRenderTargets[1] = { nullptr };
        g_pd3dDeviceContext->OMGetRenderTargets(1, backupRenderTargets, nullptr);
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        if (backupRenderTargets[0]) {
            g_pd3dDeviceContext->OMSetRenderTargets(1, backupRenderTargets, nullptr);
            backupRenderTargets[0]->Release();
        }
    }
}

DWORD WINAPI MainThread(LPVOID lpReserved) {
    LOG_INFO("========================================");
    LOG_INFO("EZCS2 Internal Module Starting");
    LOG_INFO("Version: 2.0.0");
    LOG_INFO("========================================");

    // Check for mod conflicts before initializing
    if (!CheckModCompatibility()) {
        LOG_FATAL("Mod compatibility check failed! Please disable other mods.");
        LOG_INFO("Detected conflicts with other mods in ExLoader cache.");
        LOG_INFO("Please disable 'Enigma Legit' or other CS2 mods before using EZCS2.");

        // Show message box to user
        MessageBoxA(nullptr,
            "EZCS2 detected conflicting mods (e.g., Enigma Legit).\n\n"
            "Please disable other CS2 mods in ExLoader before using EZCS2.\n"
            "Conflicting mods cause DirectX hook crashes.",
            "EZCS2 - Mod Conflict Detected",
            MB_OK | MB_ICONWARNING);

        return 1;
    }

    LOG_INFO("Mod compatibility check passed");

    LOG_INFO("Waiting for game modules to load...");
    int waitCount = 0;
    while ((!GetModuleHandleA("client.dll") || !GetModuleHandleA("rendersystemdx11.dll")) && waitCount < 50) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        waitCount++;
    }

    if (waitCount >= 50) {
        LOG_ERROR("Timeout waiting for game modules");
        return 1;
    }
    LOG_INFO("Game modules loaded");

    LOG_INFO("Initializing data collector...");
    g_DataCollector = std::make_unique<PlayerDataCollector>();
    g_DataCollector->start();

    LOG_INFO("Initializing training modules...");
    g_CsTrainer = std::make_unique<CounterStrafeTrainer>();
    g_CsTrainer->initialize(g_DataCollector.get());
    g_CsTrainer->setEnabled(true);

    g_PreaimTrainer = std::make_unique<PreaimTrainer>();
    g_PreaimTrainer->initialize(g_DataCollector.get());
    g_PreaimTrainer->setEnabled(true);

    g_BallisticVisualizer = std::make_unique<BallisticVisualizer>();
    g_BallisticVisualizer->initialize(g_DataCollector.get());
    g_BallisticVisualizer->setEnabled(true);

    g_AiCoach = std::make_unique<AICoach>();
    g_AiCoach->initialize(g_DataCollector.get());
    g_AiCoach->setEnabled(true);

    LOG_INFO("Initializing MCP service on port 8080...");
    g_McpService = std::make_unique<MCPService>();
    g_McpService->setTrainingStatsProvider([]() -> std::string {
        if (!g_CsTrainer) return "{}";
        auto stats = g_CsTrainer->getStats();
        nlohmann::json j;
        j["totalShots"] = stats.totalShots;
        j["perfectStops"] = stats.perfectStops;
        j["goodStops"] = stats.goodStops;
        j["movingShots"] = stats.movingShots;
        j["accuracy"] = stats.accuracy;
        return j.dump();
    });

    if (!g_McpService->start(8080)) {
        LOG_WARNING("Failed to start MCP service on port 8080");
    } else {
        LOG_INFO("MCP service started on port 8080");
    }

    LOG_INFO("Initializing render hook...");
    g_RenderHook = hook::CreateRenderHook();
    if (!g_RenderHook->Initialize(RenderCallback)) {
        LOG_ERROR("Failed to initialize render hook");
    } else {
        LOG_INFO("Render hook initialized");
    }

    LOG_INFO("Entering main loop");
    while (!g_Unload) {
        if (GetAsyncKeyState(VK_END) & 0x8000) {
            LOG_INFO("Unload hotkey pressed");
            g_Unload = true;
            break;
        }

        SafeTrainingUpdate();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    LOG_INFO("========================================");
    LOG_INFO("Shutting down EZCS2 Internal Module...");

    if (g_RenderHook) {
        g_RenderHook->Shutdown();
        delete g_RenderHook;
        g_RenderHook = nullptr;
        LOG_INFO("Render hook shutdown");
    }

    if (g_ImGuiInitialized) {
        SetWindowLongPtr(g_hWnd, GWLP_WNDPROC, (LONG_PTR)g_OriginalWndProcHandler);
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        if (g_mainRenderTargetView) g_mainRenderTargetView->Release();
        if (g_pd3dDeviceContext) g_pd3dDeviceContext->Release();
        if (g_pd3dDevice) g_pd3dDevice->Release();
        LOG_INFO("ImGui shutdown");
    }

    if (g_DataCollector) {
        g_DataCollector->stop();
        LOG_INFO("Data collector stopped");
    }

    if (g_McpService) {
        g_McpService->stop();
        LOG_INFO("MCP service stopped");
    }

    LOG_INFO("Shutdown complete");
    LOG_INFO("========================================");

    LOG_SHUTDOWN();
    FreeLibraryAndExitThread((HMODULE)lpReserved, 0);
    return 0;
}

// Export function - called by external injector
extern "C" __declspec(dllexport) void InitializeEZCS2() {
    static HANDLE hThread = nullptr;
    if (!hThread) {
        HMODULE hModule = GetModuleHandleA("EZCS2_Internal.dll");
        hThread = CreateThread(nullptr, 0, MainThread, hModule, 0, nullptr);
        if (hThread) CloseHandle(hThread);
    }
}

// Export function to set log directory from injector
extern "C" __declspec(dllexport) void SetLogDirectory(const char* logDir) {
    if (logDir) {
        LOG_INIT("Internal", std::string(logDir));
    }
}

// Auto-start flag - can be disabled by injector if needed
BOOL g_AutoStart = TRUE;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        LOG_INIT("Internal", "");
        char modulePath[MAX_PATH] = {};
        GetModuleFileNameA(hModule, modulePath, MAX_PATH);
        LOG_INFO("Loaded module path: " + std::string(modulePath));
        LOG_INFO("Build identity: " + std::string(__DATE__) + " " + __TIME__);
        LOG_INFO("DLL attached to process");

        // Auto-start main thread if flag is set
        if (g_AutoStart) {
            LOG_INFO("Auto-start enabled, creating main thread...");
            HANDLE hThread = CreateThread(nullptr, 0, MainThread, hModule, 0, nullptr);
            if (hThread) CloseHandle(hThread);
        }
    } else if (ul_reason_for_call == DLL_PROCESS_DETACH) {
        LOG_INFO("DLL detached from process");
        LOG_SHUTDOWN();
    }
    return TRUE;
}