// Draws with Direct2D and DirectWrite into plain memory, on the processor. The graphics card, and with it the game's own
// drawing, upscaling and frame generation, isn't touched. Only used on the store's thread.
#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "ui/types.h"

namespace ms::ui {
enum class Align { Left, Center, Right };
struct Style {
    float size = 20;
    Color color;
    int weight = 400;
    Align align = Align::Left;
    int lines = 1;            // more than one wraps; what doesn't fit ends in an ellipsis. 0: no limit
    bool middle = false;      // centred in the height of its rectangle
    bool icon = false;        // a sign of the system's icon font
};

// A picture as plain pixels, made on any thread.
struct Pixels { int w = 0, h = 0; std::vector<uint32_t> data; };   // premultiplied BGRA

class Canvas {
public:
    bool start();
    bool resize(int width, int height);
    void begin();
    bool end();   // false: what was made for this canvas is lost, draw again
    HDC dc() const { return m_dc; }
    int pixelWidth() const { return m_w; }
    int pixelHeight() const { return m_h; }
    const uint32_t* pixels() const { return m_bits; }
    float scale() const { return m_scale; }
    float width() const { return m_w / m_scale; }
    float height() const { return m_h / m_scale; }

    void fill(const Rect& r, Color c, float radius = 0);
    void fade(const Rect& r, Color top, Color bottom, float radius = 0, bool sideways = false);
    // One of icons.h, as large as fits in the middle of `box`. The path has to stay where it is: it is remembered by its address.
    // `line` is how thick its lines are, in the units of the screen.
    void lines(const Rect& box, const char* path, float line, Color top, Color bottom);
    void outline(const Rect& r, Color c, float thickness, float radius = 0);
    Size text(const Rect& r, const std::string& utf8, const Style& style);   // what it took
    Size measure(const std::string& utf8, const Style& style, float width = 10000);
    void picture(const Rect& r, const std::shared_ptr<const Pixels>& pixels, float radius = 0);   // fills `r`, cut to its shape
    void clip(const Rect& r);
    void unclip();
    void forgetPictures() { m_bitmaps.clear(); }

private:
    template <class T> using Com = Microsoft::WRL::ComPtr<T>;
    struct Laid { Com<IDWriteTextLayout> layout; Size size; };
    struct Kept { Com<ID2D1Bitmap> bitmap; std::weak_ptr<const Pixels> from; };
    Laid lay(const std::string& utf8, const Style& style, float width);
    ID2D1PathGeometry* path(const char* svg);
    ID2D1SolidColorBrush* brush(Color c);
    D2D1_RECT_F px(const Rect& r) const;

    Com<ID2D1Factory> m_d2d;
    Com<IDWriteFactory> m_write;
    Com<ID2D1DCRenderTarget> m_target;
    Com<ID2D1SolidColorBrush> m_brush;
    std::unordered_map<std::string, Laid> m_laid;
    std::unordered_map<const char*, Com<ID2D1PathGeometry>> m_paths;
    Com<ID2D1StrokeStyle> m_round;
    std::unordered_map<const Pixels*, Kept> m_bitmaps;
    std::wstring m_textFont, m_iconFont;
    HDC m_dc = nullptr;
    HBITMAP m_bitmap = nullptr;
    HGDIOBJ m_before = nullptr;
    uint32_t* m_bits = nullptr;
    int m_w = 0, m_h = 0;
    float m_scale = 1;

public:
    Canvas() = default;
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;
    ~Canvas();
};
}  // namespace ms::ui
