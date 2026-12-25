#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>
#include "lobby_members.h"

// Read-only account IDs ("1-S2-1-1234567") for the current lobby.
// SC2 keeps a lobby object (IdTableType) with a table of member objects
// (IdMemberType), each holding the ID, "Name#123" and lobby position. No
// fixed pointer to it is known, so a background thread searches for it once per
// lobby. It must carry this lobby's id and the same names before it is used.
namespace sc2 {
class LobbyIds {
public:
    explicit LobbyIds(HANDLE target = GetCurrentProcess(), uintptr_t module = 0) : process(target), base(module) {}
    // Fills in IDs and positions for members whose exact Name#code is in SC2's table.
    // Returns how many were found; starts a search when some are missing.
    int Fill(LobbyMember* members, int count) {
        if (!base) base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        uint32_t lobby = 0;
        if (count <= 0 || !finder.Get().Ids() || !CurrentLobby(lobby)) return 0;
        const int found = Match(object.load(), lobby, members, count);
        if (found < count) Search();
        return found;
    }
    // Call before the DLL is freed.
    void Stop() {
        stopping = true;
        if (worker) { WaitForSingleObject(worker, INFINITE); CloseHandle(worker); worker = nullptr; }
    }
    bool Searching() const { return busy; }
private:
    struct Member { char name[64]; char id[32]; uint32_t position; };
    template <class T> bool Read(uintptr_t address, T* output, size_t size = sizeof(T)) const {
        SIZE_T done = 0;
        return ReadProcessMemory(process, reinterpret_cast<void*>(address), output, size, &done) && done == size;
    }
    template <class T> static T Field(const unsigned char* data, size_t offset) { T value; std::memcpy(&value, data + offset, sizeof(T)); return value; }
    // Member ids and the lobby object share the low half of their id.
    bool CurrentLobby(uint32_t& lobby) const {
        uintptr_t list = 0, type = 0;
        return Read(At(base, Item::MemberList), &list) && list && Read(list, &type) && type == At(base, Item::MemberListType) &&
               Read(list + 0x40, &lobby) && lobby;
    }
    bool ReadMember(uintptr_t address, uintptr_t owner, Member& member) const {
        unsigned char data[0x90]{};
        if (!address || (address & 7) || !Read(address, data, sizeof(data))) return false;
        const auto region = Field<uint32_t>(data, 0x18), realm = Field<uint32_t>(data, 0x20);
        const auto number = Field<uint64_t>(data, 0x28), length = Field<uint64_t>(data, 0x40);
        if (Field<uintptr_t>(data, 0) != At(base, Item::IdMemberType) || Field<uintptr_t>(data, 8) != owner ||
            std::memcmp(data + 0x1c, "2S\0\0", 4) || !region || region > 99 || !realm || realm > 99 ||
            !number || number > 0xffffffffull || !length || length >= sizeof(member.name)) return false;
        std::memcpy(member.name, data + 0x50, size_t(length));
        member.name[length] = 0;
        std::snprintf(member.id, sizeof(member.id), "%u-S2-%u-%llu", region, realm, static_cast<unsigned long long>(number));
        member.position = Field<uint32_t>(data, 0x14);
        return true;
    }
    int Match(uintptr_t address, uint32_t lobby, LobbyMember* members, int count) const {
        uintptr_t header[0x1a8 / 8]{};
        if (!address || !Read(address, header, sizeof(header)) || header[0] != At(base, Item::IdTableType) ||
            uint32_t(header[0x1a0 / 8]) != lobby) return 0;
        const uintptr_t table = header[0x178 / 8];
        const uint64_t used = header[0x180 / 8], capacity = header[0x188 / 8];
        if (!table || !used || used > capacity || capacity > 64) return 0;
        uintptr_t slots[64 * 3]{};
        if (!Read(table, slots, size_t(capacity) * 24)) return 0;
        int found = 0;
        for (uint64_t i = 0; i < capacity; ++i) {
            Member member{};
            if (!ReadMember(slots[i * 3 + 1], address, member)) continue;
            for (int j = 0; j < count; ++j) if (!members[j].id[0] && !std::strcmp(members[j].name, member.name)) {
                strcpy_s(members[j].id, member.id); members[j].position = member.position; ++found; break;
            }
        }
        return found;
    }
    void Search() {
        const ULONGLONG now = GetTickCount64();
        if (busy || stopping || now < nextSearch) return;
        if (worker) { CloseHandle(worker); worker = nullptr; }
        nextSearch = now + 4000;
        busy = true;
        worker = CreateThread(nullptr, 0, &LobbyIds::Run, this, 0, nullptr);
        if (!worker) busy = false;
        else SetThreadPriority(worker, THREAD_PRIORITY_BELOW_NORMAL);
    }
    static DWORD WINAPI Run(void* self) { static_cast<LobbyIds*>(self)->Scan(); return 0; }
    void Scan() {
        uint32_t lobby = 0;
        const uintptr_t wanted = At(base, Item::IdTableType);
        std::vector<uintptr_t> buffer(0x100000 / 8);
        MEMORY_BASIC_INFORMATION info{};
        if (CurrentLobby(lobby)) for (uintptr_t at = 0x10000; !stopping && VirtualQueryEx(process, reinterpret_cast<void*>(at), &info, sizeof(info));) {
            const auto start = reinterpret_cast<uintptr_t>(info.BaseAddress);
            const uintptr_t end = start + info.RegionSize;
            if (info.State == MEM_COMMIT && info.Type == MEM_PRIVATE && info.Protect == PAGE_READWRITE)
                for (uintptr_t chunk = start; chunk < end && !stopping; chunk += buffer.size() * 8) {
                    const size_t bytes = size_t(end - chunk < buffer.size() * 8 ? end - chunk : buffer.size() * 8);
                    SIZE_T done = 0;
                    ReadProcessMemory(process, reinterpret_cast<void*>(chunk), buffer.data(), bytes, &done);
                    for (size_t i = 0; i < done / 8; ++i) if (buffer[i] == wanted) {
                        uint32_t id = 0;
                        uintptr_t table = 0, used = 0;
                        const uintptr_t found = chunk + i * 8;
                        if (Read(found + 0x1a0, &id) && id == lobby && Read(found + 0x178, &table) && table &&
                            Read(found + 0x180, &used) && used && used <= 64) { object = found; busy = false; return; }
                    }
                }
            if (end <= at) break;
            at = end;
        }
        busy = false;
    }
    HANDLE process, worker = nullptr;
    uintptr_t base;
    ULONGLONG nextSearch = 0;
    std::atomic<uintptr_t> object{0};
    std::atomic<bool> busy{false}, stopping{false};
};
}
