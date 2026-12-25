#include <windows.h>
#include <d3d9.h>
#include <cstdio>
#include <cstdlib>
#include "imgui_impl_dx9.h"
#include "menu_ui.h"

// Draws one tab with made-up players into a BMP file. Used for the README pictures.
int main(int argc, char** argv) {
    if (argc != 3) { std::printf("Usage: menu_preview <tab 0-3, or 4 for the ban window> <output.bmp>\n"); return 1; }
    const int width = 760, height = 520;
    HWND window = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, width, height, nullptr, nullptr, nullptr, nullptr);
    auto* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    IDirect3DDevice9* device = nullptr;
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = window;
    pp.BackBufferWidth = width; pp.BackBufferHeight = height; pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    if (!d3d || FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &device))) return 2;
    IDirect3DSurface9 *target = nullptr, *copy = nullptr;
    device->CreateRenderTarget(width, height, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &target, nullptr);
    device->CreateOffscreenPlainSurface(width, height, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr);
    if (!target || !copy) return 2;
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr; io.DisplaySize = ImVec2(float(width), float(height)); io.DeltaTime = 1 / 60.0f;
    sc2ui::Setup("C:\\Windows\\Fonts\\segoeui.ttf", "C:\\Windows\\Fonts\\seguisb.ttf");
    ImGui_ImplDX9_Init(device);
    sc2ui::state.pos = ImVec2(20, 20); sc2ui::state.size = ImVec2(720, 480);

    const sc2::BanEntry bans[] = {
        {"EarlyLeaver#303", "Leaves early", "2026-01-15", "1-S2-1-1000003", false, {"Kerrigan Survival 2", "Direct Strike", "Example Arena"}},
        {"OtherGame#606", "Unfriendly", "2026-02-10", "1-S2-1-1000006", false, {"Direct Strike"}},
        {"SpamExample#505", "Chat spam", "2026-02-02", "1-S2-1-1000005"}};
    const sc2ui::PlayerRow players[] = {
        {"SampleHost#101", 1, true, nullptr, "1-S2-1-1000001", true},
        {"FriendlyAlly#202", 2, false, nullptr, "1-S2-1-1000002", false, "Good survivor, knows the map."},
        {"EarlyLeaver#303", 3, false, "Leaves early", "1-S2-1-1000003", false, nullptr, false, &bans[0]},
        {"OtherGame#606", 4, false, nullptr, "1-S2-1-1000006", false, nullptr, true, &bans[1]}};
    const sc2ui::NoteRow notes[] = {{"FriendlyAlly#202", "Good survivor, knows the map.", "2026-01-20", "1-S2-1-1000002"}};
    sc2ui::View view;
    view.phase = sc2ui::Phase::Lobby; view.hosting = true; view.playersLive = true;
    view.lobbyTitle = "Friendly games, all welcome"; view.gameName = "Kerrigan Survival 2";
    view.players = players; view.playerCount = 4; view.bans = bans; view.banCount = 3; view.notes = notes; view.noteCount = 1;
    sc2ui::ActiveTab(view.phase);
    const int tab = std::atoi(argv[1]);
    sc2ui::state.next = tab == 4 ? sc2ui::Tab::Bans : sc2ui::Tab(tab & 3);
    for (int frame = 0; frame < (tab == 4 ? 14 : 4); ++frame) {
        sc2ui::ActiveTab(view.phase);
        ImGui_ImplDX9_NewFrame(); ImGui::NewFrame();
        if (tab == 4 && frame == 4) { ImGui::GetIO().AddMousePosEvent(260, 290); }   // On the first player's name.
        if (tab == 4 && (frame == 6 || frame == 8)) ImGui::GetIO().AddMouseButtonEvent(0, frame == 6);
        sc2ui::Draw(view);
        ImGui::Render();
        device->SetRenderTarget(0, target);
        device->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(24, 32, 42), 1, 0);
        device->BeginScene(); ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData()); device->EndScene();
    }
    D3DLOCKED_RECT locked{};
    if (FAILED(device->GetRenderTargetData(target, copy)) || FAILED(copy->LockRect(&locked, nullptr, D3DLOCK_READONLY))) return 3;
    BITMAPFILEHEADER file{}; BITMAPINFOHEADER info{};
    info.biSize = sizeof(info); info.biWidth = width; info.biHeight = -height; info.biPlanes = 1; info.biBitCount = 32;
    file.bfType = 0x4d42; file.bfOffBits = sizeof(file) + sizeof(info); file.bfSize = file.bfOffBits + width * height * 4;
    FILE* output = nullptr;
    if (fopen_s(&output, argv[2], "wb") || !output) return 4;
    std::fwrite(&file, sizeof(file), 1, output); std::fwrite(&info, sizeof(info), 1, output);
    for (int y = 0; y < height; ++y) std::fwrite(static_cast<char*>(locked.pBits) + y * locked.Pitch, 4, width, output);
    std::fclose(output);
    return 0;
}
