#include "net/http.h"
#include <windows.h>
#include <winhttp.h>
#include <memory>
#include <vector>
#include "core/text.h"
#include "core/version.h"

namespace ms::net {
namespace {
struct Close { void operator()(void* h) const { WinHttpCloseHandle(h); } };
using Handle = std::unique_ptr<void, Close>;

bool g_offline;
std::function<std::string(const std::string&)> g_answer;

// One session for all downloads, so connections are used again.
HINTERNET session() {
    static const HINTERNET h = [] {
        HINTERNET s = WinHttpOpen(L"ModStore/" MODSTORE_VERSION_W, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
        if (!s) return s;
        WinHttpSetTimeouts(s, 10000, 10000, 15000, 30000);
        DWORD packed = WINHTTP_DECOMPRESSION_FLAG_ALL, http2 = WINHTTP_PROTOCOL_FLAG_HTTP2;
        WinHttpSetOption(s, WINHTTP_OPTION_DECOMPRESSION, &packed, sizeof packed);
        WinHttpSetOption(s, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &http2, sizeof http2);
        return s;
    }();
    return h;
}
std::string failure(const char* step) { return std::string(step) + " failed (" + std::to_string(GetLastError()) + ")"; }
std::string header(HINTERNET request, DWORD which) {
    wchar_t text[256];
    DWORD size = sizeof text;
    return WinHttpQueryHeaders(request, which, nullptr, text, &size, nullptr) ? narrow(text) : std::string();
}
}  // namespace

void pretendOffline(bool on) { g_offline = on; }
void pretend(std::function<std::string(const std::string&)> answer) { g_answer = std::move(answer); }

bool isHttps(std::string_view url) { return url.starts_with("https://") && url.size() < 2000; }
std::string hostOf(std::string_view url) {
    if (!isHttps(url)) return {};
    url.remove_prefix(8);
    const std::string host(url.substr(0, url.find_first_of("/?#")));
    return host.find('@') != std::string::npos || host.find(':') != std::string::npos ? std::string() : lower(host);
}

Reply get(const Request& r) {
    Reply reply;
    const std::wstring url = wide(r.url);
    wchar_t host[256], path[2048];
    URL_COMPONENTS parts{sizeof parts};
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 2048;
    if (!isHttps(r.url) || !WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) {
        reply.error = "not an https address";
        return reply;
    }
    if (g_offline) { reply.error = "offline"; return reply; }
    const auto tooMuch = [&] { reply.error = "larger than expected"; reply.larger = true; return reply; };
    if (g_answer) {
        const std::string all = g_answer(r.url);
        reply.status = 200;
        if (all.size() > r.most) return tooMuch();
        if (r.part && !r.part(all.data(), all.size(), all.size())) reply.error = "stopped";
        return reply;
    }
    const Handle connection(WinHttpConnect(session(), host, parts.nPort, 0));
    if (!connection) { reply.error = failure("connecting"); return reply; }
    const Handle request(WinHttpOpenRequest(connection.get(), L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request) { reply.error = failure("the request"); return reply; }
    DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP, off = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof never);
    WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off);
    std::wstring headers;
    if (!r.accept.empty()) headers += L"Accept: " + wide(r.accept) + L"\r\n";
    if (!r.etag.empty()) headers += L"If-None-Match: " + wide(r.etag) + L"\r\n";
    if (!WinHttpSendRequest(request.get(), headers.empty() ? nullptr : headers.c_str(), static_cast<DWORD>(headers.size()), nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) {
        reply.error = failure("the answer");
        return reply;
    }
    DWORD status = 0, size = sizeof status;
    WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr);
    reply.status = static_cast<int>(status);
    reply.etag = header(request.get(), WINHTTP_QUERY_ETAG);
    if (status != 200) {
        if (status != 304) reply.error = "status " + std::to_string(status);
        return reply;
    }
    uint64_t total = 0, got = 0;
    if (const std::string length = header(request.get(), WINHTTP_QUERY_CONTENT_LENGTH); !length.empty()) total = strtoull(length.c_str(), nullptr, 10);
    std::vector<char> buffer(1 << 17);
    for (;;) {
        DWORD n = 0;
        if (r.cancel && *r.cancel) { reply.error = "cancelled"; return reply; }
        if (!WinHttpReadData(request.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &n)) { reply.error = failure("reading"); return reply; }
        if (!n) break;
        got += n;
        if (got > r.most) return tooMuch();
        if (r.part && !r.part(buffer.data(), n, total)) { reply.error = "stopped"; return reply; }
    }
    return reply;
}

Reply get(const Request& request, std::string& body) {
    Request r = request;
    body.clear();
    r.part = [&body](const char* data, size_t size, uint64_t) { body.append(data, size); return true; };
    return get(r);
}
}  // namespace ms::net
