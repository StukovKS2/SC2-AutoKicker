#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <cstdio>
#include "addresses.h"

// Shows which lobby addresses can be found in an SC2 version. Read-only.
//   check_signatures              reads the running SC2
//   check_signatures <file>       reads a saved copy of its code section (loaded at 0x1000)
int main(int argc, char** argv) {
    std::vector<uint8_t> text;
    uint32_t textAt = 0x1000, imageSize = 0x10000000;
    if (argc > 1) {
        FILE* file = std::fopen(argv[1], "rb");
        if (!file) { std::printf("Cannot open %s\n", argv[1]); return 2; }
        std::fseek(file, 0, SEEK_END);
        text.resize(size_t(std::ftell(file)));
        std::rewind(file);
        text.resize(std::fread(text.data(), 1, text.size(), file));
        std::fclose(file);
    } else {
        DWORD pid = 0;
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        for (BOOL more = Process32FirstW(list, &entry); more && !pid; more = Process32NextW(list, &entry))
            if (!_wcsicmp(entry.szExeFile, L"SC2_x64.exe")) pid = entry.th32ProcessID;
        HANDLE process = pid ? OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid) : nullptr;
        HMODULE module = nullptr;   // The first module is the program itself.
        DWORD needed = 0;
        if (!process || !EnumProcessModulesEx(process, &module, sizeof(module), &needed, LIST_MODULES_64BIT) ||
            !sc2::ReadCodeSection(process, reinterpret_cast<uintptr_t>(module), text, textAt, imageSize)) {
            std::printf("SC2 is not running or cannot be read\n");
            return 2;
        }
    }
    const ULONGLONG started = GetTickCount64();
    const sc2::Addresses found = sc2::FindAddresses(text.data(), text.size(), textAt, imageSize);
    static const char* names[] = {"Kick", "OpenState", "Manager", "ManagerType", "StateType", "MemberList",
                                  "MemberListType", "IdTableType", "IdMemberType", "PresenceStore"};
    for (int i = 0; i < int(sc2::Item::Count); ++i)
        if (found.at[i]) std::printf("%-15s 0x%x\n", names[i], found.at[i]); else std::printf("%-15s NOT FOUND\n", names[i]);
    std::printf("Lobby: %s, auto-kick: %s, searched in %llu ms\n", found.Lobby() ? "yes" : "NO", found.CanKick() ? "yes" : "NO", GetTickCount64() - started);
    return found.Complete() ? 0 : 1;
}
