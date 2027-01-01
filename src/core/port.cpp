#include "core/port.h"
#include <windows.h>
#include "core/text.h"

namespace ms::port {
namespace {
struct Known { std::string_view program; const char* name; std::vector<std::string> ids; };
const std::vector<Known>& all() {
    static const std::vector<Known> known = {
        {"vodka", "Vodka", {"vodka"}},
        {"vodka-continued", "Vodka Continued", {"vodka-continued", "vodka"}},   // Vodka, kept up by others
        {"larp", "Larp", {"larpcity", "larp-more-better", "bandaid", "anachronic"}},   // all call their program larp.exe, so all marks count
        {"tequila", "TEQUILA", {"tequila"}},
        {"yotikz", "Yotikz", {"yotikz"}},
        {"limberdev", "LimberDev", {"limberdev"}},
        {"hyperport", "Hyperport", {"hyperport"}},
        {"vcrr", "VCRR", {"vcrr"}},
        {"flint-vi", "Flint-VI", {"flint-vi"}},
        {"vivid", "VIvid", {"vivid"}},
        {"vdl-fsr", "VDL-FSR", {"vdl-fsr"}},
        {"vigilante", "VIgilante", {"vigilante"}},
        {"omega", "Omega", {"omega"}},
        {"victory", "VIctory", {"victory"}},
        {"victory-amd", "VIctory Bogdy", {"victory-bogdy"}},
        {"bogdy", "VIctory Bogdy", {"victory-bogdy"}},
        {"victory-suspect", "VIctory Suspect", {"victory-suspect"}},
        {"suspect-classic", "VIctory Suspect", {"victory-suspect"}},
        {"suspect-native", "VIctory Suspect", {"victory-suspect"}},
        {"revive-runtime", "ReVIve", {"revive"}},
        {"darner", "Darner", {"darner"}},
        {"clancy", "Clancy", {"clancy"}},
        {"jaxe", "Jaxe", {"jaxe"}},
        {"kelvaroq-engine", "Kelvaroq", {"kelvaroq"}},
        {"palmline", "Palmline", {"palmline"}},
        {"coroq-engine", "Coroq", {"coroq"}},
        {"miamiviceruntime", "MiamiVice", {"miamivice"}},
        {"ctavi", "ctavi", {"ctavi"}},
        {"delphinium", "delphinium", {"delphinium"}}};
    return known;
}
// Vodka Continued makes a program from the game for its native version and runs that from its cache, as larp.exe in
// cache\native\<a number>. The folder is a new one every time it is made. Mods and VISE stay beside the port's own program.
bool beside(const std::filesystem::path& mods, const wchar_t* name) { return GetFileAttributesW((mods.parent_path() / name).c_str()) != INVALID_FILE_ATTRIBUTES; }
bool continued(const std::filesystem::path& mods) { return beside(mods, L"vodka-continued.exe") || beside(mods, L"vodka.exe"); }   // the second when built from source
bool inCache(const std::filesystem::path& program, const std::filesystem::path& mods) {
    std::error_code e;
    if (mods.empty() || lower(narrow(program.filename().wstring())) != "larp.exe" || std::filesystem::equivalent(program.parent_path(), mods.parent_path(), e)) return false;
    return lower(narrow(program.parent_path().parent_path().filename().wstring())) == "native" || (GetModuleHandleW(L"hustler_game.dll") && continued(mods));
}
Port& current() {
    static Port p = of(narrow(program().filename().wstring()));
    return p;
}
}  // namespace

std::filesystem::path program() {
    // Some ports change what GetModuleFileName says while mods load. This one asks Windows itself.
    wchar_t path[1024];
    DWORD n = 1024;
    return QueryFullProcessImageNameW(GetCurrentProcess(), 0, path, &n) ? std::filesystem::path(std::wstring_view(path, n)) : std::filesystem::path();
}

std::filesystem::path home(const std::filesystem::path& program, const std::filesystem::path& mods) {
    if (inCache(program, mods)) return mods.parent_path();
    // The native versions run from a folder of their own. TEQUILA and Bogdy load VISE from the folder above it, as for the
    // classic one. Darner and Suspect don't: there it has to be beside the program.
    const std::filesystem::path in = program.parent_path();
    if (lower(narrow(in.filename().wstring())) == "native")
        for (const wchar_t* above : {L"tequila.exe", L"bogdy.exe"})
            if (GetFileAttributesW((in.parent_path() / above).c_str()) != INVALID_FILE_ATTRIBUTES) return in.parent_path();
    return in;
}

Port of(std::string_view program) {
    const std::string s = lower(program);
    if (!s.ends_with(".exe")) return {};
    const std::string_view name = std::string_view(s).substr(0, s.size() - 4);
    const Known* best = nullptr;   // the longest that fits: a build for some processors has a word more, as in larp-znver5
    for (const Known& k : all())
        if (name.starts_with(k.program) && (name.size() == k.program.size() || name[k.program.size()] == '-') && !name.ends_with("-launcher") &&
            (!best || k.program.size() > best->program.size()))
            best = &k;
    return best ? Port{best->name, best->ids} : Port{};
}
Port of(const std::filesystem::path& program, const std::filesystem::path& mods) {
    return of(inCache(program, mods) && continued(mods) ? "vodka-continued.exe" : narrow(program.filename().wstring()));
}
const Port& now() { return current(); }
void begin(const std::filesystem::path& mods) { current() = of(program(), mods); }
void pretend(std::string_view program) { current() = of(program); }
}  // namespace ms::port
