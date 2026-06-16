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
#include "../training/AimDiagnosis.hpp"
#include "../training/AICoach.hpp"
#include "../mcp/MCPService.hpp"
#include "../ui/UIManager.hpp"
#include "../hook/IRenderHook.hpp"

using namespace ezcs2;

// 全局状态
bool g_Unload = false;
ID3D11Device* g_pd3dDevice = nullptr;
ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;
ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;
HWND g_hWnd = nullptr;
WNDPROC g_OriginalWndProcHandler = nullptr;
bool g_ImGuiInitialized = false;
bool g_ShowMenu = true;
std::mutex g_InitMutex;

// Hook 实例
hook::IRenderHook* g_RenderHook = nullptr;

// 游戏组件
std::unique_ptr<PlayerDataCollector> g_DataCollector;
std::unique_ptr<CounterStrafeTrainer> g_CsTrainer;
std::unique_ptr<PreaimTrainer> g_PreaimTrainer;
std::unique_ptr<BallisticVisualizer> g_BallisticVisualizer;
std::unique_ptr<AICoach> g_AiCoach;
std::unique_ptr<MCPService> g_McpService;

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT CALLBACK hWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (uMsg == WM_KEYDOWN && wParam == VK_INSERT) {
        g_ShowMenu = !g_ShowMenu;
        return true;
    }
    
    if (g_ImGuiInitialized && g_ShowMenu) {
        if (ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam))
            return true;
    }
    return CallWindowProc(g_OriginalWndProcHandler, hWnd, uMsg, wParam, lParam);
}

void LogError(const std::string& msg) {
    std::ofstream ofs("C:\\ezcs2_probe.log", std::ios::app);
    if(ofs.is_open()) {
        ofs << "[ERROR] " << msg << std::endl;
    }
}

void InitImGui(IDXGISwapChain* pSwapChain) {
    std::lock_guard<std::mutex> lock(g_InitMutex);
    if (g_ImGuiInitialized) return;

    if (SUCCEEDED(pSwapChain->GetDevice(__uuidof(ID3D11Device), (void**)&g_pd3dDevice))) {
        g_pd3dDevice->GetImmediateContext(&g_pd3dDeviceContext);
        
        DXGI_SWAP_CHAIN_DESC sd;
        pSwapChain->GetDesc(&sd);
        g_hWnd = sd.OutputWindow; // 从 SwapChain 描述中取窗口句柄，移除 FindWindow
        
        ID3D11Texture2D* pBackBuffer;
        pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (LPVOID*)&pBackBuffer);
        g_pd3dDevice->CreateRenderTargetView(pBackBuffer, NULL, &g_mainRenderTargetView);
        pBackBuffer->Release();
        
        g_OriginalWndProcHandler = (WNDPROC)SetWindowLongPtr(g_hWnd, GWLP_WNDPROC, (LONG_PTR)hWndProc);
        
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO(); (void)io;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        
        ImGui::StyleColorsDark();
        
        ImGui_ImplWin32_Init(g_hWnd);
        ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);
        
        g_ImGuiInitialized = true;
    }
}

void DrawUI() {
    ImGui::SetNextWindowBgAlpha(0.85f);
    ImGui::Begin("EZCS2 Internal", &g_ShowMenu, ImGuiWindowFlags_AlwaysAutoResize);
    
    if (g_DataCollector && g_CsTrainer && g_PreaimTrainer && g_BallisticVisualizer) {
        auto data = g_DataCollector->getCurrentData();
        
        if (ImGui::CollapsingHeader("Counter-Strafe Stats", ImGuiTreeNodeFlags_DefaultOpen)) {
            auto stats = g_CsTrainer->getStats();
            ImGui::Text("Total Shots: %d", stats.totalShots);
            ImGui::Text("Perfect: %d", stats.perfectStops);
            ImGui::Text("Good: %d", stats.goodStops);
            ImGui::Text("Insufficient: %d", stats.insufficientStops);
            ImGui::Text("Moving: %d", stats.movingShots);
        }
        
        if (ImGui::CollapsingHeader("Preaim Stats", ImGuiTreeNodeFlags_DefaultOpen)) {
            auto pstats = g_PreaimTrainer->getStats();
            ImGui::Text("Total Checks: %d", pstats.totalChecks);
            ImGui::Text("Perfect: %d", pstats.perfectCount);
            ImGui::Text("Good: %d", pstats.goodCount);
            ImGui::Text("Bad: %d", pstats.badCount);
            ImGui::Text("Terrible: %d", pstats.terribleCount);
            ImGui::Text("Feedback: %s", pstats.feedback.c_str());
        }
        
        if (ImGui::CollapsingHeader("Ballistic Visualizer", ImGuiTreeNodeFlags_DefaultOpen)) {
            g_BallisticVisualizer->renderBallisticGraph(300, 300);
        }
        
        if (ImGui::CollapsingHeader("Aim Diagnosis", ImGuiTreeNodeFlags_DefaultOpen)) {
            auto diagnosis = AimDiagnosis::Analyze(g_CsTrainer->getStats(), g_PreaimTrainer->getStats(), g_BallisticVisualizer->getData().controlScore);
            ImGui::TextWrapped("Summary: %s", diagnosis.summary.c_str());
            
            if (!diagnosis.weaknesses.empty()) {
                ImGui::TextColored(ImVec4(1, 0.5f, 0, 1), "Weaknesses:");
                for (const auto& w : diagnosis.weaknesses) ImGui::BulletText("%s", w.c_str());
            }
            if (!diagnosis.advice.empty()) {
                ImGui::TextColored(ImVec4(0.5f, 1, 0.5f, 1), "Advice:");
                for (const auto& a : diagnosis.advice) ImGui::BulletText("%s", a.c_str());
            }
        }
        
        if (ImGui::CollapsingHeader("AI Coach Advice", ImGuiTreeNodeFlags_DefaultOpen)) {
            auto advices = g_AiCoach->getRecentAdvice(3);
            if (advices.empty()) {
                ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1), "No recent advice");
            } else {
                for (auto it = advices.rbegin(); it != advices.rend(); ++it) {
                    ImVec4 color;
                    if (it->urgency == AICoachAdvice::Urgency::WARNING) color = ImVec4(1, 0.2f, 0.2f, 1);
                    else if (it->urgency == AICoachAdvice::Urgency::SUGGESTION) color = ImVec4(1, 0.8f, 0.2f, 1);
                    else color = ImVec4(0.5f, 1, 0.5f, 1);
                    
                    ImGui::TextColored(color, "[%s] %s", it->context.c_str(), it->message.c_str());
                }
            }
        }
        
        ImGui::Separator();
        
        if (data.isAlive) {
            ImGui::Text("Player Health: %d", data.health);
            ImGui::Text("Weapon: %s", data.weaponName.c_str());
            ImGui::Text("Speed: %.1f", data.horizontalSpeed);
            ImGui::Text("Pitch: %.2f", data.viewAngles[0]);
        }
    }
    
    if (ImGui::Button("Unload (End)")) {
        g_Unload = true;
    }
    
    ImGui::End();
}

void OnRender() {
    if (!g_RenderHook) return;
    IDXGISwapChain* pSwapChain = g_RenderHook->GetSwapChain();
    if (!pSwapChain) return;

    if (!g_ImGuiInitialized) {
        InitImGui(pSwapChain);
    }

    if (g_ImGuiInitialized) {
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        if (g_ShowMenu) {
            DrawUI();
        }

        ImGui::Render();
        if (g_pd3dDeviceContext && g_mainRenderTargetView) {
            g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, NULL);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        }
    }
}

void DoTrainingUpdate() {
    g_CsTrainer->update();
    g_PreaimTrainer->update();
    g_BallisticVisualizer->update();

    GameContext ctx;
    ctx.playerData = g_DataCollector->getCurrentData();
    ctx.csResult = g_CsTrainer->getStats();
    ctx.preaimResult = g_PreaimTrainer->getStats();
    ctx.roundKills = ctx.playerData.roundKills;
    g_AiCoach->update(ctx);
}

void SafeTrainingUpdate() {
    __try {
        DoTrainingUpdate();
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        LogError("Exception in MainThread training loop");
    }
}

DWORD WINAPI MainThread(LPVOID lpReserved) {
    // 强制内部读取模式
    #ifndef EZCS2_INTERNAL
    #define EZCS2_INTERNAL
    #endif

    // 修正初始化时机逻辑：先主动检测模块是否已加载，再决定等待或直接执行
    while (!GetModuleHandleA("client.dll") || !GetModuleHandleA("rendersystemdx11.dll")) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    
    // 初始化数据采集
    g_DataCollector = std::make_unique<PlayerDataCollector>();
    g_CsTrainer = std::make_unique<CounterStrafeTrainer>();
    g_PreaimTrainer = std::make_unique<PreaimTrainer>();
    g_BallisticVisualizer = std::make_unique<BallisticVisualizer>();
    g_AiCoach = std::make_unique<AICoach>();
    g_McpService = std::make_unique<MCPService>();
    
    g_DataCollector->start();
    g_CsTrainer->initialize(g_DataCollector.get());
    g_CsTrainer->setEnabled(true);
    
    g_PreaimTrainer->initialize(g_DataCollector.get());
    g_PreaimTrainer->setEnabled(true);
    
    g_BallisticVisualizer->initialize(g_DataCollector.get());
    g_BallisticVisualizer->setEnabled(true);
    
    g_AiCoach->initialize(g_DataCollector.get());
    g_AiCoach->setEnabled(true);
    
    g_McpService->setTrainingStatsProvider([]() {
        if (!g_CsTrainer || !g_PreaimTrainer) return std::string("{}");
        
        auto csStats = g_CsTrainer->getStats();
        auto preaimStats = g_PreaimTrainer->getStats();
        
        nlohmann::json j;
        j["counter_strafe"] = {
            {"total_shots", csStats.totalShots},
            {"perfect", csStats.perfectStops},
            {"good", csStats.goodStops},
            {"insufficient", csStats.insufficientStops},
            {"moving", csStats.movingShots},
            {"accuracy", csStats.accuracy}
        };
        j["preaim"] = {
            {"total_checks", preaimStats.totalChecks},
            {"perfect", preaimStats.perfectCount},
            {"good", preaimStats.goodCount},
            {"bad", preaimStats.badCount},
            {"terrible", preaimStats.terribleCount},
            {"accuracy", preaimStats.accuracy}
        };
        
        return j.dump();
    });
    
    g_McpService->setGameStateProvider([]() {
        if (!g_DataCollector) return std::string("{}");
        auto data = g_DataCollector->getCurrentData();
        nlohmann::json j;
        j["health"] = data.health;
        j["weapon"] = data.weaponName;
        j["speed"] = data.horizontalSpeed;
        j["is_alive"] = data.isAlive;
        return j.dump();
    });
    g_McpService->start(8080);
    
    // 使用新 Hook 方案
    g_RenderHook = hook::CreateRenderHook();
    if (!g_RenderHook->Initialize(OnRender)) {
        LogError("RenderHook Initialize failed");
    }
    
    // 训练逻辑更新循环
    while (!g_Unload) {
        if (GetAsyncKeyState(VK_END) & 0x8000) {
            g_Unload = true;
        }
        
        // SEH 保护关键逻辑
        SafeTrainingUpdate();
        
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    
    // 卸载流程
    if (g_RenderHook) {
        g_RenderHook->Shutdown();
        delete g_RenderHook;
        g_RenderHook = nullptr;
    }
    
    if (g_ImGuiInitialized) {
        SetWindowLongPtr(g_hWnd, GWLP_WNDPROC, (LONG_PTR)g_OriginalWndProcHandler);
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        if (g_mainRenderTargetView) g_mainRenderTargetView->Release();
        if (g_pd3dDeviceContext) g_pd3dDeviceContext->Release();
        if (g_pd3dDevice) g_pd3dDevice->Release();
    }
    
    g_DataCollector->stop();
    
    FreeLibraryAndExitThread((HMODULE)lpReserved, 0);
    return TRUE;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        HANDLE hThread = CreateThread(nullptr, 0, MainThread, hModule, 0, nullptr);
        if (hThread) CloseHandle(hThread);
    }
    return TRUE;
}