#include "ui/canvas.h"
#include <algorithm>
#include <cmath>
#include "core/text.h"

namespace ms::ui {
namespace {
D2D1_COLOR_F d2d(Color c) { return {c.r, c.g, c.b, c.a}; }
bool hasFont(IDWriteFactory* write, const wchar_t* name) {
    Microsoft::WRL::ComPtr<IDWriteFontCollection> fonts;
    UINT32 index;
    BOOL exists = FALSE;
    return SUCCEEDED(write->GetSystemFontCollection(&fonts)) && SUCCEEDED(fonts->FindFamilyName(name, &index, &exists)) && exists;
}
}  // namespace

Canvas::~Canvas() {
    m_target.Reset();
    if (m_dc) {
        SelectObject(m_dc, m_before);
        DeleteDC(m_dc);
    }
    if (m_bitmap) DeleteObject(m_bitmap);
}

bool Canvas::start() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, m_d2d.GetAddressOf())) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(m_write.GetAddressOf()))))
        return false;
    m_textFont = hasFont(m_write.Get(), L"Segoe UI Variable Text") ? L"Segoe UI Variable Text" : L"Segoe UI";
    m_iconFont = hasFont(m_write.Get(), L"Segoe Fluent Icons") ? L"Segoe Fluent Icons" : L"Segoe MDL2 Assets";
    return true;
}

bool Canvas::resize(int width, int height) {
    if (width < 1 || height < 1) return false;
    if (width == m_w && height == m_h && m_target) return true;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap) return false;
    if (!m_dc) m_dc = CreateCompatibleDC(nullptr);
    const HGDIOBJ before = SelectObject(m_dc, bitmap);
    if (!m_before) m_before = before;
    if (m_bitmap) DeleteObject(m_bitmap);
    m_bitmap = bitmap;
    m_bits = static_cast<uint32_t*>(bits);
    m_w = width;
    m_h = height;
    // A narrow window (4:3, or tall) gets smaller units, so the columns still fit.
    m_scale = std::min(height / 1080.f, width / 1440.f);
    m_laid.clear();
    m_bitmaps.clear();
    m_brush.Reset();
    m_target.Reset();
    const D2D1_RENDER_TARGET_PROPERTIES how = {D2D1_RENDER_TARGET_TYPE_SOFTWARE, {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
    return SUCCEEDED(m_d2d->CreateDCRenderTarget(&how, &m_target));
}

void Canvas::begin() {
    const RECT all = {0, 0, m_w, m_h};
    m_target->BindDC(m_dc, &all);
    m_target->BeginDraw();
    m_target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
}

bool Canvas::end() {
    const HRESULT result = m_target->EndDraw();
    GdiFlush();
    for (auto i = m_bitmaps.begin(); i != m_bitmaps.end();) i = i->second.from.expired() ? m_bitmaps.erase(i) : std::next(i);
    if (result != D2DERR_RECREATE_TARGET) return true;
    const int w = m_w, h = m_h;
    m_w = 0;
    resize(w, h);
    return false;
}

D2D1_RECT_F Canvas::px(const Rect& r) const {   // whole pixels, so edges are sharp
    return {std::round(r.x * m_scale), std::round(r.y * m_scale), std::round(r.right() * m_scale), std::round(r.bottom() * m_scale)};
}

ID2D1SolidColorBrush* Canvas::brush(Color c) {
    if (!m_brush) m_target->CreateSolidColorBrush(d2d(c), &m_brush);
    else m_brush->SetColor(d2d(c));
    return m_brush.Get();
}

void Canvas::fill(const Rect& r, Color c, float radius) {
    if (radius <= 0) m_target->FillRectangle(px(r), brush(c));
    else m_target->FillRoundedRectangle({px(r), radius * m_scale, radius * m_scale}, brush(c));
}

void Canvas::fade(const Rect& r, Color top, Color bottom, float radius, bool sideways) {
    const D2D1_GRADIENT_STOP stops[2] = {{0, d2d(top)}, {1, d2d(bottom)}};
    Com<ID2D1GradientStopCollection> list;
    Com<ID2D1LinearGradientBrush> made;
    const D2D1_RECT_F p = px(r);
    if (FAILED(m_target->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &list)) ||
        FAILED(m_target->CreateLinearGradientBrush({{p.left, p.top}, {sideways ? p.right : p.left, sideways ? p.top : p.bottom}}, D2D1::BrushProperties(), list.Get(), &made)))
        return;
    if (radius <= 0) m_target->FillRectangle(p, made.Get());
    else m_target->FillRoundedRectangle({p, radius * m_scale, radius * m_scale}, made.Get());
}

ID2D1PathGeometry* Canvas::path(const char* svg) {   // M, L, H, V, C, A and Z, all with absolute places
    Com<ID2D1PathGeometry>& g = m_paths[svg];
    if (g) return g.Get();
    Com<ID2D1GeometrySink> to;
    if (FAILED(m_d2d->CreatePathGeometry(&g)) || FAILED(g->Open(&to))) return nullptr;
    D2D1_POINT_2F at{};
    bool open = false;
    char what = 0;
    const char* c = svg;
    const auto number = [&c] { char* end; const float v = strtof(c, &end); if (end == c) c += *c != 0; else c = end; return v; };
    const auto point = [&] { const float x = number(), y = number(); return D2D1_POINT_2F{x, y}; };
    while (*c) {
        if (*c == ' ') { c++; continue; }
        if (*c >= 'A' && *c <= 'Z') what = *c++;
        switch (what) {
        case 'M':
            if (open) to->EndFigure(D2D1_FIGURE_END_OPEN);
            to->BeginFigure(at = point(), D2D1_FIGURE_BEGIN_HOLLOW);
            open = true;
            break;
        case 'L': to->AddLine(at = point()); break;
        case 'H': at.x = number(); to->AddLine(at); break;
        case 'V': at.y = number(); to->AddLine(at); break;
        case 'C': { const auto a = point(), b = point(); to->AddBezier({a, b, at = point()}); break; }
        case 'A': {
            const float rx = number(), ry = number(), turn = number();
            const bool large = number() != 0, clockwise = number() != 0;
            to->AddArc({at = point(), {rx, ry}, turn, clockwise ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                        large ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
            break;
        }
        case 'Z': if (open) to->EndFigure(D2D1_FIGURE_END_CLOSED); open = false; break;
        default: c++;
        }
    }
    if (open) to->EndFigure(D2D1_FIGURE_END_OPEN);
    to->Close();
    return g.Get();
}
void Canvas::lines(const Rect& box, const char* svg, float line, Color top, Color bottom) {
    if (!m_round) {
        const auto round = D2D1_CAP_STYLE_ROUND;
        m_d2d->CreateStrokeStyle(D2D1::StrokeStyleProperties(round, round, round, D2D1_LINE_JOIN_ROUND), nullptr, 0, &m_round);
    }
    ID2D1PathGeometry* g = path(svg);
    const D2D1_GRADIENT_STOP stops[2] = {{0, d2d(top)}, {1, d2d(bottom)}};
    Com<ID2D1GradientStopCollection> list;
    Com<ID2D1LinearGradientBrush> made;
    if (!g || FAILED(m_target->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &list)) ||
        FAILED(m_target->CreateLinearGradientBrush({{0, 2}, {0, 46}}, D2D1::BrushProperties(), list.Get(), &made)))
        return;
    const float size = std::min(box.w, box.h) * m_scale / 48;
    m_target->SetTransform(D2D1::Matrix3x2F(size, 0, 0, size, box.midX() * m_scale - 24 * size, box.midY() * m_scale - 24 * size));
    m_target->DrawGeometry(g, made.Get(), line * m_scale / size, m_round.Get());
    m_target->SetTransform(D2D1::Matrix3x2F::Identity());
}
void Canvas::outline(const Rect& r, Color c, float thickness, float radius) {
    D2D1_RECT_F p = px(r);
    const float line = std::max(1.f, std::round(thickness * m_scale));
    p = {p.left + line / 2, p.top + line / 2, p.right - line / 2, p.bottom - line / 2};
    m_target->DrawRoundedRectangle({p, radius * m_scale, radius * m_scale}, brush(c), line);
}

Canvas::Laid Canvas::lay(const std::string& utf8, const Style& s, float width) {
    const float room = std::max(1.f, std::floor(width * m_scale));
    char how[96];
    snprintf(how, sizeof how, "%.2f|%d|%d|%d|%d|%.0f|", s.size, s.weight, static_cast<int>(s.align), s.lines, s.icon, room);
    const std::string key = how + utf8;
    if (const auto found = m_laid.find(key); found != m_laid.end()) return found->second;
    if (m_laid.size() > 1500) m_laid.clear();

    Laid laid;
    Com<IDWriteTextFormat> format;
    const float size = s.size * m_scale;
    if (FAILED(m_write->CreateTextFormat((s.icon ? m_iconFont : m_textFont).c_str(), nullptr, static_cast<DWRITE_FONT_WEIGHT>(s.weight),
                                         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", &format)))
        return laid;
    format->SetTextAlignment(s.align == Align::Center ? DWRITE_TEXT_ALIGNMENT_CENTER : s.align == Align::Right ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
    format->SetWordWrapping(s.lines == 1 ? DWRITE_WORD_WRAPPING_NO_WRAP : DWRITE_WORD_WRAPPING_WRAP);
    const float line = std::round(size * 1.36f);
    if (!s.icon) format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, line, line * 0.78f);
    const std::wstring text = wide(utf8);
    const float tall = s.lines > 0 && !s.icon ? line * s.lines + 0.5f : 100000.f;
    if (FAILED(m_write->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), format.Get(), room, tall, &laid.layout))) return laid;
    if (s.lines > 0 && !s.icon) {
        Com<IDWriteInlineObject> dots;
        const DWRITE_TRIMMING trim = {DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        if (SUCCEEDED(m_write->CreateEllipsisTrimmingSign(format.Get(), &dots))) laid.layout->SetTrimming(&trim, dots.Get());
    }
    DWRITE_TEXT_METRICS m{};
    laid.layout->GetMetrics(&m);
    laid.size = {std::ceil(m.widthIncludingTrailingWhitespace) / m_scale, std::min(m.height, tall) / m_scale};
    m_laid.emplace(key, laid);
    return laid;
}

Size Canvas::measure(const std::string& utf8, const Style& style, float width) { return utf8.empty() ? Size{} : lay(utf8, style, width).size; }

Size Canvas::text(const Rect& r, const std::string& utf8, const Style& style) {
    if (utf8.empty()) return {};
    const Laid laid = lay(utf8, style, r.w);
    if (!laid.layout) return {};
    const float y = style.middle ? r.y + (r.h - laid.size.h) / 2 : r.y;
    m_target->DrawTextLayout({std::round(r.x * m_scale), std::round(y * m_scale)}, laid.layout.Get(), brush(style.color), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    return laid.size;
}

void Canvas::picture(const Rect& r, const std::shared_ptr<const Pixels>& pixels, float radius) {
    if (!pixels || pixels->w < 1 || pixels->h < 1) return;
    Kept& kept = m_bitmaps[pixels.get()];
    if (!kept.bitmap || kept.from.lock() != pixels) {
        kept.from = pixels;
        kept.bitmap.Reset();
        const D2D1_BITMAP_PROPERTIES how = {{DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
        m_target->CreateBitmap({static_cast<UINT32>(pixels->w), static_cast<UINT32>(pixels->h)}, pixels->data.data(), pixels->w * 4, &how, &kept.bitmap);
    }
    if (!kept.bitmap) return;
    const D2D1_RECT_F p = px(r);
    const float w = p.right - p.left, h = p.bottom - p.top;
    const float zoom = std::max(w / pixels->w, h / pixels->h);   // cover: the longer side is cut, evenly
    Com<ID2D1BitmapBrush> made;
    D2D1_MATRIX_3X2_F place = D2D1::Matrix3x2F::Scale(zoom, zoom) *
                              D2D1::Matrix3x2F::Translation(p.left + (w - pixels->w * zoom) / 2, p.top + (h - pixels->h * zoom) / 2);
    const bool exact = std::abs(w - pixels->w) < 0.5f && std::abs(h - pixels->h) < 0.5f;   // pictures are made to measure: no need to blend
    const auto how = D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, exact ? D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR : D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    if (FAILED(m_target->CreateBitmapBrush(kept.bitmap.Get(), how, D2D1::BrushProperties(1, place), &made))) return;
    if (radius <= 0) m_target->FillRectangle(p, made.Get());
    else m_target->FillRoundedRectangle({p, radius * m_scale, radius * m_scale}, made.Get());
}

void Canvas::clip(const Rect& r) { m_target->PushAxisAlignedClip(px(r), D2D1_ANTIALIAS_MODE_ALIASED); }
void Canvas::unclip() { m_target->PopAxisAlignedClip(); }
}  // namespace ms::ui
