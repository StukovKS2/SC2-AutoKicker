#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "banlist.h"
#include "lobby_members.h"
#include "presence.h"

// Removes banned players from a lobby the local player hosts.
// The host's right-click item "Remove From Lobby" (action 0x1d)
// calls a function (Kick in signatures.h) with (lobby state, slot index), which asks Battle.net to set that
// slot back to Open. lobby_host.h describes the lobby state; each slot
// also holds region +0x38, "S2" +0x3c, realm +0x40 and account number +0x48.
// A player who is still joining shows "Pending..." in SC2: SC2's IsPending
// getter reads the byte at slot +0x34. Such a slot has a presence
// handle (+0x28) but no name, region or account yet. The handle starts with a
// Battle.net user id, and presence.h gives that user's name and account
// ID. This covers invited players too, who are not in the lobby member list
// until they accept. The member list (lobby_members.h) is only the fallback.
namespace sc2 {
constexpr uint32_t kLobbySlots = 16, kNoSlot = 0x16;
struct LobbySlotInfo {
    char name[64]{};        // "Name#123" for joined slots; from the member list while pending.
    char id[32]{};          // Account ID for joined slots; from the member table while pending, when known.
    uint64_t memberId = 0;  // Slot +0x1b0, or the member-list entry id while pending.
    bool pending = false;   // Still joining; SC2 shows "Pending..." (slot +0x34).
    bool inferred = false;  // Pending player found by elimination, not by a member ID or position.
};
struct LobbySlotsInfo {
    uintptr_t state = 0;
    uint32_t own = kNoSlot, host = kNoSlot;
    LobbySlotInfo slots[kLobbySlots]{};
    bool Hosting() const { return own < kLobbySlots && own == host; }
};

inline bool ReadLobbySlots(LobbySlotsInfo& output, HANDLE process = GetCurrentProcess(), uintptr_t base = 0) {
    output = LobbySlotsInfo{};
    if (!finder.Get().Slots()) return false;
    if (!base) base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto read = [&](uintptr_t address, void* data, size_t size) {
        SIZE_T done = 0;
        return ReadProcessMemory(process, reinterpret_cast<void*>(address), data, size, &done) && done == size;
    };
    uintptr_t manager = 0, type = 0, state = 0;
    uint32_t seats[2]{}, again[2]{}, count = 0;
    static unsigned char data[kLobbySlots * 0x1b8];   // Callers hold the render lock.
    if (!read(At(base, Item::Manager), &manager, 8) || !manager || !read(manager, &type, 8) || type != At(base, Item::ManagerType) ||
        !read(manager + 0x60, &state, 8) || !state || !read(state, &type, 8) || type != At(base, Item::StateType) ||
        !read(state + 0x48, seats, 8) || !read(state + 0x88, &count, 4) || !count || count > kLobbySlots ||
        !read(state + 0x90, data, size_t(count) * 0x1b8) ||
        !read(state + 0x48, again, 8) || std::memcmp(seats, again, 8)) return false;   // Unchanged while reading.
    for (uint32_t i = 0; i < count; ++i) {
        const unsigned char* slot = data + size_t(i) * 0x1b8;
        uint32_t index = 0, region = 0, realm = 0;
        uint64_t presence = 0, account = 0, length = 0, memberId = 0;
        std::memcpy(&index, slot, 4);
        std::memcpy(&presence, slot + 0x28, 8);
        std::memcpy(&memberId, slot + 0x1b0, 8);
        if (index != i) continue;
        if (slot[0x34] && presence) {   // Joining or invited.
            output.slots[i].pending = true;
            output.slots[i].memberId = memberId;
            uint32_t user = 0;
            if (read(uintptr_t(presence), &user, 4))
                PresenceReader(process, base).Read(user, output.slots[i].name, output.slots[i].id);
            continue;
        }
        std::memcpy(&region, slot + 0x38, 4);
        std::memcpy(&realm, slot + 0x40, 4);
        std::memcpy(&account, slot + 0x48, 8);
        std::memcpy(&length, slot + 0x6c, 8);
        if (!presence || std::memcmp(slot + 0x3c, "2S\0\0", 4) || !length || length >= sizeof(output.slots[i].name) ||
            !region || region > 99 || !realm || realm > 99 || !account || account > 0xffffffffu) continue;
        std::memcpy(output.slots[i].name, slot + 0x7c, size_t(length));
        std::snprintf(output.slots[i].id, sizeof(output.slots[i].id), "%u-S2-%u-%llu", region, realm,
                      static_cast<unsigned long long>(account));
        output.slots[i].memberId = memberId;
    }
    output.state = state; output.own = seats[0]; output.host = seats[1];
    return true;
}

// Everyone who has joined, in slot order. Returns how many.
inline int MembersFromSlots(const LobbySlotsInfo& lobby, LobbyMember (&members)[16]) {
    int count = 0;
    for (uint32_t i = 0; i < kLobbySlots; ++i) {
        const auto& slot = lobby.slots[i];
        if (slot.pending || !slot.name[0]) continue;
        LobbyMember& member = members[count++];
        std::snprintf(member.name, sizeof(member.name), "%s", slot.name);
        std::snprintf(member.id, sizeof(member.id), "%s", slot.id);
        member.self = i == lobby.own; member.position = i; member.memberId = slot.memberId;
    }
    return count;
}

// Fills in the player behind each pending slot from the lobby member list.
// A joined slot holds its member ID at +0x1b0, and SC2 hands out member IDs in
// slot order: one shared low half and (base + slot index) in the high half.
// Seen live in a 16-player lobby: slots 0-8 held ...bd4..bdc, and the pending
// slot 9 matched the member-list entry ...bdd. The lobby ID table's position
// (+0x14, from lobby_ids.h) is a second route when it matches joined slots.
inline void AttachPendingPlayers(LobbySlotsInfo& slots, const LobbyMember* members, int count) {
    if (count <= 0 || count > int(kLobbySlots)) return;
    bool used[kLobbySlots]{};
    const auto freeMember = [&](int j) { return j >= 0 && j < count && !used[j] && !members[j].self; };
    const auto attach = [&](uint32_t slot, int member) {
        LobbySlotInfo& target = slots.slots[slot];
        std::snprintf(target.name, sizeof(target.name), "%s", members[member].name);
        std::snprintf(target.id, sizeof(target.id), "%s", members[member].id);
        target.memberId = members[member].memberId;
        used[member] = true;
    };
    bool pending = false;
    for (const auto& slot : slots.slots) pending = pending || (slot.pending && !slot.name[0]);
    if (!pending) return;
    // Members who already hold a slot cannot be the one joining.
    int occupied = 0;
    bool allKnown = true;
    for (const auto& slot : slots.slots) {
        if (slot.pending) {
            ++occupied;
            for (int j = 0; j < count; ++j) if (slot.name[0] && !std::strcmp(slot.name, members[j].name)) used[j] = true;
            continue;
        }
        if (!slot.name[0]) continue;
        ++occupied;
        bool known = false;
        for (int j = 0; j < count; ++j) if (slot.memberId && members[j].memberId == slot.memberId) { used[j] = true; known = true; }
        allKnown = allKnown && known;
    }
    // A pending slot that already carries its member ID.
    for (uint32_t i = 0; i < kLobbySlots; ++i) {
        const auto& slot = slots.slots[i];
        if (!slot.pending || !slot.memberId || slot.name[0]) continue;
        int match = -1, matches = 0;
        for (int j = 0; j < count; ++j) if (freeMember(j) && members[j].memberId == slot.memberId) {
            match = j; ++matches;
        }
        if (matches == 1) attach(i, match);
    }
    // One pending slot and one member without a slot: that is the player joining.
    // This still works after people leave and rejoin, when IDs no longer run in slot order.
    int openSlot = -1, openSlots = 0, freeOne = -1, freeCount = 0;
    for (uint32_t i = 0; i < kLobbySlots; ++i)
        if (slots.slots[i].pending && !slots.slots[i].name[0]) { openSlot = int(i); ++openSlots; }
    for (int j = 0; j < count; ++j) if (freeMember(j)) { freeOne = j; ++freeCount; }
    if (allKnown && occupied == count && openSlots == 1 && freeCount == 1) {
        attach(uint32_t(openSlot), freeOne);
        slots.slots[openSlot].inferred = true;
        return;
    }
    // Member IDs run in slot order. Only use that when every joined slot agrees
    // and every pending slot finds its member; otherwise two joining players could be mixed up.
    bool haveBase = false, consistent = true;
    uint32_t base = 0, low = 0;
    for (uint32_t i = 0; i < kLobbySlots; ++i) {
        const auto& slot = slots.slots[i];
        if (slot.pending || !slot.memberId) continue;
        const uint32_t hi = uint32_t(slot.memberId >> 32), lo = uint32_t(slot.memberId);
        if (!haveBase) { haveBase = true; base = hi - i; low = lo; }
        else if (hi - i != base || lo != low) consistent = false;
    }
    for (uint32_t i = 0; i < kLobbySlots && haveBase && consistent; ++i) {
        if (!slots.slots[i].pending || slots.slots[i].name[0]) continue;
        const uint64_t wanted = (uint64_t(uint32_t(base + i)) << 32) | low;
        bool found = false;
        for (int j = 0; j < count; ++j) found = found || (freeMember(j) && members[j].memberId == wanted);
        consistent = found;
    }
    if (haveBase && consistent) {
        for (uint32_t i = 0; i < kLobbySlots; ++i) {
            if (!slots.slots[i].pending || slots.slots[i].name[0]) continue;
            const uint64_t wanted = (uint64_t(uint32_t(base + i)) << 32) | low;
            int match = -1, matches = 0;
            for (int j = 0; j < count; ++j) if (freeMember(j) && members[j].memberId == wanted) {
                match = j; ++matches;
            }
            if (matches == 1) attach(i, match);
        }
    }
    // Fallback: the lobby member table's position, when it matches joined slots.
    bool positionSeen = false, positionValid = true;
    for (uint32_t i = 0; i < kLobbySlots && positionValid; ++i) {
        const auto& slot = slots.slots[i];
        if (slot.pending || !slot.id[0]) continue;
        for (int j = 0; j < count; ++j) if (members[j].id[0] && !std::strcmp(members[j].id, slot.id)) {
            positionSeen = true;
            if (members[j].position != i) positionValid = false;
            break;
        }
    }
    if (positionSeen && positionValid) {
        for (uint32_t i = 0; i < kLobbySlots; ++i) {
            if (!slots.slots[i].pending || slots.slots[i].name[0]) continue;
            int match = -1, matches = 0;
            for (int j = 0; j < count; ++j) if (freeMember(j) && members[j].id[0] && members[j].position == i) {
                match = j; ++matches;
            }
            if (matches == 1) attach(i, match);
        }
    }
}

// Names can be shared, so only the same account ID, or the exact Name#123 of a
// ban saved without an ID, is certain enough to remove someone. The ban must also
// cover this lobby's game.
inline bool CertainlyBanned(const BanList& bans, const std::string& name, const std::string& id, const std::string& game) {
    if (id.empty()) return false;
    for (const auto& entry : bans.Entries()) if (entry.id == id && entry.AppliesTo(game)) return true;
    if (BaseName(name) == name) return false;
    for (const auto& entry : bans.Entries()) if (entry.id.empty() && entry.AppliesTo(game) && FoldName(entry.name) == FoldName(name)) return true;
    return false;
}

// While a player is still joining, the slot has no account ID yet. If the
// lobby member table did not supply one, the exact Name#123 still names one
// BattleTag; a bare name is not enough.
inline bool BannedWhileJoining(const BanList& bans, const std::string& name, const std::string& id, const std::string& game) {
    if (CertainlyBanned(bans, name, id, game)) return true;
    if (!id.empty() || BaseName(name) == name) return false;
    for (const auto& entry : bans.Entries()) if (entry.AppliesTo(game) && FoldName(entry.name) == FoldName(name)) return true;
    return false;
}

// What the render thread picks and the game window's thread checks again.
struct KickTarget {
    uint32_t slot = 0;
    bool pending = false;
    uint64_t memberId = 0;
    char name[64]{};
    char id[32]{};
};

inline KickTarget TargetFor(const LobbySlotsInfo& lobby, uint32_t slot) {
    KickTarget target;
    if (slot >= kLobbySlots) return target;
    const auto& source = lobby.slots[slot];
    target.slot = slot; target.pending = source.pending; target.memberId = source.memberId;
    std::snprintf(target.name, sizeof(target.name), "%s", source.name);
    std::snprintf(target.id, sizeof(target.id), "%s", source.id);
    return target;
}

// Chooses whom to remove next. A full lobby starts its countdown at once and SC2
// stops allowing removals at about 8 seconds, so requests start almost
// immediately and repeat quickly until the player is gone. SC2 drops some
// requests: its sender does nothing while the slot still reads Open, which can
// be so during a join. Finishing the join therefore starts a fresh set of tries.
class LobbyKicker {
public:
    static constexpr uint64_t kSettle = 100, kInferredSettle = 400, kGap = 200, kRetry = 500;
    static constexpr int kTries = 20;
    // Returns the slot to remove now, or -1.
    int Next(const LobbySlotsInfo& lobby, const BanList& bans, const std::string& game, uint64_t now) {
        if (game != lastGame) { lastGame = game; visits.clear(); }   // Another map: look at everyone afresh.
        for (size_t i = visits.size(); i-- > 0;) {
            bool here = false;
            for (const auto& slot : lobby.slots) if (Key(slot) == visits[i].id) { here = true; break; }
            if (!here) visits.erase(visits.begin() + i);
        }
        if (!lobby.Hosting()) { visits.clear(); return -1; }
        for (uint32_t i = 0; i < kLobbySlots; ++i) {
            const auto& slot = lobby.slots[i];
            if (i == lobby.own || !slot.name[0] || (slot.memberId && slot.memberId == lobby.slots[lobby.own].memberId) ||
                (slot.pending ? !BannedWhileJoining(bans, slot.name, slot.id, game) : !CertainlyBanned(bans, slot.name, slot.id, game))) continue;
            const std::string key = Key(slot);
            Visit* visit = nullptr;
            for (auto& item : visits) if (item.id == key) visit = &item;
            if (!visit) { visits.push_back({key, now, 0, 0, i, slot.pending}); continue; }   // Let a new arrival settle first.
            if (visit->slot != i) { visit->slot = i; visit->since = now; }
            if (visit->pending != slot.pending) {   // Joined now: ask again straight away.
                visit->pending = slot.pending; visit->tries = 0; visit->last = 0;
            }
            if (now - visit->since < (slot.inferred ? kInferredSettle : kSettle) || visit->tries >= kTries || (visit->tries && now - visit->last < kRetry) ||
                (lastRequest && now - lastRequest < kGap)) continue;
            ++visit->tries; visit->last = now; lastRequest = now;
            return int(i);
        }
        return -1;
    }
    void Reset() { visits.clear(); }
private:
    static std::string Key(const LobbySlotInfo& slot) {
        if (slot.memberId) return "m" + std::to_string(slot.memberId);
        if (slot.id[0]) return slot.id;
        return slot.name;
    }
    struct Visit { std::string id; uint64_t since, last; int tries; uint32_t slot; bool pending; };
    std::vector<Visit> visits;
    std::string lastGame;
    uint64_t lastRequest = 0;
};

inline const char* KickPattern() {
    for (const Signature& signature : kSignatures) if (signature.item == Item::Kick) return signature.pattern;
    return "";
}

// Must run on the game window's thread. Checks again that the local player is
// still host and that the same player is still in that slot. A player who was
// pending may still be pending or may have finished joining during the call.
inline bool RemoveFromLobby(const LobbySlotsInfo& lobby, const KickTarget& target) {
    const uint32_t slot = target.slot;
    if (!lobby.state || !lobby.Hosting() || slot >= kLobbySlots || slot == lobby.own || !lobby.slots[slot].name[0])
        return false;
    const auto& current = lobby.slots[slot];
    bool same = false;
    if (target.pending) {
        if (target.memberId && current.memberId) same = target.memberId == current.memberId;
        if (!same && target.id[0] && current.id[0]) same = !std::strcmp(target.id, current.id);
        if (!same && target.name[0] && current.name[0] && BaseName(target.name) != target.name)
            same = !std::strcmp(target.name, current.name);
    } else {
        same = target.id[0] && !std::strcmp(current.id, target.id);
    }
    if (!same) return false;
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (!finder.Get().CanKick()) return false;
    // Check the whole function again right before calling it.
    static const Pattern expected(KickPattern());
    std::vector<uint8_t> code(expected.bytes.size());
    char open[4]{};
    if (!ReadExact(At(base, Item::Kick), code.data(), code.size()) || !expected.Matches(code.data()) ||
        !ReadExact(At(base, Item::OpenState), open, 4) || std::memcmp(open, "nepO", 4)) return false;
    reinterpret_cast<void(*)(uintptr_t, uint32_t)>(At(base, Item::Kick))(lobby.state, slot);
    return true;
}
}
