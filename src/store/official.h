// The newest VISE and ViceHook as their authors publish them on GitHub. aVIary's list has them too, but some hours later, and
// it leaves versions out. Only these two: every other mod comes from the list. See docs/VISE.md.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "net/http.h"

namespace ms::store::official {
struct Release {
    std::string id, version, released, url, sha256, changes;
    uint64_t size = 0;
    std::vector<std::pair<std::string, std::string>> files;   // that the author wants in place: from the archive, to mods
};
// From what GitHub says about the release and the author's own list of fingerprints. Nothing, with the reason, unless all of it fits.
std::optional<Release> vise(std::string_view release, std::string_view sums, std::string_view signature, std::string& error);
std::optional<Release> viceHook(std::string_view release, std::string_view bundle, std::string& error);

std::vector<Release> known();                // as of the last look, read from the disk and checked again
void look();                                 // asks GitHub
void refuse(std::string_view sha256);        // this download isn't put together as expected: not offered again
using Get = std::function<net::Reply(const net::Request&, std::string&)>;
void pretend(Get get);                       // for the tests
}
