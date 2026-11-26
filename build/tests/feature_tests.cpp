#include "../../src/main.cpp"
#include <array>
#include <cstring>

void WriteTo(FileLogger& logger, const char* format, ...) {
    va_list args;
    va_start(args, format);
    logger.Write(format, args);
    va_end(args);
}
bool Check(bool condition, const char* label) {
    printf("%s: %s\n", condition ? "PASS" : "FAIL", label);
    return condition;
}
bool SaveFrame(const wchar_t* path) {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Texture2D> back, staging;
    ComPtr<ID3D11Resource> rendered;
    g_rtv->GetResource(rendered.GetAddressOf());
    if (FAILED(rendered.As(&back))) return false;
    D3D11_TEXTURE2D_DESC desc{};
    back->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    if (FAILED(g_dev->CreateTexture2D(&desc, nullptr, staging.GetAddressOf()))) return false;
    g_ctx->CopyResource(staging.Get(), back.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(g_ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
    std::vector<unsigned char> pixels(static_cast<size_t>(desc.Width) * desc.Height * 4);
    size_t colored = 0;
    for (UINT y = 0; y < desc.Height; ++y) {
        const auto* source = static_cast<const unsigned char*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch;
        auto* dest = pixels.data() + static_cast<size_t>(y) * desc.Width * 4;
        for (UINT x = 0; x < desc.Width; ++x) {
            dest[x*4] = source[x*4+2]; dest[x*4+1] = source[x*4+1];
            dest[x*4+2] = source[x*4]; dest[x*4+3] = 255;
            if (source[x*4] || source[x*4+1] || source[x*4+2]) ++colored;
        }
    }
    g_ctx->Unmap(staging.Get(), 0);
    BITMAPFILEHEADER file{};
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    file.bfSize = file.bfOffBits + static_cast<DWORD>(pixels.size());
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = static_cast<LONG>(desc.Width);
    info.biHeight = -static_cast<LONG>(desc.Height);
    info.biPlanes = 1; info.biBitCount = 32;
    FILE* output = nullptr;
    if (_wfopen_s(&output, path, L"wb") != 0) return false;
    const bool saved = fwrite(&file, sizeof(file), 1, output) == 1 &&
        fwrite(&info, sizeof(info), 1, output) == 1 &&
        fwrite(pixels.data(), 1, pixels.size(), output) == pixels.size();
    fclose(output);
    return saved && colored > 100000;
}
int main() {
    bool ok = true;
    g_mem.hProcess = GetCurrentProcess();
    int value = 123, copy = 0;
    ok &= Check(g_mem.ReadBuffer(reinterpret_cast<uintptr_t>(&value), &copy, sizeof(copy)) && copy == 123,
        "read own process memory");
    const auto failed = g_mem.failedReads.load();
    ok &= Check(!g_mem.ReadBuffer(1, &copy, sizeof(copy)) && g_mem.failedReads.load() == failed + 1,
        "failed reads counted");
    std::array<uintptr_t, 66> list{};
    std::array<uintptr_t, 512 * 14> chunk0{}, chunk1{};
    chunk0[14] = reinterpret_cast<uintptr_t>(&value);
    chunk0[511*14] = reinterpret_cast<uintptr_t>(&value);
    chunk1[0] = reinterpret_cast<uintptr_t>(&value);
    list[2] = reinterpret_cast<uintptr_t>(chunk0.data());
    list[3] = reinterpret_cast<uintptr_t>(chunk1.data());
    uintptr_t pointer = reinterpret_cast<uintptr_t>(list.data());
    g_mem.base = reinterpret_cast<uintptr_t>(&pointer) - offsets::dwEntityList;
    ok &= Check(GetEntityFromHandle(1) == reinterpret_cast<uintptr_t>(&value) &&
        GetEntityFromHandle(511) == reinterpret_cast<uintptr_t>(&value) &&
        GetEntityFromHandle((9u << 15) | 512u) == reinterpret_cast<uintptr_t>(&value) &&
        !GetEntityFromHandle(1024) && !GetEntityFromHandle(UINT32_MAX), "entity lookup regression");
    {
        // Synthetic controller/pawn/node graph exercises the real update thread.
        const size_t span = offsets::dwEntityList - offsets::dwLocalPlayerController + sizeof(uintptr_t);
        auto* module = static_cast<unsigned char*>(VirtualAlloc(nullptr, span, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        if (!module) return 2;
        std::array<unsigned char, 4096> localCtrl{}, enemyCtrl{}, allyCtrl{};
        std::array<unsigned char, 4096> localPawn{}, enemyPawn{}, allyPawn{};
        std::array<unsigned char, 512> localNode{}, enemyNode{}, allyNode{};
        auto put = [](unsigned char* destination, uintptr_t offset, const auto& v) {
            memcpy(destination + offset, &v, sizeof(v));
        };
        chunk0.fill(0);
        chunk0[14] = reinterpret_cast<uintptr_t>(localCtrl.data());
        chunk0[2*14] = reinterpret_cast<uintptr_t>(enemyCtrl.data());
        chunk0[3*14] = reinterpret_cast<uintptr_t>(allyCtrl.data());
        chunk0[37*14] = reinterpret_cast<uintptr_t>(localPawn.data());
        chunk0[38*14] = reinterpret_cast<uintptr_t>(enemyPawn.data());
        chunk0[39*14] = reinterpret_cast<uintptr_t>(allyPawn.data());
        put(localCtrl.data(), offsets::m_hPlayerPawn, uint32_t{37});
        put(enemyCtrl.data(), offsets::m_hPlayerPawn, uint32_t{38});
        put(allyCtrl.data(), offsets::m_hPlayerPawn, uint32_t{39});
        put(localCtrl.data(), offsets::m_iTeamNum, uint8_t{3});
        put(enemyPawn.data(), offsets::m_iTeamNum, uint8_t{2});
        put(allyPawn.data(), offsets::m_iTeamNum, uint8_t{3});
        put(enemyPawn.data(), offsets::m_iHealth, int{75});
        put(allyPawn.data(), offsets::m_iHealth, int{100});
        put(localPawn.data(), offsets::m_pGameSceneNode, reinterpret_cast<uintptr_t>(localNode.data()));
        put(enemyPawn.data(), offsets::m_pGameSceneNode, reinterpret_cast<uintptr_t>(enemyNode.data()));
        put(allyPawn.data(), offsets::m_pGameSceneNode, reinterpret_cast<uintptr_t>(allyNode.data()));
        put(enemyNode.data(), offsets::m_vecAbsOrigin, Vector3{-100,0,0});
        put(allyNode.data(), offsets::m_vecAbsOrigin, Vector3{100,0,0});
        put(module, 0, reinterpret_cast<uintptr_t>(localCtrl.data()));
        put(module, offsets::dwEntityList - offsets::dwLocalPlayerController, pointer);
        g_mem.base = reinterpret_cast<uintptr_t>(module) - offsets::dwLocalPlayerController;
        g_running = true;
        std::thread worker(UpdateThread);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
        bool populated = false;
        while (std::chrono::steady_clock::now() < deadline) {
            { std::lock_guard<std::mutex> lock(g_mtx); populated = g_snapshot.players.size() == 2; }
            if (populated) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        g_running = false;
        worker.join();
        ok &= Check(populated && g_snapshot.localTeam == 3 && g_snapshot.hasLocalOrigin &&
            g_snapshot.players[0].team == 2 && g_snapshot.players[1].team == 3,
            "update thread collects allies and enemies and resolves local position");
        VirtualFree(module, 0, MEM_RELEASE);
        g_snapshot = Snapshot{};
        g_running = true;
    }
    ok &= Check(PassTeamFilter(2, 3, 0) && !PassTeamFilter(3, 3, 0) &&
        PassTeamFilter(3, 3, 1) && !PassTeamFilter(2, 3, 1) &&
        PassTeamFilter(2, 3, 2) && PassTeamFilter(3, 3, 2) &&
        !PassTeamFilter(0, 3, 2) && !PassTeamFilter(2, 0, 0), "team filters and unavailable team");
    ok &= Check(std::fabs(DistanceMeters({0,0,0}, {39.37008f,0,0}) - 1.f) < .001f,
        "distance conversion");
    const auto settingsPath = AppPath(L"feature-test.ini");
    Settings settings;
    settings.names = false; settings.distance = true; settings.teamMode = 2;
    settings.thickness = 3.25f; settings.textSize = 21.f;
    settings.maxDistance = 80.f; settings.allyColor[3] = .4f;
    ok &= Check(SaveSettings(settings, settingsPath), "save settings atomically");
    const auto loaded = LoadSettings(settingsPath);
    ok &= Check(!loaded.names && loaded.distance && loaded.teamMode == 2 &&
        std::fabs(loaded.thickness - 3.25f) < .001f && loaded.maxDistance == 80.f &&
        std::fabs(loaded.allyColor[3] - .4f) < .001f, "settings round trip");
    settings.textSize = 18.f;
    ok &= Check(SaveSettings(settings, settingsPath) && LoadSettings(settingsPath).textSize == 18.f,
        "replace saved configuration");
    WritePrivateProfileStringW(L"overlay", L"thickness", L"nan", settingsPath.c_str());
    WritePrivateProfileStringW(L"overlay", L"text_size", L"9999", settingsPath.c_str());
    const auto invalid = LoadSettings(settingsPath);
    ok &= Check(invalid.thickness == 1.5f && invalid.textSize == 26.f, "reject malformed and clamp oversized settings");
    DeleteFileW(settingsPath.c_str());
    const auto logPath = AppPath(L"feature-test.log");
    DeleteFileW(logPath.c_str()); DeleteFileW((logPath + L".1").c_str());
    {
        FileLogger logger(logPath, 4096);
        WriteTo(logger, "disabled");
        ok &= Check(GetFileAttributesW(logPath.c_str()) == INVALID_FILE_ATTRIBUTES, "logger disabled by default");
        logger.Enable(true);
        for (int i = 0; i < 250; ++i) WriteTo(logger, "line %d abcdefghijklmnopqrstuvwxyz abcdefghijklmnopqrstuvwxyz", i);
        logger.Enable(false);
        WIN32_FILE_ATTRIBUTE_DATA current{}, backup{};
        ok &= Check(GetFileAttributesExW(logPath.c_str(), GetFileExInfoStandard, &current) &&
            GetFileAttributesExW((logPath + L".1").c_str(), GetFileExInfoStandard, &backup) &&
            current.nFileSizeLow <= 4096 && backup.nFileSizeLow <= 4096 && !logger.Error(), "logger rotation and size limits");
    }
    DeleteFileW(logPath.c_str()); DeleteFileW((logPath + L".1").c_str());

    // Hidden window: render real ImGui/D3D content without opening or attaching to CS2.
    WNDCLASSEXW wc{sizeof(wc)};
    wc.hInstance = GetModuleHandleW(nullptr); wc.lpfnWndProc = WndProc;
    wc.lpszClassName = L"cs2esp_feature_test";
    if (!RegisterClassExW(&wc)) return 2;
    HWND window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOREDIRECTIONBITMAP | WS_EX_NOACTIVATE,
        wc.lpszClassName, L"Feature test", WS_POPUP, 0, 0, 960, 640,
        nullptr, nullptr, wc.hInstance, nullptr);
    if (!window) return 2;
    SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA);
    g_screenW = 960; g_screenH = 640;
    if (!Check(InitD3D(window), "D3D / composition initialization")) return 2;
    IMGUI_CHECKVERSION(); ImGui::CreateContext(); ConfigureStyle();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().ConfigInputTrickleEventQueue = false;
    if (!ImGui_ImplWin32_Init(window) || !ImGui_ImplDX11_Init(g_dev, g_ctx)) return 2;
    SetMenuOpen(window, nullptr, true, false);
    ok &= Check((GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TRANSPARENT) == 0, "menu captures mouse when open");
    SetMenuOpen(window, nullptr, false, false);
    ok &= Check((GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TRANSPARENT) != 0, "overlay passes clicks when menu closed");
    SetWindowPos(window, nullptr, 20, 30, 1024, 720, SWP_NOACTIVATE | SWP_NOZORDER);
    RECT rect{};
    ok &= Check(ClientScreenRect(window, rect) && rect.left == 20 && rect.top == 30 &&
        rect.right - rect.left == 1024, "client coordinates follow window movement");
    ok &= Check(ResizeD3D(1024, 720) && g_screenW == 1024 && g_screenH == 720, "swapchain resize");
    std::array<float, 16> view{};
    view[0] = .005f; view[6] = .01f; view[15] = 1.f;
    g_mem.base = reinterpret_cast<uintptr_t>(view.data()) - offsets::dwViewMatrix;
    g_snapshot.localTeam = 3; g_snapshot.hasLocalOrigin = true;
    g_snapshot.players = {{{-150,0,0}, 75, 2, "BOT Preview"}, {{150,0,0}, 100, 3, "Ally Preview"}};
    g_settings = Settings{}; g_settings.teamMode = 2; g_settings.distance = true; g_menuOpen = true;
    for (int frame = 0; frame < 40; ++frame) {
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame();
        auto& io = ImGui::GetIO();
        io.DeltaTime = 1.f / 60.f;
        io.AddFocusEvent(true);
        ImGui::NewFrame();
        RenderFrame(); RenderMenu(window, nullptr, frame < 10 ? 0 : (frame < 24 ? 1 : 2)); ImGui::Render();
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        const float clear[4]{};
        g_ctx->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        if (frame == 8) ok &= Check(SaveFrame(AppPath(L"menu-preview.bmp").c_str()), "render menu and capture real framebuffer");
        if (frame == 22) ok &= Check(SaveFrame(AppPath(L"teams-preview.bmp").c_str()), "render teams tab");
        if (frame == 38) ok &= Check(SaveFrame(AppPath(L"system-preview.bmp").c_str()), "render system tab");
        // Offscreen capture does not present the hidden window between frames.
    }
    ok &= Check(SUCCEEDED(g_swap->Present(0, 0)) && SUCCEEDED(g_dev->GetDeviceRemovedReason()),
        "presentation and device status");
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    ShutdownD3D(); DestroyWindow(window); UnregisterClassW(wc.lpszClassName, wc.hInstance);
    g_mem.hProcess = nullptr;
    return ok ? 0 : 1;
}
