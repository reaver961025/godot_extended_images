#ifndef COLOR_MGMT_H
#define COLOR_MGMT_H

// v1.3.0 — Color management: convert decoded pixels from the file's embedded
// color profile (ICC) or video color description (CICP/nclx) to sRGB, using
// the skcms library that ships inside libjxl.
//
//   extended_images/icc_conversion (bool, default true)
//
// Sources carrying PQ/HLG (HDR) transfer functions are NOT converted:
// PQ→sRGB without tone mapping would clip the whole highlight range. They
// keep their raw encoding (same as v1.2), and float sources stay untouched.

#include <cstdint>
#include <cstddef>

// skcms (vendored by libjxl) — include path set in CMakeLists.
#include "skcms.h"

namespace extimg {

// True when ICC→sRGB conversion is enabled. Cached after first read.
bool get_icc_conversion();

// A decoded source color description, ready for skcms_Transform.
struct ColorSource {
    bool valid = false;          // usable for a transform
    bool is_hdr = false;         // PQ/HLG source — leave pixels alone
    bool hlg = false;            // v1.4.0: HLG (true) vs PQ (false) when is_hdr
    skcms_ICCProfile profile;    // parsed ICC or synthetic from CICP
};

// Analyze embedded ICC profile bytes (AVIF, JXL, HEIC).
// Returns false when there is no profile or skcms cannot parse it.
bool color_source_from_icc(const uint8_t *icc, size_t icc_size, ColorSource &out);

// Analyze CICP values (AVIF nclx / HEIC nclx). Builds a synthetic profile
// from known primaries + transfer functions. Returns false for unknown
// values or PQ/HLG transfers (out.is_hdr = true).
bool color_source_from_cicp(int primaries, int transfer, ColorSource &out);

// Same, but with explicit primaries chromaticities (e.g. from libheif's
// decoded nclx coordinates when the code point is exotic).
bool color_source_from_primaries(float rx, float ry, float gx, float gy,
                                 float bx, float by, float wx, float wy,
                                 int transfer, ColorSource &out);

// True when src maps to sRGB within numerical tolerance (709 primaries are
// identical to sRGB, sRGB transfer = sRGB) — callers can skip the transform.
bool color_source_is_srgb(const ColorSource &src);

// v1.4.0: for an HDR-flagged source (is_hdr), which transfer it carries.
// PQ (CICP 16 / skcms TFType_PQ*) -> false; HLG (CICP 18 / HLG*) -> true.
// Only meaningful when is_hdr is set.
bool hdr_source_is_hlg(const ColorSource &src);

// Transform npixels in place from src.profile to sRGB.
// fmt selects the buffer layout (skcms_PixelFormat_RGB_888, RGBA_8888,
// RGB_161616LE, RGBA_16161616LE, RGBA_hhhh). Alpha is kept unpremultiplied.
// Returns true when the buffer was rewritten; false when skipped (no-op /
// HDR source / transform impossible).
bool transform_to_srgb(const ColorSource &src, void *pixels, skcms_PixelFormat fmt,
                       size_t npixels, const char *dbg_format);

} // namespace extimg

#endif // COLOR_MGMT_H
