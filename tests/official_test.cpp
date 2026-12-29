// VISE and ViceHook straight from their authors. The proofs are the real ones of VISE 1.2.0 and ViceHook 0.36.0.
#include "core/files.h"
#include "core/hash.h"
#include "core/paths.h"
#include "core/port.h"
#include "core/text.h"
#include "store/catalogue.h"
#include "store/official.h"
#include "test.h"
#include <windows.h>
#include <algorithm>
#include <map>

using namespace ms;
using namespace ms::store;
namespace fs = std::filesystem;

namespace {
const std::string kSums = R"(3012b12467edd214e2f364666c58e95b865465a9568be8c29500e524f540a318  VISE-Developer-SDK-1.2.0-windows-x64.zip
40eaae6dacb53644d389944094e86a393f785854732bf69ce1d01b12589b34a1  VISE-Kelvaroq-1.2.0-windows-x64.zip
0c257fbdb0b1f956ebdfba31f4027216c06984b6c26fb038dab2f9f332014ead  VISE-Linux-Runner-Bundle-1.2.0-linux-x64.tar.gz
eb2016852b25548f850b3aefe694fd9945f3a5209bbede6cb2fd3a00050d92b4  VISE-Manager-1.2.0-windows-x64.zip
52838d2a19b1d103f64c2664189b682c08ffa82b38c23d4b4d8aa0f9e6d97ee6  VISE-Runner-Bundle-1.2.0-windows-x64.zip
)";
const std::string kSignature = R"(untrusted comment: signature from minisign secret key
RUQoFIylBEuwftGVgfjqp3DJi2R/nkZYQpGN27qU+x44gIQw0GTWZk94wLvfjPWisUXWx+FIbEr/Gwni1RcHBWUD3lHrGCZbDQo=
trusted comment: VISE release v1.2.0
tRzCBY6JQRiVjlJeG8EAyDJrYOUKUho4kjpADLmJLVRUsMY1C++IdEdJm1+zxTD/opDiQxxDOfQMq8v3CD1CAg==
)";
const std::string kViseSum = "52838d2a19b1d103f64c2664189b682c08ffa82b38c23d4b4d8aa0f9e6d97ee6", kHookSum = "327f61c78a29b6a2cea4ffe23f5f874ee2fd238bcc43ca085907a323a97c41f0";

std::string release(const std::string& version, const std::string& file, const std::string& sum, const std::string& size, const char* more = R"("draft":false,"prerelease":false)") {
    return R"({"tag_name":"v)" + version + R"(","published_at":"2026-12-28T00:34:07Z","body":"| Download | File |\n|:---|:---|\nNews",)" + more + R"(,"assets":[{"name":"other.zip","size":1,"digest":"sha256:)" + std::string(64, '0') +
           R"("},{"name":")" + file + R"(","size":)" + size + R"(,"digest":"sha256:)" + sum + R"("}]})";
}
const std::string kVise = release("1.2.0", "VISE-Runner-Bundle-1.2.0-windows-x64.zip", kViseSum, "19201880");
const std::string kHook = release("0.36.0", "ViceHook-0.36.0-windows-x64.zip", kHookSum, "24481356");
const std::string kBundle = R"({"schema":1,"name":"ViceHook","version":"0.36.0","game_builds":["1.0.2.1"],"zip":{"name":"ViceHook-0.36.0-windows-x64.zip","size":24481356,"sha256":")" + kHookSum +
    R"(","url":"https://github.com/0x000NULL/vicehook/releases/download/v0.36.0/ViceHook-0.36.0-windows-x64.zip"},"files":[{"path":"bin/ViceHook.dll","to":"mods/ViceHook.dll"},{"path":"bin/New.asi","to":"mods/New.asi"}]})";

std::string swap(std::string text, const std::string& from, const std::string& to) {
    const size_t at = text.find(from);
    CHECK(at != std::string::npos);
    return at == std::string::npos ? text : text.replace(at, from.size(), to);
}
std::string entry(const char* id, const char* version, const char* released, const std::string& from, const char* to, const char* more = "") {
    return std::string(R"({"version":")") + version + R"(","released":")" + released + R"(","asset":{"url":"https://github.com/a/b/releases/download/v1/)" + id + version + R"(.zip","sha256":")" + std::string(64, 'a') +
           R"(","size":10},"builds":{"vodka":"works"},"install":[{"from":")" + from + R"(","to":")" + to + R"("}])" + more + "}";
}
std::string mod(const char* id, const std::string& versions, const char* more = "") {
    return std::string(R"({"id":")") + id + R"(","name":")" + id + R"(","author":"x","kind":"framework","category":["tools"],"summary":{"en":"Text"},"versions":[)" + versions + "]" + more + "}";
}
std::string whole(const std::string& mods) { return R"({"schema":1,"generated":"2026-12-28T00:00:00Z","mods":[)" + mods + "]}"; }
const std::string kList = whole(mod("vicehook", entry("vicehook", "0.35.0", "2026-12-26", "bin/ViceHook.dll", "{mods}/")) + "," +
                                mod("vise", entry("vise", "1.1.0", "2026-12-27", "VISE-Runner-Bundle-1.1.0-windows-x64/vise_core.dll", "{exe}/")) + "," +
                                mod("other", entry("other", "1", "2026-12-26", "Other.asi", "{mods}/"), R"(,"requires":[{"id":"vicehook","min":"0.36.0"}])"));

struct World {
    fs::path root = fs::temp_directory_path() / ("modstore-official-" + std::to_string(GetCurrentProcessId())) / "mods";
    std::map<std::string, std::string> web;   // address -> content
    std::vector<std::string> asked;
    int down = 0;
    World() {
        fs::create_directories(root);
        paths::initTo(root);
        const std::string at = "https://github.com/letilav0/VISE/releases/download/v1.2.0/";
        web = {{"https://api.github.com/repos/letilav0/VISE/releases/latest", kVise}, {at + "SHA256SUMS.txt", kSums}, {at + "SHA256SUMS.txt.minisig", kSignature},
               {"https://api.github.com/repos/0x000NULL/vicehook/releases/latest", kHook},
               {"https://github.com/0x000NULL/vicehook/releases/download/v0.36.0/vicehook-bundle.json", kBundle}};
        official::pretend([this](const net::Request& r, std::string& body) {
            asked.push_back(r.url);
            net::Reply reply;
            if (down) { reply.status = down < 0 ? 0 : down; reply.error = "down"; return reply; }
            const auto i = web.find(r.url);
            reply.status = i == web.end() ? 404 : 200;
            if (i == web.end()) { reply.error = "status 404"; return reply; }
            reply.etag = "\"" + hash::sha256(std::string_view(i->second)).substr(0, 8) + "\"";
            if (r.etag == reply.etag) reply.status = 304; else body = i->second;
            return reply;
        });
    }
    ~World() { official::pretend([](const net::Request& r, std::string& body) { return net::get(r, body); }); test::removeAll(root.parent_path()); }
    std::string look() {
        asked.clear();
        official::look();
        std::string out;
        for (const auto& r : official::known()) out += r.id + " " + r.version + " ";
        return out;
    }
};
}  // namespace

TEST("a release of VISE counts only with the signature of its author") {
    std::string error;
    const auto r = official::vise(kVise, kSums, kSignature, error);
    CHECK(r && r->id == "vise" && r->version == "1.2.0" && r->released == "2026-12-28" && r->size == 19201880 && r->sha256 == kViseSum && r->changes == "News");
    CHECK(r && r->url == "https://github.com/letilav0/VISE/releases/download/v1.2.0/VISE-Runner-Bundle-1.2.0-windows-x64.zip");
    const auto no = [&](const std::string& a, const std::string& b, const std::string& c) { error.clear(); return !official::vise(a, b, c, error) && !error.empty(); };
    CHECK(no(kVise, swap(kSums, "3012b", "3012c"), kSignature));
    CHECK(no(kVise, kSums + "\n", kSignature));
    CHECK(no(kVise, kSums, swap(kSignature, "v1.2.0", "v1.3.0")));              // what the signer wrote is signed too
    CHECK(no(kVise, kSums, swap(kSignature, "RUQoFIylBEuwftGV", "RUQoFIylBEuwftGW")));
    CHECK(no(kVise, kSums, swap(kSignature, "RUQo", "RUQp")));                  // another key
    CHECK(no(kVise, kSums, swap(kSignature, "tRzC", "tRzD")));
    CHECK(no(kVise, kSums, "") && no(kVise, kSums, "a\nb\nc\nd") && no(kVise, "", kSignature) && no("", kSums, kSignature) && no("[]", kSums, kSignature));
    // The signature of 1.2.0 doesn't do for another version, nor for another file.
    CHECK(no(release("1.3.0", "VISE-Runner-Bundle-1.3.0-windows-x64.zip", kViseSum, "19201880"), kSums, kSignature));
    CHECK(no(release("1.2.0", "VISE-Runner-Bundle-1.2.0-windows-x64.zip", std::string(64, 'b'), "19201880"), kSums, kSignature));
    CHECK(no(release("1.2.0", "VISE-Manager-1.2.0-windows-x64.zip", "eb2016852b25548f850b3aefe694fd9945f3a5209bbede6cb2fd3a00050d92b4", "5"), kSums, kSignature));
    CHECK(no(release("1.2.0", "VISE-Runner-Bundle-1.2.0-windows-x64.zip", kViseSum, "0"), kSums, kSignature));
    CHECK(no(release("1.2.0", "VISE-Runner-Bundle-1.2.0-windows-x64.zip", kViseSum, "999999999999"), kSums, kSignature));
    for (const char* flags : {R"("draft":true,"prerelease":false)", R"("draft":false,"prerelease":true)", R"("draft":false)"})
        CHECK(no(release("1.2.0", "VISE-Runner-Bundle-1.2.0-windows-x64.zip", kViseSum, "19201880", flags), kSums, kSignature));
    for (const char* odd : {"1.2.0/../..", "1.2.0-beta", "..", "1..2", "", "1.2.0?x"}) CHECK(no(release(odd, "VISE-Runner-Bundle-1.2.0-windows-x64.zip", kViseSum, "19201880"), kSums, kSignature));
}

TEST("a release of ViceHook has to fit the bundle that comes with it") {
    std::string error;
    const auto r = official::viceHook(kHook, kBundle, error);
    CHECK(r && r->id == "vicehook" && r->version == "0.36.0" && r->size == 24481356 && r->sha256 == kHookSum && r->files.size() == 2 && r->files[1].second == "New.asi");
    const auto no = [&](const std::string& from, const std::string& to) { error.clear(); return !official::viceHook(kHook, swap(kBundle, from, to), error) && !error.empty(); };
    CHECK(no("\"schema\":1", "\"schema\":2") && no("0.36.0", "0.37.0") && no("24481356", "24481357") && no(kHookSum, std::string(64, 'c')) && no("1.0.2.1", "1.0.3"));
    CHECK(no("https://github.com/0x000NULL/", "https://github.com/someone/") && no("https://", "http://"));
    for (const char* bad : {"mods/../New.asi", "New.asi", "mods/", "mods/New.exe", "mods/C:/New.asi", "game/New.asi", "mods/{exe}/New.asi"}) CHECK(no("mods/New.asi", bad));
    CHECK(no("bin/New.asi", "../New.asi") && !official::viceHook(kHook, "", error) && !official::viceHook(kHook, "[]", error));
}

TEST("the newer of the list and the author counts, for these two only") {
    port::pretend("vodka.exe");
    std::string error;
    const auto vise = official::vise(kVise, kSums, kSignature, error), hook = official::viceHook(kHook, kBundle, error);
    CHECK(vise && hook);
    if (!vise || !hook) return;
    const auto plain = parse(kList, error), all = parse(kList, error, {*vise, *hook});
    CHECK(plain && all && !plain->find("vicehook")->newest().direct);
    if (!plain || !all) return;
    const Mod* h = all->find("vicehook");
    CHECK(h && h->versions.size() == 2 && h->newest().name == "0.36.0" && h->newest().direct && h->newest().sha256 == kHookSum && h->newest().released == "2026-12-28" && h->newest().changes == "News");
    CHECK(h && !h->newest().works && h->versions[1].works && h->versions[1].name == "0.35.0" && !h->versions[1].direct);
    // The list's rules stay, and what the author adds comes along.
    CHECK(h && h->newest().rules.size() == 2 && h->newest().rules[0].from == "bin/ViceHook.dll" && h->newest().rules[1].from == "bin/New.asi" && h->newest().rules[1].to == "New.asi");
    CHECK(all->find("other") && !all->find("other")->newest().direct);
    const auto other = side(*all, true);
    const Mod* v = other->find("vise");
    CHECK(v && v->newest().name == "1.2.0" && v->newest().direct && v->newest().size == 19201880);
    CHECK(v && v->newest().rules[0].from == "VISE-Runner-Bundle-1.2.0-windows-x64/vise_core.dll" && v->versions[1].rules[0].from == "VISE-Runner-Bundle-1.1.0-windows-x64/vise_core.dll");

    // Once the list has it, or a newer one, or has taken it out, the list counts.
    const auto with = [&](const char* version, const char* more) {
        const auto l = parse(whole(mod("vicehook", entry("vicehook", "0.35.0", "2026-12-26", "bin/ViceHook.dll", "{mods}/") + "," + entry("vicehook", version, "2026-12-27", "bin/ViceHook.dll", "{mods}/", more))), error, {*hook});
        return l && l->find("vicehook") ? l->find("vicehook")->newest().name + (l->find("vicehook")->newest().direct ? " direct" : "") : "none";
    };
    CHECK(with("0.36.0", "") == "0.36.0" && with("0.37.0", "") == "0.37.0" && with("0.36.0", R"(,"available":false)") == "0.35.0");
    CHECK(with("0.35.1", "") == "0.36.0 direct");
    // A date in the list that is ahead doesn't hide it.
    const auto late = parse(whole(mod("vicehook", entry("vicehook", "0.35.0", "2026-12-30", "bin/ViceHook.dll", "{mods}/"))), error, {*hook});
    CHECK(late && late->find("vicehook")->newest().name == "0.36.0");
    // Without the mod in the list there are no rules to go by.
    const auto none = parse(whole(mod("other", entry("other", "1", "2026-12-26", "Other.asi", "{mods}/"))), error, {*vise, *hook});
    CHECK(none && !none->find("vicehook") && !none->find("vise"));
    // One that can't be read leaves the version of the list.
    auto odd = *hook;
    odd.url = "https://example.com/x.zip";
    const auto kept = parse(kList, error, {odd});
    CHECK(kept && kept->find("vicehook") && kept->find("vicehook")->newest().name == "0.35.0");
}

TEST("what the authors have out is asked for once, kept, and checked again when it is read") {
    World w;
    CHECK(official::known().empty());
    CHECK(w.look() == "vise 1.2.0 vicehook 0.36.0 " && w.asked.size() == 5);
    CHECK(w.look() == "vise 1.2.0 vicehook 0.36.0 " && w.asked.size() == 2);   // nothing new: one small question each
    for (const int down : {-1, 403, 429, 500}) { w.down = down; CHECK(w.look() == "vise 1.2.0 vicehook 0.36.0 "); }
    w.down = 0;
    // A changed copy on the disk isn't believed, and is fetched again.
    const fs::path file = paths::data() / L"cache" / L"official.json";
    files::write(file, swap(files::read(file, 1u << 20).value_or(""), "52838d2a", "52838d2b"));
    CHECK(official::known().size() == 1);
    CHECK(w.look() == "vise 1.2.0 vicehook 0.36.0 ");
    files::write(file, "{]");
    CHECK(official::known().empty());
    CHECK(w.look() == "vise 1.2.0 vicehook 0.36.0 ");
    // One that turned out to be packed otherwise isn't offered again.
    official::refuse(kHookSum);
    CHECK(w.look() == "vise 1.2.0 ");
}

TEST("a release that doesn't fit leaves what was known, and one that is taken back goes") {
    World w;
    CHECK(w.look() == "vise 1.2.0 vicehook 0.36.0 ");
    const std::string vise = "https://api.github.com/repos/letilav0/VISE/releases/latest", hook = "https://api.github.com/repos/0x000NULL/vicehook/releases/latest";
    w.web[vise] = release("1.3.0", "VISE-Runner-Bundle-1.3.0-windows-x64.zip", kViseSum, "19201880");   // not signed
    CHECK(w.look() == "vise 1.2.0 vicehook 0.36.0 ");
    w.web[vise] = release("1.1.0", "VISE-Runner-Bundle-1.1.0-windows-x64.zip", kViseSum, "19201880");   // 1.2.0 is gone
    CHECK(w.look() == "vicehook 0.36.0 ");
    w.web.erase(hook);
    CHECK(w.look().empty());
}
