// Master Session - tiny software renderer for the VST3 editor.
// Draws into a 32-bit BGRA buffer (premultiplied-free, opaque target) with anti-aliased shapes from signed
// distance functions, and text through stb_truetype. All coordinates are logical; `scale` maps them to pixels
// (2 on Retina, the host's content scale on Windows).
#pragma once

#include <cstdint>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <array>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"
#include "ms_fonts.h"

namespace msg {

struct Col
{
    uint8_t r, g, b, a;
    constexpr Col(uint32_t argb = 0xff000000) : r((argb >> 16) & 255), g((argb >> 8) & 255), b(argb & 255), a(argb >> 24) {}
    constexpr Col(int R, int G, int B, int A) : r((uint8_t)R), g((uint8_t)G), b((uint8_t)B), a((uint8_t)A) {}
    bool operator==(const Col& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; }
    Col alpha(float f) const { return Col(r, g, b, (int)std::lround(a * std::min(1.0f, std::max(0.0f, f)))); }
    static Col mix(Col x, Col y, float t) { auto L = [t](int p, int q) { return (int)std::lround(p + (q - p) * t); };
        return Col(L(x.r, y.r), L(x.g, y.g), L(x.b, y.b), L(x.a, y.a)); }
};

enum class Font { Regular = 0, SemiBold, Bold, Light };
enum Align { Left = 0, Center = 1, Right = 2 };

class Fonts
{
public:
    static Fonts& get() { static Fonts f; return f; }
    stbtt_fontinfo info[4];
    struct Glyph { int w = 0, h = 0, xoff = 0, yoff = 0; float adv = 0; std::vector<uint8_t> px; };
    std::unordered_map<uint64_t, Glyph> cache;
    const Glyph& glyph(Font f, int codepoint, float px)
    {
        const uint64_t key = ((uint64_t)f << 48) | ((uint64_t)(uint32_t)std::lround(px * 4) << 21) | (uint64_t)(codepoint & 0x1fffff);
        auto it = cache.find(key);
        if (it != cache.end()) return it->second;
        Glyph g;
        stbtt_fontinfo& fi = info[(int)f];
        const float sc = stbtt_ScaleForPixelHeight(&fi, px);
        int adv, lsb; stbtt_GetCodepointHMetrics(&fi, codepoint, &adv, &lsb);
        g.adv = adv * sc;
        int x0, y0, x1, y1;
        stbtt_GetCodepointBitmapBox(&fi, codepoint, sc, sc, &x0, &y0, &x1, &y1);
        g.w = x1 - x0; g.h = y1 - y0; g.xoff = x0; g.yoff = y0;
        if (g.w > 0 && g.h > 0)
        {
            g.px.resize((size_t)(g.w * g.h));
            stbtt_MakeCodepointBitmap(&fi, g.px.data(), g.w, g.h, g.w, sc, sc, codepoint);
        }
        if (cache.size() > 6000) cache.clear();
        return cache.emplace(key, std::move(g)).first->second;
    }
    float ascent(Font f, float px) { int a, d, l; stbtt_GetFontVMetrics(&info[(int)f], &a, &d, &l); return a * stbtt_ScaleForPixelHeight(&info[(int)f], px); }
    float kern(Font f, int a, int b, float px) { return stbtt_GetCodepointKernAdvance(&info[(int)f], a, b) * stbtt_ScaleForPixelHeight(&info[(int)f], px); }
private:
    Fonts()
    {
        const unsigned char* d[4] = {kFontRegular, kFontSemiBold, kFontBold, kFontLight};
        for (int i = 0; i < 4; ++i) stbtt_InitFont(&info[i], d[i], stbtt_GetFontOffsetForIndex(d[i], 0));
    }
};

class Surface
{
public:
    int W = 0, H = 0;          // pixels
    float s = 1.0f;            // logical -> pixel scale
    std::vector<uint32_t> px;  // BGRA in memory (0xAARRGGBB as little-endian uint32)
    float clipX0 = 0, clipY0 = 0, clipX1 = 0, clipY1 = 0;
    float textScale = 1.0f;    // enlarges interface text (sizes up to 30); display type is left alone
    // small print grows most: 9-12 px labels by ~40%, larger readouts by textScale
    float ts(float size) const { return size > 30.f ? size : size <= 12.f ? size * (1.f + (textScale - 1.f) * 1.8f) : size * textScale; }

    void resize(int lw, int lh, float scale)
    {
        s = scale; W = (int)std::lround(lw * scale); H = (int)std::lround(lh * scale);
        px.assign((size_t)W * H, 0xff000000u);
        resetClip();
    }
    void resetClip() { clipX0 = 0; clipY0 = 0; clipX1 = (float)W; clipY1 = (float)H; }
    void clip(float x, float y, float w, float h) { clipX0 = std::max(0.f, x * s); clipY0 = std::max(0.f, y * s); clipX1 = std::min((float)W, (x + w) * s); clipY1 = std::min((float)H, (y + h) * s); }

    inline void blend(int x, int y, Col c, float cov)
    {
        if (cov <= 0.0f) return;
        const int a = (int)(c.a * std::min(1.0f, cov) + 0.5f);
        if (a <= 0) return;
        uint32_t& d = px[(size_t)y * W + x];
        if (a >= 255) { d = 0xff000000u | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b; return; }
        const int dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;
        const int r = dr + (((int)c.r - dr) * a + 127) / 255, g = dg + (((int)c.g - dg) * a + 127) / 255, b = db + (((int)c.b - db) * a + 127) / 255;
        d = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    }

    // ---- shape helpers: iterate pixels of a logical bbox, evaluate coverage from a distance function ----
    template <typename F> void shade(float x0, float y0, float x1, float y1, Col c, F dist)
    {
        int ix0 = std::max((int)std::floor(x0 * s) - 1, (int)clipX0), iy0 = std::max((int)std::floor(y0 * s) - 1, (int)clipY0);
        int ix1 = std::min((int)std::ceil(x1 * s) + 1, (int)clipX1), iy1 = std::min((int)std::ceil(y1 * s) + 1, (int)clipY1);
        for (int y = iy0; y < iy1; ++y)
            for (int x = ix0; x < ix1; ++x)
            {
                const float d = dist(x + 0.5f, y + 0.5f);        // pixel space distance (negative inside)
                blend(x, y, c, 0.5f - d);
            }
    }

    void fillRect(float x, float y, float w, float h, Col c)
    {
        const float X0 = x * s, Y0 = y * s, X1 = (x + w) * s, Y1 = (y + h) * s;
        const int ix0 = std::max((int)std::floor(X0), (int)clipX0), iy0 = std::max((int)std::floor(Y0), (int)clipY0);
        const int ix1 = std::min((int)std::ceil(X1), (int)clipX1), iy1 = std::min((int)std::ceil(Y1), (int)clipY1);
        if (ix0 >= ix1 || iy0 >= iy1 || c.a == 0) return;
        // fully covered interior: integer spans
        const int fx0 = std::max(ix0, (int)std::ceil(X0)), fx1 = std::min(ix1, (int)std::floor(X1));
        for (int yy = iy0; yy < iy1; ++yy)
        {
            const float cy = std::min(Y1, yy + 1.0f) - std::max(Y0, (float)yy);
            if (cy >= 0.999f && fx0 < fx1)
            {
                for (int xx = ix0; xx < fx0; ++xx) blend(xx, yy, c, std::min(X1, xx + 1.0f) - std::max(X0, (float)xx));
                span(yy, fx0, fx1, c);
                for (int xx = std::max(fx1, fx0); xx < ix1; ++xx) blend(xx, yy, c, std::min(X1, xx + 1.0f) - std::max(X0, (float)xx));
                continue;
            }
            for (int xx = ix0; xx < ix1; ++xx)
            {
                const float cx = std::min(X1, xx + 1.0f) - std::max(X0, (float)xx);
                blend(xx, yy, c, cx * cy);
            }
        }
    }
    // a horizontal run of full-coverage pixels
    inline void span(int y, int x0, int x1, Col c)
    {
        uint32_t* d = &px[(size_t)y * W];
        if (c.a == 255) { const uint32_t v = 0xff000000u | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b; std::fill(d + x0, d + x1, v); return; }
        const uint32_t a = c.a, ia = 255 - a;
        const uint32_t rb = ((uint32_t)c.r << 16 | c.b) * a, gg = (uint32_t)c.g * a;
        for (int x = x0; x < x1; ++x)
        {
            const uint32_t v = d[x];
            const uint32_t drb = ((v & 0xff00ffu) * ia + rb + 0x800080u) , dg = ((v & 0xff00u) >> 8) * ia + gg + 0x80u;
            d[x] = 0xff000000u | (((drb + ((drb >> 8) & 0xff00ffu)) >> 8) & 0xff00ffu) | ((((dg + (dg >> 8)) >> 8) & 0xffu) << 8);
        }
    }
    void vGradient(float x, float y, float w, float h, Col top, Col bot)
    {
        const int iy0 = std::max((int)(y * s), 0), iy1 = std::min((int)((y + h) * s), H);
        for (int yy = iy0; yy < iy1; ++yy)
        {
            const float t = (yy - y * s) / std::max(1.0f, h * s);
            const Col c = Col::mix(top, bot, t);
            fillRect(x, yy / s, w, 1.0f / s, c);
        }
    }
    void fillRound(float x, float y, float w, float h, float r, Col c)
    {
        r = std::min(r, std::min(w, h) / 2);
        // large rectangles: flat middle + bands with rectangle fills, distance function only in the corners
        const float rr = std::ceil(r * s + 1) / s;
        if (w * s > 24 && h * s > 24 && rr * 2 < std::min(w, h))
        {
            fillRect(x, y + rr, w, h - 2 * rr, c);
            fillRect(x + rr, y, w - 2 * rr, rr, c);
            fillRect(x + rr, y + h - rr, w - 2 * rr, rr, c);
            const float S = s, cx = (x + w / 2) * S, cy = (y + h / 2) * S, hx = w / 2 * S, hy = h / 2 * S, R = r * S;
            auto sdf = [=](float px_, float py_) {
                const float qx = std::fabs(px_ - cx) - hx + R, qy = std::fabs(py_ - cy) - hy + R;
                const float ox = std::max(qx, 0.f), oy = std::max(qy, 0.f);
                return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.f) - R; };
            const float sx0 = clipX0, sy0 = clipY0, sx1 = clipX1, sy1 = clipY1;
            const float bx[2] = {x, x + w - rr}, by[2] = {y, y + h - rr};
            for (float yy : by) for (float xx : bx)
            {
                // restrict to whole pixels of this corner box so neighbouring pieces never overlap
                clipX0 = std::max(sx0, std::round(xx * s)); clipX1 = std::min(sx1, std::round((xx + rr) * s));
                clipY0 = std::max(sy0, std::round(yy * s)); clipY1 = std::min(sy1, std::round((yy + rr) * s));
                shade(xx, yy, xx + rr, yy + rr, c, sdf);
            }
            clipX0 = sx0; clipY0 = sy0; clipX1 = sx1; clipY1 = sy1;
            return;
        }
        const float S = s, cx = (x + w / 2) * S, cy = (y + h / 2) * S, hx = w / 2 * S, hy = h / 2 * S, R = std::min(r * S, std::min(hx, hy));
        shade(x, y, x + w, y + h, c, [=](float px_, float py_) {
            const float qx = std::fabs(px_ - cx) - hx + R, qy = std::fabs(py_ - cy) - hy + R;
            const float ox = std::max(qx, 0.f), oy = std::max(qy, 0.f);
            return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.f) - R; });
    }
    void strokeRound(float x, float y, float w, float h, float r, float t, Col c)
    {
        const float S = s, cx = (x + w / 2) * S, cy = (y + h / 2) * S, hx = w / 2 * S, hy = h / 2 * S, R = std::min(r * S, std::min(hx, hy)), T = t * S * 0.5f;
        shade(x - t, y - t, x + w + t, y + h + t, c, [=](float px_, float py_) {
            const float qx = std::fabs(px_ - cx) - hx + R, qy = std::fabs(py_ - cy) - hy + R;
            const float ox = std::max(qx, 0.f), oy = std::max(qy, 0.f);
            const float d = std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.f) - R;
            return std::fabs(d) - T; });
    }
    void fillCircle(float cx, float cy, float r, Col c)
    {
        const float S = s, X = cx * S, Y = cy * S, R = r * S;
        shade(cx - r, cy - r, cx + r, cy + r, c, [=](float px_, float py_) { return std::hypot(px_ - X, py_ - Y) - R; });
    }
    void ring(float cx, float cy, float r, float t, Col c)
    {
        const float S = s, X = cx * S, Y = cy * S, R = r * S, T = t * S * 0.5f;
        shade(cx - r - t, cy - r - t, cx + r + t, cy + r + t, c, [=](float px_, float py_) { return std::fabs(std::hypot(px_ - X, py_ - Y) - R) - T; });
    }
    // Arc from angle a0 to a1 (radians, 0 = up, clockwise), round caps.
    void arc(float cx, float cy, float r, float t, float a0, float a1, Col c)
    {
        if (a1 < a0) std::swap(a0, a1);
        const float S = s, X = cx * S, Y = cy * S, R = r * S, T = t * S * 0.5f;
        const float e0x = X + R * std::sin(a0), e0y = Y - R * std::cos(a0), e1x = X + R * std::sin(a1), e1y = Y - R * std::cos(a1);
        const float mid = 0.5f * (a0 + a1), half = 0.5f * (a1 - a0);
        shade(cx - r - t, cy - r - t, cx + r + t, cy + r + t, c, [=](float px_, float py_) {
            const float dx = px_ - X, dy = py_ - Y;
            const float dr = std::fabs(std::sqrt(dx * dx + dy * dy) - R) - T;
            if (dr >= 0.5f) return dr;                 // off the ring: the caps lie on it, so they are no closer
            float ang = std::atan2(dx, -dy) - mid;
            while (ang > 3.14159265f) ang -= 6.2831853f;
            while (ang < -3.14159265f) ang += 6.2831853f;
            if (std::fabs(ang) <= half) return std::fabs(std::hypot(dx, dy) - R) - T;
            return std::min(std::hypot(px_ - e0x, py_ - e0y), std::hypot(px_ - e1x, py_ - e1y)) - T; });
    }
    void line(float x0, float y0, float x1, float y1, float t, Col c)
    {
        const float S = s, X0 = x0 * S, Y0 = y0 * S, X1 = x1 * S, Y1 = y1 * S, T = t * S * 0.5f;
        const float vx = X1 - X0, vy = Y1 - Y0, ll = std::max(1e-6f, vx * vx + vy * vy);
        shade(std::min(x0, x1) - t, std::min(y0, y1) - t, std::max(x0, x1) + t, std::max(y0, y1) + t, c, [=](float px_, float py_) {
            const float h = std::min(1.f, std::max(0.f, ((px_ - X0) * vx + (py_ - Y0) * vy) / ll));
            return std::hypot(px_ - X0 - vx * h, py_ - Y0 - vy * h) - T; });
    }
    void polyline(const std::vector<float>& xs, const std::vector<float>& ys, float t, Col c)
    {
        for (size_t i = 1; i < xs.size(); ++i) line(xs[i - 1], ys[i - 1], xs[i], ys[i], t, c);
    }
    // Fill between a curve y(x) (sampled at xs, increasing) and a baseline, column by column.
    void fillToBaseline(const std::vector<float>& xs, const std::vector<float>& ys, float base, Col c)
    {
        if (xs.size() < 2) return;
        const int ix0 = std::max((int)(xs.front() * s), (int)clipX0), ix1 = std::min((int)(xs.back() * s), (int)clipX1);
        size_t k = 0;
        for (int x = ix0; x < ix1; ++x)
        {
            const float lx = (x + 0.5f) / s;
            while (k + 2 < xs.size() && xs[k + 1] < lx) ++k;
            const float t = std::min(1.f, std::max(0.f, (lx - xs[k]) / std::max(1e-6f, xs[k + 1] - xs[k])));
            const float yv = (ys[k] + (ys[k + 1] - ys[k]) * t) * s, b = base * s;
            const float lo = std::min(yv, b), hi = std::max(yv, b);
            const int y0 = std::max((int)std::floor(lo), (int)clipY0), y1 = std::min((int)std::ceil(hi), (int)clipY1);
            for (int y = y0; y < y1; ++y)
            {
                const float cov = std::min(hi, y + 1.0f) - std::max(lo, (float)y);
                blend(x, y, c, cov);
            }
        }
    }

    // copy another surface's pixels to pixel position (px, py), clipped
    void blit(const Surface& src, int px, int py)
    {
        const int x0 = std::max(px, (int)clipX0), y0 = std::max(py, (int)clipY0);
        const int x1 = std::min(px + src.W, (int)clipX1), y1 = std::min(py + src.H, (int)clipY1);
        for (int y = y0; y < y1; ++y)
            std::memcpy(&px_at(x0, y), &src.px[(size_t)(y - py) * src.W + (x0 - px)], sizeof(uint32_t) * (size_t)std::max(0, x1 - x0));
    }
    uint32_t& px_at(int x, int y) { return px[(size_t)y * W + x]; }

    // ---- text ----
    float textWidth(const std::string& str, float size, Font f)
    {
        Fonts& F = Fonts::get(); float w = 0; int prev = 0;
        size = ts(size);
        for (unsigned char ch : str) { if (prev) w += F.kern(f, prev, ch, size * s); w += F.glyph(f, ch, size * s).adv; prev = ch; }
        return w / s;
    }
    // y is the vertical centre of the line
    void text(const std::string& str, float x, float y, float size, Col c, Font f = Font::Regular, Align al = Left, float maxW = 0)
    {
        Fonts& F = Fonts::get();
        std::string t = str;
        // too wide for its space: shrink a little first (down to the nominal size), then shorten
        float sz = size;
        if (maxW > 0 && textScale > 1.f && textWidth(t, size, f) > maxW)
        {
            const float nominal = size * size / std::max(1.f, ts(size));
            sz = std::max(nominal, size * maxW / std::max(1.f, textWidth(t, size, f)));
        }
        if (maxW > 0) while (t.size() > 1 && textWidth(t, sz, f) > maxW) { t.pop_back(); if (t.size() > 1) t.back() = '.'; }
        size = sz;
        const float w = textWidth(t, size, f);
        float X = (al == Left ? x : al == Center ? x - w / 2 : x - w) * s;
        const float px = ts(size) * s;
        static const auto lut = [] { std::array<float, 256> l{}; for (int i = 0; i < 256; ++i) l[(size_t)i] = std::pow(i / 255.f, 0.78f); return l; }();
        const float base = y * s + F.ascent(f, px) * 0.5f - px * 0.06f;
        int prev = 0;
        for (unsigned char ch : t)
        {
            if (prev) X += F.kern(f, prev, ch, px);
            const Fonts::Glyph& g = F.glyph(f, ch, px);
            const int gx = (int)std::lround(X) + g.xoff, gy = (int)std::lround(base) + g.yoff;
            for (int j = 0; j < g.h; ++j)
            {
                const int yy = gy + j; if (yy < clipY0 || yy >= clipY1) continue;
                for (int i = 0; i < g.w; ++i)
                {
                    const int xx = gx + i; if (xx < clipX0 || xx >= clipX1) continue;
                    const uint8_t a = g.px[(size_t)(j * g.w + i)];
                    if (a) blend(xx, yy, c, lut[a]);     // slightly heavier strokes: small text reads cleaner
                }
            }
            X += g.adv; prev = ch;
        }
    }
};

} // namespace msg
