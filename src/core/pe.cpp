#include "core/pe.h"
#include <windows.h>
#include <cstring>
#include "core/text.h"

namespace ms::pe {
namespace {
struct File {
    std::string_view data;
    IMAGE_NT_HEADERS64 head{};
    std::vector<IMAGE_SECTION_HEADER> sections;

    template <class T> bool get(size_t at, T& out) const {
        if (at > data.size() || data.size() - at < sizeof(T)) return false;
        memcpy(&out, data.data() + at, sizeof(T));
        return true;
    }
    explicit File(std::string_view d) : data(d) {
        IMAGE_DOS_HEADER dos;
        if (!get(0, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 || !get(dos.e_lfanew, head) || head.Signature != IMAGE_NT_SIGNATURE ||
            head.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) { head = {}; return; }
        const size_t from = static_cast<size_t>(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + head.FileHeader.SizeOfOptionalHeader;
        for (size_t i = 0; i < head.FileHeader.NumberOfSections && i < 96; i++) {
            IMAGE_SECTION_HEADER s;
            if (!get(from + i * sizeof s, s)) break;
            sections.push_back(s);
        }
    }
    size_t at(DWORD rva) const {   // npos: not in the file
        for (const auto& s : sections)
            if (rva >= s.VirtualAddress && rva - s.VirtualAddress < s.SizeOfRawData) return static_cast<size_t>(s.PointerToRawData) + (rva - s.VirtualAddress);
        return std::string_view::npos;
    }
    std::string text(DWORD rva) const {
        const size_t from = at(rva);
        if (from >= data.size()) return {};
        const std::string_view rest = data.substr(from, 512);
        const size_t end = rest.find('\0');
        return end == std::string_view::npos ? std::string() : std::string(rest.substr(0, end));
    }
    DWORD directory(int which) const { return static_cast<DWORD>(which) < head.OptionalHeader.NumberOfRvaAndSizes && which < 16 ? head.OptionalHeader.DataDirectory[which].VirtualAddress : 0; }
};
}  // namespace

std::vector<std::string> imports(std::string_view data, std::string_view from) {
    std::vector<std::string> out;
    const File f(data);
    const auto names = [&](DWORD table) {
        for (size_t i = 0; table && i < 20000; i++) {
            uint64_t one;
            const size_t at = f.at(table);
            if (at == std::string_view::npos || !f.get(at + i * 8, one) || !one) return;
            if (!(one >> 63)) if (std::string name = f.text(static_cast<DWORD>(one) + 2); !name.empty()) out.push_back(std::move(name));
        }
    };
    if (const DWORD all = f.directory(IMAGE_DIRECTORY_ENTRY_IMPORT))
        for (size_t i = 0; i < 1000; i++) {
            IMAGE_IMPORT_DESCRIPTOR d;
            const size_t at = f.at(all);
            if (at == std::string_view::npos || !f.get(at + i * sizeof d, d) || !d.Name) break;
            if (lower(f.text(d.Name)) == lower(from)) names(d.OriginalFirstThunk ? d.OriginalFirstThunk : d.FirstThunk);
        }
    return out;
}

std::unordered_set<std::string> exports(std::string_view data) {
    std::unordered_set<std::string> out;
    const File f(data);
    IMAGE_EXPORT_DIRECTORY d;
    const DWORD all = f.directory(IMAGE_DIRECTORY_ENTRY_EXPORT);
    if (!all || !f.get(f.at(all), d)) return out;
    const size_t table = f.at(d.AddressOfNames);
    for (size_t i = 0; table != std::string_view::npos && i < d.NumberOfNames && i < 65536; i++) {
        DWORD name;
        if (!f.get(table + i * 4, name)) break;
        out.insert(f.text(name));
    }
    return out;
}
}  // namespace ms::pe
