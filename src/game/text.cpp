#include "game/text.h"
#include <windows.h>
#include <atomic>
#include <cstring>

namespace ms::text {
namespace {
constexpr uintptr_t kLookup = 0x37580D0;
constexpr uintptr_t kCalls[] = {0xC3F5FB, 0x375D28C};   // the two places that ask it: for a text on the screen, and for its bare words
constexpr uint64_t kFound = 0xFFFFFFFEA5B67FD4;   // what the game stores for a text that is in a table

// What the lookup returns: an object whose second method writes the text's address into the caller's record.
struct Entry { const void* const* methods; };
std::atomic<const char*> g_row;

bool giveText(void*, int, void* record) {
    const char* text = g_row;
    if (!text || !record) return false;
    memcpy(static_cast<char*>(record) + 0x18, &text, sizeof text);
    return true;
}
bool nothing(void*, int, void*) { return false; }
const void* const kMethods[6] = {
    reinterpret_cast<const void*>(&nothing), reinterpret_cast<const void*>(&giveText), reinterpret_cast<const void*>(&nothing),
    reinterpret_cast<const void*>(&nothing), reinterpret_cast<const void*>(&nothing), reinterpret_cast<const void*>(&nothing)};
Entry g_entry = {kMethods};

using LookupFn = void* (*)(void*, uint32_t, uint8_t, void*);
LookupFn g_lookup[2];

template <int Place> void* lookup(void* table, uint32_t hash, uint8_t exact, void* found) {
    if (hash == kRow && g_row) {
        __try {
            if (table) *static_cast<uint64_t*>(table) = kFound;
            if (found) *static_cast<uint64_t*>(found) = kFound;
            return &g_entry;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return g_lookup[Place](table, hash, exact, found);
}
}  // namespace

hook::Result install(uintptr_t gameBase) {
    static int next;
    void* const ours[] = {reinterpret_cast<void*>(&lookup<0>), reinterpret_cast<void*>(&lookup<1>)};
    for (; next < 2; next++) {
        const hook::Result result = hook::call(gameBase + kCalls[next], gameBase + kLookup, ours[next], reinterpret_cast<void**>(&g_lookup[next]));
        if (result != hook::Result::Installed) return result;
    }
    return hook::Result::Installed;
}

// A text replaced is never freed: the game may still hold its address. It only changes with the language.
void setRow(const char* utf8) { g_row = _strdup(utf8); }
}  // namespace ms::text
