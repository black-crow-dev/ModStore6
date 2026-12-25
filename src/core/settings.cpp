#include "core/settings.h"
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "core/log.h"
#include "core/paths.h"

namespace ms::settings {
namespace {
// Not a function key: the mods players use most take nearly all of them, and so does Vodka.
int g_key = VK_END;
std::string g_name = "End";
std::atomic<bool> g_look = true, g_alone = false;

std::filesystem::path file() { return paths::data() / L"settings.ini"; }
bool isOn(const wchar_t* name, const wchar_t* otherwise) {
    wchar_t value[8];
    GetPrivateProfileStringW(L"Updates", name, otherwise, value, 8, file().c_str());
    return _wcsicmp(value, L"On") == 0;
}
}

int keyOf(const char* name) {
    const struct { const char* name; int key; } others[] = {{"Insert", VK_INSERT}, {"Delete", VK_DELETE}, {"Home", VK_HOME},
                                                             {"End", VK_END}, {"PageUp", VK_PRIOR}, {"PageDown", VK_NEXT}};
    for (const auto& o : others)
        if (!_stricmp(name, o.name)) return o.key;
    if (name[0] != 'F' && name[0] != 'f') return 0;
    char* end;
    const long n = strtol(name + 1, &end, 10);
    return end != name + 1 && !*end && n >= 1 && n <= 24 ? VK_F1 + static_cast<int>(n) - 1 : 0;
}

void load() {
    const auto file = settings::file();
    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES)
        if (FILE* f = _wfopen(file.c_str(), L"wb")) {
            fputs("; Mod Store\r\n[Keys]\r\n; Opens the store while the game is paused: F1 to F24, Insert, Delete, Home, End, PageUp, PageDown, or Off\r\nOpen=End\r\n"
                  "[Updates]\r\n; New versions of the store itself: look for them, and put them in without asking. On or Off\r\nLook=On\r\nAlone=Off\r\n", f);
            fclose(f);
        }
    g_look = isOn(L"Look", L"On");
    g_alone = isOn(L"Alone", L"Off");
    wchar_t value[32];
    GetPrivateProfileStringW(L"Keys", L"Open", L"End", value, 32, file.c_str());
    g_name.clear();
    for (const wchar_t* c = value; *c; c++) g_name += *c < 128 ? static_cast<char>(*c) : '?';
    g_key = keyOf(g_name.c_str());
    if (!g_key && _stricmp(g_name.c_str(), "Off") != 0) log("settings: \"%s\" is not a key the store can use; the hotkey is off", g_name.c_str());
}

bool lookForUpdates() { return g_look; }
bool updatesAlone() { return g_alone; }
void updateAlone(bool on) {
    g_alone = on;
    if (!WritePrivateProfileStringW(L"Updates", L"Alone", on ? L"On" : L"Off", file().c_str())) log("settings: could not be saved (error %lu)", GetLastError());
}

int openKey() { return g_key; }
const char* openKeyName() { return g_name.c_str(); }
}  // namespace ms::settings
