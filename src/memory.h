#pragma once
#include <windows.h>
#include <cstdint>

namespace sc2 {
// Reads this process without crashing on a bad address.
inline bool ReadExact(uintptr_t address, void* output, SIZE_T length) {
    SIZE_T count = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(address), output, length, &count)
        && count == length;
}
}
