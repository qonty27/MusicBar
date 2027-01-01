// See ui_canvas.h.
#include "ui_theme.h"
#include "text_mask.h"
#include "text_limits.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace kui {

namespace {
float Clamp(float v, float a, float b) {
    return v < a ? a : v > b ? b : v;
}
} // namespace

Col Mix(Col a, Col b, float t) {
    t = Clamp(t, 0, 1);
    Col out = 0;
    for (int s = 0; s < 32; s += 8) {
        const float x = (float)((a >> s) & 255), y = (float)((b >> s) & 255);
        out |= (Col)(x + (y - x) * t + 0.5f) << s;
    }
    return out;
}

bool MotionOff() {
    BOOL on = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
    return !on;
}

// ---- icons ----

const char* IconPath(const char* name) {
    static const struct {
        const char* n;
        const char* d;
    } k[] = {
        {"keyboard",
         "M4.5 6h15a2.5 2.5 0 0 1 2.5 2.5v7a2.5 2.5 0 0 1-2.5 2.5h-15a2.5 2.5 0 0 1-2.5-2.5v-7a2.5 2.5 0 0 1 2.5-2.5z"
         "M6 10h.01M10 10h.01M14 10h.01M18 10h.01M7.5 14h9"},
        {"headset",
         "M4 14v-2a8 8 0 0 1 16 0v2M4.6 13h1.3a1.6 1.6 0 0 1 1.6 1.6v3.8a1.6 1.6 0 0 1-1.6 1.6h-1.3a1.6 1.6 0 0 1-1.6-1.6v-3.8"
         "a1.6 1.6 0 0 1 1.6-1.6zM18.1 13h1.3a1.6 1.6 0 0 1 1.6 1.6v3.8a1.6 1.6 0 0 1-1.6 1.6h-1.3a1.6 1.6 0 0 1-1.6-1.6v-3.8a1.6 1.6 0 0 1 1.6-1.6z"},
        {"volume", "M4 9.5h3.5L12 5.5v13l-4.5-4H4zM15.5 9.2a4 4 0 0 1 0 5.6M18.2 6.8a7.6 7.6 0 0 1 0 10.4"},
        {"volumeoff", "M4 9.5h3.5L12 5.5v13l-4.5-4H4zM16 9.5l5 5M21 9.5l-5 5"},
        {"device",
         "M7 5h10a3 3 0 0 1 3 3v8a3 3 0 0 1-3 3h-10a3 3 0 0 1-3-3v-8a3 3 0 0 1 3-3zM10 10a2 2 0 1 1 2.6 1.9c-.4.2-.6.5-.6 1M12 15.5h.01"},
        {"check", "M5 12.5l4.5 4.5L19 7.5"},
        {"next", "M9 5l7 7-7 7"},
        {"down", "M6 9l6 6 6-6"},
        {"refresh", "M20 11a8 8 0 1 0-2.3 5.7M20 4v7h-7"},
        {"playlist", "M3 5H15M3 11H12M3 17H9M18 18V7L22 6M18 18a3 3 0 1 1-6 0a3 3 0 1 1 6 0Z"},
        {"power", "M12 2V12M6 5a9 9 0 1 0 12 0"},
        {"moon", "M20 14.5A8 8 0 0 1 9.5 4a8 8 0 1 0 10.5 10.5Z"},
        {"settings",
         "M19.7 10.1L22.3 10.4L22.3 13.6L19.7 13.9L18.8 16.1L20.4 18.1L18.1 20.4L16.1 18.8L13.9 19.7L13.6 22.3L10.4 22.3L10.1 19.7L7.9 18.8L5.9 20.4L3.6 18.1L5.2 16.1L4.3 13.9L1.7 13.6L1.7 10.4L4.3 10.1L5.2 7.9L3.6 5.9L5.9 3.6L7.9 5.2L10.1 4.3L10.4 1.7L13.6 1.7L13.9 4.3L16.1 5.2L18.1 3.6L20.4 5.9L18.8 7.9z"
         "M15.5 12a3.5 3.5 0 1 0-7 0 3.5 3.5 0 1 0 7 0"},
        {"sliders",
         "M4 7h9M19 7h1M4 17h1M11 17h9M13.5 7a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0-5 0zM5.5 17a2.5 2.5 0 1 0 5 0a2.5 2.5 0 1 0-5 0z"},
        {"bar",
         "M5.5 5h13a2.5 2.5 0 0 1 2.5 2.5v9a2.5 2.5 0 0 1-2.5 2.5h-13a2.5 2.5 0 0 1-2.5-2.5v-9a2.5 2.5 0 0 1 2.5-2.5zM3 15h18M7 17h.01M11 17h.01"},
        {"look", "M3.5 12a8.5 8.5 0 1 0 17 0a8.5 8.5 0 1 0-17 0zM12 3.5v17M12 8h7.5M12 12h8.5M12 16h7.5"},
        {"heart", "M12 20l-7.3-7.2a4.7 4.7 0 0 1 6.6-6.7l.7.7.7-.7a4.7 4.7 0 0 1 6.6 6.7z"},
    };

    for (const auto& i : k)
        if (!std::strcmp(i.n, name))
            return i.d;
    return nullptr;
}

// ---- paths ----

Xf Xf::Then(const Xf& o) const {
    return {a * o.a + b * o.c, a * o.b + b * o.d,       c * o.a + d * o.c,
            c * o.b + d * o.d, e * o.a + f * o.c + o.e, e * o.b + f * o.d + o.f};
}

Xf Xf::Turn(float degrees) {
    const float r = degrees * 0.01745329f, s = std::sin(r), q = std::cos(r);
    return {q, s, -s, q, 0, 0};
}

namespace {

using Pt = POINTFLOAT;
using Polys = std::vector<std::vector<Pt>>;

// An SVG path's subpaths as points, placed by `m`. `closed[i]`: it ended with z.
void Flatten(const char* s, const Xf& m, Polys& out, std::vector<bool>& closed) {
    const float grow = std::sqrt(std::fabs(m.a * m.d - m.b * m.c));
    auto put = [&](float x, float y) {
        out.back().push_back({x * m.a + y * m.c + m.e, x * m.b + y * m.d + m.f});
    };
    auto steps = [&](float length) { return (int)Clamp(length * grow / 1.6f, 3, 48); };
    auto isNum = [](char c) { return (c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.'; };
    auto skip = [&] {
        while (*s == ' ' || *s == ',' || *s == '\n')
            ++s;
    };
    auto flag = [&] { // an arc's flags may be written together: "a5 5 0 015 5"
        skip();
        return *s ? *s++ == '1' : false;
    };
    auto num = [&]() -> float {
        skip();
        char* end = nullptr;
        const float v = std::strtof(s, &end);
        if (end == s)
            return 0;
        s = end;
        return v;
    };
    float x = 0, y = 0, sx = 0, sy = 0;
    char c = 0;
    while (true) {
        skip();
        if (!*s)
            break;
        if (!isNum(*s))
            c = *s++;
        else if (!c || c == 'z' || c == 'Z')
            break;
        const bool rel = c >= 'a';
        const float bx = rel ? x : 0, by = rel ? y : 0;
        switch (c) {
        case 'M':
        case 'm':
            x = bx + num(), y = by + num(), sx = x, sy = y;
            out.emplace_back(), closed.push_back(false);
            put(x, y);
            c = rel ? 'l' : 'L';
            continue;
        case 'z':
        case 'Z':
            if (!closed.empty())
                closed.back() = true;
            x = sx, y = sy;
            continue;
        default:
            break;
        }
        if (out.empty())
            return;
        if (closed.back())
            out.emplace_back(), closed.push_back(false), put(x, y);
        switch (c) {
        case 'L':
        case 'l':
            x = bx + num(), y = by + num(), put(x, y);
            break;
        case 'H':
        case 'h':
            x = bx + num(), put(x, y);
            break;
        case 'V':
        case 'v':
            y = by + num(), put(x, y);
            break;
        case 'C':
        case 'c':
        case 'Q':
        case 'q': {
            float p[6];
            const bool cubic = c == 'C' || c == 'c';
            for (int i = 0; i < (cubic ? 6 : 4); ++i)
                p[i] = num() + (i & 1 ? by : bx);
            if (!cubic) {
                const float qx = p[0], qy = p[1], ex = p[2], ey = p[3];
                p[0] = x + (qx - x) * 2 / 3, p[1] = y + (qy - y) * 2 / 3, p[2] = ex + (qx - ex) * 2 / 3,
                p[3] = ey + (qy - ey) * 2 / 3, p[4] = ex, p[5] = ey;
            }
            const int n = steps(std::hypot(p[0] - x, p[1] - y) + std::hypot(p[2] - p[0], p[3] - p[1]) +
                                std::hypot(p[4] - p[2], p[5] - p[3]));
            for (int i = 1; i <= n; ++i) {
                const float t = i / (float)n, u = 1 - t, a0 = u * u * u, a1 = 3 * u * u * t,
                            a2 = 3 * u * t * t, a3 = t * t * t;
                put(a0 * x + a1 * p[0] + a2 * p[2] + a3 * p[4], a0 * y + a1 * p[1] + a2 * p[3] + a3 * p[5]);
            }
            x = p[4], y = p[5];
            break;
        }
        case 'A':
        case 'a': {
            float rx = std::fabs(num()), ry = std::fabs(num());
            num(); // x-axis-rotation: not used by any of the design's paths
            const bool large = flag(), sweep = flag();
            const float ex = bx + num(), ey = by + num();
            const float dx = (x - ex) / 2, dy = (y - ey) / 2;
            if (rx < 1e-4f || ry < 1e-4f || (dx == 0 && dy == 0)) {
                put(x = ex, y = ey);
                break;
            }
            const float l = dx * dx / (rx * rx) + dy * dy / (ry * ry);
            if (l > 1)
                rx *= std::sqrt(l), ry *= std::sqrt(l);
            const float q = rx * rx * dy * dy + ry * ry * dx * dx;
            float f = std::sqrt(std::max(0.0f, (rx * rx * ry * ry - q) / q));
            if (large == sweep)
                f = -f;
            const float cx0 = f * rx * dy / ry, cy0 = -f * ry * dx / rx, cx = cx0 + (x + ex) / 2,
                        cy = cy0 + (y + ey) / 2;
            const float a0 = std::atan2((dy - cy0) / ry, (dx - cx0) / rx);
            float da = std::atan2((-dy - cy0) / ry, (-dx - cx0) / rx) - a0;
            if (sweep && da < 0)
                da += 6.2831853f;
            if (!sweep && da > 0)
                da -= 6.2831853f;
            const int n = steps(std::fabs(da) * std::max(rx, ry) * 1.5f);
            for (int i = 1; i < n; ++i)
                put(cx + rx * std::cos(a0 + da * i / n), cy + ry * std::sin(a0 + da * i / n));
            put(x = ex, y = ey);
            break;
        }
        default:
            return;
        }
    }
}

void AddDisc(Polys& out, float cx, float cy, float r) {
    const int n = (int)Clamp(r * 4, 8, 40);
    std::vector<Pt> p(n);
    for (int i = 0; i < n; ++i)
        p[i] = {cx + r * std::cos(i * 6.2831853f / n), cy + r * std::sin(i * 6.2831853f / n)};
    out.push_back(std::move(p));
}

// A line of width 2r with round joins and ends, as overlapping polygons that all turn the same way.
void Outline(const std::vector<Pt>& p, bool closed, float r, Polys& out) {
    const size_t n = p.size();
    for (size_t i = 0; i < n; ++i) {
        AddDisc(out, p[i].x, p[i].y, r);
        if (i + 1 == n && !closed)
            break;
        const Pt &a = p[i], &b = p[(i + 1) % n];
        const float dx = b.x - a.x, dy = b.y - a.y, len = std::hypot(dx, dy);
        if (len < 1e-4f)
            continue;
        const float nx = -dy / len * r, ny = dx / len * r;
        out.push_back(
            {{a.x - nx, a.y - ny}, {b.x - nx, b.y - ny}, {b.x + nx, b.y + ny}, {a.x + nx, a.y + ny}});
    }
}

// Coverage of `polys` (non-zero winding) in the box (x0, y0, w, h): 4 lines a pixel, exact across.
void Raster(const Polys& polys, int x0, int y0, int w, int h, std::vector<unsigned char>& out) {
    constexpr int kSub = 4;

    struct Edge {
        float x, y0, y1, slope;
        int dir;
    };

    static std::vector<Edge> edges;
    static std::vector<std::pair<float, int>> hits;
    static std::vector<float> row;
    edges.clear();
    for (const auto& p : polys)
        for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
            Pt a = p[j], b = p[i];
            if (a.y == b.y)
                continue;
            const int dir = a.y < b.y ? 1 : -1;
            if (dir < 0)
                std::swap(a, b);
            edges.push_back({a.x, a.y, b.y, (b.x - a.x) / (b.y - a.y), dir});
        }
    std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.y0 < b.y0; });
    out.assign((size_t)w * h, 0);
    row.resize(w);
    for (int y = 0; y < h; ++y) {
        std::fill(row.begin(), row.end(), 0.0f);
        bool any = false;
        for (int s = 0; s < kSub; ++s) {
            const float sy = y0 + y + (s + 0.5f) / kSub;
            hits.clear();
            for (const Edge& e : edges) {
                if (e.y0 > sy)
                    break;
                if (e.y1 > sy)
                    hits.push_back({e.x + (sy - e.y0) * e.slope - x0, e.dir});
            }
            if (hits.size() < 2)
                continue;
            std::sort(hits.begin(), hits.end(),
                      [](const auto& a, const auto& b) { return a.first < b.first; });
            int wind = 0;
            for (size_t i = 0; i + 1 < hits.size(); ++i) {
                wind += hits[i].second;
                if (!wind)
                    continue;
                const float l = Clamp(hits[i].first, 0, (float)w), r = Clamp(hits[i + 1].first, 0, (float)w);
                if (r <= l)
                    continue;
                any = true;
                const int a = (int)l, b = std::min(w - 1, (int)r);
                if (a == b)
                    row[a] += r - l;
                else {
                    row[a] += a + 1 - l;
                    for (int x = a + 1; x < b; ++x)
                        row[x] += 1;
                    row[b] += r - b;
                }
            }
        }
        if (any)
            for (int x = 0; x < w; ++x)
                out[(size_t)y * w + x] = (unsigned char)(Clamp(row[x] / kSub, 0, 1) * 255 + 0.5f);
    }
}

// ---- fonts and text ----

struct FontKey {
    int px, weight;
    Face display;
    HFONT font;
};

std::vector<FontKey> g_fonts;
HDC g_textDc;
HBITMAP g_textBmp;
HGDIOBJ g_textOld;
std::uint32_t* g_textPx;
int g_textW, g_textH;

// GDI knows the half-bold cut only as a family of its own.
const wchar_t* FaceName(bool display, bool semi) {
    static const wchar_t* found[4] = {};
    const int at = display * 2 + semi;
    if (!found[at]) {
        static const wchar_t* const want[] = {L"Segoe UI Variable Text", L"Segoe UI Variable Text Semibold",
                                              L"Segoe UI Variable Display",
                                              L"Segoe UI Variable Display Semib"}; // as cut by GDI
        HDC dc = CreateCompatibleDC(nullptr);
        HFONT f = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, want[at]);
        HGDIOBJ old = SelectObject(dc, f);
        wchar_t got[LF_FACESIZE] = {};
        GetTextFaceW(dc, LF_FACESIZE, got);
        SelectObject(dc, old);
        DeleteObject(f);
        DeleteDC(dc);
        found[at] = _wcsicmp(got, want[at]) ? (semi ? L"Segoe UI Semibold" : L"Segoe UI") : want[at];
    }
    return found[at];
}

HFONT Font(int px, int weight, Face display) {
    static bool missingStudio = false;
    if (display == Studio && missingStudio)
        display = Body;
    for (const FontKey& f : g_fonts)
        if (f.px == px && f.weight == weight && f.display == display)
            return f.font;
    const bool semi = weight == 600 && display != Studio;
    HFONT f = CreateFontW(-px, 0, 0, 0, semi ? FW_NORMAL : weight, 0, 0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
                          display == Studio ? theme::typeface : FaceName(display == Display, semi));
    if (display == Studio) {
        HDC check = CreateCompatibleDC(nullptr);
        auto old = SelectObject(check, f);
        wchar_t name[LF_FACESIZE]{};
        GetTextFaceW(check, LF_FACESIZE, name);
        SelectObject(check, old);
        DeleteDC(check);
        if (_wcsicmp(name, theme::typeface) != 0) {
            DeleteObject(f);
            missingStudio = true;
            return Font(px, weight, Body);
        }
    }
    g_fonts.push_back({px, weight, display, f});
    return f;
}

HDC TextDc(int w, int h) {
    if (!g_textDc) {
        g_textDc = CreateCompatibleDC(nullptr);
        SetBkMode(g_textDc, TRANSPARENT);
        SetTextColor(g_textDc, RGB(255, 255, 255));
        SetGraphicsMode(g_textDc, GM_ADVANCED);
    }
    if (w > g_textW || h > g_textH) {
        w = (std::max(w, g_textW) + 63) & ~63, h = (std::max(h, g_textH) + 15) & ~15;
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        void* bits = nullptr;
        HBITMAP b = CreateDIBSection(g_textDc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!b)
            return g_textDc;
        HGDIOBJ old = SelectObject(g_textDc, b);
        if (g_textBmp)
            DeleteObject(g_textBmp);
        else
            g_textOld = old;
        g_textBmp = b, g_textPx = static_cast<std::uint32_t*>(bits), g_textW = w, g_textH = h;
    }
    return g_textDc;
}

Face Resolve(Face f, float size) {
    return f == Auto ? (size >= 17 ? Studio : Body) : f;
}

// Icons are asked for again and again at a few sizes: their coverage is kept.
struct IconMask {
    const char* path;
    int size, stroke;
    std::vector<unsigned char> mask;
};

std::vector<std::unique_ptr<IconMask>> g_icons;

} // namespace

namespace {
// Extra horizontal samples preserve spacing, vertical samples smooth
// small curves and diagonals without blurring the surrounding controls.
constexpr int kWide = 4, kTall = 2;

struct Ink {
    int w = 0, h = 0, pad = 0, ascent = 0; // real px; the text starts `pad` from the left
    float width = 0;
    std::vector<unsigned char> a;
};

void ScaleInk(HDC dc, bool on) {
    const XFORM m{on ? (FLOAT)kWide : 1.0f, 0, 0, on ? (FLOAT)kTall : 1.0f, 0, 0};
    SetWorldTransform(dc, &m);
}

Ink DrawInk(const std::wstring& s, int fpx, int weight, Face display, int border, float tracking) {
    Ink o;
    if (s.size() > 4096 || fpx > 512 || border > 128)
        return o;
    HFONT font = Font(fpx, weight, display);
    o.width = TextWidth(s, (float)fpx, weight, display) + tracking * s.size();
    o.pad = border + fpx / 4 + 1;
    o.w = (int)std::ceil(o.width) + 2 * o.pad;
    if (o.w < 1 || o.w > 32768)
        return {};
    HDC dc = TextDc(o.w * kWide, (fpx * 2 + 2 * border + 8) * kTall);
    if (!g_textPx || g_textW < o.w * kWide)
        return {};
    SelectObject(dc, font);
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    o.h = std::min<int>(g_textH / kTall, tm.tmHeight + 2 * border);
    o.ascent = border + tm.tmAscent;
    const int span = std::min(g_textW, o.w * kWide);
    GdiFlush();
    for (int y = 0; y < o.h * kTall; ++y)
        std::memset(g_textPx + (size_t)y * g_textW, 0, (size_t)span * 4);
    ScaleInk(dc, true);
    if (tracking == 0)
        TextOutW(dc, o.pad, border, s.c_str(), (int)s.size());
    else {
        ScaleInk(dc, false);
        for (size_t i = 0; i < s.size();) {
            const float x =
                o.pad + (i ? TextWidth(s.substr(0, i), (float)fpx, weight, display) : 0) + tracking * i;
            SelectObject(dc, font);
            const XFORM m{(FLOAT)kWide, 0, 0, (FLOAT)kTall, x * kWide, 0};
            SetWorldTransform(dc, &m);
            const size_t end = mb::utf16::next(s, i);
            TextOutW(dc, 0, border, &s[i], int(end - i));
            i = end;
        }
    }
    ScaleInk(dc, false);
    GdiFlush();
    o.a.assign((size_t)o.w * o.h, 0);
    for (int y = 0; y < o.h; ++y)
        for (int x = 0; x < o.w && (x + 1) * kWide <= span; ++x) {
            const auto* p = g_textPx + (size_t)y * kTall * g_textW + (size_t)x * kWide;
            o.a[(size_t)y * o.w + x] = coverage<kWide, kTall>(p, g_textW);
        }
    return o;
}
} // namespace

float TextWidth(const std::wstring& s, float px, int weight, Face face) {
    const int size = std::max(1, (int)(px + 0.5f)), big = size < 40 ? 8 : 2; // measured large: no rounding
    HDC dc = TextDc(1, 1);
    SelectObject(dc, Font(size * big, weight, Resolve(face, px)));
    SIZE z{};
    GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &z);
    float w = z.cx / (float)big;
    // Chinese, Japanese and Korean letters come from another font, which Windows draws wider at small sizes.
    if (std::any_of(s.begin(), s.end(), [](wchar_t ch) { return ch >= 0x2E80; })) {
        SelectObject(dc, Font(size, weight, Resolve(face, px)));
        GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &z);
        w = std::max(w, (float)z.cx);
    }
    return w;
}

void Trim() {
    if (g_textDc) {
        SelectObject(g_textDc, GetStockObject(SYSTEM_FONT));
        if (g_textBmp)
            SelectObject(g_textDc, g_textOld), DeleteObject(g_textBmp);
        DeleteDC(g_textDc);
        g_textDc = nullptr, g_textBmp = nullptr, g_textPx = nullptr, g_textW = g_textH = 0;
    }
    for (FontKey& f : g_fonts)
        DeleteObject(f.font);
    g_fonts.clear();
    g_icons.clear();
}

// ---- the canvas ----

Canvas::Canvas(int width, int height, float scale) : w(std::max(1, width)), h(std::max(1, height)), k(scale) {
    if (g_fonts.size() > 64)
        Trim(); // many scales in one session
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    dc = CreateCompatibleDC(nullptr);
    bmp_ = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, reinterpret_cast<void**>(&px), nullptr, 0);
    old_ = SelectObject(dc, bmp_);
    clip_ = {0, 0, px ? w : 0, px ? h : 0};
}

Canvas::~Canvas() {
    SelectObject(dc, old_);
    if (bmp_)
        DeleteObject(bmp_);
    DeleteDC(dc);
}

void Canvas::Clear(Col c) {
    if (!px)
        return;
    const std::uint32_t a = c >> 24;
    const std::uint32_t v = (a << 24) | (((c >> 16) & 255) * a / 255 << 16) |
                            (((c >> 8) & 255) * a / 255 << 8) | ((c & 255) * a / 255);
    std::fill(px, px + (size_t)w * h, v);
}

void Canvas::Clip(float x, float y, float cw, float ch) {
    if (mirror > 0)
        x = mirror - x - cw;
    clip_ = {std::max(0, P(x)), std::max(0, P(y)), std::min(w, P(x + cw)), std::min(h, P(y + ch))};
    if (!px)
        clip_ = {};
}

void Canvas::Unclip() {
    clip_ = {0, 0, px ? w : 0, px ? h : 0};
}

namespace {
inline void Over(std::uint32_t& d, Col c, std::uint32_t a) { // a: 0..255, the colour's alpha already in it
    if (a >= 255) {
        d = c | 0xFF000000u;
        return;
    }
    const std::uint32_t q = 255 - a;
    auto ch = [&](int s) { return ((((c >> s) & 255) * a + ((d >> s) & 255) * q + 127) / 255) << s; };
    d = ch(0) | ch(8) | ch(16) | (((255 * a + (d >> 24) * q + 127) / 255) << 24);
}
} // namespace

void Canvas::Cover(int x, int y, int cw, int ch, const std::vector<unsigned char>& mask, Col c) {
    const std::uint32_t a = c >> 24;
    for (int yy = std::max<int>(0, clip_.top - y); yy < ch && y + yy < clip_.bottom; ++yy)
        for (int xx = std::max<int>(0, clip_.left - x); xx < cw && x + xx < clip_.right; ++xx)
            if (const std::uint32_t m = mask[(size_t)yy * cw + xx])
                Over(px[(size_t)(y + yy) * w + x + xx], c, m * a / 255);
}

void Canvas::Box(float x, float y, float bw, float bh, float r, Col c) {
    if (!(c >> 24) || bw <= 0 || bh <= 0)
        return;
    if (mirror > 0)
        x = mirror - x - bw;
    // whole pixels, as a browser places boxes; never thinner than one
    const int l = P(x), t = P(y), rr = std::max(l + 1, P(x + bw)), b = std::max(t + 1, P(y + bh));
    const float rad = std::min(r * k, std::min(rr - l, b - t) / 2.0f);
    const std::uint32_t a = c >> 24;
    for (int yy = std::max<int>(t, clip_.top); yy < std::min<int>(b, clip_.bottom); ++yy) {
        const float dy = std::max(0.0f, std::max(t + rad - yy - 0.5f, yy + 0.5f - (b - rad)));
        std::uint32_t* row = px + (size_t)yy * w;
        for (int xx = std::max<int>(l, clip_.left); xx < std::min<int>(rr, clip_.right); ++xx) {
            const float dx = std::max(0.0f, std::max(l + rad - xx - 0.5f, xx + 0.5f - (rr - rad)));
            if (dx <= 0 || dy <= 0) {
                Over(row[xx], c, a);
                continue;
            }
            const float cov = rad - std::sqrt(dx * dx + dy * dy) + 0.5f;
            if (cov > 0)
                Over(row[xx], c, cov >= 1 ? a : (std::uint32_t)(a * cov));
        }
    }
}

namespace {
// Distance outside (+) or inside (-) a rounded box.
float Dist(float x, float y, float l, float t, float r, float b, float rad) {
    const float cx = (l + r) / 2, cy = (t + b) / 2, qx = std::fabs(x - cx) - (r - l) / 2 + rad,
                qy = std::fabs(y - cy) - (b - t) / 2 + rad;
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - rad;
}
} // namespace

void Canvas::Ring(float x, float y, float bw, float bh, float r, float t, Col c) {
    if (mirror > 0)
        x = mirror - x - bw;
    const int l = P(x), tp = P(y), rr = P(x + bw), b = P(y + bh);
    const float th = std::max(1.0f, (float)P(t)), rad = std::min(r * k, std::min(rr - l, b - tp) / 2.0f);
    for (int yy = std::max<int>(tp, clip_.top); yy < std::min<int>(b, clip_.bottom); ++yy)
        for (int xx = std::max<int>(l, clip_.left); xx < std::min<int>(rr, clip_.right); ++xx) {
            const float d = Dist(xx + 0.5f, yy + 0.5f, (float)l, (float)tp, (float)rr, (float)b, rad);
            const float cov = Clamp(0.5f - d, 0, 1) - Clamp(0.5f - d - th, 0, 1);
            if (cov > 0)
                Over(px[(size_t)yy * w + xx], c, (std::uint32_t)((c >> 24) * cov));
        }
}

void Canvas::Shadow(float x, float y, float bw, float bh, float r, float blur, float dy, Col c) {
    if (mirror > 0)
        x = mirror - x - bw;
    const float l = x * k, t = (y + dy) * k, rr = (x + bw) * k, b = (y + bh + dy) * k,
                s = std::max(1.0f, blur * k), rad = r * k;
    for (int yy = std::max<int>((int)(t - s), clip_.top); yy < std::min<int>((int)(b + s) + 1, clip_.bottom);
         ++yy)
        for (int xx = std::max<int>((int)(l - s), clip_.left);
             xx < std::min<int>((int)(rr + s) + 1, clip_.right); ++xx) {
            const float u = Clamp(0.5f - Dist(xx + 0.5f, yy + 0.5f, l, t, rr, b, rad) / (2 * s), 0, 1),
                        cov = u * u * (3 - 2 * u);
            if (cov > 0.004f)
                Over(px[(size_t)yy * w + xx], c, (std::uint32_t)((c >> 24) * cov));
        }
}

void Canvas::Card(float x, float y, float bw, float bh, float r, const Tok& t, Col fill, bool floating) {
    const float one = 1 / k;
    {
        if (floating)
            Shadow(x, y, bw, bh, r, 24, 12, t.dark ? XA(0, 0.5f) : XA(0, 0.13f));
        else if (!t.dark)
            Shadow(x, y, bw, bh, r, 5, 1.5f, XA(0, 0.05f));
        Box(x - one, y - one, bw + 2 * one, bh + 2 * one, r + one, XA(0, t.dark ? 0.5f : 0.06f));
    }
    Box(x, y, bw, bh, r, fill);
    if (t.dark) { // light along the top edge
        const float half = std::min(r, bh / 2);
        const RECT was = clip_;
        clip_.bottom = std::min<LONG>(clip_.bottom, P(y + half));
        const float m = mirror, X0 = m > 0 ? m - x - bw : x;
        const int l = P(X0), tp = P(y), rr = P(X0 + bw), b = P(y + bh);
        for (int yy = std::max<int>(tp, clip_.top); yy < clip_.bottom; ++yy)
            for (int xx = std::max<int>(l, clip_.left); xx < std::min<int>(rr, clip_.right); ++xx) {
                const float in = Clamp(0.5f - Dist(xx + 0.5f, yy + 0.5f, (float)l, (float)tp, (float)rr,
                                                   (float)b, r * k),
                                       0, 1),
                            low = Clamp(0.5f - Dist(xx + 0.5f, yy - 0.5f, (float)l, (float)tp, (float)rr,
                                                    (float)b, r * k),
                                        0, 1);
                if (in > low)
                    Over(px[(size_t)yy * w + xx], 0xFFFFFFFFu, (std::uint32_t)(255 * 0.06f * (in - low)));
            }
        clip_ = was;
    }
}

void Canvas::Shape(const Polys& polys, Col c) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const auto& p : polys)
        for (const Pt& q : p)
            x0 = std::min(x0, q.x), x1 = std::max(x1, q.x), y0 = std::min(y0, q.y), y1 = std::max(y1, q.y);
    const int l = std::max<int>(clip_.left, (int)std::floor(x0)),
              t = std::max<int>(clip_.top, (int)std::floor(y0)),
              r = std::min<int>(clip_.right, (int)std::ceil(x1) + 1),
              b = std::min<int>(clip_.bottom, (int)std::ceil(y1) + 1);
    if (r <= l || b <= t)
        return;
    static std::vector<unsigned char> mask;
    Raster(polys, l, t, r - l, b - t, mask);
    Cover(l, t, r - l, b - t, mask, c);
}

void Canvas::Disc(float cx, float cy, float r, Col c) {
    if (mirror > 0)
        cx = mirror - cx;
    Polys p;
    AddDisc(p, cx * k, cy * k, r * k);
    Shape(p, c);
}

void Canvas::Line(float x0, float y0, float x1, float y1, float t, Col c) {
    Polyline({{x0, y0}, {x1, y1}}, t, c);
}

void Canvas::Polyline(const std::vector<Pt>& p, float t, Col c) {
    if (p.empty())
        return;
    std::vector<Pt> q = p;
    for (Pt& v : q)
        v = {(mirror > 0 ? mirror - v.x : v.x) * k, v.y * k};
    Polys out;
    Outline(q, false, t * k / 2, out);
    Shape(out, c);
}

void Canvas::Path(const char* d, const Xf& m, Col c, float stroke) {
    Polys polys, out;
    std::vector<bool> closed;
    const Xf at = m.Then(Xf::Scale(k, k));
    Flatten(d, at, polys, closed);
    if (stroke <= 0) {
        Shape(polys, c);
        return;
    }
    const float r = stroke / 2 * std::sqrt(std::fabs(at.a * at.d - at.b * at.c));
    for (size_t i = 0; i < polys.size(); ++i)
        Outline(polys[i], closed[i], r, out);
    Shape(out, c);
}

void Canvas::Icon(const char* name, float x, float y, float size, Col c, float stroke) {
    const char* d = IconPath(name);
    if (!d || !px)
        return;
    if (mirror > 0)
        x = mirror - x - size;
    const int s = std::max(1, P(size)), sw = (int)(stroke * 10 + 0.5f);
    IconMask* found = nullptr;
    for (const auto& i : g_icons)
        if (i->path == d && i->size == s && i->stroke == sw)
            found = i.get();
    if (!found) {
        if (g_icons.size() >= 96)
            g_icons.erase(g_icons.begin(), g_icons.begin() + 32);
        auto m = std::make_unique<IconMask>();
        m->path = d, m->size = s, m->stroke = sw;
        Polys polys, out;
        std::vector<bool> closed;
        Flatten(d, Xf::Scale(s / 24.0f, s / 24.0f), polys, closed);
        if (sw)
            for (size_t i = 0; i < polys.size(); ++i)
                Outline(polys[i], closed[i], stroke / 2 * s / 24.0f, out);
        Raster(sw ? out : polys, 0, 0, s, s, m->mask);
        found = m.get();
        g_icons.push_back(std::move(m));
    }
    Cover(P(x), P(y), s, s, found->mask, c);
}

void Canvas::Hicon(HICON icon, float x, float y, float size, float alpha) {
    if (!icon || !px)
        return;
    if (mirror > 0)
        x = mirror - x - size;
    const int s = std::max(1, P(size)), X0 = P(x), Y0 = P(y);
    Canvas tmp(s, s, 1); // DrawIconEx leaves the destination's alpha alone: draw it apart, then blend
    if (!tmp.px)
        return;
    tmp.Clear(0);
    DrawIconEx(tmp.dc, 0, 0, icon, s, s, 0, nullptr, DI_NORMAL);
    GdiFlush();
    for (int yy = 0; yy < s; ++yy)
        for (int xx = 0; xx < s; ++xx) {
            const std::uint32_t v = tmp.px[(size_t)yy * s + xx],
                                a = v >> 24; // premultiplied by DrawIconEx over nothing
            if (!a || X0 + xx < clip_.left || X0 + xx >= clip_.right || Y0 + yy < clip_.top ||
                Y0 + yy >= clip_.bottom)
                continue;
            auto un = [&](int sh) { return std::min<std::uint32_t>(255, ((v >> sh) & 255) * 255 / a) << sh; };
            Over(px[(size_t)(Y0 + yy) * w + X0 + xx], un(0) | un(8) | un(16), (std::uint32_t)(a * alpha));
        }
}

float Canvas::Width(const std::wstring& s, float size, int weight, Face face) const {
    return TextWidth(s, size * k, weight, Resolve(face, size)) / k;
}

float Canvas::Text(const std::wstring& text, float x, float y, float bw, float bh, float size, int weight,
                   Col c, Align al, Face face) {
    if (text.empty())
        return 0;
    const int fpx = std::max(1, P(size));
    const Face display = Resolve(face, size);
    std::wstring s = mb::utf16::capped(text, 1024);
    float tw = TextWidth(s, (float)fpx, weight, display);
    const float room = bw * k;
    if (bw > 0 && tw > room + 1) {
        s = mb::utf16::ellipsis(s, [&](const std::wstring& candidate) {
            return TextWidth(candidate, (float)fpx, weight, display) <= room;
        });
        tw = TextWidth(s, (float)fpx, weight, display);
    }
    if (mirror > 0) {
        x = mirror - x - (bw > 0 ? bw : al == Left ? tw / k : 0);
        al = al == Left ? Right : al == Right ? Left : Center;
        if (bw <= 0)
            al = Left;
    }
    const Ink ink = DrawInk(s, fpx, weight, display, 0, 0);
    const float left = x * k + (al == Center ? (room - tw) / 2 : al == Right ? room - tw : 0);
    Cover((int)std::floor(left + 0.5f) - ink.pad, (int)std::floor(y * k + (bh * k - ink.h) / 2 + 0.5f), ink.w,
          ink.h, ink.a, c);
    return tw / k;
}

void Canvas::Stamp(const Canvas& from, float x, float y, float r, float alpha) {
    if (!px || !from.px)
        return;
    GdiFlush();
    const int X0 = mirror > 0 ? P(mirror - x) - from.w : P(x), Y0 = P(y);
    const float rad = std::min(r * k, std::min(from.w, from.h) / 2.0f);
    for (int yy = std::max<int>(0, clip_.top - Y0); yy < from.h && Y0 + yy < clip_.bottom; ++yy) {
        const float dy = std::max(0.0f, std::max(rad - yy - 0.5f, yy + 0.5f - (from.h - rad)));
        for (int xx = std::max<int>(0, clip_.left - X0); xx < from.w && X0 + xx < clip_.right; ++xx) {
            float cov = alpha;
            if (dy > 0) {
                const float dx = std::max(0.0f, std::max(rad - xx - 0.5f, xx + 0.5f - (from.w - rad)));
                if (dx > 0)
                    cov *= Clamp(rad - std::sqrt(dx * dx + dy * dy) + 0.5f, 0, 1);
            }
            if (cov <= 0)
                continue;
            const std::uint32_t v = from.px[(size_t)yy * from.w + xx], m = (std::uint32_t)(cov * 256);
            const std::uint32_t s =
                (((v & 0xFF00FF) * m >> 8) & 0xFF00FF) | (((v >> 8) & 0xFF00FF) * m & 0xFF00FF00);
            std::uint32_t& d = px[(size_t)(Y0 + yy) * w + X0 + xx];
            const std::uint32_t q = 256 - (s >> 24) - ((s >> 24) >> 7);
            d = s + ((((d & 0xFF00FF) * q >> 8) & 0xFF00FF) | (((d >> 8) & 0xFF00FF) * q & 0xFF00FF00));
        }
    }
}

float Canvas::Para(const std::wstring& s, float x, float y, float bw, float size, float lh, int weight, Col c,
                   Align al, int maxLines) {
    size_t at = 0;
    int lines = 0;
    while (at < s.size() && lines < maxLines) {
        size_t end = at, good = 0;
        const size_t nl = std::min(s.find(L'\n', at), s.size());
        if (at == nl || lines + 1 == maxLines)
            good = nl;             // the last line takes the rest, cut with an ellipsis
        while (!good && at < nl) { // word by word; languages without spaces break anywhere
            size_t next = end;
            while (next < nl && s[next] != L' ' && s[next] < 0x2E80)
                ++next;
            if (next == end && next < nl)
                next = mb::utf16::next(s, next);
            if (Width(s.substr(at, next - at), size, weight) > bw && end > at)
                good = end;
            else if (next >= nl)
                good = nl;
            else
                end = s[next] == L' ' ? next + 1 : next;
        }
        std::wstring line = s.substr(at, good - at);
        while (!line.empty() && line.back() == L' ')
            line.pop_back();
        if (c >> 24)
            Text(line, x, y + lines * lh, bw, lh, size, weight, c, al);
        ++lines;
        at = good;
        if (at < s.size() && s[at] == L'\n')
            ++at;
    }
    return lines * lh;
}

void Canvas::Blit(HDC to, int x, int y) const {
    GdiFlush();
    BitBlt(to, x, y, w, h, dc, 0, 0, SRCCOPY);
}

// ---- controls ----

void Switch(Canvas& c, float right, float cy, float on, const Tok& t) {
    const Col track = Mix(t.track, t.acc, on);
    const float x = right - 40, y = cy - 11, knob = x + 3 + 18 * on;
    c.Box(x, y, 40, 22, 11, track);
    c.Disc(knob + 8, y + 12, 8.3f, XA(0, 0.18f));
    c.Disc(knob + 8, y + 11, 8, Mix(t.fg, t.priFg, on));
}

} // namespace kui
