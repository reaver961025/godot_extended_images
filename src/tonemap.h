#ifndef EXTIMG_TONEMAP_H
#define EXTIMG_TONEMAP_H

// v1.4.0 — optional HDR tone mapping.
//
// PQ/HLG sources are normally passed through with their coded transfer
// (v1.3.0 policy: converting them to sRGB without tone mapping would clip
// the whole highlight range). When the user opts in with
//
//   extended_images/hdr_tone_map (bool, default false)
//
// those sources are instead mapped to 8-bit display-referred sRGB with a
// curve that preserves midtones and rolls off highlights, instead of the
// naive clip the plain ICC transform would produce.
//
// Works on the two buffer shapes the decoders produce for HDR sources:
//   - RGBA/RGB 16-bit integer (AVIF 10/12-bit PQ, JXL uint16)
//   - RGBA/RGB half-float    (JXL float HDR)
// Operates in place; the caller repacks the result as 8-bit afterwards.

#include <cstdint>
#include <cstddef>

namespace extimg {

// True when the hdr_tone_map setting is enabled. Cached after first read.
bool get_hdr_tone_map();

// Tone-maps an interleaved integer 16-bit buffer (uint16 per channel,
// `channels` = 3 RGB or 4 RGBA) from a PQ (transfer 16) or HLG (transfer 18)
// source to 8-bit sRGB display-referred values, writing `channels`-component
// 8-bit output into the SAME buffer (in place; the upper bytes become the
// result, row stride shrinks by half — callers copy out afterwards).
// `divisor` is the max code the source carries (1023 for 10-bit, 4095 for
// 12-bit, 65535 for 16-bit). n = number of PIXELS.
void tonemap_u16_to_u8(void *pixels, size_t n, int channels, uint32_t divisor,
                       bool is_hlg);

// Tone-maps an interleaved half-float buffer (IEEE754 half per channel,
// linear light values 0..~10) to 8-bit sRGB display-referred, in place,
// same buffer-shrinking contract as above. n = number of PIXELS.
void tonemap_f16_to_u8(void *pixels, size_t n, int channels, bool is_hlg);

} // namespace extimg

#endif // EXTIMG_TONEMAP_H
