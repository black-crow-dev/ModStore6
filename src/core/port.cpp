#include "core/port.h"
#include <windows.h>
#include "core/text.h"

namespace ms::port {
namespace {
struct Known { std::string_view program; const char* name; std::vector<std::string> ids; };
const std::vector<Known>& all() {
    static const std::vector<Known> known = {
        {"vodka", "Vodka", {"vodka"}},
        {"larp", "Larp", {"larpcity", "larp-more-better", "bandaid"}},   // all three call their program larp.exe, so all marks count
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
        {"victory-suspect", "VIctory Suspect", {"victory-suspect"}},
        {"revive-runtime", "ReVIve", {"revive"}},
        {"darner", "Darner", {"darner"}},
        {"clancy", "Clancy", {"clancy"}},
        {"jaxe", "Jaxe", {"jaxe"}},
        {"kelvaroq-engine", "Kelvaroq", {"kelvaroq"}},
        {"palmline", "Palmline", {"palmline"}},
        {"miamiviceruntime", "MiamiVice", {"miamivice"}},
        {"ctavi", "ctavi", {"ctavi"}},
        {"delphinium", "delphinium", {"delphinium"}}};
    return known;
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

std::filesystem::path home(const std::filesystem::path& program) {
    // TEQUILA's native version runs from a folder of its own; mods and VISE stay where they are for the classic one.
    const std::filesystem::path in = program.parent_path();
    const bool below = lower(narrow(in.filename().wstring())) == "native" && GetFileAttributesW((in.parent_path() / L"tequila.exe").c_str()) != INVALID_FILE_ATTRIBUTES;
    return below ? in.parent_path() : in;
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
const Port& now() { return current(); }
void pretend(std::string_view program) { current() = of(program); }
}  // namespace ms::port
