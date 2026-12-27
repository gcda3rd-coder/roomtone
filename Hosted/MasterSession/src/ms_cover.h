// Master Session - cover art from the song itself (no AI service: generative design driven by the analysis).
//   key  -> palette (hue walks the circle of fifths; minor keys cooler and darker)
//   bpm  -> rhythm of the pattern (layer / ring / particle counts)
//   energy (low PLR = dense) -> contrast and saturation
//   spectrum -> the shapes themselves (ring arcs, skyline bars, wave heights)
// Drawn in a 1000 x 1000 logical space: preview at any size, export at 3000 x 3000 (streaming stores' size).
#pragma once
#include "ms_render.h"
#include <random>

namespace msg {

struct CoverInfo
{
    int key = 0;                 // 0 none, 1..12 major, 13..24 minor
    double bpm = 0, plr = 10, bright = 0.5;
    double bands[31] = {};       // dB, tilted 4.5 dB/oct (flat = balanced)
    int style = 0;               // 0 Waves, 1 Rings, 2 Skyline, 3 Orb
    uint32_t seed = 1;
    std::string title;
    bool showTitle = true;
};
static const char* kCoverStyles[4] = {"Waves", "Rings", "Skyline", "Orb"};

inline Col hsv(double h, double s, double v, int a = 255)
{
    h = std::fmod(std::fmod(h, 360.0) + 360.0, 360.0) / 60.0;
    const int i = (int)h; const double f = h - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    double r, g, b;
    switch (i) { case 0: r = v; g = t; b = p; break; case 1: r = q; g = v; b = p; break; case 2: r = p; g = v; b = t; break;
                 case 3: r = p; g = q; b = v; break; case 4: r = t; g = p; b = v; break; default: r = v; g = p; b = q; }
    return Col((int)std::lround(r * 255), (int)std::lround(g * 255), (int)std::lround(b * 255), a);
}

inline void drawCover(Surface& g, const CoverInfo& ci)
{
    std::mt19937 rng(ci.seed * 2654435761u + (uint32_t)ci.key * 97u + (uint32_t)ci.style);
    std::uniform_real_distribution<double> U(0.0, 1.0);
    const bool minor = ci.key > 12;
    const int pc = ci.key > 0 ? (ci.key - 1) % 12 : (int)(U(rng) * 12);
    const int fifths = (pc * 7) % 12;                                   // position on the circle of fifths
    const double hue = fifths * 30.0 + (minor ? 200.0 : 20.0) + (U(rng) - 0.5) * 30.0;
    const double energy = std::min(1.0, std::max(0.0, (14.0 - ci.plr) / 8.0));
    const double tempo = ci.bpm > 0 ? std::min(1.0, std::max(0.0, (ci.bpm - 60.0) / 120.0)) : 0.5;
    const double sat = (minor ? 0.62 : 0.75) + 0.2 * energy;
    const double val = (minor ? 0.78 : 0.95);
    double lv[31];
    double mx = -1e9, mn = 1e9;
    for (int b = 0; b < 31; ++b) { lv[b] = ci.bands[b]; mx = std::max(mx, lv[b]); mn = std::min(mn, lv[b]); }
    for (int b = 0; b < 31; ++b) lv[b] = mx > mn ? (lv[b] - mn) / (mx - mn) : 0.5 + 0.3 * std::sin(b * 0.7 + ci.seed);

    const float W = 1000, H = 1000;
    g.textScale = 1.0f;
    g.resetClip();
    // background
    g.vGradient(0, 0, W, H, hsv(hue, sat * 0.8, 0.16 + 0.12 * energy), hsv(hue + 50, sat, 0.04));

    switch (ci.style & 3)
    {
        case 0: {   // Waves
            const int layers = 5 + (int)std::lround(tempo * 5);
            for (int i = 0; i < layers; ++i)
            {
                const double u = (double)i / (layers - 1);
                const double base = 380 + u * 520, amp = 40 + 110 * lv[(int)(u * 28) + 1] * (0.6 + 0.6 * energy);
                const double k = 1.0 + U(rng) * 2.5 + tempo * 2.0, ph = U(rng) * 6.283;
                std::vector<float> xs, ys;
                for (int x = 0; x <= 200; ++x)
                {
                    const double fx = x / 200.0;
                    xs.push_back((float)(fx * W));
                    ys.push_back((float)(base - amp * std::sin(6.283 * k * fx + ph) - 0.35 * amp * std::sin(6.283 * 2.7 * k * fx + 2 * ph)));
                }
                const Col c = hsv(hue + i * (minor ? -14 : 14), sat, 0.25 + 0.7 * val * (1 - 0.6 * u), 150);
                g.fillToBaseline(xs, ys, H, c);
                g.polyline(xs, ys, 2.0f, hsv(hue + i * 14 + 30, sat * 0.6, 1.0, 120));
            }
            break; }
        case 1: {   // Rings: a radial spectrum
            const float cx = 500, cy = 470;
            for (int r = 0; r < 40; ++r) g.fillCircle(cx, cy, 470 - r * 8.f, hsv(hue + r * 2, sat, 0.08 + r * 0.012, 18));
            for (int b = 0; b < 31; ++b)
            {
                const double a0 = U(rng) * 6.283, span = 1.0 + 4.6 * lv[b];
                const float rad = 90.0f + b * 11.5f;
                g.arc(cx, cy, rad, 3.0f + 6.0f * (float)lv[b], (float)a0, (float)(a0 + span), hsv(hue + b * 6, sat, 0.45 + 0.55 * lv[b], 230));
            }
            g.fillCircle(cx, cy, 60, hsv(hue + 180, sat * 0.5, 0.95));
            break; }
        case 2: {   // Skyline: spectrum bars with a sun and a reflection
            const float sunY = 360;
            for (int r = 0; r < 30; ++r) g.fillCircle(500, sunY, 260 - r * 6.f, hsv(hue + 40 - r, sat, 0.5 + r * 0.016, 40));
            g.fillCircle(500, sunY, 150, hsv(hue + 30, sat * 0.7, 1.0));
            const float bw = W / 31.f, horizon = 700;
            for (int b = 0; b < 31; ++b)
            {
                const float h = (float)(60 + 330 * lv[b] * (0.7 + 0.5 * energy));
                const Col c = hsv(hue + 200 + b * 3, sat * 0.8, 0.12 + 0.3 * lv[b]);
                g.fillRect(b * bw + 3, horizon - h, bw - 6, h, c);
                g.fillRect(b * bw + 3, horizon, bw - 6, h * 0.5f, Col(c.r, c.g, c.b, 70));
            }
            g.fillRect(0, horizon, W, 2, hsv(hue + 30, sat * 0.6, 1.0, 200));
            break; }
        default: {  // Orb with particles
            const float cx = 500 + (float)(U(rng) - 0.5) * 200, cy = 450 + (float)(U(rng) - 0.5) * 150;
            for (int r = 0; r < 60; ++r) g.fillCircle(cx, cy, 420 - r * 6.5f, hsv(hue + r * 1.5, sat, 0.1 + r * 0.015, 26));
            const int parts = 80 + (int)(tempo * 220);
            for (int i = 0; i < parts; ++i)
            {
                const double a = U(rng) * 6.283, d = 120 + U(rng) * 420;
                g.fillCircle(cx + (float)(std::cos(a) * d), cy + (float)(std::sin(a) * d), 1.5f + (float)U(rng) * 4.5f,
                             hsv(hue + U(rng) * 60, sat * 0.4, 1.0, 60 + (int)(U(rng) * 180)));
            }
            for (int k = 0; k < 3; ++k) g.ring(cx, cy, 200.f + k * 90.f + (float)(lv[k * 9] * 40), 1.5f, hsv(hue + 120, sat * 0.4, 1.0, 120));
            break; }
    }
    // fine grain (prints well, avoids banding in the gradients)
    {
        std::mt19937 nr(ci.seed + 7);
        for (size_t i = 0; i < g.px.size(); ++i)
        {
            const int d = (int)(nr() % 9) - 4;
            uint32_t p = g.px[i];
            auto ch = [&](int sh) { int v = (int)((p >> sh) & 255) + d; v = v < 0 ? 0 : v > 255 ? 255 : v; return (uint32_t)v << sh; };
            g.px[i] = 0xff000000u | ch(16) | ch(8) | ch(0);
        }
    }
    if (ci.showTitle && !ci.title.empty())
    {
        float size = 74;
        while (size > 30 && g.textWidth(ci.title, size, Font::Bold) > 880) size -= 2;
        g.fillRect(60, 878, 120, 6, hsv(hue + 30, sat * 0.7, 1.0));
        g.text(ci.title, 60, 930, size, Col(0xffffffff), Font::Bold);
    }
}

} // namespace msg
