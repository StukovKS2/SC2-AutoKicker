#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>
#include "signatures.h"

// Finds the lobby's addresses in SC2's own code, so an SC2 patch that only moves
// things does not break the overlay. An address is used only when its patterns
// match exactly once and agree; otherwise the features that need it stay off.
namespace sc2 {
struct Pattern {
    std::vector<uint8_t> bytes, fixed;   // fixed: 1 when the byte must match.
    explicit Pattern(const char* text) {
        const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'A' + 10; };
        for (; *text; ++text) {
            if (*text == ' ') continue;
            const bool wild = *text == '?';
            bytes.push_back(wild ? 0 : uint8_t(digit(text[0]) * 16 + digit(text[1])));
            fixed.push_back(!wild);
            ++text;
        }
    }
    bool Matches(const uint8_t* data) const {
        for (size_t i = 0; i < bytes.size(); ++i) if (fixed[i] && data[i] != bytes[i]) return false;
        return true;
    }
};

// Offsets from the start of SC2_x64.exe. Zero means not found.
struct Addresses {
    uint32_t at[int(Item::Count)]{};
    uint32_t operator[](Item item) const { return at[int(item)]; }
    bool HasAll(std::initializer_list<Item> items) const {
        for (const Item item : items) if (!at[int(item)]) return false;
        return true;
    }
    bool Slots() const { return HasAll({Item::Manager, Item::ManagerType, Item::StateType}); }
    bool Members() const { return HasAll({Item::MemberList, Item::MemberListType}); }
    bool Ids() const { return Members() && HasAll({Item::IdTableType, Item::IdMemberType}); }
    bool CanKick() const { return Slots() && HasAll({Item::Kick, Item::OpenState}); }
    bool Lobby() const { return Slots() || Members(); }
    bool Complete() const { for (const uint32_t value : at) if (!value) return false; return true; }
};

// text holds the code section, which starts at textAt in an image of imageSize bytes.
inline Addresses FindAddresses(const uint8_t* text, size_t size, uint32_t textAt, uint32_t imageSize,
                               const std::atomic<bool>* stop = nullptr) {
    Addresses found;
    bool conflict[int(Item::Count)]{};
    size_t frequency[256]{};
    for (size_t i = 0; i < size; i += 7) ++frequency[text[i]];   // A sample is enough to pick rare bytes.
    for (const Signature& signature : kSignatures) {
        const Pattern pattern(signature.pattern);
        const size_t length = pattern.bytes.size();
        if (size < length) continue;
        size_t anchor = 0;   // Search for the rarest fixed byte, then compare the rest.
        while (!pattern.fixed[anchor]) ++anchor;
        for (size_t i = anchor; i < length; ++i)
            if (pattern.fixed[i] && frequency[pattern.bytes[i]] < frequency[pattern.bytes[anchor]]) anchor = i;
        size_t match = 0;
        int matches = 0;
        const uint8_t *at = text + anchor, *end = text + size - length + anchor + 1;
        while (matches < 2 && at < end && (at = static_cast<const uint8_t*>(std::memchr(at, pattern.bytes[anchor], size_t(end - at)))) != nullptr) {
            if (pattern.Matches(at - anchor)) { match = size_t(at - anchor - text); ++matches; }
            ++at;
            if (stop && *stop) return Addresses{};
        }
        if (matches != 1) continue;
        int64_t address = int64_t(textAt) + int64_t(match);
        if (signature.offset >= 0) {
            int32_t relative = 0;
            std::memcpy(&relative, text + match + signature.offset, 4);
            address += signature.offset + 4 + int64_t(relative);
            // Data lives after the code. Anything else is not what the pattern was made for.
            if (address < int64_t(textAt) + int64_t(size) || address + 8 > int64_t(imageSize)) continue;
        }
        const int item = int(signature.item);
        if (found.at[item] && found.at[item] != uint32_t(address)) conflict[item] = true;
        found.at[item] = uint32_t(address);
    }
    for (int i = 0; i < int(Item::Count); ++i) if (conflict[i]) found.at[i] = 0;
    return found;
}

// Copies the code section of a running program. Unreadable pages are left as zeros.
inline bool ReadCodeSection(HANDLE process, uintptr_t base, std::vector<uint8_t>& text, uint32_t& textAt, uint32_t& imageSize) {
    const auto read = [process](uintptr_t address, void* output, size_t size) {
        SIZE_T done = 0;
        return ReadProcessMemory(process, reinterpret_cast<void*>(address), output, size, &done) && done == size;
    };
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!read(base, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        !read(base + dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE) return false;
    imageSize = nt.OptionalHeader.SizeOfImage;
    const uintptr_t sections = base + dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!read(sections + i * sizeof(section), &section, sizeof(section))) return false;
        if (std::memcmp(section.Name, ".text", 6)) continue;
        const uint32_t size = section.Misc.VirtualSize;
        textAt = section.VirtualAddress;
        if (!size || uint64_t(textAt) + size > imageSize) return false;
        text.assign(size, 0);
        constexpr uint32_t kChunk = 0x10000, kPage = 0x1000;
        for (uint32_t at = 0; at < size; at += kChunk) {
            const uint32_t bytes = size - at < kChunk ? size - at : kChunk;
            if (read(base + textAt + at, text.data() + at, bytes)) continue;
            for (uint32_t page = 0; page < bytes; page += kPage)
                read(base + textAt + at + page, text.data() + at + page, bytes - page < kPage ? bytes - page : kPage);
        }
        return true;
    }
    return false;
}

// Searches SC2 on a background thread, so the game never waits for it.
class AddressFinder {
public:
    enum class State { Searching, Done };
    void Start() { worker = CreateThread(nullptr, 0, &AddressFinder::Run, this, 0, nullptr); if (!worker) state = State::Done; }
    // Call before the DLL is freed.
    void Stop() {
        stopping = true;
        if (worker) { WaitForSingleObject(worker, INFINITE); CloseHandle(worker); worker = nullptr; }
    }
    State Progress() const { return state; }
    // Only what was found when Done; all zero before that.
    const Addresses& Get() const { static const Addresses none; return state == State::Done ? addresses : none; }
private:
    static DWORD WINAPI Run(void* self) { static_cast<AddressFinder*>(self)->Search(); return 0; }
    void Search() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        // SC2 may still be unpacking its code just after it starts, so try a few times.
        for (int attempt = 0; attempt < 6 && !stopping; ++attempt) {
            std::vector<uint8_t> text;
            uint32_t textAt = 0, imageSize = 0;
            const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
            if (ReadCodeSection(GetCurrentProcess(), base, text, textAt, imageSize))
                addresses = FindAddresses(text.data(), text.size(), textAt, imageSize, &stopping);
            if (addresses.Complete()) break;
            for (int i = 0; i < 20 && !stopping; ++i) Sleep(100);
        }
        state = State::Done;
    }
    Addresses addresses;
    HANDLE worker = nullptr;
    std::atomic<State> state{State::Searching};
    std::atomic<bool> stopping{false};
};
inline AddressFinder finder;
// Address of an item in this process. Check the matching Addresses test first.
inline uintptr_t At(uintptr_t base, Item item) { return base + finder.Get()[item]; }
}
