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
std::atomic<bool> g_look = true, g_alone = false, g_unreviewed = false, g_noAdult = false;
std::atomic<Speaks> g_speaks = Speaks::Auto;
constexpr const wchar_t* kSpeaks[] = {L"Auto", L"English", L"Portuguese"};

std::filesystem::path file() { return paths::data() / L"settings.ini"; }
std::wstring read(const wchar_t* part, const wchar_t* name, const wchar_t* otherwise) {
    wchar_t value[32];
    GetPrivateProfileStringW(part, name, otherwise, value, 32, file().c_str());
    return value;
}
bool isOn(const wchar_t* part, const wchar_t* name, const wchar_t* otherwise) { return _wcsicmp(read(part, name, otherwise).c_str(), L"On") == 0; }
void write(const wchar_t* part, const wchar_t* name, const wchar_t* value) {
    if (!WritePrivateProfileStringW(part, name, value, file().c_str())) log("settings: could not be saved (error %lu)", GetLastError());
}
void write(const wchar_t* part, const wchar_t* name, bool on) { write(part, name, on ? L"On" : L"Off"); }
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
                  "[Mods]\r\n; Show mods from GitHub that nobody has reviewed; hide those marked 18+. On or Off\r\nUnreviewed=Off\r\nHideAdult=Off\r\n"
                  "[Store]\r\n; Auto, English or Portuguese\r\nLanguage=Auto\r\n"
                  "[Updates]\r\n; New versions of the store itself: look for them, and put them in without asking. On or Off\r\nLook=On\r\nAlone=Off\r\n", f);
            fclose(f);
        }
    g_look = isOn(L"Updates", L"Look", L"On");
    g_alone = isOn(L"Updates", L"Alone", L"Off");
    g_unreviewed = isOn(L"Mods", L"Unreviewed", L"Off");
    g_noAdult = isOn(L"Mods", L"HideAdult", L"Off");
    g_speaks = Speaks::Auto;
    for (int i = 1; i < 3; i++)
        if (_wcsicmp(read(L"Store", L"Language", L"Auto").c_str(), kSpeaks[i]) == 0) g_speaks = static_cast<Speaks>(i);
    g_name.clear();
    for (const wchar_t c : read(L"Keys", L"Open", L"End")) g_name += c < 128 ? static_cast<char>(c) : '?';
    g_key = keyOf(g_name.c_str());
    if (!g_key && _stricmp(g_name.c_str(), "Off") != 0) log("settings: \"%s\" is not a key the store can use; the hotkey is off", g_name.c_str());
}

bool lookForUpdates() { return g_look; }
bool updatesAlone() { return g_alone; }
bool unreviewed() { return g_unreviewed; }
bool hideAdult() { return g_noAdult; }
Speaks speaks() { return g_speaks; }
Lang language() { return g_speaks == Speaks::Auto ? systemLang() : g_speaks == Speaks::English ? Lang::English : Lang::Portuguese; }
int openKey() { return g_key; }
std::string openKeyName() { return g_key ? g_name : "Off"; }

void lookForUpdates(bool on) { write(L"Updates", L"Look", g_look = on); }
void updateAlone(bool on) { write(L"Updates", L"Alone", g_alone = on); }
void showUnreviewed(bool on) { write(L"Mods", L"Unreviewed", g_unreviewed = on); }
void hideAdult(bool on) { write(L"Mods", L"HideAdult", g_noAdult = on); }
void speak(Speaks how) {
    g_speaks = how;
    write(L"Store", L"Language", kSpeaks[static_cast<int>(how)]);
}
void openWith(const char* key) {   // on the thread that also watches for the key
    g_name = key;
    g_key = keyOf(key);
    write(L"Keys", L"Open", std::wstring(g_name.begin(), g_name.end()).c_str());
}
}  // namespace ms::settings
