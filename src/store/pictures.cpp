#include "store/pictures.h"
#include <windows.h>
#include <wincodec.h>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include "core/files.h"
#include "core/hash.h"
#include "core/jobs.h"
#include "core/log.h"
#include "core/paths.h"
#include "net/http.h"

namespace ms::store::pictures {
namespace {
constexpr size_t kMemory = 96u << 20;
constexpr uint64_t kMostFile = 16u << 20, kFolder = 250u << 20;
constexpr ULONGLONG kForgotten = 1500;   // ms without anyone asking
constexpr UINT kMostSide = 12000;

struct Entry { std::shared_ptr<const ui::Pixels> pixels; ULONGLONG asked = 0; bool pending = false; };
std::mutex g_lock;
std::unordered_map<std::string, Entry> g_entries;   // by address and size
std::unordered_set<std::string> g_failed;
std::unordered_set<std::string> g_fetching;
size_t g_bytes;
void (*g_changed)();
std::atomic<int64_t> g_kept = -1;
int g_round;                                        // each opening of the store is a round; work of an earlier one is dropped

std::filesystem::path folder() { return paths::data() / L"cache" / L"pictures"; }
std::filesystem::path fileOf(const std::string& url) {
    const std::string name = hash::sha256(std::string_view(url)).substr(0, 32);
    return folder() / std::filesystem::path(name + ".img");
}

struct Com {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ~Com() { if (SUCCEEDED(result)) CoUninitialize(); }
};
using Microsoft::WRL::ComPtr;

void makeRoom() {   // with the lock held
    while (g_bytes > kMemory) {
        auto oldest = g_entries.end();
        for (auto i = g_entries.begin(); i != g_entries.end(); ++i)
            if (i->second.pixels && (oldest == g_entries.end() || i->second.asked < oldest->second.asked)) oldest = i;
        if (oldest == g_entries.end() || GetTickCount64() - oldest->second.asked < kForgotten) return;
        g_bytes -= oldest->second.pixels->data.size() * 4;
        g_entries.erase(oldest);
    }
}

void load(const std::string& url, const std::string& key, int w, int h, int round) {
    const auto wanted = [&] {
        std::lock_guard lock(g_lock);
        const auto i = g_entries.find(key);
        return g_round == round && i != g_entries.end() && GetTickCount64() - i->second.asked < kForgotten;
    };
    std::shared_ptr<const ui::Pixels> pixels;
    bool bad = false, later = false;
    if (wanted()) {
        const auto file = fileOf(url);
        auto data = files::read(file, kMostFile);
        if (data) {
            std::error_code ignored;   // its date tells when it was last used
            std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now(), ignored);
            pixels = decode(*data, w, h);
        }
        if (!pixels) {
            {   // two sizes of one picture: the second waits for the first
                std::lock_guard lock(g_lock);
                later = !g_fetching.insert(url).second;
            }
            if (!later) {
                std::string body;
                net::Request r;
                r.url = url;
                r.most = kMostFile;
                const net::Reply reply = net::get(r, body);
                if (reply.ok() && (pixels = decode(body, w, h)) != nullptr) files::write(file, body);
                else {
                    bad = true;
                    log("picture: %s: %s", url.c_str(), reply.ok() ? "not a picture" : reply.error.c_str());
                }
                std::lock_guard lock(g_lock);
                g_fetching.erase(url);
            }
        }
    }
    void (*tell)() = nullptr;
    {
        std::lock_guard lock(g_lock);
        if (g_round != round) return;
        const auto i = g_entries.find(key);
        if (i == g_entries.end()) return;
        if (bad) g_failed.insert(url);
        if (pixels) {
            i->second.pixels = pixels;
            i->second.pending = false;
            g_bytes += pixels->data.size() * 4;
            makeRoom();
        } else {
            g_entries.erase(i);   // asked again, it starts again
        }
        tell = g_changed;
    }
    if (later) Sleep(50);
    if (tell) tell();
}

void trim() {
    std::error_code e;
    struct File { std::filesystem::path path; std::filesystem::file_time_type used; uint64_t size; };
    std::vector<File> all;
    uint64_t total = 0;
    for (const auto& f : std::filesystem::directory_iterator(folder(), e)) {
        if (f.path().extension() != L".img") continue;
        all.push_back({f.path(), f.last_write_time(e), f.file_size(e)});
        total += all.back().size;
    }
    std::sort(all.begin(), all.end(), [](const File& a, const File& b) { return a.used < b.used; });
    for (size_t i = 0; i < all.size() && total > kFolder; i++)
        if (std::filesystem::remove(all[i].path, e)) total -= all[i].size;
}
// Adds up the folder, or empties it.
void count(bool empty) {
    std::error_code e;
    int64_t total = 0;
    for (const auto& f : std::filesystem::directory_iterator(folder(), e)) {
        if (f.path().extension() != L".img") continue;
        const uint64_t size = f.file_size(e);
        if (e) continue;
        if (!empty || !std::filesystem::remove(f.path(), e)) total += static_cast<int64_t>(size);
    }
    g_kept = total;
    std::lock_guard lock(g_lock);
    if (g_changed) g_changed();
}
}  // namespace

int64_t kept() { return g_kept; }
void measure() { g_kept = -1; jobs::post([] { count(false); }); }
void forget() { g_kept = -1; jobs::post([] { count(true); }); }

bool allowed(const std::string& url) {
    const std::string host = net::hostOf(url);
    return host == "raw.githubusercontent.com" || host == "git.gtahub.st" || host == "github.com" || host == "user-images.githubusercontent.com";
}

std::shared_ptr<const ui::Pixels> decode(const std::string& file, int width, int height) {
    if (file.empty() || width < 1 || height < 1) return nullptr;
    const Com com;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) || FAILED(wic->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(const_cast<char*>(file.data())), static_cast<DWORD>(file.size()))) ||
        FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) || FAILED(decoder->GetFrame(0, &frame)) ||
        FAILED(frame->GetSize(&w, &h)) || !w || !h || w > kMostSide || h > kMostSide)
        return nullptr;
    // Scaled until it covers the place, then cut evenly.
    const double zoom = std::max(width / static_cast<double>(w), height / static_cast<double>(h));
    const UINT sw = std::max<UINT>(width, static_cast<UINT>(w * zoom + 0.5)), sh = std::max<UINT>(height, static_cast<UINT>(h * zoom + 0.5));
    ComPtr<IWICFormatConverter> converted;
    ComPtr<IWICBitmapScaler> scaled;
    if (sw > 4 * kMostSide || sh > 4 * kMostSide || FAILED(wic->CreateFormatConverter(&converted)) ||
        FAILED(converted->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) ||
        FAILED(wic->CreateBitmapScaler(&scaled)) || FAILED(scaled->Initialize(converted.Get(), sw, sh, WICBitmapInterpolationModeFant)))
        return nullptr;
    auto out = std::make_shared<ui::Pixels>();
    out->w = width;
    out->h = height;
    out->data.resize(static_cast<size_t>(width) * height);
    const WICRect part = {static_cast<INT>((sw - width) / 2), static_cast<INT>((sh - height) / 2), width, height};
    if (FAILED(scaled->CopyPixels(&part, width * 4, static_cast<UINT>(out->data.size() * 4), reinterpret_cast<BYTE*>(out->data.data())))) return nullptr;
    return out;
}

std::shared_ptr<const ui::Pixels> get(const std::string& url, int width, int height) {
    if (width < 1 || height < 1 || !allowed(url)) return nullptr;
    const std::string key = std::to_string(width) + "x" + std::to_string(height) + " " + url;
    int round;
    {
        std::lock_guard lock(g_lock);
        if (g_failed.contains(url)) return nullptr;
        Entry& e = g_entries[key];
        e.asked = GetTickCount64();
        if (e.pixels || e.pending) return e.pixels;
        e.pending = true;
        round = g_round;
    }
    jobs::post([=] { load(url, key, width, height, round); }, true);
    return nullptr;
}

bool failed(const std::string& url) {
    std::lock_guard lock(g_lock);
    return g_failed.contains(url) || !allowed(url);
}

void open(void (*changed)()) {
    std::lock_guard lock(g_lock);
    g_changed = changed;
    g_round++;
    g_failed.clear();
}
void close() {
    {
        std::lock_guard lock(g_lock);
        g_round++;
        g_changed = nullptr;
        g_entries.clear();
        g_bytes = 0;
    }
    jobs::post(trim);
}
}  // namespace ms::store::pictures
