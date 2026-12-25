// Updates of the store itself. The newest release has a small file about it, signed with our key; without a key in
// self_key.h nothing is asked and nothing is offered. How it works: docs/UPDATES.md.
#pragma once
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include "net/http.h"

namespace ms::store::self {
struct Release {
    std::string version, released, url, sha256;
    uint64_t size = 0;
    std::string english, portuguese;   // what is new
};
enum class Phase { None, Found, Working, Ready, Failed };   // Ready: in place, used from the next start of the game
struct State { Phase phase = Phase::None; Release next; };

// At the start, before anything else is done. False: the update that was put in never got as far as started(), so the
// version from before is back in its place and this one must stay off.
bool begin(const std::filesystem::path& dll);
void started();                  // this version works

void open(void (*changed)());    // the store opened: look for a release, at most once a day
void close();
State now();
void install();                  // the release that was found

bool newer(std::string_view a, std::string_view b);   // 0.10.0 is newer than 0.9.2
std::optional<Release> read(const std::string& json, const std::string& signature, const std::string& key);

struct Pretend { std::string key, version; std::function<net::Reply(const net::Request&, std::string&)> get; };
void pretend(Pretend with);      // for the tests and the preview
}
