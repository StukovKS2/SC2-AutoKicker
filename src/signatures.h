#pragma once
// Code patterns that lead to each address the overlay needs. Made from SC2 build
// 98745 and checked against build 98310: every one matches exactly once in both.
// "??" marks bytes that move in a patch (addresses). Everything else must match,
// including the structure offsets that lobby_*.h relies on.
namespace sc2 {
enum class Item { Kick, OpenState, Manager, ManagerType, StateType, MemberList, MemberListType, IdTableType, IdMemberType, PresenceStore, Count };
// offset: where the 4-byte relative address sits in the pattern; -1 means the pattern's own start.
struct Signature { Item item; int offset; const char* pattern; };
inline constexpr Signature kSignatures[] = {
    {Item::Kick, -1,
     "40 53 55 57 48 83 EC 20 8B 05 ?? ?? ?? ?? 4C 8D 4C 24 40 4C 8D 44 24 50 89 44 24 40 8B EA C7 44 "
     "24 50 E7 03 00 00 48 8B F9 C7 44 24 54 F4 01 00 00 E8 ?? ?? ?? ?? 33 DB 39 9F 88 00 00 00 0F 86 "
     "?? ?? ?? ?? 48 89 74 24 48 0F 1F 80 00 00 00 00 8B C3 48 8D 8F 90 00 00 00 48 69 F0 B8 01 00 00 "
     "48 03 CE E8 ?? ?? ?? ?? 3B C5 75 46 48 8D 8F 90 00 00 00 48 03 CE E8 ?? ?? ?? ?? 3C 01 75 33 8B "
     "05 ?? ?? ?? ?? 4C 8D 4C 24 40 8B 94 3E 90 00 00 00 4C 8D 44 24 50 48 8B CF 89 44 24 40 C7 44 24 "
     "50 E7 03 00 00 C7 44 24 54 F4 01 00 00 E8 ?? ?? ?? ?? FF C3 3B 9F 88 00 00 00 72 94 48 8B 74 24 "
     "48 48 83 C4 20 5F 5D 5B C3"},
    {Item::OpenState, 10,
     "40 53 55 57 48 83 EC 20 8B 05 ?? ?? ?? ?? 4C 8D 4C 24 40 4C 8D 44 24 50 89 44 24 40 8B EA C7 44 "
     "24 50 E7 03 00 00 48 8B F9 C7 44 24 54 F4 01 00 00 E8 ?? ?? ?? ?? 33 DB 39 9F 88 00 00 00 0F 86 "
     "?? ?? ?? ?? 48 89 74 24 48 0F 1F 80 00 00 00 00 8B C3 48 8D 8F 90 00 00 00 48 69 F0 B8 01 00 00 "
     "48 03 CE E8 ?? ?? ?? ?? 3B C5 75 46 48 8D 8F 90 00 00 00 48 03 CE E8 ?? ?? ?? ?? 3C 01 75 33 8B "
     "05 ?? ?? ?? ?? 4C 8D 4C 24 40 8B 94 3E 90 00 00 00 4C 8D 44 24 50 48 8B CF 89 44 24 40 C7 44 24 "
     "50 E7 03 00 00 C7 44 24 54 F4 01 00 00 E8 ?? ?? ?? ?? FF C3 3B 9F 88 00 00 00 72 94 48 8B 74 24 "
     "48 48 83 C4 20 5F 5D 5B C3"},
    {Item::Manager, 12,
     "40 53 48 83 EC 20 48 8B D9 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 08 32 C0 48 83 C4 20 5B C3 83 BB D4 "
     "01 00 00 16 74 EF E8 ?? ?? ?? ?? 8B 8B D4 01 00 00 39 48 4C 0F 94 C0 48 83 C4 20 5B C3"},
    {Item::Manager, 10,
     "48 83 EC 28 48 8B C1 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 07 32 C0 48 83 C4 28 C3 48 89 5C 24 20 8B "
     "98 D4 01 00 00 83 FB 16 75 0C 32 C0 48 8B 5C 24 20 48 83 C4 28 C3 E8 ?? ?? ?? ?? 48 8B C8 8B D3 "
     "E8 ?? ?? ?? ?? 48 8B 5C 24 20 0F B6 40 34 48 83 C4 28 C3"},
    {Item::ManagerType, 3,
     "48 8D 05 ?? ?? ?? ?? BB 23 01 00 00 48 89 01 48 8D 05 ?? ?? ?? ??"},
    {Item::ManagerType, 3,
     "48 8D 05 ?? ?? ?? ?? 48 8B F1 48 89 01 48 8D 05 ?? ?? ?? ?? 48 89 41 10 48 81 C1 18 0A 00 00 E8 "
     "?? ?? ?? ??"},
    {Item::StateType, 3,
     "48 8D 05 ?? ?? ?? ?? 48 89 01 48 8B D9 C7 41 08 01 00 00 00"},
    {Item::StateType, 3,
     "48 8D 05 ?? ?? ?? ?? 48 8B D9 48 89 01 E8 ?? ?? ?? ?? 48 8D 8B 10 20 00 00 E8 ?? ?? ?? ?? 48 8D "
     "8B F0 1F 00 00"},
    {Item::MemberList, 3,
     "48 8B 0D ?? ?? ?? ?? 84 C0 40 0F B6 FF BE 01 00 00 00"},
    {Item::MemberList, 3,
     "48 8B 0D ?? ?? ?? ?? 83 CA FF 0F B6 5F 20 89 94 24 C0 00 00 00"},
    {Item::MemberList, 3,
     "48 8B 0D ?? ?? ?? ?? C7 44 24 40 FF FF FF FF 48 85 C9 74 3D"},
    {Item::MemberList, 3,
     "48 8B 0D ?? ?? ?? ?? 48 89 B4 24 C0 0A 00 00 4C 89 B4 24 C8 0A 00 00 48 85 C9"},
    {Item::MemberListType, 3,
     "48 8D 05 ?? ?? ?? ?? 48 89 01 48 8D B1 C0 01 00 00 48 89 69 08"},
    {Item::MemberListType, 3,
     "48 8D 05 ?? ?? ?? ?? 48 8B F1 48 89 01 E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? C6 86 D4 01 00 00 10 44 8B "
     "46 20"},
    {Item::IdTableType, 3,
     "48 8D 05 ?? ?? ?? ?? 48 89 01 33 F6 48 89 71 08 4C 8D 49 10 49 89 31 48 83 C1 18"},
    {Item::IdTableType, 3,
     "48 8D 05 ?? ?? ?? ?? 48 89 01 48 81 C1 68 08 00 00 E8 ?? ?? ?? ??"},
    {Item::IdMemberType, 3,
     "48 8D 05 ?? ?? ?? ?? 48 89 01 48 89 51 08 48 83 C1 10 49 8B D0 E8 ?? ?? ?? ?? 90"},
    {Item::IdMemberType, 3,
     "48 8D 05 ?? ?? ?? ?? 48 89 01 8B 41 14 89 44 24 40"},
    {Item::PresenceStore, 3,
     "48 8B 0D ?? ?? ?? ?? 48 8B 49 68 E9 ?? ?? ?? ?? 4C 8B C2 48 8B D1 48 8B 0D ?? ?? ?? ?? 48 8B 49 "
     "10"},
    {Item::PresenceStore, 21,
     "E9 ?? ?? ?? ?? CC CC CC CC CC CC CC CC CC CC 48 8B D1 48 8B 0D ?? ?? ?? ?? 48 8B 49 10"},
    {Item::PresenceStore, 7,
     "C3 0F B6 D1 48 8B 0D ?? ?? ?? ?? 48 8B 89 00 01 00 00"},
    {Item::PresenceStore, 6,
     "C3 8B D1 48 8B 0D ?? ?? ?? ?? 48 8B 49 70 E9 ?? ?? ?? ?? CC"},
};
}
