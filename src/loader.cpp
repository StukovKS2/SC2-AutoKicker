#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <cwchar>
#include <string>

// Double-click program: loads the overlay into a running StarCraft II, then
// closes. It shows a message only when something needs the user's attention.
static const wchar_t* const kTitle = L"SC2 AutoKicker - made by Stukov";
static const wchar_t* const kDllName = L"SC2AutoKicker.dll";

static int Tell(const wchar_t* text, UINT icon) {
    MessageBoxW(nullptr, text, kTitle, MB_OK | icon | MB_SETFOREGROUND);
    return icon == MB_ICONINFORMATION ? 0 : 1;
}
static const wchar_t* FileName(const wchar_t* path) {
    const wchar_t* slash = wcsrchr(path, L'\\');
    return slash ? slash + 1 : path;
}
static DWORD FindGame() {
    HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (list == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    DWORD pid = 0;
    for (BOOL more = Process32FirstW(list, &entry); more && !pid; more = Process32NextW(list, &entry))
        if (!_wcsicmp(entry.szExeFile, L"SC2_x64.exe")) pid = entry.th32ProcessID;
    CloseHandle(list);
    return pid;
}
static uintptr_t FindModule(HANDLE process, const wchar_t* name) {
    static HMODULE modules[2048];
    DWORD needed = 0;
    if (!EnumProcessModulesEx(process, modules, sizeof(modules), &needed, LIST_MODULES_64BIT) || needed > sizeof(modules)) return 0;
    for (unsigned i = 0; i < needed / sizeof(HMODULE); ++i) {
        wchar_t path[MAX_PATH]{};
        if (GetModuleFileNameExW(process, modules[i], path, MAX_PATH) && !_wcsicmp(FileName(path), name))
            return reinterpret_cast<uintptr_t>(modules[i]);
    }
    return 0;
}
// Windows loads DLLs from disk only, so the packed one is written beside the saved settings.
static bool UnpackDll(std::wstring& path) {
    wchar_t folder[MAX_PATH]{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", folder, MAX_PATH);
    HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(101), MAKEINTRESOURCEW(10));   // 10: RT_RCDATA.
    HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
    const void* data = loaded ? LockResource(loaded) : nullptr;
    if (!length || length >= MAX_PATH || !data) return false;
    path = std::wstring(folder) + L"\\SC2AutoKicker";
    CreateDirectoryW(path.c_str(), nullptr);
    path += std::wstring(L"\\") + kDllName;
    if (path.size() >= MAX_PATH) return false;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    const DWORD size = SizeofResource(nullptr, found);
    DWORD written = 0;
    const bool ok = WriteFile(file, data, size, &written, nullptr) && written == size;
    CloseHandle(file);
    return ok;
}
static bool Load(HANDLE process, const std::wstring& dll) {
    // LoadLibraryW sits at the same offset inside its module in every process.
    const auto load = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
    HMODULE owner = nullptr;
    wchar_t ownerPath[MAX_PATH]{};
    if (!load || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                     reinterpret_cast<LPCWSTR>(load), &owner)) return false;
    GetModuleFileNameW(owner, ownerPath, MAX_PATH);
    uintptr_t remoteOwner = 0;   // Missing for a moment while SC2 is starting.
    for (int i = 0; i < 20 && !(remoteOwner = FindModule(process, FileName(ownerPath))); ++i) Sleep(500);
    if (!remoteOwner) return false;

    const SIZE_T bytes = (dll.size() + 1) * sizeof(wchar_t);
    SIZE_T written = 0;
    void* path = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!path) return false;
    HANDLE thread = nullptr;
    if (WriteProcessMemory(process, path, dll.c_str(), bytes, &written) && written == bytes) {
        const uintptr_t address = remoteOwner + (reinterpret_cast<uintptr_t>(load) - reinterpret_cast<uintptr_t>(owner));
        thread = CreateRemoteThread(process, nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(address), path, 0, nullptr);
    }
    // On a timeout the path stays allocated, because SC2 may still read it.
    const bool finished = !thread || WaitForSingleObject(thread, 15000) == WAIT_OBJECT_0;
    if (finished) VirtualFreeEx(process, path, 0, MEM_RELEASE);
    if (thread) CloseHandle(thread);
    return thread && finished && FindModule(process, kDllName);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    HANDLE single = CreateMutexW(nullptr, FALSE, L"Local\\SC2AutoKickerLoader");
    if (single && GetLastError() == ERROR_ALREADY_EXISTS) return 0;   // Double-clicked twice.
    const DWORD pid = FindGame();
    if (!pid) return Tell(L"StarCraft II is not running.\n\nStart it, then open this again.", MB_ICONWARNING);
    HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION |
                                 PROCESS_CREATE_THREAD, FALSE, pid);
    if (!process) return Tell(L"Windows did not allow access to StarCraft II.\n\nIf SC2 runs as administrator, run this as administrator too.", MB_ICONERROR);
    int result = 0;
    std::wstring dll;
    if (FindModule(process, kDllName)) result = Tell(L"The overlay is already loaded.\n\nPress Insert in SC2 to show it.", MB_ICONINFORMATION);
    else if (!UnpackDll(dll)) result = Tell(L"The overlay could not be unpacked.\n\nSecurity software may have blocked it.", MB_ICONERROR);
    else if (!Load(process, dll)) result = Tell(L"StarCraft II did not load the overlay.\n\nSecurity software may have blocked it.", MB_ICONERROR);
    CloseHandle(process);
    return result;
}
