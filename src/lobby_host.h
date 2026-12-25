#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include "memory.h"
#include "addresses.h"

// Read-only name of the lobby's host. SC2's own lobby screen (its
// IsHost getter) compares a slot with [[Manager]+0x60]+0x4c.
// Slots start at +0x90, 0x1b8 bytes each: index +0, presence +0x28 (null once
// the player has left), "S2" program +0x3c, name length +0x6c, "Name#123" +0x7c.
namespace sc2 {
// Host as "Name#123". False when there is none or anything looks unfamiliar.
inline bool ReadLobbyHost(char (&name)[64], HANDLE process = GetCurrentProcess(), uintptr_t base = 0) {
    if (!base) base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto read = [&](uintptr_t address, void* output, size_t size) {
        SIZE_T done = 0;
        return ReadProcessMemory(process, reinterpret_cast<void*>(address), output, size, &done) && done == size;
    };
    if (!finder.Get().Slots()) return false;
    uintptr_t manager = 0, type = 0, state = 0, presence = 0;
    uint32_t host = 0, again = 0;
    if (!read(At(base, Item::Manager), &manager, 8) || !manager || !read(manager, &type, 8) || type != At(base, Item::ManagerType) ||
        !read(manager + 0x60, &state, 8) || !state || !read(state, &type, 8) || type != At(base, Item::StateType) ||
        !read(state + 0x4c, &host, 4) || host >= 0x16) return false;   // 0x16 means no host.
    unsigned char slot[0xc0]{};
    if (!read(state + 0x90 + uintptr_t(host) * 0x1b8, slot, sizeof(slot))) return false;
    uint32_t index = 0;
    uint64_t length = 0;
    std::memcpy(&index, slot, 4);
    std::memcpy(&presence, slot + 0x28, 8);
    std::memcpy(&length, slot + 0x6c, 8);
    if (index != host || !presence || std::memcmp(slot + 0x3c, "2S\0\0", 4) || !length || length >= sizeof(name)) return false;
    std::memcpy(name, slot + 0x7c, size_t(length));
    name[length] = 0;
    return read(state + 0x4c, &again, 4) && again == host;   // Unchanged while reading.
}
}
