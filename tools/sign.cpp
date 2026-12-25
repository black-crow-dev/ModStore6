// Signs releases of the store. The key file stays with whoever releases it: anyone who has it can send an update to every
// player, and without it no update can be sent. See docs/UPDATES.md.
//   modstore_sign new-key <key file>       makes a key, and prints the public half for src/store/self_key.h
//   modstore_sign public <key file>        prints the public half again
//   modstore_sign sign <key file> <file>   writes <file>.sig
//   modstore_sign check <file>             checks <file>.sig, as the store with the key in self_key.h does
#include <windows.h>
#include <bcrypt.h>
#include <cstdio>
#include <filesystem>
#include <string>
#include "core/files.h"
#include "core/hash.h"
#include "core/text.h"
#include "monocypher-ed25519.h"
#include "monocypher.h"
#include "store/self.h"
#include "store/self_key.h"

using namespace ms;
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
struct Pair {
    uint8_t secret[64], open[32];
    ~Pair() { crypto_wipe(secret, sizeof secret); }
};
bool load(const fs::path& file, Pair& p) {
    auto seed = hash::base64(files::read(file, 4096).value_or(""));
    if (!seed || seed->size() != 32) { fprintf(stderr, "This is not a key file.\n"); return false; }
    crypto_ed25519_key_pair(p.secret, p.open, seed->data());   // wipes the seed
    return true;
}
int newKey(const fs::path& given) {
    std::error_code e;
    const fs::path file = fs::absolute(given);
    if (fs::exists(file, e)) { fprintf(stderr, "There is a file with this name already. A key is never written over.\n"); return 1; }
    for (fs::path p = file.parent_path(); p.has_relative_path(); p = p.parent_path())
        if (fs::exists(p / ".git", e)) { fprintf(stderr, "Choose a folder outside any repository, so the key can't be published by mistake.\n"); return 1; }
    uint8_t seed[32];
    if (BCryptGenRandom(nullptr, seed, sizeof seed, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return 1;
    const bool written = files::write(file, base64(seed, sizeof seed) + "\n");
    crypto_wipe(seed, sizeof seed);
    Pair p;
    if (!written || !load(file, p)) { fprintf(stderr, "The key could not be written.\n"); return 1; }
    printf("%s\n", base64(p.open, sizeof p.open).c_str());
    return 0;
}
}  // namespace

int wmain(int count, wchar_t** args) {
    const std::wstring what = count > 1 ? args[1] : L"";
    if (what == L"new-key" && count == 3) return newKey(args[2]);
    if (what == L"check" && count == 3) {
        const auto about = files::read(args[2]), signature = files::read(std::wstring(args[2]) + L".sig");
        const auto r = about && signature ? store::self::read(*about, *signature, kOurKey) : std::nullopt;
        if (!r) { fprintf(stderr, !*kOurKey ? "There is no key in src/store/self_key.h.\n" : "The store would refuse this file.\n"); return 1; }
        printf("%s %s\n", r->version.c_str(), r->sha256.c_str());
        return 0;
    }
    Pair p;
    if (what == L"public" && count == 3 && load(args[2], p)) { printf("%s\n", base64(p.open, sizeof p.open).c_str()); return 0; }
    if (what == L"sign" && count == 4 && load(args[2], p)) {
        const auto data = files::read(args[3]);
        if (!data) { fprintf(stderr, "The file to sign can't be read.\n"); return 1; }
        uint8_t signature[64];
        crypto_ed25519_sign(signature, p.secret, reinterpret_cast<const uint8_t*>(data->data()), data->size());
        return files::write(std::wstring(args[3]) + L".sig", base64(signature, sizeof signature) + "\n") ? 0 : 1;
    }
    fprintf(stderr, "new-key <key file> | public <key file> | sign <key file> <file> | check <file>\n");
    return 1;
}
