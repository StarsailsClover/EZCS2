// src/dllmain.cpp
#include <Windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <thread>
#include <chrono>
#include <atomic>
#include <MinHook.h>
#include <nlohmann/json.hpp>

#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx11.h>

#include "core/PlayerData.hpp"
#include "gsi/GSIServer.hpp"
#include "training/CounterStrafeTrainer.hpp"
#include "training/PreaimTrainer.hpp"
#include "training/BallisticVisualizer.hpp"
#include "ui/UIManager.hpp"
#include "mcp/MCPService.hpp"
#include "core/DatabaseManager.hpp"

using namespace ezcs2;

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// 全局变量
std::atomic<bool> g_dllRunning{false};
HWND g_gameHwnd = nullptr;
WNDPROC g_originalWndProc = nullptr;
ID3D11Device* g_d3dDevice = nullptr;
ID3D11DeviceContext* g_d3dContext = nullptr;
ID3D11RenderTargetView* g_renderTargetView = nullptr;
bool g_imGuiInitialized = false;

// 核心组件
GSIServer* g_gsiServer = nullptr;
PlayerDataCollector* g_dataCollector = nullptr;
CounterStrafeTrainer* g_csTrainer = nullptr;
PreaimTrainer* g_preaimTrainer = nullptr;
BallisticVisualizer* g_ballisticVisualizer = nullptr;
UIManager* g_uiManager = nullptr;
MCPService* g_mcpService = nullptr;
DatabaseManager* g_dbManager = nullptr;
int g_sessionId = -1;

// Hook类型定义
typedef HRESULT(__stdcall* Present_t)(IDXGISwapChain*, UINT, UINT);
typedef HRESULT(__stdcall* ResizeBuffers_t)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);

Present_t g_originalPresent = nullptr;
ResizeBuffers_t g_originalResizeBuffers = nullptr;

LRESULT CALLBACK HookedWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_imGuiInitialized && g_uiManager && g_uiManager->isVisible()) {
        if (ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam)) {
            return true;
        }
    }
    
    if (uMsg == WM_KEYDOWN && wParam == VK_INSERT) {
        if (g_uiManager) g_uiManager->toggle();
        return true;
    }
    
    if (uMsg == WM_KEYDOWN && wParam == VK_END) {
        g_dllRunning = false;
    }

    return CallWindowProc(g_originalWndProc, hWnd, uMsg, wParam, lParam);
}

void CleanupRenderTarget() {
    if (g_renderTargetView) {
        g_renderTargetView->Release();
        g_renderTargetView = nullptr;
    }
}

void CreateRenderTarget(IDXGISwapChain* pSwapChain) {
    ID3D11Texture2D* pBackBuffer = nullptr;
    if (SUCCEEDED(pSwapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (LPVOID*)&pBackBuffer))) {
        g_d3dDevice->CreateRenderTargetView(pBackBuffer, NULL, &g_renderTargetView);
        pBackBuffer->Release();
    }
}

HRESULT __stdcall HookedPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags) {
    if (!g_dllRunning) {
        return g_originalPresent(pSwapChain, SyncInterval, Flags);
    }

    if (!g_imGuiInitialized) {
        if (SUCCEEDED(pSwapChain->GetDevice(__uuidof(ID3D11Device), (void**)&g_d3dDevice))) {
            g_d3dDevice->GetImmediateContext(&g_d3dContext);
            DXGI_SWAP_CHAIN_DESC sd;
            pSwapChain->GetDesc(&sd);
            g_gameHwnd = sd.OutputWindow;
            
            CreateRenderTarget(pSwapChain);
            
            ImGui::CreateContext();
            ImGuiIO& io = ImGui::GetIO();
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
            ImGui::StyleColorsDark();
            
            ImGui_ImplWin32_Init(g_gameHwnd);
            ImGui_ImplDX11_Init(g_d3dDevice, g_d3dContext);
            
            g_originalWndProc = (WNDPROC)SetWindowLongPtr(g_gameHwnd, GWLP_WNDPROC, (LONG_PTR)HookedWndProc);
            
            g_imGuiInitialized = true;
        }
    }

    if (g_imGuiInitialized && g_uiManager) {
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        
        g_uiManager->drawOverlay();
        
        if (g_ballisticVisualizer && g_uiManager->isVisible()) {
            ImGui::SetNextWindowPos(ImVec2(10, ImGui::GetIO().DisplaySize.y - 250), ImGuiCond_FirstUseEver);
            g_ballisticVisualizer->renderBallisticGraph(300, 200);
        }
        
        ImGui::Render();
        g_d3dContext->OMSetRenderTargets(1, &g_renderTargetView, NULL);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    }

    return g_originalPresent(pSwapChain, SyncInterval, Flags);
}

HRESULT __stdcall HookedResizeBuffers(IDXGISwapChain* pSwapChain, UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT NewFormat, UINT SwapChainFlags) {
    if (g_imGuiInitialized) {
        CleanupRenderTarget();
        HRESULT hr = g_originalResizeBuffers(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);
        CreateRenderTarget(pSwapChain);
        return hr;
    }
    return g_originalResizeBuffers(pSwapChain, BufferCount, Width, Height, NewFormat, SwapChainFlags);
}

bool GetD3D11SwapchainDeviceContext(void** pSwapchainTable) {
    WNDCLASSEX wc = { sizeof(WNDCLASSEX), CS_CLASSDC, DefWindowProc, 0L, 0L, GetModuleHandle(NULL), NULL, NULL, NULL, NULL, L"EZCS2Dummy", NULL };
    RegisterClassEx(&wc);
    HWND hWnd = CreateWindow(wc.lpszClassName, L"Dummy", WS_OVERLAPPEDWINDOW, 100, 100, 100, 100, NULL, NULL, wc.hInstance, NULL);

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
    ID3D11Device* pDummyDevice = nullptr;
    ID3D11DeviceContext* pDummyContext = nullptr;
    IDXGISwapChain* pDummySwapChain = nullptr;

    HRESULT hr = D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, featureLevelArray, 2,
        D3D11_SDK_VERSION, &sd, &pDummySwapChain, &pDummyDevice, &featureLevel, &pDummyContext);

    if (SUCCEEDED(hr)) {
        memcpy(pSwapchainTable, *(void***)pDummySwapChain, 18 * sizeof(void*));
        pDummySwapChain->Release();
        pDummyContext->Release();
        pDummyDevice->Release();
        DestroyWindow(hWnd);
        UnregisterClass(wc.lpszClassName, wc.hInstance);
        return true;
    }
    
    DestroyWindow(hWnd);
    UnregisterClass(wc.lpszClassName, wc.hInstance);
    return false;
}

void InitHooks() {
    void* swapchainTable[18];
    if (GetD3D11SwapchainDeviceContext(swapchainTable)) {
        MH_Initialize();
        MH_CreateHook(swapchainTable[8], (void*)HookedPresent, (void**)&g_originalPresent);
        MH_CreateHook(swapchainTable[13], (void*)HookedResizeBuffers, (void**)&g_originalResizeBuffers);
        MH_EnableHook(MH_ALL_HOOKS);
    }
}

void UnhookAndCleanup() {
    MH_DisableHook(MH_ALL_HOOKS);
    MH_Uninitialize();
    
    if (g_originalWndProc && g_gameHwnd) {
        SetWindowLongPtr(g_gameHwnd, GWLP_WNDPROC, (LONG_PTR)g_originalWndProc);
    }
    
    if (g_imGuiInitialized) {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        CleanupRenderTarget();
        if (g_d3dContext) g_d3dContext->Release();
        if (g_d3dDevice) g_d3dDevice->Release();
    }
}

void MainThread(HMODULE hModule) {
    g_gsiServer = new GSIServer();
    g_dataCollector = new PlayerDataCollector();
    g_csTrainer = new CounterStrafeTrainer();
    g_preaimTrainer = new PreaimTrainer();
    g_ballisticVisualizer = new BallisticVisualizer();
    g_uiManager = new UIManager();
    g_mcpService = new MCPService();
    g_dbManager = new DatabaseManager();

    if (g_dbManager->initialize()) {
        g_sessionId = g_dbManager->startSession();
    }

    if (g_gsiServer->start(3000)) {
        g_dataCollector->start();
        g_csTrainer->initialize(g_dataCollector);
        g_csTrainer->setEnabled(true);
        g_preaimTrainer->initialize(g_dataCollector);
        g_preaimTrainer->setEnabled(true);
        g_ballisticVisualizer->initialize(g_dataCollector);
        g_ballisticVisualizer->setEnabled(true);
        
        g_mcpService->setGameStateProvider([&]() {
            auto data = g_dataCollector->getCurrentData();
            nlohmann::json j;
            j["health"] = data.health;
            j["weapon"] = data.weaponName;
            j["kills"] = data.roundKills;
            return j.dump();
        });

        g_mcpService->setTrainingStatsProvider([&]() {
            auto stats = g_csTrainer->getStats();
            auto preaimStats = g_preaimTrainer->getStats();
            nlohmann::json j;
            j["counter_strafe"]["score"] = stats.accuracy;
            j["counter_strafe"]["perfect_stops"] = stats.perfectStops;
            j["counter_strafe"]["total_shots"] = stats.totalShots;
            
            j["preaim"]["accuracy"] = preaimStats.accuracy;
            j["preaim"]["average_deviation"] = preaimStats.averageDeviation;
            j["preaim"]["perfect_checks"] = preaimStats.onTargetCount;
            return j.dump();
        });

        g_mcpService->start(8080);

        g_csTrainer->setResultCallback([&](const CounterStrafeResult& result) {
            if (g_uiManager) {
                g_uiManager->setCounterStrafeData(result);
                float score = result.totalShots > 0 ? 
                    (static_cast<float>(result.perfectStops + result.goodStops) * 100 / result.totalShots) : 0;
                g_uiManager->setScore(score);
            }
            
            if (g_dbManager && g_sessionId >= 0) {
                auto data = g_dataCollector->getCurrentData();
                ShotRecord record;
                record.sessionId = g_sessionId;
                record.position[0] = data.position[0];
                record.position[1] = data.position[1];
                record.position[2] = data.position[2];
                record.viewAngles[0] = data.viewAngles[0];
                record.viewAngles[1] = data.viewAngles[1];
                record.horizontalSpeed = data.horizontalSpeed;
                record.wasMoving = result.quality == CounterStrafeResult::Quality::MOVING;
                record.deviation = 0; // Not calculated here
                record.weaponId = data.weaponIdx;
                g_dbManager->recordShot(g_sessionId, record);
            }
        });

        g_dllRunning = true;
        InitHooks();

        // 训练逻辑线程
        while (g_dllRunning) {
            if (g_uiManager) {
                g_uiManager->setPlayerData(g_dataCollector->getCurrentData());
            }
            g_csTrainer->update();
            g_preaimTrainer->update();
            g_ballisticVisualizer->update();
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }

        UnhookAndCleanup();
    }

    if (g_dbManager && g_sessionId >= 0) {
        TrainingSession stats;
        auto csStats = g_csTrainer->getStats();
        auto preaimStats = g_preaimTrainer->getStats();
        stats.totalShots = csStats.totalShots;
        stats.perfectStops = csStats.perfectStops;
        stats.goodStops = csStats.goodStops;
        stats.movingShots = csStats.movingShots;
        stats.averageSpeed = csStats.averageSpeed;
        stats.csScore = csStats.accuracy;
        stats.preaimAccuracy = preaimStats.accuracy;
        stats.averageDeviation = preaimStats.averageDeviation;
        stats.preaimChecks = preaimStats.totalChecks;
        g_dbManager->endSession(g_sessionId, stats);
    }

    g_mcpService->stop();
    g_dataCollector->stop();
    g_gsiServer->stop();

    delete g_mcpService;
    delete g_uiManager;
    g_uiManager = nullptr;
    delete g_csTrainer;
    delete g_preaimTrainer;
    delete g_ballisticVisualizer;
    delete g_dataCollector;
    delete g_gsiServer;
    delete g_dbManager;

    FreeLibraryAndExitThread(hModule, 0);
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    switch (ul_reason_for_call) {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(hModule);
        CreateThread(nullptr, 0, (LPTHREAD_START_ROUTINE)MainThread, hModule, 0, nullptr);
        break;
    case DLL_PROCESS_DETACH:
        g_dllRunning = false;
        break;
    }
    return TRUE;
}