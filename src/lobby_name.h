#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>
#include "memory.h"
#include "addresses.h"

// Read-only lobby title and game name. Both are SC2 strings in the
// lobby state object that lobby_host.h describes ([[Manager]+0x60]):
//   +0x08  the map or arcade game, such as "Kerrigan Survival 2"
//   +0x38  the title the host gave the lobby; empty when there is none
// An SC2 string is: length << 2 (+0), capacity << 2 and flags (+4), text (+8).
// Flag bit 1 means +8 holds a pointer to the text instead of the text itself.
namespace sc2 {
struct LobbyName { char title[128]; char game[128]; };

inline bool DecodeSc2String(const unsigned char* object, char* output, size_t size) {
    output[0] = 0;
    uint32_t packed = 0, flags = 0;
    std::memcpy(&packed, object, 4);
    std::memcpy(&flags, object + 4, 4);
    const uint32_t length = packed >> 2;
    if (!length || length >= size) return false;
    if (flags & 2) {
        uintptr_t text = 0;
        std::memcpy(&text, object + 8, 8);
        if (!text || !ReadExact(text, output, length)) { output[0] = 0; return false; }
    } else {
        if (length > 8) return false;
        std::memcpy(output, object + 8, length);
    }
    output[length] = 0;
    for (uint32_t i = 0; i < length; ++i)
        if (static_cast<unsigned char>(output[i]) < 32) { output[0] = 0; return false; }
    return true;
}

// SC2 text can carry style tags such as <c val="FF0000">. They are not part of the name.
inline void StripTags(char* text) {
    char* out = text;
    for (const char* in = text; *in; ++in) {
        if (*in == '<') if (const char* close = std::strchr(in, '>')) { in = close; continue; }
        *out++ = *in;
    }
    *out = 0;
}

// True when at least one of the two names was read.
inline bool ReadLobbyName(LobbyName& name) {
    name.title[0] = name.game[0] = 0;
    if (!finder.Get().Slots()) return false;
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    uintptr_t manager = 0, type = 0, state = 0;
    unsigned char data[0x48]{};
    if (!ReadExact(At(base, Item::Manager), &manager, 8) || !manager || !ReadExact(manager, &type, 8) || type != At(base, Item::ManagerType) ||
        !ReadExact(manager + 0x60, &state, 8) || !state || !ReadExact(state, data, sizeof(data))) return false;
    std::memcpy(&type, data, 8);
    if (type != At(base, Item::StateType)) return false;
    const bool game = DecodeSc2String(data + 0x08, name.game, sizeof(name.game));
    const bool title = DecodeSc2String(data + 0x38, name.title, sizeof(name.title));
    StripTags(name.game); StripTags(name.title);
    return game || title;
}
}
