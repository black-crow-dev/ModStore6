#include "store/cars.h"
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <set>
#include <sstream>
#include "core/files.h"
#include "core/log.h"
#include "core/text.h"
#include "nlohmann/json.hpp"
#include "store/catalogue.h"
#include "store/plan.h"

namespace ms::store::cars {
namespace {
namespace fs = std::filesystem;
constexpr char kData[] = "@vise/autoport/", kPackages[] = "@vise/packages/";

bool there(const fs::path& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
void all(const std::string& folder, Made& out) {
    const fs::path at = library::where(folder);
    if (!there(at)) return;
    out.folders.push_back(folder);
    std::error_code e;
    for (fs::recursive_directory_iterator i(at, fs::directory_options::skip_permission_denied, e), end; !e && i != end; i.increment(e)) {
        std::error_code ignored;
        const std::string place = folder + "/" + narrow(i->path().lexically_relative(at).generic_wstring());
        (i->is_directory(ignored) ? out.folders : out.files).push_back(place);
    }
}
// Someone can have a package of that name that isn't Autoport's.
bool its(const std::string& id) {
    const auto j = nlohmann::json::parse(files::read(library::where(kPackages + id + "/vise.mod.json"), 1u << 20).value_or(""), nullptr, false);
    return j.is_object() && j.value("id", nlohmann::json()) == id && j.contains("name") && j["name"].is_string() && j["name"].get<std::string>().starts_with("Autoport");
}
// Autoport unpacks x.zip into cache/x.zip-<size>-<time>, with a long name cut short.
bool from(const std::string& folder, const std::string& file) {
    size_t cut = folder.rfind('-');
    cut = cut == std::string::npos || !cut ? std::string::npos : folder.rfind('-', cut - 1);
    if (cut == std::string::npos) return false;
    const std::string name = placeKey(folder.substr(0, cut)), whole = placeKey(file);
    return name == whole || (name.size() >= 32 && whole.starts_with(name));
}
fs::path menu() {
    wchar_t at[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", at, MAX_PATH);
    return n && n < MAX_PATH ? fs::path(at) / L"VehicleForge" / L"addons.tsv" : fs::path();
}
std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) out.push_back(line);
    }
    return out;
}
}  // namespace

bool packed(const Installed& m) { return std::any_of(m.files.begin(), m.files.end(), [](const PlacedFile& f) { return placeKey(f.path).starts_with(kFolder); }); }
bool autoport(const Installed& m) { return std::any_of(m.files.begin(), m.files.end(), [](const PlacedFile& f) { return placeKey(f.path) == "@vise/plugins/autoport.asi"; }); }
bool adds(const Installed& m) {
    return m.id == kCarLoader || packed(m) || autoport(m) ||
           std::any_of(m.files.begin(), m.files.end(), [](const PlacedFile& f) { return placeKey(f.path).ends_with(".s21reg") || placeKey(f.path).ends_with(".s21models"); });
}
std::string asleep(std::string_view place) {
    const size_t cut = place.rfind('/') + 1;
    return std::string(place.substr(0, cut)) + "." + std::string(place.substr(cut)) + ".disabled";
}

Made made(const Installed& m) {
    Made out;
    const std::string cache = std::string(kData) + "cache";
    if (packed(m)) {
        std::error_code e;
        for (fs::directory_iterator i(library::where(cache), e), end; !e && i != end; i.increment(e)) {
            const std::string name = narrow(i->path().filename().wstring());
            if (std::any_of(m.files.begin(), m.files.end(), [&](const PlacedFile& f) { return from(name, f.path.substr(f.path.rfind('/') + 1)); })) all(cache + "/" + name, out);
        }
    }
    if (!autoport(m)) return out;
    for (int i = 1; i <= 8; i++) {
        const std::string id = i == 1 ? "autoport" : "autoport-" + std::to_string(i), says = kPackages + id + "/vise.mod.json";
        if (!its(id)) continue;
        Made package;
        all(kPackages + id, package);
        std::erase(package.files, says);
        out.files.push_back(says);   // first: without it VISE doesn't load the rest, should some of that be in use
        out.files.insert(out.files.end(), package.files.begin(), package.files.end());
        out.folders.insert(out.folders.end(), package.folders.begin(), package.folders.end());
    }
    all(cache, out);
    for (const char* f : {"autoport.log", "autoport.old.log", "cars-metadata.json", "addons-written.txt", "cars/README.txt"})
        if (there(library::where(std::string(kData) + f))) out.files.push_back(std::string(kData) + f);
    for (const char* f : {"@vise/autoport", "@vise/autoport/cars"}) out.folders.push_back(f);   // the player's own cars stay in there
    return out;
}

std::vector<std::string> named() { return lines(files::read(library::where(std::string(kData) + "addons-written.txt"), 1u << 20).value_or("")); }
void unname(const std::vector<std::string>& gone) {
    const fs::path file = menu();
    const auto text = gone.empty() || file.empty() ? std::nullopt : files::read(file, 1u << 20);
    if (!text) return;
    const std::set<std::string> ids(gone.begin(), gone.end());
    std::string left;
    size_t out = 0;
    for (const std::string& line : lines(*text)) {
        if (ids.contains(line.substr(0, line.find('\t')))) out++;
        else left += line + "\n";
    }
    if (!out) return;
    if (!(left.empty() ? DeleteFileW(file.c_str()) != 0 : files::write(file, left))) log("cars: the list of VISE's menu could not be changed");
}
}  // namespace ms::store::cars
