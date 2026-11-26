#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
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
#include <chrono>
#include <cmath>
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "mem.hpp"
#include "math.hpp"
#include "offsets.hpp"
#include "settings.hpp"
#include "diagnostics.hpp"

struct Player { Vector3 feet; int hp; int team; char name[32]; };
struct Snapshot {
    std::vector<Player> players;
    int localTeam = 0;
    Vector3 localOrigin{};
    bool hasLocalOrigin = false;
};
Memory g_mem;
std::mutex g_mtx;
Snapshot g_snapshot;
std::atomic_bool g_running{true};
Settings g_settings;
FileLogger g_logger(AppPath(L"cs2esp.log"));
bool g_menuOpen = false, g_dirty = false, g_viewAvailable = false;
ULONGLONG g_lastEdit = 0;
std::string g_saveMessage;
int g_screenW = 0, g_screenH = 0;
ID3D11Device* g_dev = nullptr;
ID3D11DeviceContext* g_ctx = nullptr;
IDXGISwapChain1* g_swap = nullptr;
ID3D11RenderTargetView* g_rtv = nullptr;
Microsoft::WRL::ComPtr<IDCompositionDevice> g_compDevice;
Microsoft::WRL::ComPtr<IDCompositionTarget> g_compTarget;
Microsoft::WRL::ComPtr<IDCompositionVisual> g_compVisual;
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

void Log(const char* format, ...) {
    va_list args;
    va_start(args, format);
    g_logger.Write(format, args);
    va_end(args);
}
thread_local bool g_traceReads = false;
template <typename T> T TraceRead(uintptr_t address, const char* stage) {
    T value{};
    const bool ok = g_mem.ReadBuffer(address, &value, sizeof(value));
    const DWORD error = ok ? ERROR_SUCCESS : GetLastError();
    if (g_traceReads) Log("read stage=%s address=0x%p ok=%d error=%lu value=0x%llX",
        stage, reinterpret_cast<void*>(address), ok ? 1 : 0, error,
        static_cast<unsigned long long>(value));
    return ok ? value : T{};
}
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui::GetCurrentContext() && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return true;
    if (msg == WM_NCHITTEST && !g_menuOpen) return HTTRANSPARENT;
    if (msg == WM_MOUSEACTIVATE && !g_menuOpen) return MA_NOACTIVATE;
    if (msg == WM_DESTROY) { g_running = false; PostQuitMessage(0); return 0; }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
uintptr_t GetEntityFromHandle(uint32_t handle) {
    if (!handle || handle == UINT32_MAX) return 0;
    const auto list = TraceRead<uintptr_t>(g_mem.base + offsets::dwEntityList, "handle.list");
    if (!list) return 0;
    const auto chunk = TraceRead<uintptr_t>(list + 0x10 + 8 * ((handle & 0x7FFF) >> 9), "handle.chunk");
    if (!chunk) return 0;
    return TraceRead<uintptr_t>(chunk + 0x70 * (handle & 0x1FF), "handle.pawn");
}
bool FinitePosition(const Vector3& p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}
float DistanceMeters(const Vector3& a, const Vector3& b) {
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x*x + y*y + z*z) * .0254f;
}
void UpdateThread() {
    auto nextTrace = std::chrono::steady_clock::now();
    while (g_running) {
        const auto now = std::chrono::steady_clock::now();
        g_traceReads = g_logger.Enabled() && now >= nextTrace;
        if (g_traceReads) { nextTrace = now + std::chrono::seconds(1); Log("trace.begin tick=%llu", GetTickCount64()); }
        Snapshot snapshot;
        const auto list = TraceRead<uintptr_t>(g_mem.base + offsets::dwEntityList, "list");
        const auto local = TraceRead<uintptr_t>(g_mem.base + offsets::dwLocalPlayerController, "local");
        snapshot.localTeam = local ? TraceRead<uint8_t>(local + offsets::m_iTeamNum, "local.team") : 0;
        if (local) {
            const auto handle = TraceRead<uint32_t>(local + offsets::m_hPlayerPawn, "local.handle");
            const auto pawn = GetEntityFromHandle(handle);
            const auto node = pawn ? TraceRead<uintptr_t>(pawn + offsets::m_pGameSceneNode, "local.node") : 0;
            snapshot.hasLocalOrigin = node && g_mem.ReadBuffer(node + offsets::m_vecAbsOrigin,
                &snapshot.localOrigin, sizeof(snapshot.localOrigin)) && FinitePosition(snapshot.localOrigin);
        }
        if (list) {
            for (int i = 1; i <= 64; ++i) {
                if (g_traceReads) Log("trace.slot i=%d", i);
                const auto chunk = TraceRead<uintptr_t>(list + 0x10 + 8 * (i >> 9), "chunk");
                if (!chunk) continue;
                const auto ctrl = TraceRead<uintptr_t>(chunk + 0x70 * (i & 0x1FF), "ctrl");
                if (!ctrl || ctrl == local) continue;
                const auto handle = TraceRead<uint32_t>(ctrl + offsets::m_hPlayerPawn, "handle");
                const auto pawn = GetEntityFromHandle(handle);
                if (!pawn) continue;
                const auto node = TraceRead<uintptr_t>(pawn + offsets::m_pGameSceneNode, "node");
                if (!node || TraceRead<bool>(node + offsets::m_bDormant, "dormant")) continue;
                const int hp = TraceRead<int>(pawn + offsets::m_iHealth, "hp");
                const int team = TraceRead<uint8_t>(pawn + offsets::m_iTeamNum, "team");
                if (g_traceReads) Log("i=%d hp=%d team=%d", i, hp, team);
                if (hp <= 0 || hp > 100) continue;
                Player p{};
                if (!g_mem.ReadBuffer(node + offsets::m_vecAbsOrigin, &p.feet, sizeof(p.feet)) || !FinitePosition(p.feet)) continue;
                p.hp = hp; p.team = team;
                if (g_mem.ReadBuffer(ctrl + offsets::m_iszPlayerName, p.name, 31)) p.name[31] = '\0';
                else p.name[0] = '\0';
                snapshot.players.push_back(p);
            }
        }
        if (g_traceReads) Log("list=0x%p local=0x%p team=%d n=%zu",
            reinterpret_cast<void*>(list), reinterpret_cast<void*>(local), snapshot.localTeam, snapshot.players.size());
        { std::lock_guard<std::mutex> lock(g_mtx); g_snapshot = std::move(snapshot); }
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
}
void RenderFrame() {
    float view[16]{};
    g_viewAvailable = g_mem.ReadBuffer(g_mem.base + offsets::dwViewMatrix, view, sizeof(view));
    if (!g_settings.enabled || !g_viewAvailable) return;
    for (float v : view) if (!std::isfinite(v)) { g_viewAvailable = false; return; }
    Snapshot snapshot;
    { std::lock_guard<std::mutex> lock(g_mtx); snapshot = g_snapshot; }
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    for (const auto& p : snapshot.players) {
        if (!PassTeamFilter(p.team, snapshot.localTeam, g_settings.teamMode)) continue;
        float distance = 0.f;
        if (snapshot.hasLocalOrigin) {
            distance = DistanceMeters(snapshot.localOrigin, p.feet);
            if (!std::isfinite(distance)) continue;
            if (g_settings.maxDistance > 0.f && distance > g_settings.maxDistance) continue;
        }
        Vector2 head{}, feet{};
        if (!WorldToScreen({p.feet.x, p.feet.y, p.feet.z + 72.f}, head, view, g_screenW, g_screenH)) continue;
        if (!WorldToScreen(p.feet, feet, view, g_screenW, g_screenH)) continue;
        const float h = feet.y - head.y, w = h / 2.2f, x = head.x - w / 2.f;
        if (!std::isfinite(h) || !std::isfinite(x) || !std::isfinite(feet.x) || h <= 0.f) continue;
        const float* rgba = p.team == snapshot.localTeam ? g_settings.allyColor : g_settings.enemyColor;
        const ImU32 color = ImGui::ColorConvertFloat4ToU32({rgba[0], rgba[1], rgba[2], rgba[3]});
        if (g_settings.boxes) draw->AddRect({x, head.y}, {x + w, feet.y}, color, 0.f, 0, g_settings.thickness);
        if (g_settings.health) {
            const float bh = h * (static_cast<float>(p.hp) / 100.f);
            draw->AddRectFilled({x - 6.f, head.y}, {x - 2.f, feet.y}, IM_COL32(0, 0, 0, 160));
            draw->AddRectFilled({x - 5.f, feet.y - bh}, {x - 3.f, feet.y}, IM_COL32(60, 220, 90, 220));
        }
        float textY = feet.y + 2.f;
        auto text = [&](const char* value) {
            draw->AddText(ImGui::GetFont(), g_settings.textSize, {x + 1.f, textY + 1.f}, IM_COL32(0, 0, 0, 220), value);
            draw->AddText(ImGui::GetFont(), g_settings.textSize, {x, textY}, IM_COL32(255, 255, 255, 240), value);
            textY += g_settings.textSize + 2.f;
        };
        if (g_settings.names) text(p.name);
        if (g_settings.distance) {
            char label[64]{};
            if (snapshot.hasLocalOrigin) snprintf(label, sizeof(label), "%.1f m", static_cast<double>(distance));
            else snprintf(label, sizeof(label), "distancia no disponible");
            text(label);
        }
    }
}
void SaveNow() {
    g_saveMessage = SaveSettings(g_settings) ? "Preferencias guardadas" : "No se pudo guardar cs2esp.ini";
    g_dirty = false;
}
void SetMenuOpen(HWND overlay, HWND game, bool open, bool returnFocus = true) {
    g_menuOpen = open;
    LONG_PTR style = GetWindowLongPtrW(overlay, GWL_EXSTYLE);
    if (open) style &= ~(static_cast<LONG_PTR>(WS_EX_TRANSPARENT) | WS_EX_NOACTIVATE);
    else style |= WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    SetWindowLongPtrW(overlay, GWL_EXSTYLE, style);
    SetWindowPos(overlay, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    if (open) SetForegroundWindow(overlay);
    else {
        if (g_dirty) SaveNow();
        if (returnFocus && IsWindow(game)) SetForegroundWindow(game);
    }
}
void ConfigureStyle() {
    ImGui::StyleColorsDark();
    auto& s = ImGui::GetStyle();
    s.WindowRounding = 10.f; s.FrameRounding = 5.f; s.GrabRounding = 5.f;
    s.WindowPadding = {20.f, 18.f}; s.ItemSpacing = {10.f, 10.f};
    s.Colors[ImGuiCol_WindowBg] = {.055f, .065f, .09f, .98f};
    s.Colors[ImGuiCol_CheckMark] = {.25f, .72f, 1.f, 1.f};
    s.Colors[ImGuiCol_SliderGrab] = {.25f, .62f, .95f, 1.f};
    s.Colors[ImGuiCol_Button] = {.13f, .28f, .45f, 1.f};
}
void RenderMenu(HWND overlay, HWND game) {
    if (!g_menuOpen) return;
    ImGui::SetNextWindowSize({470.f, 520.f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos({static_cast<float>(g_screenW) * .5f,
        static_cast<float>(g_screenH) * .5f}, ImGuiCond_FirstUseEver, {.5f, .5f});
    bool open = true, changed = false;
    if (ImGui::Begin("CS2 ESP | Ajustes", &open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::TextDisabled("INSERT  menu     FIN  salir");
        changed |= ImGui::Checkbox("Overlay activado", &g_settings.enabled);
        ImGui::Separator();
        if (ImGui::BeginTabBar("ajustes")) {
            if (ImGui::BeginTabItem("Visuales")) {
                changed |= ImGui::Checkbox("Cajas", &g_settings.boxes);
                changed |= ImGui::Checkbox("Nombres", &g_settings.names);
                changed |= ImGui::Checkbox("Barra de vida", &g_settings.health);
                changed |= ImGui::Checkbox("Distancia", &g_settings.distance);
                changed |= ImGui::SliderFloat("Grosor", &g_settings.thickness, 1.f, 5.f, "%.1f px");
                changed |= ImGui::SliderFloat("Texto", &g_settings.textSize, 10.f, 26.f, "%.0f px");
                changed |= ImGui::SliderFloat("Alcance", &g_settings.maxDistance, 0.f, 500.f, "%.0f m");
                ImGui::TextDisabled("Alcance 0 = sin limite. Distancia aproximada.");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Equipos")) {
                changed |= ImGui::Combo("Mostrar", &g_settings.teamMode, "Enemigos\0Aliados\0Ambos\0");
                changed |= ImGui::ColorEdit4("Enemigos", g_settings.enemyColor, ImGuiColorEditFlags_AlphaBar);
                changed |= ImGui::ColorEdit4("Aliados", g_settings.allyColor, ImGuiColorEditFlags_AlphaBar);
                ImGui::TextWrapped("Jugadores vivos y no dormidos. No distingue bots de humanos.");
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Sistema")) {
                changed |= ImGui::Checkbox("Guardar logs de diagnostico", &g_settings.diagnostics);
                ImGui::TextWrapped("Desactivados por defecto. Rotacion: 4 MB por archivo y una copia anterior.");
                Snapshot snap;
                { std::lock_guard<std::mutex> lock(g_mtx); snap = g_snapshot; }
                ImGui::Text("Entidades vivas: %zu | Equipo: %d", snap.players.size(), snap.localTeam);
                ImGui::Text("Posicion local: %s", snap.hasLocalOrigin ? "disponible" : "no disponible");
                ImGui::Text("Matriz: %s", g_viewAvailable ? "lectura correcta" : "no disponible");
                ImGui::Text("Lecturas: %llu | Fallidas: %llu", g_mem.reads.load(), g_mem.failedReads.load());
                ImGui::Text("Interfaz: %.0f FPS", static_cast<double>(ImGui::GetIO().Framerate));
                if (g_logger.Error()) ImGui::Text("Error de log: %lu", g_logger.Error());
                if (!snap.hasLocalOrigin) ImGui::TextWrapped("Sin posicion local, no se aplica el limite de distancia.");
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::Separator();
        if (ImGui::Button("Guardar")) SaveNow();
        ImGui::SameLine();
        if (ImGui::Button("Restablecer")) { g_settings = Settings{}; changed = true; }
        ImGui::SameLine();
        if (ImGui::Button("Salir")) g_running = false;
        if (!g_saveMessage.empty()) ImGui::TextWrapped("%s", g_saveMessage.c_str());
        if (changed) {
            g_dirty = true; g_lastEdit = GetTickCount64();
            g_saveMessage = "Cambios pendientes de guardar...";
            const bool wasEnabled = g_logger.Enabled();
            g_logger.Enable(g_settings.diagnostics);
            if (!wasEnabled && g_settings.diagnostics) Log("diagnostics enabled revision=menu-v1");
        }
    }
    ImGui::End();
    if (!open) SetMenuOpen(overlay, game, false);
}
struct GameWindowSearch { DWORD pid; HWND window = nullptr; };
BOOL CALLBACK FindGameWindowCallback(HWND window, LPARAM param) {
    auto& search = *reinterpret_cast<GameWindowSearch*>(param);
    DWORD pid = 0; GetWindowThreadProcessId(window, &pid);
    RECT client{};
    if (pid == search.pid && IsWindowVisible(window) && !GetWindow(window, GW_OWNER)
        && GetClientRect(window, &client) && client.right > 0 && client.bottom > 0) {
        search.window = window; return FALSE;
    }
    return TRUE;
}
HWND FindGameWindow() {
    GameWindowSearch search{GetProcessId(g_mem.hProcess)};
    EnumWindows(FindGameWindowCallback, reinterpret_cast<LPARAM>(&search));
    return search.window;
}
bool ClientScreenRect(HWND window, RECT& rect) {
    if (!IsWindow(window) || !GetClientRect(window, &rect)) return false;
    POINT point{};
    if (!ClientToScreen(window, &point)) return false;
    OffsetRect(&rect, point.x, point.y);
    return rect.right > rect.left && rect.bottom > rect.top;
}
bool ResizeD3D(int width, int height) {
    if (width == g_screenW && height == g_screenH) return true;
    g_ctx->OMSetRenderTargets(0, nullptr, nullptr);
    if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; }
    const HRESULT hr = g_swap->ResizeBuffers(0, static_cast<UINT>(width), static_cast<UINT>(height), DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr)) { Log("resize.failed hr=0x%08lX", static_cast<unsigned long>(hr)); return false; }
    Microsoft::WRL::ComPtr<ID3D11Texture2D> back;
    if (FAILED(g_swap->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf())))) return false;
    if (FAILED(g_dev->CreateRenderTargetView(back.Get(), nullptr, &g_rtv))) return false;
    g_screenW = width; g_screenH = height;
    return true;
}
void ShutdownD3D() {
    if (g_ctx) { g_ctx->OMSetRenderTargets(0, nullptr, nullptr); g_ctx->ClearState(); }
    g_compVisual.Reset(); g_compTarget.Reset(); g_compDevice.Reset();
    if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; }
    if (g_swap) { g_swap->Release(); g_swap = nullptr; }
    if (g_ctx) { g_ctx->Release(); g_ctx = nullptr; }
    if (g_dev) { g_dev->Release(); g_dev = nullptr; }
}
// INIT_D3D_PRESERVED
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_settings = LoadSettings();
    g_logger.Enable(g_settings.diagnostics);
    Log("startup revision=menu-v1 pid=%lu", GetCurrentProcessId());
    if (!g_mem.Attach(L"cs2.exe")) {
        MessageBoxW(nullptr, L"No se pudo abrir cs2.exe o localizar client.dll.", L"CS2 ESP", MB_ICONERROR);
        return 1;
    }
    HWND game = FindGameWindow();
    RECT gameRect{};
    if (!ClientScreenRect(game, gameRect)) gameRect = {0, 0, 800, 600};
    g_screenW = gameRect.right - gameRect.left; g_screenH = gameRect.bottom - gameRect.top;
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = WndProc; wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"cs2esp"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassExW(&wc)) { g_mem.Detach(); return 1; }
    HWND overlay = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED |
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_NOACTIVATE, wc.lpszClassName, L"CS2 ESP",
        WS_POPUP, gameRect.left, gameRect.top, g_screenW, g_screenH,
        nullptr, nullptr, wc.hInstance, nullptr);
    if (!overlay) { g_mem.Detach(); UnregisterClassW(wc.lpszClassName, wc.hInstance); return 1; }
    SetLayeredWindowAttributes(overlay, 0, 255, LWA_ALPHA);
    if (!InitD3D(overlay)) {
        MessageBoxW(nullptr, L"No se pudo inicializar D3D11 / DirectComposition.", L"CS2 ESP", MB_ICONERROR);
        ShutdownD3D(); DestroyWindow(overlay); g_mem.Detach();
        UnregisterClassW(wc.lpszClassName, wc.hInstance); return 1;
    }
    IMGUI_CHECKVERSION(); ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    ConfigureStyle();
    const bool win32Ready = ImGui_ImplWin32_Init(overlay);
    const bool dx11Ready = win32Ready && ImGui_ImplDX11_Init(g_dev, g_ctx);
    if (!dx11Ready) {
        if (win32Ready) ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(); ShutdownD3D(); DestroyWindow(overlay); g_mem.Detach();
        UnregisterClassW(wc.lpszClassName, wc.hInstance); return 1;
    }
    std::thread updateThread(UpdateThread);
    bool insertDown = false, endDown = false;
    RECT previousRect{};
    const ULONGLONG started = GetTickCount64();
    while (g_running) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) g_running = false;
        }
        if (!g_running) break;
        DWORD exitCode = 0;
        if (!GetExitCodeProcess(g_mem.hProcess, &exitCode) || exitCode != STILL_ACTIVE) break;
        if (!IsWindow(game)) game = FindGameWindow();
        const HWND foreground = GetForegroundWindow();
        const bool active = (foreground == game && game) || foreground == overlay;
        const bool insertNow = (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0;
        const bool endNow = (GetAsyncKeyState(VK_END) & 0x8000) != 0;
        if (active && endNow && !endDown) g_running = false;
        if (active && insertNow && !insertDown) SetMenuOpen(overlay, game, !g_menuOpen);
        insertDown = insertNow; endDown = endNow;
        if (!g_running) break;
        const bool visible = active && !IsIconic(game) && ClientScreenRect(game, gameRect);
        if (!visible) {
            if (g_menuOpen) SetMenuOpen(overlay, game, false, false);
            ShowWindow(overlay, SW_HIDE);
            std::this_thread::sleep_for(std::chrono::milliseconds(50)); continue;
        }
        if (!ResizeD3D(gameRect.right - gameRect.left, gameRect.bottom - gameRect.top)) break;
        if (!EqualRect(&gameRect, &previousRect) || !IsWindowVisible(overlay)) {
            SetWindowPos(overlay, HWND_TOPMOST, gameRect.left, gameRect.top, g_screenW, g_screenH,
                SWP_NOACTIVATE | SWP_SHOWWINDOW);
            previousRect = gameRect;
        }
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        RenderFrame(); RenderMenu(overlay, game);
        if (!g_menuOpen && GetTickCount64() - started < 8000)
            ImGui::GetForegroundDrawList()->AddText({18.f, 18.f}, IM_COL32(180, 220, 255, 255), "INSERT  ajustes     FIN  salir");
        if (g_dirty && GetTickCount64() - g_lastEdit >= 1500) SaveNow();
        ImGui::Render();
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        const float clear[4]{0.f, 0.f, 0.f, 0.f};
        g_ctx->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        const HRESULT present = g_swap->Present(1, 0);
        if (FAILED(present)) { Log("present.failed hr=0x%08lX", static_cast<unsigned long>(present)); break; }
    }
    g_running = false; updateThread.join(); SaveNow();
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    ShutdownD3D();
    if (IsWindow(overlay)) DestroyWindow(overlay);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    g_mem.Detach(); g_logger.Enable(false);
    return 0;
}
