// The seal: an inverted engraving that wakes while the tape rolls. No Windows calls.
#pragma once
#include <cmath>
#include <cstdint>
namespace art {
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float hash(int x, int y) { uint32_t n = x * 374761393u + y * 668265263u; n = (n ^ (n >> 13)) * 1274126177u; return (n >> 24) / 255.f; }
// how dark the engraving is at (x,y): 0 = paper, 1 = ink
static inline float ink(const uint8_t* s, int w, int h, float x, float y) {
    if (x < 0 || y < 0 || x >= w - 1 || y >= h - 1) return 0;
    int i = (int)x, j = (int)y; float a = x - i, b = y - j; const uint8_t* p = s + j * w + i;
    float g = (p[0] * (1-a) + p[1] * a) * (1-b) + (p[w] * (1-a) + p[w+1] * a) * b;
    return 1 - g / 255.f;
}
// dst is 0x00RRGGBB, top row first
static void render(const uint8_t* src, int sw, int sh, uint32_t* dst, int dw, int dh, float t, float level, float hit, bool live) {
    if (!live) { t = 0; level = hit = 0; }
    const float ox = (dw - sw) * .5f, oy = (dh - sh) * .5f;
    const float flicker = live && fmodf(t, 6.7f) > 6.5f ? .5f : 1.f;
    for (int v = 0; v < dh; ++v) for (int u = 0; u < dw; ++u) {
        float x = u - ox, y = v - oy, nx = x / sw, ny = y / sh;
        float ex = (nx - .497f) / .436f, ey = (ny - .497f) / .455f, e = sqrtf(ex*ex + ey*ey);
        // the lower half is water
        if (live && ny > .47f && e < .93f) x += sinf(y * .22f - t * 2.6f) * (.6f + 3.2f * level) * clampf((ny - .47f) * 9, 0, 1);
        float d = ink(src, sw, sh, x, y) * (live ? 1 : .6f) * flicker;
        // violet haze behind the seal
        float gx = (u - dw * .5f) / (dw * .5f), gy = (v - dh * .5f) / (dh * .62f);
        float haze = clampf(1 - (gx*gx + gy*gy), 0, 1) * (live ? .7f + .3f * sinf(t * 1.1f) + .5f * level : .45f);
        float r = 8 + 26 * haze, g = 6 + 14 * haze, b = 12 + 44 * haze;
        r += d * (196 - r); g += d * (184 - g); b += d * (210 - b);
        if (live) {
            if (e > .93f && e < 1.07f) {
                // purple spreads from the mouth all the way round, then keeps pulsing
                float turn = fmodf(atan2f(ey, ex) + 1.5707963f + 12.566371f, 6.2831853f), front = t * 1.3f;
                if (turn <= front) {
                    float lag = fmodf(front - turn, 6.2831853f), pulse = clampf(1 - lag / 1.2f, 0, 1);
                    r += d * (10 + 80 * pulse); g -= d * (120 - 40 * pulse); b += d * (35 + 20 * pulse);
                    float edge = clampf(1 - fabsf(e - 1) / .07f, 0, 1) * .25f;
                    r += edge * 130; g += edge * 30; b += edge * 190;
                }
            }
            for (int k = 0; k < 2; ++k) { // eyes
                float ax = (nx - (k ? .515f : .452f)) * sw, ay = (ny - .254f) * sh;
                float glow = clampf(1 - (ax*ax + ay*ay) / 22.f, 0, 1) * (.35f + .65f * level);
                r += glow * 230; g += glow * 40; b += glow * 90;
            }
            float tx = (nx - .497f) / .14f, ty = (ny - .925f) / .055f; // rising light in the pyramid
            float sun = clampf(1 - (tx*tx + ty*ty), 0, 1) * level;
            r += sun * 110; g += sun * 50; b += sun * 130;
        }
        float vx = (u - dw * .5f) / (dw * .7f), vy = (v - dh * .5f) / (dh * .78f);
        float vig = clampf(1.15f - .7f * (vx*vx + vy*vy), .1f, 1), grain = (hash(u + (int)(t * 18) * 7, v) - .5f) * 11;
        r = clampf(r * vig + grain, 0, 255); g = clampf(g * vig + grain, 0, 255); b = clampf(b * vig + grain, 0, 255);
        dst[v * dw + u] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    }
    if (live) for (int i = 0; i < 46; ++i) { // drifting ash
        float fy = fmodf(i * 61 + t * (7 + i % 4 * 4), (float)dh);
        int u = (int)fmodf(i * 113 + 9 * sinf(t * .7f + i), (float)dw), v = dh - 1 - (int)fy;
        if (u >= 0 && u < dw - 1 && v >= 0) dst[v * dw + u] = dst[v * dw + u + 1] = 0x8A7C9E;
    }
}
}
