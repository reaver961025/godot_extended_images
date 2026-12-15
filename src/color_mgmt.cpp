#include "color_mgmt.h"
#include "image_decoders.h"

#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/variant/utility_functions.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstring>
#include <cmath>

// skcms public API comes from libjxl's vendored copy; the implementation is
// linked through libjxl_cms (see thirdparty/libjxl/third_party/skcms.cmake).

using namespace godot;

namespace extimg {

// ------------------------------------------------------------
// Setting (same lazy pattern as max_pixels / hdr_output)
// ------------------------------------------------------------
static bool g_icc_conversion = true;
static bool g_icc_conversion_read = false;

bool get_icc_conversion() {
    if (g_icc_conversion_read) return g_icc_conversion;
    ProjectSettings *ps = ProjectSettings::get_singleton();
    if (ps) {
        Variant v = ps->get_setting("extended_images/icc_conversion", Variant());
        g_icc_conversion = (v.get_type() == Variant::NIL) ? true : (bool)v;
    } else {
        g_icc_conversion = true;
    }
    g_icc_conversion_read = true;
    return g_icc_conversion;
}

// ------------------------------------------------------------
// Synthetic profiles (same shape as skcms' own sRGB builtin)
// ------------------------------------------------------------

// sRGB transfer function in skcms parametric form: encoded->linear
// (g=2.4, a=1/1.055, b=0.055/1.055, c=1/12.92, d=0.04045).
static const skcms_TransferFunction k_sRGB_TF = {
    2.4f, 1.0f / 1.055f, 0.055f / 1.055f, 1.0f / 12.92f, 0.04045f, 0.0f, 0.0f,
};

// Pure gamma curve: linear = encoded^g.
static skcms_TransferFunction gamma_tf(float g) {
    skcms_TransferFunction tf;
    memset(&tf, 0, sizeof(tf));
    tf.g = g;
    tf.a = 1.0f;
    return tf;
}

// Linear identity transfer: linear = encoded.
static skcms_TransferFunction linear_tf() {
    skcms_TransferFunction tf;
    memset(&tf, 0, sizeof(tf));
    tf.g = 1.0f;
    tf.a = 1.0f;
    return tf;
}

// Build a matrix-based profile (no ICC buffer): primaries matrix + TRC.
static bool make_synthetic_profile(const skcms_Matrix3x3 &toXYZD50,
                                   const skcms_TransferFunction &tf,
                                   ColorSource &out) {
    memset(&out.profile, 0, sizeof(out.profile));
    out.profile.buffer = nullptr;
    out.profile.size = 0;
    out.profile.data_color_space = skcms_Signature_RGB;
    out.profile.pcs = skcms_Signature_XYZ;
    out.profile.tag_count = 0;
    for (int i = 0; i < 3; i++) {
        // alias_of_table_entries = 0 -> parametric curve
        out.profile.trc[i].alias_of_table_entries = 0;
        out.profile.trc[i].parametric = tf;
    }
    out.profile.toXYZD50 = toXYZD50;
    out.profile.has_trc = true;
    out.profile.has_toXYZD50 = true;
    out.profile.has_A2B = false;
    out.profile.has_B2A = false;
    out.profile.has_CICP = false;
    out.valid = true;
    return true;
}

// ------------------------------------------------------------
// ICC path
// ------------------------------------------------------------
bool color_source_from_icc(const uint8_t *icc, size_t icc_size, ColorSource &out) {
    out.valid = false;
    out.is_hdr = false;
    if (!icc || icc_size < 132) return false;
    // Detect a dynamic range mismatch up front: PQ/HLG sources must not be
    // silently squeezed into sRGB (no tone mapping here).
    if (!skcms_Parse(icc, icc_size, &out.profile)) return false;
    // CICP tag: authoritative when present.
    if (out.profile.has_CICP &&
        (out.profile.CICP.transfer_characteristics == 16 ||
         out.profile.CICP.transfer_characteristics == 18)) {
        out.is_hdr = true;
        out.valid = false;
        return true; // parsed fine, but flagged as HDR: caller skips
    }
    if (out.profile.has_trc) {
        // Table-based curves (e.g. libjxl's synthesized kTRC LUT for PQ/HLG,
        // or camera LUT profiles) cannot be classified reliably here:
        // converting them risks mangling HDR content. Conservative policy:
        // leave those files unconverted (v1.3.0 supports matrix+parametric
        // profiles, which is what phones and the web produce).
        if (out.profile.trc[0].alias_of_table_entries != 0 ||
            out.profile.trc[1].alias_of_table_entries != 0 ||
            out.profile.trc[2].alias_of_table_entries != 0) {
            out.valid = false;
            return true;
        }
        skcms_TFType t = skcms_TransferFunction_getType(&out.profile.trc[0].parametric);
        if (t == skcms_TFType_PQ || t == skcms_TFType_HLG ||
            t == skcms_TFType_PQish || t == skcms_TFType_HLGish) {
            out.is_hdr = true;
            out.valid = false;
            return true; // parsed fine, but flagged as HDR: caller skips
        }
    } else if (out.profile.has_A2B) {
        // LUT-based profile without parseable TRC: same conservative skip.
        out.valid = false;
        return true;
    }
    out.valid = out.profile.has_toXYZD50;
    return out.valid;
}

// ------------------------------------------------------------
// CICP path (H.273 code points)
// ------------------------------------------------------------
// Primaries chromaticities (rx, ry, gx, gy, bx, by, wx, wy).
struct PrimXY { float r[2], g[2], b[2], w[2]; };

static const PrimXY k_prim_709  = {{0.640f, 0.330f}, {0.300f, 0.600f}, {0.150f, 0.060f}, {0.3127f, 0.3290f}};
static const PrimXY k_prim_601  = {{0.630f, 0.340f}, {0.310f, 0.595f}, {0.155f, 0.070f}, {0.3127f, 0.3290f}}; // SMPTE170M, D65
static const PrimXY k_prim_2020 = {{0.708f, 0.292f}, {0.170f, 0.797f}, {0.131f, 0.046f}, {0.3127f, 0.3290f}};
static const PrimXY k_prim_p3   = {{0.680f, 0.320f}, {0.265f, 0.690f}, {0.150f, 0.060f}, {0.3127f, 0.3290f}}; // Display P3 D65

bool color_source_from_primaries(float rx, float ry, float gx, float gy,
                                 float bx, float by, float wx, float wy,
                                 int transfer, ColorSource &out) {
    out.valid = false;
    out.is_hdr = false;
    if (transfer == 16 || transfer == 18) { // PQ / HLG
        out.is_hdr = true;
        return true;
    }
    if (rx <= 0 || gx <= 0 || bx <= 0 || wx <= 0) return false; // garbage coords
    skcms_Matrix3x3 m;
    if (!skcms_PrimariesToXYZD50(rx, ry, gx, gy, bx, by, wx, wy, &m)) {
        return false;
    }
    skcms_TransferFunction tf;
    switch (transfer) {
        case 1:  // BT.709 OETF ≈ sRGB TF for display-referred content
        case 6:
        case 7:
        case 13: // sRGB
        case 15: // legacy: treated as sRGB
            tf = k_sRGB_TF;
            break;
        case 4:  tf = gamma_tf(2.2f); break;
        case 5:  tf = gamma_tf(2.8f); break;
        case 8:  tf = linear_tf();    break;
        default: return false; // unknown transfer -> don't guess
    }
    return make_synthetic_profile(m, tf, out);
}

bool color_source_from_cicp(int primaries, int transfer, ColorSource &out) {
    out.valid = false;
    out.is_hdr = false;
    if (transfer == 16 || transfer == 18) { // PQ / HLG
        out.is_hdr = true;
        return true;
    }
    const PrimXY *prim = nullptr;
    switch (primaries) {
        case 1:  prim = &k_prim_709;  break;  // BT.709 == sRGB chromaticities
        case 6:                                   // SMPTE 170M
        case 7:  prim = &k_prim_601;  break;  // SMPTE 240M (approx)
        case 9:  prim = &k_prim_2020; break;  // BT.2020
        case 12: prim = &k_prim_p3;   break;  // Display P3 D65
        case 22: prim = &k_prim_709;  break;  // EBU 3213 ≈ 709 (approx)
        default:
            // 2 = unspecified, and exotic ones we do not map.
            return false;
    }
    return color_source_from_primaries(prim->r[0], prim->r[1], prim->g[0], prim->g[1],
                                       prim->b[0], prim->b[1], prim->w[0], prim->w[1],
                                       transfer, out);
}

// ------------------------------------------------------------
// sRGB short-circuit
// ------------------------------------------------------------
bool color_source_is_srgb(const ColorSource &src) {
    if (!src.valid) return false;
    if (src.profile.has_A2B || src.profile.has_B2A) return false; // LUT profile: not the builtin
    if (!src.profile.has_toXYZD50 || !src.profile.has_trc) return false;
    const skcms_ICCProfile *srgb = skcms_sRGB_profile();
    // Compare the D50 gamut matrix and the TRC parametric.
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            if (fabsf(src.profile.toXYZD50.vals[r][c] - srgb->toXYZD50.vals[r][c]) > 0.001f) {
                return false;
            }
        }
    }
    const skcms_TransferFunction &a = src.profile.trc[0].parametric;
    const skcms_TransferFunction &b = srgb->trc[0].parametric;
    return fabsf(a.g - b.g) < 0.005f && fabsf(a.a - b.a) < 0.005f &&
           fabsf(a.b - b.b) < 0.005f && fabsf(a.c - b.c) < 0.005f &&
           fabsf(a.d - b.d) < 0.005f;
}

// v1.4.0: PQ or HLG for an HDR-flagged source. The CICP code (when the
// source came from nclx), the explicit hlg flag (JXL structured profile),
// or the skcms TRC type (when it came from an ICC profile) tell which
// inverse OETF the tone map must apply.
bool hdr_source_is_hlg(const ColorSource &src) {
    if (!src.is_hdr) return false;
    if (src.hlg) return true; // set by the JXL encoded-profile path
    if (src.profile.has_CICP) {
        // CICP.transfer_characteristics == 18 is HLG; 16 is PQ.
        if (src.profile.CICP.transfer_characteristics == 18) return true;
        if (src.profile.CICP.transfer_characteristics == 16) return false;
    }
    if (src.profile.has_trc) {
        skcms_TFType t = skcms_TransferFunction_getType(&src.profile.trc[0].parametric);
        if (t == skcms_TFType_HLG || t == skcms_TFType_HLGish) return true;
    }
    return false; // default: PQ (the most common HDR photo/video transfer)
}

// ------------------------------------------------------------
// The transform
// ------------------------------------------------------------
bool transform_to_srgb(const ColorSource &src, void *pixels, skcms_PixelFormat fmt,
                       size_t npixels, const char *dbg_format) {
    if (!get_icc_conversion()) return false;
    if (!src.valid) return false;         // no profile / HDR: leave as-is
    if (color_source_is_srgb(src)) return false; // no-op
    // skcms' builtin sRGB profile is usable as a destination as-is.
    const skcms_ICCProfile *dst = skcms_sRGB_profile();
    if (!skcms_Transform(pixels, fmt, skcms_AlphaFormat_Unpremul, &src.profile,
                         pixels, fmt, skcms_AlphaFormat_Unpremul, dst, npixels)) {
        print_decode_error(String("extended_images: ") + String(dbg_format) +
                           String(": ICC: transform failed; colors left unconverted."));
        return false;
    }
    return true;
}

} // namespace extimg
