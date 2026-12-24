#include "core/text.h"
#include <windows.h>

namespace ms {
std::wstring wide(std::string_view s) {
    if (s.empty()) return {};
    std::wstring out(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), static_cast<int>(out.size()));
    return out;
}
std::string narrow(std::wstring_view s) {
    if (s.empty()) return {};
    std::string out(WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr);
    return out;
}
std::string lower(std::string_view s) {
    const std::wstring in = wide(s);
    if (in.empty()) return {};
    // Take letters and accents apart, then leave the accents out.
    std::wstring apart(in.size() * 4 + 8, L'\0');
    const int n = FoldStringW(MAP_COMPOSITE, in.data(), static_cast<int>(in.size()), apart.data(), static_cast<int>(apart.size()));
    std::wstring out;
    for (int i = 0; i < n; i++) {
        WORD type = 0;
        GetStringTypeW(CT_CTYPE3, &apart[i], 1, &type);
        if (!(type & C3_NONSPACING)) out += apart[i];
    }
    CharLowerBuffW(out.data(), static_cast<DWORD>(out.size()));
    return narrow(out);
}
}  // namespace ms
