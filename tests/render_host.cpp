#include <windows.h>
#include <d3d9.h>
#include <cstdlib>
#include <cwchar>

// Loads the real overlay DLL into a small Direct3D 9 window without SC2.
// render_host [seconds]: after that time it clicks the menu's Unload button and
// returns 0 once the DLL has unloaded. Lobby data is never available here.
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR arguments, int) {
    const ULONGLONG run = (*arguments ? _wtoi(arguments) : 120) * 1000ull;
    WNDCLASSW cls{};
    cls.hInstance = instance; cls.lpszClassName = L"SC2AutoKickerTest";
    cls.lpfnWndProc = [](HWND h, UINT message, WPARAM wp, LPARAM lp) -> LRESULT {
        if (message == WM_DESTROY) { PostQuitMessage(0); return 0; }
        return DefWindowProcW(h, message, wp, lp);
    };
    RegisterClassW(&cls);
    HWND window = CreateWindowW(cls.lpszClassName, L"SC2 AutoKicker render test", WS_OVERLAPPEDWINDOW, 100, 100, 900, 620, nullptr, nullptr, instance, nullptr);
    auto* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    IDirect3DDevice9* device = nullptr;
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = window;
    if (!d3d || FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &device))) return 2;
    if (!LoadLibraryW(L"SC2AutoKicker.dll")) return 3;
    ShowWindow(window, SW_SHOWNOACTIVATE);
    const ULONGLONG started = GetTickCount64();
    bool reset = false;
    unsigned next = 0;
    MSG message{};
    while (message.message != WM_QUIT) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
        const ULONGLONG elapsed = GetTickCount64() - started;
        if (!reset && elapsed > 2000) { device->Reset(&pp); reset = true; }
        // Posted clicks: the Settings tab, then its "Unload overlay" button (default menu position).
        // Each click moves first: Windows reports the real mouse leaving the window in between.
        static const struct { ULONGLONG at; UINT message; LPARAM where; } clicks[] = {
            {0, WM_LBUTTONDOWN, MAKELPARAM(100, 239)}, {200, WM_LBUTTONUP, MAKELPARAM(100, 239)},
            {600, WM_LBUTTONDOWN, MAKELPARAM(390, 435)}, {800, WM_LBUTTONUP, MAKELPARAM(390, 435)}};
        if (next < ARRAYSIZE(clicks) && elapsed > run + clicks[next].at) {
            PostMessageW(window, WM_MOUSEMOVE, 0, clicks[next].where);
            PostMessageW(window, clicks[next].message, clicks[next].message == WM_LBUTTONDOWN ? MK_LBUTTON : 0, clicks[next].where);
            ++next;
        }
        if (elapsed > 500 && !GetModuleHandleW(L"SC2AutoKicker.dll")) return 0;
        if (elapsed > run + 15000) return 4;   // Did not unload.
        device->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(20, 29, 37), 1, 0);
        device->BeginScene(); device->EndScene(); device->Present(nullptr, nullptr, nullptr, nullptr);
        Sleep(16);
    }
    return 0;
}
