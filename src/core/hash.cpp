#include "core/hash.h"
#include <windows.h>
#include <bcrypt.h>
#include <cstdio>
#include "monocypher-ed25519.h"

namespace ms::hash {
Sha256::Sha256() {
    BCryptOpenAlgorithmProvider(&m_algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
    BCryptCreateHash(m_algorithm, &m_hash, nullptr, 0, nullptr, 0, 0);
}
Sha256::~Sha256() {
    if (m_hash) BCryptDestroyHash(m_hash);
    if (m_algorithm) BCryptCloseAlgorithmProvider(m_algorithm, 0);
}
void Sha256::add(const void* data, size_t size) {
    auto* p = static_cast<UCHAR*>(const_cast<void*>(data));
    while (size) {
        const ULONG part = size > 1u << 30 ? 1u << 30 : static_cast<ULONG>(size);
        BCryptHashData(m_hash, p, part, 0);
        p += part;
        size -= part;
    }
}
std::string Sha256::done() {
    UCHAR out[32];
    if (BCryptFinishHash(m_hash, out, sizeof out, 0) != 0) return {};
    std::string text;
    for (const UCHAR b : out) {
        text += "0123456789abcdef"[b >> 4];
        text += "0123456789abcdef"[b & 15];
    }
    return text;
}

std::string sha256(std::string_view data) {
    Sha256 h;
    h.add(data.data(), data.size());
    return h.done();
}
std::string sha256(const std::filesystem::path& file) {
    FILE* f = _wfsopen(file.c_str(), L"rb", _SH_DENYNO);
    if (!f) return {};
    Sha256 h;
    std::vector<char> buffer(1 << 18);
    size_t n;
    while ((n = fread(buffer.data(), 1, buffer.size(), f)) > 0) h.add(buffer.data(), n);
    const bool ok = !ferror(f);
    fclose(f);
    return ok ? h.done() : std::string();
}

std::optional<std::vector<uint8_t>> base64(std::string_view text) {
    std::vector<uint8_t> out;
    uint32_t bits = 0;
    int have = 0;
    bool ended = false;
    for (const char c : text) {
        int v;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '+') v = 62;
        else if (c == '/') v = 63;
        else if (c == '=') { ended = true; continue; }
        else if (c == ' ' || c == '\r' || c == '\n' || c == '\t') continue;
        else return std::nullopt;
        if (ended) return std::nullopt;
        bits = bits << 6 | static_cast<uint32_t>(v);
        if ((have += 6) >= 8) out.push_back(static_cast<uint8_t>(bits >> (have -= 8)));
    }
    return out;
}

bool ed25519(std::string_view message, std::string_view signature64, std::string_view publicKey64) {
    const auto signature = base64(signature64), key = base64(publicKey64);
    return signature && signature->size() == 64 && key && key->size() == 32 &&
           crypto_ed25519_check(signature->data(), key->data(), reinterpret_cast<const uint8_t*>(message.data()), message.size()) == 0;
}
}  // namespace ms::hash
