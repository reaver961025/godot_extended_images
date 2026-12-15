#include "tonemap.h"
#include "image_decoders.h"

#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cmath>
#include <cstring>

using namespace godot;

namespace extimg {

// ------------------------------------------------------------
// Setting (same lazy pattern as icc_conversion / hdr_output)
// ------------------------------------------------------------
static bool g_tone_map = false;
static bool g_tone_map_read = false;

bool get_hdr_tone_map() {
    if (g_tone_map_read) return g_tone_map;
    ProjectSettings *ps = ProjectSettings::get_singleton();
    if (ps) {
        Variant v = ps->get_setting("extended_images/hdr_tone_map", Variant());
        g_tone_map = (v.get_type() == Variant::NIL) ? false : (bool)v;
    } else {
        g_tone_map = false;
    }
    g_tone_map_read = true;
    return g_tone_map;
}

// ------------------------------------------------------------
// Transfer functions
// ------------------------------------------------------------

// SMPTE ST 2084 (PQ) inverse OETF: coded signal -> absolute luminance
// (nits, 0..10000). m1 = 0.1593017578125, m2 = 78.84375,
// c1 = 0.8359375, c2 = 18.8515625, c3 = 18.6875.
static float pq_to_luminance(float e) {
    if (e <= 0.0f) return 0.0f;
    if (e >= 1.0f) return 10000.0f;
    const float m1 = 0.1593017578125f, m2 = 78.84375f;
    const float c1 = 0.8359375f, c2 = 18.8515625f, c3 = 18.6875f;
    float ep = powf(e, 1.0f / m2);
    float num = fmaxf(ep - c1, 0.0f);
    float den = c2 - c3 * ep;
    float y = powf(num / den, 1.0f / m1);
    return 10000.0f * y;
}

// ARIB STD-B67 (HLG) inverse OETF: coded signal -> scene-linear light,
// normalized 0..1 (relative). a = 0.17883277, b = 0.28466892, c = 0.55991073.
static float hlg_to_linear(float e) {
    const float a = 0.17883277f, b = 0.28466892f, c = 0.55991073f;
    if (e <= 0.0f) return 0.0f;
    if (e <= 0.5f) return (e * e) / (3.0f * a);
    return (expf((e - c) / a) + b) / 12.0f;
}

// Half-float <-> uint16 bit twiddling (avoid pulling libhalf).
static float half_to_float(uint16_t h) {
    // IEEE754 half -> float via exponent/mantissa unpack. Subnormals and
    // zero/nan/inf handled by the general path.
    uint32_t sign = (uint32_t)(h >> 15) << 31;
    uint32_t exp = (h >> 10) & 0x1F;
    uint32_t man = h & 0x3FF;
    uint32_t bits;
    if (exp == 0) {
        if (man == 0) {
            bits = sign; // +/-0
        } else {
            // subnormal: normalize
            exp = 127 - 15 + 1;
            while ((man & 0x400) == 0) { man <<= 1; exp--; }
            man &= 0x3FF;
            bits = sign | (exp << 23) | (man << 13);
        }
    } else if (exp == 0x1F) {
        bits = sign | 0x7F800000u | (man << 13); // inf / nan
    } else {
        bits = sign | ((exp - 15 + 127) << 23) | (man << 13);
    }
    float out;
    memcpy(&out, &bits, sizeof out);
    return out;
}

// ------------------------------------------------------------
// The display-referred mapping
// ------------------------------------------------------------
// Maps source luminance (PQ: absolute nits; HLG/float: scene-linear 0..~4
// mapped through a nominal 1000-nit reference) to sRGB 0..1 with a
// perceptual (Reinhard-style with midtone lift) curve, then applies the
// sRGB encode. Display-referred target: peak display assumed 100 nits
// SDR, consistent with how editors show an HDR file's proxy.
//
// PQ absolute luminance -> display: normalized stimulus
//   s = (nits / 100)^(1/2.4) is the BT.1886-ish intent for SDR displays;
// a soft shoulder keeps highlights from clipping hard. We use
//   t = (L * k) / (1 + L * k)  (Reinhard, k calibrated so midtones land
//   near the sRGB curve) applied in linear light, then sRGB-encode.
static inline float scene_to_srgb_encode(float L) {
    // L: linear light, arbitrary scale ~ [0, 4] after normalization below.
    // Normalize: 1.0 = nominal SDR white (PQ: 100 nits; HLG: 1.0 scene).
    float x = (L < 0.0f) ? 0.0f : L;
    const float k = 1.6f; // midtone brightness; 1.6 ≈ ITU-R BT.2408 SDR look
    float t = (x * k) / (1.0f + x * k); // Reinhard shoulder: never clips
    // sRGB encode (the display's inverse)
    if (t <= 0.0031308f) return 12.92f * t;
    if (t >= 1.0f - 0.0001f) return 1.0f;
    const float a = 1.055f;
    return a * powf(t, 1.0f / 2.4f) - 0.055f;
}

static inline uint8_t encode8(float s) {
    if (s <= 0.0f) return 0;
    if (s >= 1.0f) return 255;
    return (uint8_t)(s * 255.0f + 0.5f);
}

// ------------------------------------------------------------
// Buffers
// ------------------------------------------------------------
void tonemap_u16_to_u8(void *pixels, size_t n, int channels, uint32_t divisor,
                       bool is_hlg) {
    if (!pixels || !n) return;
    uint16_t *src = (uint16_t *)pixels;
    uint8_t *dst = (uint8_t *)pixels;
    const float dmax = (float)divisor;
    for (size_t i = 0; i < n; i++) {
        float c[3];
        for (int ch = 0; ch < 3; ch++) {
            float e = (float)src[i * channels + ch] / dmax; // coded 0..1
            float L;
            if (is_hlg) {
                L = hlg_to_linear(e) * 1.0f; // scene-linear, 1.0 = SDR white
            } else {
                // PQ: absolute nits -> normalize by SDR white (100 nits).
                L = pq_to_luminance(e) / 100.0f;
            }
            c[ch] = scene_to_srgb_encode(L);
        }
        for (int ch = 0; ch < 3; ch++) dst[(i * channels + ch) * 2] = encode8(c[ch]);
        if (channels == 4) {
            // alpha is opacity, not light: rescale 16->8 bits directly.
            // low byte of the alpha slot holds the meaningful 8-bit value.
            dst[(i * channels + 3) * 2] = (uint8_t)(src[i * channels + 3] >> 8);
        }
    }
}

void tonemap_f16_to_u8(void *pixels, size_t n, int channels, bool is_hlg) {
    if (!pixels || !n) return;
    uint16_t *src = (uint16_t *)pixels;
    uint8_t *dst = (uint8_t *)pixels;
    for (size_t i = 0; i < n; i++) {
        float c[3];
        for (int ch = 0; ch < 3; ch++) {
            float L = half_to_float(src[i * channels + ch]);
            if (!is_hlg) {
                // Linear float HDR (JXL float): treat as scene-linear with
                // 1.0 = SDR white, same contract as HLG above.
            }
            c[ch] = scene_to_srgb_encode(L);
        }
        for (int ch = 0; ch < 3; ch++) dst[i * channels + ch] = encode8(c[ch]);
        if (channels == 4) {
            uint16_t a = src[i * channels + 3];
            dst[i * channels + 3] = (uint8_t)(a >> 8);
        }
    }
}

} // namespace extimg
