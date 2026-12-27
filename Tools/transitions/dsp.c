// Hot loops for make_transitions.py: a state-variable filter whose cutoff moves every sample, and a
// Schroeder/Freeverb-style stereo reverb. Built to a small shared library and called with ctypes.
#include <math.h>
#include <stdlib.h>
#include <string.h>

// mode 0 low-pass, 1 band-pass, 2 high-pass. cutoff in Hz per sample; res 0..1
void svf(const float* x, float* y, int n, const float* cutoff, float res, int mode, float sr) {
    float ic1 = 0, ic2 = 0;
    const float k = 2.0f - 2.0f * fminf(res, 0.98f);
    for (int i = 0; i < n; ++i) {
        const float fc = fminf(cutoff[i], sr * 0.45f);
        const float g = tanf(3.14159265f * fc / sr);
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x[i] - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        y[i] = mode == 0 ? v2 : mode == 1 ? v1 * k : x[i] - k * v1 - v2;
    }
}

typedef struct { float* b; int n, i; float s; } line;
static float comb(line* c, float in, float fb, float damp) {
    float o = c->b[c->i];
    c->s = o * (1 - damp) + c->s * damp;
    c->b[c->i] = in + c->s * fb;
    if (++c->i >= c->n) c->i = 0;
    return o;
}
static float allp(line* a, float in) {
    float o = a->b[a->i];
    a->b[a->i] = in + o * 0.5f;
    if (++a->i >= a->n) a->i = 0;
    return o - in;
}

// in: mono input, outL/outR: wet only. size 0..1 (decay), damp 0..1
void reverb(const float* in, float* outL, float* outR, int n, float size, float damp, float sr) {
    static const int cl[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
    static const int al[4] = { 556, 441, 341, 225 };
    const float sc = sr / 44100.0f, fb = 0.7f + 0.28f * size;
    line c[2][8], a[2][4];
    for (int ch = 0; ch < 2; ++ch) {
        for (int j = 0; j < 8; ++j) { c[ch][j].n = (int)((cl[j] + ch * 23) * sc); c[ch][j].b = calloc(c[ch][j].n, 4); c[ch][j].i = 0; c[ch][j].s = 0; }
        for (int j = 0; j < 4; ++j) { a[ch][j].n = (int)((al[j] + ch * 23) * sc); a[ch][j].b = calloc(a[ch][j].n, 4); a[ch][j].i = 0; a[ch][j].s = 0; }
    }
    for (int i = 0; i < n; ++i) {
        const float x = in[i] * 0.015f;
        for (int ch = 0; ch < 2; ++ch) {
            float s = 0;
            for (int j = 0; j < 8; ++j) s += comb(&c[ch][j], x, fb, damp);
            for (int j = 0; j < 4; ++j) s = allp(&a[ch][j], s);
            (ch ? outR : outL)[i] = s;
        }
    }
    for (int ch = 0; ch < 2; ++ch) { for (int j = 0; j < 8; ++j) free(c[ch][j].b); for (int j = 0; j < 4; ++j) free(a[ch][j].b); }
}
