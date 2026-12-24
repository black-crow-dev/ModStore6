// Downloads over HTTPS. Nothing about the player or the computer is sent: only the address asked for and the mod's name.
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <string_view>

namespace ms::net {
struct Reply {
    int status = 0;        // 0: no answer
    std::string etag;
    std::string error;     // for the log
    bool ok() const { return status == 200 && error.empty(); }
};
struct Request {
    std::string url;       // https only, here and wherever it is sent on to
    std::string accept, etag;
    uint64_t most = 64u << 20;                                  // more than this is refused
    const std::atomic<bool>* cancel = nullptr;
    std::function<bool(const char* data, size_t size, uint64_t total)> part;   // false stops; total is 0 when it isn't known
};
Reply get(const Request& request);
Reply get(const Request& request, std::string& body);
void pretendOffline(bool on);   // for the preview and the tests
bool isHttps(std::string_view url);
std::string hostOf(std::string_view url);
}
