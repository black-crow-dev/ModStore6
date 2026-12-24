#include "game/memory.h"
#include <windows.h>
#include <cstring>

namespace ms::memory {
bool plausible(uint64_t p) { return p >= 0x10000 && (p >> 47) == 0 && (p & 3) == 0; }

bool copy(void* to, uintptr_t from, size_t size) {
    thread_local uintptr_t low, high;   // the region of the last read: most reads are near each other
    for (size_t done = 0; done < size;) {
        const uintptr_t at = from + done;
        if (at < low || at >= high) {
            MEMORY_BASIC_INFORMATION info;
            low = high = 0;
            if (!VirtualQuery(reinterpret_cast<void*>(at), &info, sizeof info) || info.State != MEM_COMMIT ||
                (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
                return false;
            low = reinterpret_cast<uintptr_t>(info.BaseAddress);
            high = low + info.RegionSize;
        }
        const size_t part = size - done < high - at ? size - done : high - at;
        __try {
            memcpy(static_cast<char*>(to) + done, reinterpret_cast<const void*>(at), part);
        } __except (EXCEPTION_EXECUTE_HANDLER) {   // freed between the question and the read
            low = high = 0;
            return false;
        }
        done += part;
    }
    return true;
}
}  // namespace ms::memory
