#include <cstdio>
#include <cstdlib>
#include "screens/pages.h"

namespace ms::store {
std::string shortNumber(int64_t n) {
    const bool pt = lang() == Lang::Portuguese;
    char out[32];
    if (n < 1000) snprintf(out, sizeof out, "%lld", static_cast<long long>(n));
    else {
        const bool millions = n >= 999500;
        const double v = n / (millions ? 1e6 : 1e3);
        snprintf(out, sizeof out, v < 9.95 ? "%.1f" : "%.0f", v);
        std::string s = out;
        if (s.ends_with(".0")) s.resize(s.size() - 2);
        if (pt)
            for (char& c : s)
                if (c == '.') c = ',';
        return s + (pt ? (millions ? " mi" : " mil") : (millions ? "M" : "K"));
    }
    return out;
}

std::string dateText(const std::string& iso) {
    if (iso.size() < 10) return iso;
    const int month = atoi(iso.c_str() + 5), day = atoi(iso.c_str() + 8);
    static const char* en[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    static const char* pt[] = {"jan", "fev", "mar", "abr", "mai", "jun", "jul", "ago", "set", "out", "nov", "dez"};
    if (month < 1 || month > 12 || day < 1 || day > 31) return iso.substr(0, 10);
    const std::string d = std::to_string(day), year = iso.substr(0, 4);
    return lang() == Lang::Portuguese ? d + " de " + pt[month - 1] + ". de " + year : std::string(en[month - 1]) + " " + d + ", " + year;
}

std::string sizeText(uint64_t bytes) {
    char out[32];
    if (bytes < 1000000) snprintf(out, sizeof out, "%llu KB", static_cast<unsigned long long>((bytes + 999) / 1000));
    else snprintf(out, sizeof out, bytes < 100000000 ? "%.1f MB" : "%.0f MB", bytes / 1e6);
    std::string s = out;
    if (lang() == Lang::Portuguese)
        for (char& c : s)
            if (c == '.') c = ',';
    return s;
}

// The authors write their notes in Markdown. Only its signs are taken out; what they say stays.
std::string plainText(const std::string& md) {
    std::string out;
    size_t at = 0;
    int empty = 0;
    while (at < md.size() && out.size() < 6000) {
        size_t end = md.find('\n', at);
        if (end == std::string::npos) end = md.size();
        std::string line = md.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        size_t indent = line.find_first_not_of(" \t");
        if (indent == std::string::npos) indent = line.size();
        std::string body = line.substr(indent), lead;
        if (body.starts_with("```") || body.starts_with("---") || body.starts_with("<!--")) continue;
        if (const size_t hashes = body.find_first_not_of('#'); body.starts_with("#") && hashes != std::string::npos && body[hashes] == ' ') body = body.substr(hashes + 1);
        else if (body.starts_with("- ") || body.starts_with("* ") || body.starts_with("+ ")) { lead = indent > 1 ? "    \xE2\x80\xA2 " : "\xE2\x80\xA2 "; body = body.substr(2); }
        else if (body.starts_with("> ")) body = body.substr(2);
        std::string plain;
        for (size_t i = 0; i < body.size(); i++) {
            const char c = body[i];
            if (c == '`' || (c == '*' && i + 1 < body.size() && body[i + 1] == '*')) { if (c == '*') i++; continue; }
            if (c == '!' && i + 1 < body.size() && body[i + 1] == '[') continue;
            if (c == '[') {   // [words](address): the words
                const size_t close = body.find("](", i), last = close == std::string::npos ? close : body.find(')', close);
                if (last != std::string::npos) {
                    plain += body.substr(i + 1, close - i - 1);
                    i = last;
                    continue;
                }
            }
            if (c == '<') {   // <br>, <b>, <img ...>
                const size_t close = body.find('>', i);
                if (close != std::string::npos && i + 1 < body.size() && (isalpha(static_cast<unsigned char>(body[i + 1])) || body[i + 1] == '/')) { i = close; continue; }
            }
            plain += c;
        }
        if (plain.empty()) { empty++; continue; }
        if (!out.empty()) out += empty ? "\n\n" : "\n";
        empty = 0;
        out += lead + plain;
    }
    return out;
}
}  // namespace ms::store
