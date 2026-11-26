#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <wrl/client.h>
#include <thread>
#include <mutex>
#include <vector>
#include <string>
#include <cstdio>
#include <cstdarg>
#include <atomic>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "mem.hpp"
#include "math.hpp"
#include "offsets.hpp"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

struct Player { Vector3 feet; int hp; int team; char name[32]; };

Memory g_mem;
std::mutex g_mtx;
std::vector<Player> g_players;
std::atomic_bool g_running{true};
int  g_screenW = 0, g_screenH = 0;

ID3D11Device*           g_dev = nullptr;
ID3D11DeviceContext*    g_ctx = nullptr;
IDXGISwapChain1*        g_swap = nullptr;
ID3D11RenderTargetView* g_rtv = nullptr;

Microsoft::WRL::ComPtr<IDCompositionDevice> g_compDevice;
Microsoft::WRL::ComPtr<IDCompositionTarget> g_compTarget;
Microsoft::WRL::ComPtr<IDCompositionVisual> g_compVisual;

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

void Log(const char* format, ...) {
    static FILE* file = []() -> FILE* {
        wchar_t executable[32768]{};
        const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
        if (length == 0 || length >= 32768) return nullptr;
        std::wstring path(executable, length);
        const auto separator = path.find_last_of(L"\\/");
        if (separator == std::wstring::npos) return nullptr;
        path.resize(separator + 1);
        path += L"cs2esp.log";
        FILE* output = nullptr;
        if (_wfopen_s(&output, path.c_str(), L"w") != 0) return nullptr;
        return output;
    }();
    if (!file) return;
    va_list args;
    va_start(args, format);
    vfprintf(file, format, args);
    va_end(args);
    fputc('\n', file);
    fflush(file);
}

thread_local bool g_traceReads = false;

template <typename T>
T TraceRead(uintptr_t address, const char* stage) {
    T value{};
    SIZE_T bytes = 0;
    const BOOL ok = ReadProcessMemory(g_mem.hProcess, reinterpret_cast<LPCVOID>(address),
        &value, sizeof(value), &bytes);
    const DWORD error = ok ? ERROR_SUCCESS : GetLastError();
    if (g_traceReads) {
        Log("read stage=%s address=0x%p ok=%d bytes=%zu/%zu error=%lu value=0x%llX",
            stage, reinterpret_cast<void*>(address), static_cast<int>(ok), bytes,
            sizeof(value), error, static_cast<unsigned long long>(value));
    }
    return value;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return true;
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

uintptr_t GetEntityFromHandle(uint32_t handle) {
    if (!handle || handle == UINT32_MAX) return 0;
    uintptr_t list = TraceRead<uintptr_t>(g_mem.base + offsets::dwEntityList, "handle.list");
    if (!list) return 0;
    uintptr_t chunk = TraceRead<uintptr_t>(list + 0x10 + 8 * ((handle & 0x7FFF) >> 9), "handle.chunk");
    if (!chunk) return 0;
    return TraceRead<uintptr_t>(chunk + 8 * (handle & 0x1FF), "handle.pawn");
}

void UpdateThread() {
    auto nextTrace = std::chrono::steady_clock::now();
    while (g_running) {
        const auto now = std::chrono::steady_clock::now();
        g_traceReads = now >= nextTrace;
        if (g_traceReads) {
            nextTrace = now + std::chrono::seconds(1);
            Log("trace.begin tick=%llu", GetTickCount64());
        }
        std::vector<Player> snapshot;
        uintptr_t list = TraceRead<uintptr_t>(g_mem.base + offsets::dwEntityList, "list");
        uintptr_t local = TraceRead<uintptr_t>(g_mem.base + offsets::dwLocalPlayerController, "local");
        int localTeam = local ? TraceRead<int>(local + offsets::m_iTeamNum, "local.team") : 0;

        if (list) {
            for (int i = 1; i <= 64; i++) {
                if (g_traceReads) Log("trace.slot i=%d", i);
                uintptr_t chunk = TraceRead<uintptr_t>(list + 0x10 + 8 * (i >> 9), "chunk");
                if (!chunk) continue;
                uintptr_t ctrl = TraceRead<uintptr_t>(chunk + 8 * (i & 0x1FF), "ctrl");
                if (!ctrl || ctrl == local) continue;

                uint32_t handle = TraceRead<uint32_t>(ctrl + offsets::m_hPlayerPawn, "handle");
                uintptr_t pawn  = GetEntityFromHandle(handle);
                if (!pawn) continue;

                uintptr_t node = TraceRead<uintptr_t>(pawn + offsets::m_pGameSceneNode, "node");
                if (!node) continue;
                if (TraceRead<bool>(node + offsets::m_bDormant, "dormant")) continue;

                int hp   = TraceRead<int>(pawn + offsets::m_iHealth, "hp");
                int team = TraceRead<int>(pawn + offsets::m_iTeamNum, "team");
                Log("i=%d ctrl=0x%p pawn=0x%p hp=%d team=%d", i, (void*)ctrl, (void*)pawn, hp, team);
                if (hp <= 0 || hp > 100 || team == localTeam) continue;

                Player p{};
                p.feet = g_mem.Read<Vector3>(node + offsets::m_vecAbsOrigin);
                p.hp = hp; p.team = team;
                if (g_mem.ReadBuffer(ctrl + offsets::m_iszPlayerName, p.name, 31)) p.name[31] = '\0';
                else p.name[0] = '\0';
                snapshot.push_back(p);
            }
        }

        Log("list=0x%p local=0x%p team=%d n=%zu", (void*)list, (void*)local, localTeam, snapshot.size());
        { std::lock_guard<std::mutex> lk(g_mtx); g_players = std::move(snapshot); }
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
}

void RenderFrame() {
    float view[16]{};
    if (!g_mem.ReadBuffer(g_mem.base + offsets::dwViewMatrix, view, sizeof(view))) return;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();

    std::vector<Player> copy;
    { std::lock_guard<std::mutex> lk(g_mtx); copy = g_players; }

    for (const auto& p : copy) {
        Vector2 head, feet;
        if (!WorldToScreen({p.feet.x, p.feet.y, p.feet.z + 72.f}, head, view, g_screenW, g_screenH)) continue;
        if (!WorldToScreen(p.feet, feet, view, g_screenW, g_screenH)) continue;

        float h = feet.y - head.y;
        float w = h / 2.2f;
        float x = head.x - w / 2.f;

        ImU32 col = p.team == 2 ? IM_COL32(255, 60, 60, 220) : IM_COL32(80, 160, 255, 220);
        dl->AddRect({x, head.y}, {x + w, feet.y}, col, 0.f, 0, 1.5f);
        dl->AddText({x, feet.y + 2}, IM_COL32(255,255,255,230), p.name);

        // barra de vida
        float bh = h * (p.hp / 100.f);
        dl->AddRectFilled({x - 5, feet.y - bh}, {x - 2, feet.y}, IM_COL32(60, 220, 90, 200));
    }
}

bool InitD3D(HWND hwnd) {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
        device.GetAddressOf(), nullptr, context.GetAddressOf()))) return false;

    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(device.As(&dxgiDevice))) return false;
    if (FAILED(dxgiDevice->GetAdapter(adapter.GetAddressOf()))) return false;
    if (FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) return false;

    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = static_cast<UINT>(g_screenW);
    sd.Height = static_cast<UINT>(g_screenH);
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.Scaling = DXGI_SCALING_STRETCH;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

    ComPtr<IDXGISwapChain1> swap;
    if (FAILED(factory->CreateSwapChainForComposition(device.Get(), &sd, nullptr,
        swap.GetAddressOf()))) return false;

    ComPtr<ID3D11Texture2D> back;
    ComPtr<ID3D11RenderTargetView> rtv;
    if (FAILED(swap->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf())))) return false;
    if (FAILED(device->CreateRenderTargetView(back.Get(), nullptr, rtv.GetAddressOf()))) return false;

    ComPtr<IDCompositionDevice> composition;
    ComPtr<IDCompositionTarget> target;
    ComPtr<IDCompositionVisual> visual;
    if (FAILED(DCompositionCreateDevice(dxgiDevice.Get(),
        IID_PPV_ARGS(composition.GetAddressOf())))) return false;
    if (FAILED(composition->CreateTargetForHwnd(hwnd, TRUE, target.GetAddressOf()))) return false;
    if (FAILED(composition->CreateVisual(visual.GetAddressOf()))) return false;
    if (FAILED(visual->SetContent(swap.Get()))) return false;
    if (FAILED(target->SetRoot(visual.Get()))) return false;
    if (FAILED(composition->Commit())) return false;

    g_dev = device.Detach();
    g_ctx = context.Detach();
    g_swap = swap.Detach();
    g_rtv = rtv.Detach();
    g_compDevice = composition;
    g_compTarget = target;
    g_compVisual = visual;
    return true;
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    Log("startup revision=entity-stride-0x70 pid=%lu", GetCurrentProcessId());
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_screenW = GetSystemMetrics(SM_CXSCREEN);
    g_screenH = GetSystemMetrics(SM_CYSCREEN);

    if (!g_mem.Attach(L"cs2.exe")) {
        Log("startup attach.failed");
        MessageBoxW(0, L"No se pudo abrir cs2.exe o localizar client.dll.", L"CS2 ESP", 0);
        return 1;
    }
    Log("startup attached client=0x%p", reinterpret_cast<void*>(g_mem.base));

    WNDCLASSEXW wc{ sizeof(wc) };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"cs2esp";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_NOREDIRECTIONBITMAP, L"cs2esp", L"CS2 ESP",
        WS_POPUP, 0, 0, g_screenW, g_screenH, nullptr, nullptr, wc.hInstance, nullptr);
    SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
    ShowWindow(hwnd, SW_SHOW);

    if (!hwnd) { Log("startup window.failed error=%lu", GetLastError()); return 1; }
    if (!InitD3D(hwnd)) { Log("startup d3d.failed"); MessageBoxW(0, L"Fallo al crear D3D11", L"Error", 0); return 1; }
    Log("startup d3d.ready");

    IMGUI_CHECKVERSION(); ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    if (!ImGui_ImplWin32_Init(hwnd)) { Log("startup imgui.win32.failed"); return 1; }
    if (!ImGui_ImplDX11_Init(g_dev, g_ctx)) { Log("startup imgui.dx11.failed"); return 1; }

    Log("startup update.start");
    std::thread updateThread(UpdateThread);

    while (g_running) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) g_running = false;
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        RenderFrame();
        ImGui::Render();

        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        const float clear[4]{ 0.f, 0.f, 0.f, 0.f };
        g_ctx->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(0, 0);
    }

    g_running = false;
    updateThread.join();
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    return 0;
}
