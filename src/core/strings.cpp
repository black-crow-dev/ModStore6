#include "core/strings.h"
#include <windows.h>
#include <atomic>

namespace ms {
namespace {
struct Pair { const char *en, *pt; };
constexpr Pair kTexts[] = {
#define T(name, en, pt) {en, pt},
    MODSTORE_TEXTS(T)
#undef T
};
std::atomic<Lang> g_lang = Lang::English;   // changed in Settings, read by every thread
}

void setLang(Lang lang) { g_lang = lang; }
Lang lang() { return g_lang; }
Lang systemLang() { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_PORTUGUESE ? Lang::Portuguese : Lang::English; }

const char* tr(S text) {
    const Pair& p = kTexts[static_cast<int>(text)];
    return g_lang == Lang::Portuguese ? p.pt : p.en;
}
std::string tr(S text, std::initializer_list<std::string> values) {
    const std::string from = tr(text);
    std::string out;
    for (size_t i = 0; i < from.size(); i++) {
        if (from[i] == '{' && i + 2 < from.size() && from[i + 2] == '}') {
            const size_t n = static_cast<size_t>(from[i + 1] - '0');
            if (n < values.size()) out += values.begin()[n];
            i += 2;
        } else {
            out += from[i];
        }
    }
    return out;
}
}  // namespace ms
