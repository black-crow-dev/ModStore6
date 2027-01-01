#include "store/plan.h"
#include <windows.h>
#include <algorithm>
#include <unordered_map>
#include "core/text.h"
#include "store/vise_home.h"

namespace ms::store {
namespace {
char low(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
std::string low(std::string_view s) { std::string out(s); for (char& c : out) c = low(c); return out; }
bool isPattern(std::string_view s) { return s.find_first_of("*?[{") != std::string_view::npos; }

size_t letter(std::string_view s) {   // bytes of the first letter
    size_t n = 1;
    while (n < s.size() && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) n++;
    return n;
}

bool part(std::string_view p, std::string_view s) {   // one folder or file name, both lowercase
    while (!p.empty()) {
        if (p[0] == '*') {
            while (!p.empty() && p[0] == '*') p.remove_prefix(1);
            if (p.empty()) return true;
            for (size_t i = 0; i <= s.size(); i++)
                if (part(p, s.substr(i))) return true;
            return false;
        }
        if (s.empty()) return false;
        if (p[0] == '?') { p.remove_prefix(1); s.remove_prefix(letter(s)); continue; }
        if (p[0] == '[') {
            const size_t end = p.find(']', 2);
            if (end == std::string_view::npos) return false;
            std::string_view set = p.substr(1, end - 1);
            const bool no = set[0] == '!' || set[0] == '^';
            if (no) set.remove_prefix(1);
            bool in = false;
            for (size_t i = 0; i < set.size(); i++) {
                if (i + 2 < set.size() && set[i + 1] == '-') { in = in || (s[0] >= set[i] && s[0] <= set[i + 2]); i += 2; }
                else in = in || s[0] == set[i];
            }
            if (in == no) return false;
            p.remove_prefix(end + 1);
            s.remove_prefix(letter(s));
            continue;
        }
        if (p[0] != s[0]) return false;
        p.remove_prefix(1);
        s.remove_prefix(1);
    }
    return s.empty();
}

std::string_view head(std::string_view s) { return s.substr(0, s.find('/')); }
std::string_view tail(std::string_view s) { const size_t n = s.find('/'); return n == std::string_view::npos ? std::string_view() : s.substr(n + 1); }

bool whole(std::string_view p, std::string_view s) {
    if (p.empty() || s.empty()) return p.empty() && s.empty();
    if (head(p) == "**") {
        const std::string_view rest = tail(p);
        if (rest.empty()) return true;   // everything below
        for (;;) {
            if (whole(rest, s)) return true;
            if (s.find('/') == std::string_view::npos) return false;
            s = tail(s);
        }
    }
    return part(head(p), head(s)) && whole(tail(p), tail(s));
}

void braces(const std::string& p, std::vector<std::string>& out) {
    const size_t open = p.find('{');
    if (open == std::string::npos || out.size() > 64) { out.push_back(p); return; }
    size_t from = open + 1;
    int depth = 1;
    std::vector<std::string> choices;
    for (size_t i = open + 1; i < p.size(); i++) {
        if (p[i] == '{') depth++;
        if (p[i] == '}') depth--;
        if (depth == 0 || (depth == 1 && p[i] == ',')) { choices.push_back(p.substr(from, i - from)); from = i + 1; }
        if (depth == 0) {
            for (const std::string& c : choices) braces(p.substr(0, open) + c + p.substr(i + 1), out);
            return;
        }
    }
    out.push_back(p);
}
}  // namespace

bool matches(std::string_view pattern, std::string_view path) {
    std::vector<std::string> all;
    braces(low(pattern), all);
    const std::string s = low(path);
    return std::any_of(all.begin(), all.end(), [&](const std::string& p) { return whole(p, s); });
}
bool isProgram(std::string_view path) {
    const std::string s = low(path);
    for (const char* e : {".exe", ".bat", ".cmd", ".ps1", ".vbs", ".js", ".scr", ".msi", ".lnk", ".com", ".hta", ".reg"})
        if (s.ends_with(e)) return true;
    return false;
}
bool isPlugin(std::string_view path) {
    const std::string s = low(path);
    return s.ends_with(".dll") || s.ends_with(".asi");
}
std::string placeKey(std::string_view path) {
    std::wstring w = wide(path);
    CharLowerBuffW(w.data(), static_cast<DWORD>(w.size()));
    return narrow(w);
}
bool ours(std::string_view path) {
    const std::string first = placeKey(head(path));
    return first == "modstore" || first.starts_with("modstore.dll");
}

bool allowed(std::string_view place) {
    if (!safePath(place) || ours(place)) return false;
    if (placeKey(head(place)) != "@vise" || vise::program(place)) return true;
    const std::string_view in = tail(place);
    const std::string folder = placeKey(head(in));
    return !tail(in).empty() && !ours(tail(in)) && (folder == "profiles" || !vise::portFolder(folder));
}

static bool viseFolder(std::string_view place) {
    const std::string folder = placeKey(head(tail(place)));
    return folder == "plugins" || folder == "scripts" || folder == "packages" || folder == "mods" || folder == "profiles";
}

bool stays(std::vector<Placement>& places) {
    constexpr size_t cut = sizeof "@vise/plugins/" - 1;
    if (std::none_of(places.begin(), places.end(), [&](const Placement& p) { return p.follows && p.to.find('/', cut) == std::string::npos && low(p.to).ends_with(".dll"); })) return false;
    for (Placement& p : places)
        if (p.follows) p.to.erase(0, cut);
    return true;
}

bool plan(const std::vector<Rule>& rules, const std::vector<Zip::Entry>& files, std::vector<Placement>& out, std::string& error) {
    out.clear();
    std::unordered_map<std::string, size_t> taken;   // place -> file
    bool follows = false, home = false, bare = false;   // only a rule leads to VISE's folders, never a name in the archive
    const auto add = [&](size_t file, const std::string& to) {
        if (!allowed(to) || vise::isHome(to) != home || (bare && !vise::program(to) && !viseFolder(to))) { error = "'" + files[file].path + "' would go to a place it may not"; return false; }
        const auto [at, fresh] = taken.emplace(placeKey(to), file);
        if (fresh) out.push_back({file, to, follows});
        else if (at->second != file) { error = "two files would go to " + to; return false; }
        return true;
    };
    for (const Rule& rule : rules) {
        const bool folder = rule.to.empty() || rule.to.back() == '/', many = isPattern(rule.from) || rule.from.ends_with('/');
        bool any = false;
        home = vise::isHome(rule.to);
        bare = placeKey(rule.to) == vise::kHome;   // the archive names the folder, so only one of VISE's
        follows = rule.follows;
        if (many) {
            if (!folder) { error = "'" + rule.from + "' is many files, but goes to one"; return false; }
            const std::string pattern = rule.from.ends_with('/') ? rule.from + "**" : rule.from;
            std::string base;   // the folders before the first pattern stay behind
            for (std::string_view rest = pattern; !rest.empty() && !isPattern(head(rest)); rest = tail(rest)) base += std::string(head(rest)) + "/";
            for (size_t i = 0; i < files.size(); i++) {
                const std::string& path = files[i].path;
                if (isProgram(path) || !matches(pattern, path)) continue;
                const std::string to = rule.to + (low(path).starts_with(low(base)) ? path.substr(base.size()) : path);
                // Directly in mods, the game would load it as a mod.
                if (rule.plugins && to.find('/') == std::string::npos && low(to).ends_with(".dll")) { error = "'" + path + "' only works in VISE's own folder"; return false; }
                if (!add(i, to)) return false;
                any = true;
            }
        } else {
            for (size_t i = 0; i < files.size() && !any; i++) {
                const std::string& path = files[i].path;
                if (low(path) != low(rule.from)) continue;
                if (isProgram(path) && !(rule.program && low(path).ends_with(".exe"))) { error = "'" + path + "' is a program"; return false; }
                if (!add(i, folder ? rule.to + path.substr(path.rfind('/') + 1) : rule.to)) return false;
                any = true;
            }
        }
        if (!any) { error = "'" + rule.from + "' is not in the download"; return false; }
    }
    if (out.empty()) error = "there is nothing to install";
    stays(out);
    return !out.empty();
}
}  // namespace ms::store
