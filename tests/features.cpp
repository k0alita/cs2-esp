#include "../src/main.cpp"
#include <array>
#include <cstring>
#include <limits>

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
        std::array<unsigned char, 0x4000> localPawn{};
        std::array<unsigned char, 4096> enemyPawn{}, allyPawn{};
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
        put(localPawn.data(), offsets::m_iHealth, int{100});
        put(localPawn.data(), kCrosshairEntityOffset, int{38});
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
            g_snapshot.localAlive && g_snapshot.capturedAt != 0 &&
            g_snapshot.players[0].team == 2 && g_snapshot.players[1].team == 3,
            "update thread collects allies and enemies and resolves local position");
        ok &= Check(g_snapshot.crosshairRead && g_snapshot.crosshairIndex == 38 &&
            g_snapshot.localPawn == reinterpret_cast<uintptr_t>(localPawn.data()) &&
            g_snapshot.crosshairTarget == reinterpret_cast<uintptr_t>(enemyPawn.data()) &&
            CrosshairEnemy(g_snapshot) != nullptr, "read engine crosshair identifier and resolve enemy pawn");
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
    {
        const std::vector<AimPoint> points{{150.f,100.f,1}, {108.f,100.f,2}, {400.f,100.f,3}};
        const auto* closest = ClosestAimPoint(points, 100.f, 100.f, 100.f);
        ok &= Check(closest && closest->id == 2 && !ClosestAimPoint(points,100.f,100.f,5.f),
            "aim selects nearest projected point inside radius");
        ok &= Check(!ClosestAimPoint({},100.f,100.f,50.f) &&
            !ClosestAimPoint(points,100.f,100.f,-1.f), "aim handles empty candidates and invalid radius");
        AimGate gate{true,true,false,true,true,true,true};
        bool gates = CanAim(gate);
        gate.enabled = false; gates &= !CanAim(gate); gate.enabled = true;
        gate.overlayEnabled = false; gates &= !CanAim(gate); gate.overlayEnabled = true;
        gate.menuOpen = true; gates &= !CanAim(gate); gate.menuOpen = false;
        gate.gameForeground = false; gates &= !CanAim(gate); gate.gameForeground = true;
        gate.localAlive = false; gates &= !CanAim(gate); gate.localAlive = true;
        gate.fresh = false; gates &= !CanAim(gate); gate.fresh = true;
        gate.keyHeld = false; gates &= !CanAim(gate);
        ok &= Check(gates, "aim paused by menu, focus, death, stale data, released key or disabled switch");
        ok &= Check(AimVirtualKey(0) == VK_LMENU && AimVirtualKey(1) == VK_RBUTTON &&
            AimVirtualKey(2) == VK_LSHIFT && AimVirtualKey(3) == VK_XBUTTON1 &&
            AimVirtualKey(4) == VK_XBUTTON2, "aim activation key mapping");
        AimStepper low, high;
        const auto slow = low.Step(100.f,-100.f,1.f,1.f/60.f,1);
        const auto fast = high.Step(100.f,-100.f,100.f,1.f/60.f,1);
        ok &= Check(slow.x > 0 && slow.y < 0 && fast.x > slow.x && fast.y < slow.y,
            "aim intensity changes correction speed and preserves direction");
        ok &= Check(std::hypot(static_cast<float>(fast.x),static_cast<float>(fast.y)) <= 51.f,
            "aim movement bounded per frame");
        const auto zero = high.Step(1.f,1.f,100.f,1.f/60.f,1);
        const auto invalidTime = high.Step(100.f,100.f,100.f,0.f,1);
        ok &= Check(!zero.x && !zero.y && !invalidTime.x && !invalidTime.y,
            "aim dead zone and invalid time produce no movement");
        AimStepper changed, fresh;
        changed.Step(10.5f,0.f,25.f,1.f/60.f,1);
        const auto next = changed.Step(10.5f,0.f,25.f,1.f/60.f,2);
        const auto initial = fresh.Step(10.5f,0.f,25.f,1.f/60.f,2);
        ok &= Check(next.x == initial.x && next.y == initial.y,
            "aim resets fractional movement on target change");
        auto simulate = [](int fps) {
            AimStepper controller;
            float position = 0.f;
            for (int frame = 0; frame < fps; ++frame)
                position += static_cast<float>(controller.Step(100.f-position,0.f,25.f,1.f/static_cast<float>(fps),1).x);
            return position;
        };
        ok &= Check(std::fabs(simulate(60) - simulate(120)) <= 2.f, "aim smoothing at 60 and 120 frames per second");
        const auto instant = InstantAimMove(123.4f,-75.6f);
        ok &= Check(instant.x == 123 && instant.y == -76,
            "instalock emits full rounded correction without smoothing");
        ok &= Check(AimHeight(1,1) == 64.f && AimHeight(1,0) == 64.f && AimHeight(0,0) == 64.f && AimHeight(0,1) == 48.f,
            "both aim modes use lower head/neck point and preserve torso height");
        const auto invalidMove = InstantAimMove(std::numeric_limits<float>::quiet_NaN(),0.f);
        const auto centered = InstantAimMove(.2f,.2f);
        ok &= Check(!invalidMove.x && !invalidMove.y && !centered.x && !centered.y,
            "instalock ignores invalid coordinates and centered targets");
        AutoFireTimer timer;
        bool timing = timer.Ready(1000,true,true,150) && !timer.Ready(1000,false,true,150) &&
            !timer.Ready(1000,true,false,150);
        timer.MarkFired(1000);
        timing &= !timer.Ready(1149,true,true,150) && timer.Ready(1150,true,true,150);
        timing &= !timer.Ready(999,true,true,150) && !timer.Ready(1049,true,true,-10);
        ok &= Check(timing, "autofire requires alignment and enabled switch and respects cooldown");
        std::array<INPUT,3> events{};
        const UINT combined = BuildAssistInput({25,-10},true,events);
        ok &= Check(combined == 3 && events[0].mi.dwFlags == MOUSEEVENTF_MOVE &&
            events[0].mi.dx == 25 && events[0].mi.dy == -10 &&
            events[1].mi.dwFlags == MOUSEEVENTF_LEFTDOWN && events[2].mi.dwFlags == MOUSEEVENTF_LEFTUP,
            "combined input has relative movement followed by balanced click");
        const UINT clickOnly = BuildAssistInput({},true,events);
        ok &= Check(clickOnly == 2 && events[0].mi.dwFlags == MOUSEEVENTF_LEFTDOWN &&
            events[1].mi.dwFlags == MOUSEEVENTF_LEFTUP && BuildAssistInput({},false,events) == 0,
            "autofire works without movement and disabled actions emit no events");
        ok &= Check(ValidCrosshairIndex(1) && ValidCrosshairIndex(0x7FFF) &&
            !ValidCrosshairIndex(0) && !ValidCrosshairIndex(-1) && !ValidCrosshairIndex(0x8000),
            "trigger rejects invalid crosshair entity indexes");
        ok &= Check(TriggerEnemy(38,0x100,0x200,3,2,100) &&
            !TriggerEnemy(38,0x100,0x200,3,3,100) && !TriggerEnemy(38,0x100,0x200,3,2,0) &&
            !TriggerEnemy(38,0x100,0x100,3,2,100) && !TriggerEnemy(38,0x100,0x200,0,2,100) &&
            !TriggerEnemy(38,0x100,0x200,3,0,100), "trigger filters allies, dead entities, self and invalid teams");
        Snapshot crosshair;
        crosshair.localPawn = 0x100; crosshair.localTeam = 3;
        crosshair.crosshairRead = true; crosshair.crosshairIndex = 38; crosshair.crosshairTarget = 0x200;
        crosshair.players = {{{0,0,0},100,2,"Enemy",0x200}, {{0,0,0},100,3,"Ally",0x300}};
        ok &= Check(CrosshairEnemy(crosshair) && CrosshairEnemy(crosshair)->id == 0x200,
            "trigger uses reported crosshair target rather than nearest projected point");
        crosshair.crosshairTarget = 0x300;
        bool closed = !CrosshairEnemy(crosshair);
        crosshair.crosshairTarget = 0x400; closed &= !CrosshairEnemy(crosshair);
        crosshair.crosshairTarget = 0x200; crosshair.crosshairRead = false;
        closed &= !CrosshairEnemy(crosshair);
        ok &= Check(closed, "trigger fails closed on allies, unknown targets and unavailable identifier");
        TriggerDelay reaction;
        bool delay = !reaction.Ready(0x200,1000,20) && !reaction.Ready(0x200,1019,20) &&
            reaction.Ready(0x200,1020,20) && !reaction.Ready(0x300,1021,20);
        reaction.Ready(0,1022,20);
        delay &= !reaction.Ready(0x300,1100,20) && reaction.Ready(0x300,1120,20);
        ok &= Check(delay, "trigger reaction resets on target loss and change");
        reaction.Reset();
        ok &= Check(reaction.Ready(0x200,1000,0) && !reaction.Ready(0,1001,0),
            "trigger supports zero reaction delay and never accepts absent target");
    }
    const auto settingsPath = AppPath(L"feature-test.ini");
    Settings settings;
    settings.names = false; settings.distance = true; settings.teamMode = 2;
    settings.thickness = 3.25f; settings.textSize = 21.f;
    settings.maxDistance = 80.f; settings.allyColor[3] = .4f;
    settings.aimEnabled = true; settings.aimIntensity = 65.f;
    settings.aimRadius = 220.f; settings.aimKey = 2; settings.aimPoint = 0;
    settings.aimMode = 1; settings.aimActivation = 1;
    settings.autoFire = true; settings.fireInterval = 300; settings.fireTolerance = 4.f;
    settings.triggerEnabled = true; settings.triggerActivation = 0; settings.triggerKey = 2;
    settings.triggerDelay = 50; settings.triggerInterval = 250;
    ok &= Check(SaveSettings(settings, settingsPath), "save settings atomically");
    const auto loaded = LoadSettings(settingsPath);
    ok &= Check(!loaded.names && loaded.distance && loaded.teamMode == 2 &&
        std::fabs(loaded.thickness - 3.25f) < .001f && loaded.maxDistance == 80.f &&
        std::fabs(loaded.allyColor[3] - .4f) < .001f, "settings round trip");
    ok &= Check(loaded.aimEnabled && loaded.aimIntensity == 65.f && loaded.aimRadius == 220.f &&
        loaded.aimKey == 2 && loaded.aimPoint == 0, "aim preferences persist");
    ok &= Check(loaded.aimMode == 1 && loaded.aimActivation == 1 && loaded.autoFire &&
        loaded.fireInterval == 300 && loaded.fireTolerance == 4.f, "instalock and autofire preferences persist");
    ok &= Check(loaded.triggerEnabled && loaded.triggerActivation == 0 && loaded.triggerKey == 2 &&
        loaded.triggerDelay == 50 && loaded.triggerInterval == 250, "trigger settings persist");
    settings.textSize = 18.f;
    ok &= Check(SaveSettings(settings, settingsPath) && LoadSettings(settingsPath).textSize == 18.f,
        "replace saved configuration");
    WritePrivateProfileStringW(L"overlay", L"thickness", L"nan", settingsPath.c_str());
    WritePrivateProfileStringW(L"overlay", L"text_size", L"9999", settingsPath.c_str());
    WritePrivateProfileStringW(L"overlay", L"aim_intensity", L"9999", settingsPath.c_str());
    WritePrivateProfileStringW(L"overlay", L"aim_radius", L"nan", settingsPath.c_str());
    WritePrivateProfileStringW(L"overlay", L"aim_key", L"9999", settingsPath.c_str());
    WritePrivateProfileStringW(L"overlay", L"fire_interval", L"-1", settingsPath.c_str());
    WritePrivateProfileStringW(L"overlay", L"fire_tolerance", L"nan", settingsPath.c_str());
    WritePrivateProfileStringW(L"overlay", L"aim_mode", L"9999", settingsPath.c_str());
    WritePrivateProfileStringW(L"overlay", L"trigger_delay", L"9999", settingsPath.c_str());
    WritePrivateProfileStringW(L"overlay", L"trigger_interval", L"-1", settingsPath.c_str());
    WritePrivateProfileStringW(L"overlay", L"trigger_key", L"nan", settingsPath.c_str());
    const auto invalid = LoadSettings(settingsPath);
    ok &= Check(invalid.thickness == 1.5f && invalid.textSize == 26.f, "reject malformed and clamp oversized settings");
    ok &= Check(invalid.aimIntensity == 100.f && invalid.aimRadius == 160.f && invalid.aimKey == 4,
        "aim configuration rejects malformed values and clamps ranges");
    ok &= Check(!Settings{}.aimEnabled && Settings{}.aimKey == 0, "aim disabled by default with left Alt binding");
    ok &= Check(!Settings{}.autoFire && Settings{}.aimMode == 0 && Settings{}.aimActivation == 0 &&
        invalid.fireInterval == 50 && invalid.fireTolerance == 3.f && invalid.aimMode == 1,
        "new actions default off and their configuration is validated");
    ok &= Check(!Settings{}.triggerEnabled && Settings{}.triggerActivation == 1 &&
        invalid.triggerDelay == 250 && invalid.triggerInterval == 50 && invalid.triggerKey == 0,
        "trigger defaults off with automatic activation and validates configuration");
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
    for (int frame = 0; frame < 96; ++frame) {
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame();
        auto& io = ImGui::GetIO();
        io.DeltaTime = 1.f / 60.f;
        io.AddFocusEvent(true);
        ImGui::NewFrame();
        if (frame == 40) g_settings.aimEnabled = true;
        if (frame == 54) { g_settings.aimMode = 1; g_settings.aimActivation = 1; g_settings.autoFire = true; }
        if (frame == 82) g_settings.triggerEnabled = true;
        RenderFrame(); RenderMenu(window, nullptr, frame < 10 ? 0 : (frame < 24 ? 1 : (frame < 40 ? 2 : (frame < 68 ? 3 : (frame < 82 ? 4 : 5))))); ImGui::Render();
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        const float clear[4]{};
        g_ctx->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        if (frame == 8) ok &= Check(SaveFrame(AppPath(L"menu-preview.bmp").c_str()), "render menu and capture real framebuffer");
        if (frame == 22) ok &= Check(SaveFrame(AppPath(L"teams-preview.bmp").c_str()), "render teams tab");
        if (frame == 38) ok &= Check(SaveFrame(AppPath(L"system-preview.bmp").c_str()), "render system tab");
        if (frame == 52) ok &= Check(SaveFrame(AppPath(L"aim-preview.bmp").c_str()) &&
            !g_aimHasTarget && !g_aimHolding, "render aim tab while input remains paused");
        if (frame == 66) ok &= Check(SaveFrame(AppPath(L"instalock-preview.bmp").c_str()) &&
            !g_aimHolding && !g_pendingMouseUp && !g_fireCount, "render instalock while menu blocks automatic input");
        if (frame == 80) ok &= Check(SaveFrame(AppPath(L"fire-preview.bmp").c_str()) &&
            !g_aimHolding && !g_pendingMouseUp && !g_fireCount, "render autofire without sending real clicks");
        if (frame == 94) ok &= Check(SaveFrame(AppPath(L"trigger-preview.bmp").c_str()) &&
            !g_aimHolding && !g_pendingMouseUp && !g_fireCount && !g_aimHasTarget,
            "render standalone trigger with aim and autofire enabled while menu prevents all input");
        // Offscreen capture does not present the hidden window between frames.
    }
    ok &= Check(SUCCEEDED(g_swap->Present(0, 0)) && SUCCEEDED(g_dev->GetDeviceRemovedReason()),
        "presentation and device status");
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    ShutdownD3D(); DestroyWindow(window); UnregisterClassW(wc.lpszClassName, wc.hInstance);
    g_mem.hProcess = nullptr;
    return ok ? 0 : 1;
}
