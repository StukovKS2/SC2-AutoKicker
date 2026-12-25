#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "addresses.h"

// Read-only "Name#123" and account ID of a Battle.net user SC2 knows about.
// SC2 shows a pending lobby player's name from here. SC2's string
// getter (user, field) reads the store at [[PresenceStore]+0x70]:
//   user table  store +0x88 buckets, +0x98 capacity; 0x18 bytes: hash, user id, record
//   field table record +0x10 buckets, +0x20 capacity; 0x10 bytes: hash, field, value
//   value       tag +0, data +8, size +0x10
// Hashes are FNV-1a of the 4-byte key with the top bit set; 0 marks an empty
// bucket and collisions use the next one. Two fields matter:
//   0x1000e (tag 0x11) region, "S2", realm, name length +0x10, name +0x20
//   0x10019 (tag 0x16) region, "S2", realm, account number +0x10
// Checked 2026-12-22 against the user's own slot and five pending players.
namespace sc2 {
class PresenceReader {
public:
    PresenceReader(HANDLE target, uintptr_t module) : process(target), base(module) {}
    bool Read(uint32_t user, char (&name)[64], char (&id)[32]) const {
        uintptr_t manager = 0, store = 0, record = 0, value = 0;
        if (!user || !finder.Get()[Item::PresenceStore] ||
            !Get(At(base, Item::PresenceStore), &manager, 8) || !manager || !Get(manager + 0x70, &store, 8) || !store ||
            !Find(store + 0x88, 0x18, user, record) || !Find(record + 0x10, 0x10, 0x1000e, value)) return false;
        unsigned char toon[0x88]{}, account[0x18]{};
        uint64_t length = 0, number = 0;
        uint32_t region = 0, realm = 0;
        if (!Value(value, 0x11, toon, sizeof(toon)) || std::memcmp(toon + 4, "2S\0\0", 4)) return false;
        std::memcpy(&length, toon + 0x10, 8);
        if (!length || length >= sizeof(name) || length > sizeof(toon) - 0x20) return false;
        for (size_t i = 0; i < length; ++i) if (toon[0x20 + i] < 32) return false;
        std::memcpy(name, toon + 0x20, size_t(length));
        name[length] = 0;
        id[0] = 0;   // The name alone is still useful.
        if (Find(record + 0x10, 0x10, 0x10019, value) && Value(value, 0x16, account, sizeof(account)) &&
            !std::memcmp(account + 4, "2S\0\0", 4)) {
            std::memcpy(&region, account, 4);
            std::memcpy(&realm, account + 8, 4);
            std::memcpy(&number, account + 0x10, 8);
            if (region && region <= 99 && realm && realm <= 99 && number && number <= 0xffffffffull)
                std::snprintf(id, sizeof(id), "%u-S2-%u-%llu", region, realm, static_cast<unsigned long long>(number));
        }
        return true;
    }
private:
    HANDLE process;
    uintptr_t base;
    bool Get(uintptr_t address, void* output, size_t size) const {
        SIZE_T done = 0;
        return ReadProcessMemory(process, reinterpret_cast<void*>(address), output, size, &done) && done == size;
    }
    bool Find(uintptr_t table, size_t stride, uint32_t key, uintptr_t& found) const {
        uintptr_t buckets = 0;
        uint64_t capacity = 0;
        if (!Get(table, &buckets, 8) || !buckets || !Get(table + 0x10, &capacity, 8) || !capacity ||
            capacity > (1u << 20) || (capacity & (capacity - 1))) return false;
        uint32_t hash = 0x811c9dc5u;
        for (int i = 0; i < 4; ++i) hash = (hash ^ ((key >> (i * 8)) & 0xff)) * 0x01000193u;
        hash |= 0x80000000u;
        for (uint64_t step = 0; step < capacity && step < 256; ++step) {
            struct { uint32_t hash, key; uintptr_t value; } entry{};
            if (!Get(buckets + ((hash + step) & (capacity - 1)) * stride, &entry, sizeof(entry)) || !entry.hash) return false;
            if (entry.hash == hash && entry.key == key) { found = entry.value; return found != 0; }
        }
        return false;
    }
    bool Value(uintptr_t value, uint32_t tag, void* output, size_t size) const {
        struct { uint32_t tag, unused; uintptr_t data; uint64_t size; } header{};
        return Get(value, &header, sizeof(header)) && header.tag == tag && header.data && header.size == size &&
               Get(header.data, output, size);
    }
};
}
