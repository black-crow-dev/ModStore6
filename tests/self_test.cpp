// Updates of the store itself, with a key and releases made up here.
#include <windows.h>
#include <filesystem>
#include <map>
#include "core/files.h"
#include "core/hash.h"
#include "core/jobs.h"
#include "core/paths.h"
#include "core/settings.h"
#include "monocypher-ed25519.h"
#include "store/self.h"
#include "test.h"

using namespace ms;
using namespace ms::store;
namespace fs = std::filesystem;

namespace {
std::string base64(const uint8_t* data, size_t size) {
    static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (size_t i = 0; i < size; i += 3) {
        const uint32_t n = data[i] << 16 | (i + 1 < size ? data[i + 1] << 8 : 0) | (i + 2 < size ? data[i + 2] : 0);
        for (int k = 0; k < 4; k++) out += i + k > size ? '=' : letters[n >> (18 - 6 * k) & 63];
    }
    return out;
}
struct Key {
    uint8_t secret[64], open[32];
    Key(uint8_t first) { uint8_t seed[32] = {first}; crypto_ed25519_key_pair(secret, open, seed); }
    std::string name() const { return base64(open, 32); }
    std::string sign(const std::string& text) const {
        uint8_t s[64];
        crypto_ed25519_sign(s, secret, reinterpret_cast<const uint8_t*>(text.data()), text.size());
        return base64(s, 64);
    }
};
const Key kKey(1), kOther(2);

std::string about(const std::string& version, const std::string& dll, const std::string& at = "https://github.com/black-crow-dev/ModStore6/releases/download/") {
    return R"({"format":1,"version":")" + version + R"(","released":"2026-12-25","url":")" + at + "v" + version + R"(/ModStore.dll","sha256":")" +
           hash::sha256(std::string_view(dll)) + R"(","size":)" + std::to_string(dll.size()) + R"(,"notes":{"en":"News","pt":"Novidades"}})";
}

struct World {
    static inline int count = 0;
    fs::path root = fs::temp_directory_path() / ("modstore-self-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(++count)) / "mods";   // none finds what another left
    std::map<std::string, std::string> web;   // file name -> content
    int asked = 0;
    World() {
        fs::create_directories(root);
        paths::initTo(root);
        settings::load();
        files::write(paths::dll(), "old");
    }
    ~World() { settings::updateAlone(false); self::pretend({}); test::removeAll(root.parent_path()); }
    void release(const std::string& version, const std::string& dll) {
        web["ModStore.dll"] = dll;
        web["update.json"] = about(version, dll);
        web["update.json.sig"] = kKey.sign(web["update.json"]);
    }
    bool start(const std::string& version) {   // the game starts, with this version in place
        self::pretend({kKey.name(), version, [this](const net::Request& r, std::string& body) {
            asked++;
            net::Reply reply;
            const auto i = web.find(r.url.substr(r.url.rfind('/') + 1));
            reply.status = i == web.end() ? 404 : 200;
            if (i == web.end()) reply.error = "status 404"; else body = i->second;
            return reply;
        }});
        return self::begin(paths::dll());
    }
    self::Phase open() { self::open(nullptr); return settle(); }
    self::Phase settle() {
        for (int i = 0; i < 500 && !(i > 1 && jobs::idle()); i++) Sleep(5);
        return self::now().phase;
    }
    void nextDay() {
        const fs::path file = paths::data() / "update.json";
        std::string s = files::read(file).value_or("");
        const size_t at = s.find("\"checked\": ") + 11;
        files::write(file, s.replace(at, s.find(',', at) - at, "1"));
    }
    std::string dll() { return files::read(paths::dll()).value_or("(none)"); }
};
}  // namespace

TEST("versions are compared as numbers") {
    CHECK(self::newer("0.10.0", "0.9.2") && self::newer("1.0", "0.99.99") && self::newer("0.15.1", "0.15"));
    CHECK(!self::newer("0.15.0", "0.15") && !self::newer("0.9", "0.10") && !self::newer("", "0.1"));
}

TEST("only a release signed with our key, from our page, is taken") {
    const std::string good = about("9.0", "new");
    const auto r = self::read(good, kKey.sign(good), kKey.name());
    CHECK(r && r->version == "9.0" && r->size == 3 && r->portuguese == "Novidades");
    CHECK(!self::read(good, kOther.sign(good), kKey.name()));
    CHECK(!self::read(good + " ", kKey.sign(good), kKey.name()));
    CHECK(!self::read(good, kKey.sign(good), "") && !self::read(good, "", kKey.name()));
    for (const std::string& bad : {about("9.0", "new", "https://example.com/"), about("9.0", "new", "http://github.com/black-crow-dev/ModStore6/releases/download/"),
                                   about("../9", "new"), about("9.0", ""), std::string("[]"), std::string("{}"), std::string("no")})
        CHECK(!self::read(bad, kKey.sign(bad), kKey.name()));
}

TEST("a new version is offered once a day, and put in when asked") {
    World w;
    w.release("9.0", "new");
    CHECK(w.start("1.0") && w.open() == self::Phase::Found && self::now().next.version == "9.0" && w.dll() == "old" && w.asked == 2);
    CHECK(w.start("1.0") && w.open() == self::Phase::Found && w.asked == 2);   // the same day: from the copy
    self::install();
    CHECK(w.settle() == self::Phase::Ready && w.dll() == "new" && files::read(paths::data() / "previous" / "ModStore.dll.old") == "old");
    CHECK(w.start("9.0"));
    self::started();
    for (int i = 0; i < 4; i++) CHECK(w.start("9.0"));   // it worked once, so later trouble isn't blamed on it
    CHECK(w.open() == self::Phase::None && w.dll() == "new");
}

TEST("nothing is asked without a key, or when the player turned it off") {
    World w;
    w.release("9.0", "new");
    w.start("1.0");
    self::pretend({"", "1.0", [&](const net::Request&, std::string&) { w.asked++; return net::Reply{}; }});
    CHECK(w.open() == self::Phase::None && w.asked == 0);
    WritePrivateProfileStringW(L"Updates", L"Look", L"Off", (paths::data() / "settings.ini").c_str());
    settings::load();
    CHECK(w.start("1.0") && w.open() == self::Phase::None && w.asked == 0);
}

TEST("a file that isn't the signed one changes nothing") {
    World w;
    w.release("9.0", "new");
    w.web["ModStore.dll"] = "bad";
    w.start("1.0");
    w.open();
    self::install();
    CHECK(w.settle() == self::Phase::Failed && w.dll() == "old");
    w.web["ModStore.dll"] = "new";
    self::install();
    CHECK(w.settle() == self::Phase::Ready && w.dll() == "new");
}

TEST("an update that never starts properly is taken back, and not put in again without asking") {
    World w;
    w.release("9.0", "new");
    settings::updateAlone(true);
    settings::load();
    CHECK(settings::updatesAlone());
    CHECK(w.start("1.0") && w.open() == self::Phase::Ready && w.dll() == "new");   // without asking
    CHECK(w.start("9.0") && w.start("9.0") && w.dll() == "new");
    CHECK(!w.start("9.0") && w.dll() == "old");
    CHECK(w.start("1.0") && w.open() == self::Phase::Found && w.dll() == "old");
    w.nextDay();
    CHECK(w.start("1.0") && w.open() == self::Phase::Found && w.dll() == "old");
    w.nextDay();
    w.release("9.1", "newer");
    CHECK(w.start("1.0") && w.open() == self::Phase::Ready && w.dll() == "newer");
}

TEST("a version that is known already isn't put in before a newer one was looked for") {
    World w;
    w.release("9.0", "new");
    CHECK(w.start("1.0") && w.open() == self::Phase::Found);
    settings::updateAlone(true);
    w.nextDay();
    w.release("9.1", "newer");
    CHECK(w.start("1.0") && w.open() == self::Phase::Ready && w.dll() == "newer" && self::now().next.version == "9.1");
}

TEST("a store that is loaded can be replaced") {
    World w;
    wchar_t me[1024];
    GetModuleFileNameW(nullptr, me, 1024);
    CHECK(CopyFileW((fs::path(me).parent_path() / "standin_mod.asi").c_str(), paths::dll().c_str(), FALSE));
    const HMODULE loaded = LoadLibraryW(paths::dll().c_str());
    w.release("9.0", "new");
    w.start("1.0");
    w.open();
    self::install();
    CHECK(loaded && w.settle() == self::Phase::Ready && w.dll() == "new");
    FreeLibrary(loaded);
}
