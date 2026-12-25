#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include "memory.h"
#include "addresses.h"

// Read-only list of the players in the current lobby. Found from a live
// capture: a fixed pointer (MemberList in signatures.h) leads to an object holding the
// member count (+0x20), capacity (+0x28), entry array (+0x30) and the user's own
// member id (+0x40). Entries are 0x100 bytes: id, length, length, then
// "[Toon(m_name:Name#123,m_region:1)]". The list also holds players who are
// still joining (their slot shows "Pending..."); their entry id is the member id
// that the slot receives at +0x1b0 once the join completes.
namespace sc2 {
struct LobbyMember { char name[64]; bool self; char id[32]; uint32_t position; uint64_t memberId; };   // name is "Name#123"; see lobby_ids.h for id

inline bool ParseToon(const char* text, size_t length, char (&name)[64]) {
    static const char prefix[] = "[Toon(m_name:", suffix[] = ",m_region:";
    const size_t start = sizeof(prefix) - 1, tail = sizeof(suffix) - 1;
    if (length <= start + tail || std::memcmp(text, prefix, start)) return false;
    size_t end = 0;
    for (size_t i = start; i + tail <= length; ++i) if (!std::memcmp(text + i, suffix, tail)) end = i;
    if (end <= start || end - start >= sizeof(name)) return false;
    for (size_t i = start; i < end; ++i) if (static_cast<unsigned char>(text[i]) < 32) return false;
    std::memcpy(name, text + start, end - start);
    name[end - start] = 0;
    return true;
}

// Returns the member count, or 0 when the list is not this lobby's or changed mid-read.
inline int ReadLobby(LobbyMember (&members)[16]) {
    if (!finder.Get().Members()) return 0;
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    uintptr_t object = 0;
    unsigned char header[0x48]{}, check[0x48]{};
    if (!ReadExact(At(base, Item::MemberList), &object, 8) || !object || (object & 7) ||
        !ReadExact(object, header, sizeof(header))) return 0;
    uintptr_t type = 0, entries = 0;
    uint64_t count = 0, self = 0;
    uint32_t capacity = 0;
    std::memcpy(&type, header, 8);
    std::memcpy(&count, header + 0x20, 8);
    std::memcpy(&capacity, header + 0x28, 4);
    std::memcpy(&entries, header + 0x30, 8);
    std::memcpy(&self, header + 0x40, 8);
    if (type != At(base, Item::MemberListType) || !entries || !self || !count || count > 16 || capacity < count || capacity > 64) return 0;
    bool present = false;
    for (uint64_t i = 0; i < count; ++i) {
        unsigned char entry[0xe0]{};
        uint64_t id = 0, length = 0;
        if (!ReadExact(entries + i * 0x100, entry, sizeof(entry))) return 0;
        std::memcpy(&id, entry, 8);
        std::memcpy(&length, entry + 8, 8);
        if (length > sizeof(entry) - 0x18 ||
            !ParseToon(reinterpret_cast<const char*>(entry) + 0x18, size_t(length), members[i].name)) return 0;
        members[i].self = id == self;
        members[i].memberId = id;
        present |= members[i].self;
    }
    if (!ReadExact(object, check, sizeof(check)) || std::memcmp(header, check, sizeof(header))) return 0;
    return present ? int(count) : 0;
}
}
