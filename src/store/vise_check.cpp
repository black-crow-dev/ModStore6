#include "store/vise_check.h"
#include <map>
#include <mutex>
#include <set>
#include "core/files.h"
#include "core/log.h"
#include "core/paths.h"
#include "core/strings.h"
#include "core/text.h"
#include "nlohmann/json.hpp"
#include "store/vise_home.h"

namespace fs = std::filesystem;

namespace ms::store::vise {
namespace {
struct Rule { std::string_view start; uint32_t part; };   // part 0: ViceHook has it

// Compared with ViceHook 0.36 and VISE 1.2.0. The longest start that fits counts.
constexpr Rule kFunctions[] = {
    {"menu.", Menus}, {"gameui.page", Menus}, {"gameui.pause.", Menus}, {"gameui.settings.", Menus},
    {"gameui.phone.", Phone}, {"gameui.phone.app_", 0}, {"gameui.phone.app_dot", Phone}, {"gameui.phone.app_lock", Phone}, {"gameui.phone_contact", Phone},
    {"gameui.picture_", Pictures}, {"gameui.game_atlas", Pictures}, {"gameui.texture_set", Pictures},
    {"gameui.raster_frame", Pictures}, {"gameui.sprite_budget", Pictures}, {"gameui.glyph_atlas", Pictures}, {"gameui.need_text", Pictures},
    {"ui.draw_game_atlas", Pictures}, {"ui.draw_text_px", Pictures}, {"ui.measure_text_px", Pictures}, {"ui.draw_rect_gradient", Pictures},
    {"gameui.map.", Map}, {"gameui.radio.", Sound}, {"audio.bank_", Sound}, {"audio.engine_", Sound},
    {"gameui.save_", Saves}, {"gameui.text_override", Hints},
    {"anim.flags.", Moves}, {"anim.ik_flags.", Moves}, {"anim.graph.", Moves}, {"anim.pose.", Moves}, {"anim.list_custom", Moves},
    {"wardrobe.", Clothes}, {"shop.", Items}, {"item.", Items}, {"weapon.", Items}, {"spawn.", Spawn}, {"vehicle_addons.", Spawn},
    {"vehicle.", Cars}, {"modshop.", Cars}, {"timecycle.", Weather}, {"screen.", Other}, {"input.mods_key", Other},
    {"story.inspect_", Story}, {"story.launch_", Story}, {"story.list_script_types", Story}};
constexpr Rule kNatives[] = {
    {"_SET_TEXT_LABEL", 0}, {"_CLEAR_TEXT_LABEL", 0}, {"_GET_TEXT_LABEL", 0},
    {"_SET_TIMECYCLE_VAR_OVERRIDE", 0}, {"_CLEAR_TIMECYCLE_VAR_OVERRIDE", 0}, {"_GET_TIMECYCLE_VAR", 0},
    {"_", Other}, {"_CREATE_", Spawn}, {"_ADD_CASH", Money}, {"_BANK_", Money}, {"_GIVE_ITEM", Items}, {"_ITEM_", Items}, {"_STORE_", Items},
    {"_WARDROBE_", Clothes}, {"_LOAD_OUTFIT", Clothes}, {"_REQUEST_MODEL_OUTFIT", Clothes},
    {"_PHONE_", Phone}, {"_SMS_", Phone}, {"_SOCIAL_", Phone}, {"_ADD_TEXT_MESSAGE", Phone}, {"_START_GPS", Map},
    {"_SHOW_", Hints}, {"_TEXT_SET", Hints}, {"_SET_INTERACTION_PROMPT", Hints}, {"_FLOW_", Story},
    {"_GET_VEHICLE_", Cars}, {"_SET_VEHICLE_", Cars}, {"_RESET_VEHICLE_", Cars}, {"_VEHICLE_", Cars}, {"_GET_PAINT_", Cars},
    {"_WEATHER_", Weather}, {"_WIND_", Weather}, {"_WEAPON_INFO_", Items}, {"_PED_BONE_", Clothes},
    {"_GET_", 0}, {"_IS_", 0}, {"_CLEAR_", 0}};
// These only ask, or take away what another one made: a script without that other one loses nothing.
constexpr std::string_view kQuiet[] = {"_remove", "_clear", "_release", "_poll", "_end", "_close", ".remove", ".clear", ".clear_all", ".has", ".stats",
                                       ".list", ".is_open", ".available", ".is_available", ".is_enabled", ".is_registered", ".observed_count"};

template <size_t N> uint32_t find(const Rule (&rules)[N], std::string_view name) {
    const Rule* best = nullptr;
    for (const Rule& r : rules)
        if (name.starts_with(r.start) && (!best || r.start.size() > best->start.size())) best = &r;
    return best ? best->part : 0;
}
uint32_t function(std::string_view name) {
    if (name != "menu.poll_cmd")
        for (const std::string_view q : kQuiet)
            if (name.ends_with(q)) return 0;
    return find(kFunctions, name);
}

bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool inName(char c) { return letter(c) || (c >= '0' && c <= '9'); }

uint32_t natives(std::string_view text) {   // called by name: "VISE::_ADD_CASH"
    constexpr std::string_view mark = "VISE::_";
    uint32_t parts = 0;
    for (size_t i = text.find(mark); i != std::string_view::npos; i = text.find(mark, i + 1)) {
        size_t end = i + mark.size();
        while (end < text.size() && inName(text[end])) end++;
        if (end > i + mark.size()) parts |= find(kNatives, text.substr(i + mark.size() - 1, end - i - mark.size() + 1));
    }
    return parts;
}

// `[[`, `[=[` and so on: how many signs there are before the text, 0 when it is something else.
size_t longBracket(std::string_view s, size_t at) {
    if (at >= s.size() || s[at] != '[') return 0;
    size_t i = at + 1;
    while (i < s.size() && s[i] == '=') i++;
    return i < s.size() && s[i] == '[' ? i - at + 1 : 0;
}
size_t endOfLong(std::string_view s, size_t at, size_t signs) {
    const std::string close = "]" + std::string(signs - 2, '=') + "]";
    const size_t end = s.find(close, at + signs);
    return end == std::string_view::npos ? s.size() : end + close.size();
}
}  // namespace

// Not a full reader of Luau: it follows names like vise.gameui.page, also through `local ui = vise.gameui`.
uint32_t inScript(std::string_view s) {
    std::map<std::string, std::string, std::less<>> known{{"vise", ""}};   // a local, and what it stands for
    uint32_t parts = 0;
    std::string local;    // `local x` was read, and maybe `=`
    enum { Nothing, Local, Named, Value } state = Nothing;
    for (size_t i = 0; i < s.size();) {
        const char c = s[i];
        if (c == '-' && i + 1 < s.size() && s[i + 1] == '-') {
            const size_t signs = longBracket(s, i + 2);
            i = signs ? endOfLong(s, i + 2, signs) : std::min(s.find('\n', i), s.size());
        } else if (const size_t signs = longBracket(s, i)) {
            const size_t end = endOfLong(s, i, signs);
            parts |= natives(s.substr(i, end - i));
            i = end;
        } else if (c == '"' || c == '\'' || c == '`') {
            size_t end = i + 1;
            while (end < s.size() && s[end] != c && (s[end] != '\n' || c == '`')) end += s[end] == '\\' ? 2 : 1;
            end = std::min(end + 1, s.size());
            parts |= natives(s.substr(i, end - i));
            i = end;
        } else if (letter(c)) {
            size_t end = i;
            while (end < s.size() && (inName(s[end]) || (s[end] == '.' && end + 1 < s.size() && letter(s[end + 1])))) end++;
            const std::string_view name = s.substr(i, end - i);
            i = end;
            if (name == "local") { state = Local; continue; }
            if (state == Local) { local = name; state = Named; continue; }
            if (name == "and" || name == "or") continue;
            const size_t dot = name.find('.');
            const auto base = known.find(name.substr(0, dot));
            if (base == known.end()) { if (state == Value) state = Nothing; continue; }
            std::string whole = base->second;
            if (dot != std::string_view::npos) whole += (whole.empty() ? "" : ".") + std::string(name.substr(dot + 1));
            parts |= function(whole);
            if (state == Value) known[local] = whole;
        } else {
            if (c == '=' && state == Named) state = Value;
            else if (c == '\n' || c == ';' || c == ',' || c == '(') state = state == Value || c != '\n' ? Nothing : state;
            i++;
        }
    }
    return parts;
}

uint32_t inPlugin(std::string_view program) {
    return natives(program) | (program.find("vise_core_") != std::string_view::npos ? Core : 0);
}

bool matters(std::string_view file) {
    const std::string s = lower(file);
    return s.ends_with(".luau") || s.ends_with(".asi") || s.ends_with(".dll");
}
uint32_t inFile(std::string_view file, std::string_view data) {
    if (!matters(file)) return 0;
    return lower(file).ends_with(".luau") ? inScript(data) : inPlugin(data);
}

namespace {
constexpr int kRules = 2;   // one more when the rules change: what is remembered is looked at again
struct Memory {
    std::mutex lock;
    fs::path from;
    std::map<std::string, uint32_t> all;
};
Memory& memory() { static Memory m; return m; }
fs::path record() { return paths::data() / L"cache" / L"vise-check.json"; }
void load(Memory& m) {
    if (m.from == record()) return;
    m.from = record();
    m.all.clear();
    const auto text = files::read(m.from, 1 << 20);
    const auto j = nlohmann::json::parse(text.value_or(""), nullptr, false);
    if (!j.is_object() || j.value("rules", nlohmann::json()) != kRules || !j.contains("mods") || !j["mods"].is_object()) return;
    for (const auto& [sha, parts] : j["mods"].items())
        if (parts.is_number_unsigned()) m.all[sha] = parts.get<uint32_t>();
}
}  // namespace

// A newer VISE may have what an older one hadn't.
static std::string keyOf(const std::string& sha256, bool onVise) { return onVise ? sha256 + " on VISE " + version() : sha256; }
std::optional<uint32_t> known(const std::string& sha256, bool onVise) {
    Memory& m = memory();
    std::lock_guard guard(m.lock);
    load(m);
    const auto i = m.all.find(keyOf(sha256, onVise));
    return i == m.all.end() ? std::nullopt : std::optional(i->second);
}
void remember(const std::string& sha256, bool onVise, uint32_t parts) {
    Memory& m = memory();
    std::lock_guard guard(m.lock);
    load(m);
    m.all[keyOf(sha256, onVise)] = parts;
    std::error_code e;
    fs::create_directories(m.from.parent_path(), e);
    if (!files::write(m.from, nlohmann::json{{"rules", kRules}, {"mods", m.all}}.dump())) log("vise: what was checked could not be written down");
}

std::vector<std::string> names(uint32_t parts) {
    static constexpr struct { Part part; S name; } all[] = {
        {Spawn, S::PartSpawn}, {Money, S::PartMoney}, {Items, S::PartItems}, {Clothes, S::PartClothes}, {Phone, S::PartPhone},
        {Menus, S::PartMenus}, {Pictures, S::PartPictures}, {Map, S::PartMap}, {Hints, S::PartHints}, {Saves, S::PartSaves},
        {Sound, S::PartSound}, {Moves, S::PartMoves}, {Story, S::PartStory}, {Cars, S::PartCars}, {Weather, S::PartWeather}, {Core, S::PartCore}, {Other, S::PartOther}};
    std::vector<std::string> out;
    for (const auto& one : all)
        if (parts & one.part) out.push_back(tr(one.name));
    return out;
}
}  // namespace ms::store::vise
