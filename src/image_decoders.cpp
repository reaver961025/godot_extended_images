#include "image_decoders.h"
#include "color_mgmt.h"
#include "tonemap.h"
#include <godot_cpp/variant/utility_functions.hpp>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <vector>
#include <avif/avif.h>
#include <jxl/decode.h>
#include <jxl/decode_cxx.h>
#include <libheif/heif.h>
#include <libheif/heif_properties.h>

// QOI: define implementation in this translation unit
#define QOI_IMPLEMENTATION
#define QOI_NO_STDIO
#include "qoi.h"

// ============================================================
// Limits & error reporting (v1.1.0)
// ============================================================
namespace extimg {

static uint64_t g_max_pixels = 0;
static bool g_max_pixels_read = false;
static uint64_t g_max_file_size = 0;
static bool g_max_file_size_read = false;
static bool g_hdr_output = true;
static bool g_hdr_output_read = false;
static bool g_setting_warned = false;

static void _read_settings() {
    ProjectSettings *ps = ProjectSettings::get_singleton();
    if (ps) {
        Variant v = ps->get_setting("extended_images/max_pixels", Variant());
        if (v.get_type() != Variant::NIL) g_max_pixels = (uint64_t)(int64_t)v;
        else g_max_pixels = 268435456ULL; // 268 MP, same cap as Godot's WebP
        v = ps->get_setting("extended_images/max_file_size", Variant());
        if (v.get_type() != Variant::NIL) g_max_file_size = (uint64_t)(int64_t)v;
        else g_max_file_size = 268435456ULL; // 256 MiB
        v = ps->get_setting("extended_images/hdr_output", Variant());
        if (v.get_type() != Variant::NIL) g_hdr_output = (bool)v;
        else g_hdr_output = true;
    } else {
        g_max_pixels = 268435456ULL;
        g_max_file_size = 268435456ULL;
        g_hdr_output = true;
        warn_setting_once("extended_images/*");
    }
    g_max_pixels_read = g_max_file_size_read = g_hdr_output_read = true;
}

uint64_t get_max_pixels() {
    if (!g_max_pixels_read) _read_settings();
    return g_max_pixels;
}

uint64_t get_max_file_size() {
    if (!g_max_file_size_read) _read_settings();
    return g_max_file_size;
}

bool get_hdr_output() {
    if (!g_hdr_output_read) _read_settings();
    return g_hdr_output;
}

void warn_setting_once(const char *p_setting) {
    if (g_setting_warned) return;
    g_setting_warned = true;
    UtilityFunctions::printerr(String("extended_images: could not read ProjectSettings; using default for ") + p_setting);
}

void print_decode_error(const String &p_msg) {
    UtilityFunctions::printerr(p_msg);
}

bool check_dimensions(const char *p_format, uint32_t p_w, uint32_t p_h) {
    if (p_w == 0 || p_h == 0 || p_w > 65535 || p_h > 65535) {
        print_decode_error(String("extended_images: ") + p_format + String(" image has invalid dimensions ") +
            String::num_int64(p_w) + "x" + String::num_int64(p_h) + String("."));
        return false;
    }
    uint64_t cap = get_max_pixels();
    if (cap == 0) return true; // unlimited
    uint64_t pixels = (uint64_t)p_w * (uint64_t)p_h;
    if (pixels > cap) {
        print_decode_error(String("extended_images: ") + p_format + String(" image is ") +
            String::num_int64(p_w) + "x" + String::num_int64(p_h) + String(" (") +
            String::num_int64((int64_t)(pixels / 1000000ULL)) + String(" MP), exceeding the limit of ") +
            String::num_int64((int64_t)(cap / 1000000ULL)) +
            String(" MP. Raise 'extended_images/max_pixels' in Project Settings if this file is legitimate."));
        return false;
    }
    return true;
}

bool check_file_size(const char *p_format, size_t p_size) {
    uint64_t cap = get_max_file_size();
    if (cap == 0) return true; // unlimited
    if ((uint64_t)p_size > cap) {
        print_decode_error(String("extended_images: ") + p_format + String(" file is ") +
            String::num_int64((int64_t)(p_size / (1024ULL * 1024ULL))) + String(" MiB, exceeding the limit of ") +
            String::num_int64((int64_t)(cap / (1024ULL * 1024ULL))) +
            String(" MiB. Raise 'extended_images/max_file_size' in Project Settings if this file is legitimate."));
        return false;
    }
    return true;
}

} // namespace extimg

// ============================================================
// Shared helpers (v1.2.0)
// ============================================================

// Applies the EXIF-style orientation (1-8) to a Godot Image in place,
// matching JEITA CP-3451C (Exif 2.3) semantics:
// 1 normal, 2 flip-horizontal, 3 rotate-180, 4 flip-vertical,
// 5 transpose, 6 rotate-90cw, 7 transverse, 8 rotate-90ccw.
static void _apply_orientation(const Ref<Image> &img, int orient) {
    if (orient <= 1 || orient > 8) return;
    switch (orient) {
        case 2: img->flip_x(); break;
        case 3: img->rotate_180(); break;
        case 4: img->flip_y(); break;
        case 5: img->flip_y(); img->rotate_90(ClockDirection::CLOCKWISE); break;     // transpose
        case 6: img->rotate_90(ClockDirection::CLOCKWISE); break;                    // rotate 90 CW
        case 7: img->flip_x(); img->rotate_90(ClockDirection::CLOCKWISE); break;     // transverse
        case 8: img->rotate_90(ClockDirection::COUNTERCLOCKWISE); break;             // rotate 90 CCW
        default: break;
    }
}

// Packs an interleaved 16-bit-per-channel buffer into a Godot Image.
// half_float: samples are IEEE754 half precision -> RGBH/RGBAH,
// otherwise uint16 -> RGB16/RGBA16.
static Ref<Image> _image_from_16(uint32_t w, uint32_t h, const uint8_t *src, size_t row_bytes_src,
        int channels_src, bool half_float) {
    Image::Format fmt = half_float
        ? (channels_src == 4 ? Image::FORMAT_RGBAH : Image::FORMAT_RGBH)
        : (channels_src == 4 ? Image::FORMAT_RGBA16 : Image::FORMAT_RGB16);
    size_t row_bytes_out = (size_t)w * channels_src * 2;
    PackedByteArray px; px.resize((int64_t)(row_bytes_out * h));
    if (row_bytes_src == row_bytes_out) {
        memcpy(px.ptrw(), src, row_bytes_out * h);
    } else {
        uint8_t *dst = px.ptrw();
        for (uint32_t y = 0; y < h; y++)
            memcpy(dst + y * row_bytes_out, src + y * row_bytes_src, row_bytes_out);
    }
    Ref<Image> img = memnew(Image);
    img->set_data((int)w, (int)h, false, fmt, px);
    return img;
}

// ============================================================
// AVIF (v1.2.0: 16-bit output, orientation, animation)
// v1.3.0: ICC/nclx -> sRGB color conversion
// ============================================================

// Builds the ColorSource for the file: embedded ICC profile first,
// CICP (nclx) second. Must be called right after avifDecoderParse —
// the ICC box lives on dec->image and survives NextImage.
static bool _avif_color_source(avifDecoder *dec, extimg::ColorSource &out) {
    out.valid = false; out.is_hdr = false;
    const avifImage *im = dec->image;
    if (im->icc.size > 0 && im->icc.data) {
        return extimg::color_source_from_icc(im->icc.data, im->icc.size, out);
    }
    // 2 = UNSPECIFIED for both fields in H.273.
    if (im->colorPrimaries == 2 && im->transferCharacteristics == 2) return false;
    return extimg::color_source_from_cicp((int)im->colorPrimaries,
                                          (int)im->transferCharacteristics, out);
}

static PackedByteArray _avif_icc_bytes(avifDecoder *dec) {
    PackedByteArray out;
    if (dec->image->icc.size > 0 && dec->image->icc.data) {
        const size_t n = dec->image->icc.size;
        out.resize((int64_t)n);
        memcpy(out.ptrw(), dec->image->icc.data, n);
    }
    return out;
}

// v1.4.0: applies the AVIF irot/imir transforms to a finished Image.
// irot is anti-clockwise in units of 90 degrees; imir axis 0 exchanges
// top/bottom, 1 exchanges left/right.
static void _apply_avif_orientation(const Ref<Image> &img, const avifImage *d) {
    if (d->transformFlags & AVIF_TRANSFORM_IROT) {
        switch (d->irot.angle) {
            case 1: img->rotate_90(ClockDirection::COUNTERCLOCKWISE); break;
            case 2: img->rotate_180(); break;
            case 3: img->rotate_90(ClockDirection::CLOCKWISE); break;
            default: break; // 0 = no rotation
        }
    }
    if (d->transformFlags & AVIF_TRANSFORM_IMIR) {
        if (d->imir.axis == 0) img->flip_y();
        else img->flip_x();
    }
}

// Shared worker: decodes the CURRENT frame of `dec` into a Godot Image.
// Keeps 16-bit when the source is > 8 bits and hdr_output is enabled, and
// converts colors to sRGB when the file carries a profile and icc_conversion
// is enabled.
static Ref<Image> _avif_frame_to_image(avifDecoder *dec, const extimg::ColorSource &cs) {
    const avifImage *d = dec->image;
    uint32_t w = d->width, h = d->height;
    if (!extimg::check_dimensions("AVIF", w, h)) return nullptr;
    bool alpha = (d->alphaPlane && d->alphaRowBytes > 0);
    bool want16 = extimg::get_hdr_output() && (d->depth > 8);
    avifRGBImage rgb; avifRGBImageSetDefaults(&rgb, d);
    rgb.depth = want16 ? 16 : 8;
    rgb.format = alpha ? AVIF_RGB_FORMAT_RGBA : AVIF_RGB_FORMAT_RGB;
    rgb.alphaPremultiplied = AVIF_FALSE; rgb.isFloat = AVIF_FALSE;
    avifResult r = avifRGBImageAllocatePixels(&rgb);
    if (r != AVIF_RESULT_OK) {
        extimg::print_decode_error(String("extended_images: AVIF: allocation failed: ") + avifResultToString(r));
        return nullptr;
    }
    r = avifImageYUVToRGB(d, &rgb);
    if (r != AVIF_RESULT_OK) {
        extimg::print_decode_error(String("extended_images: AVIF: YUV->RGB failed: ") + avifResultToString(r));
        avifRGBImageFreePixels(&rgb); return nullptr;
    }
    // Color management (v1.3.0): transform in place before packing.
    // v1.4.0: PQ/HLG sources (cs.is_hdr) take the optional tone map when
    // enabled — the plain transform skips them (it would clip highlights).
    const size_t npixels = (size_t)w * (size_t)h;
    if (want16 && cs.is_hdr && extimg::get_hdr_tone_map()) {
        // The 16-bit RGB buffer still carries the PQ/HLG coding; map it to
        // 8-bit display-referred sRGB in place and pack as 8-bit.
        const int chans = alpha ? 4 : 3;
        extimg::tonemap_u16_to_u8(rgb.pixels, npixels, chans, 65535,
                                  extimg::hdr_source_is_hlg(cs));
        PackedByteArray px; px.resize((int64_t)((size_t)w * chans * h));
        // tonemap wrote u8 samples over the first half of each u16 slot;
        // compact them out.
        const uint16_t *src16 = (const uint16_t *)rgb.pixels;
        const uint8_t *src8 = (const uint8_t *)rgb.pixels;
        uint8_t *dst = px.ptrw();
        for (size_t i = 0; i < npixels; i++)
            for (int ch = 0; ch < chans; ch++)
                dst[i * chans + ch] = src8[i * chans * 2 + ch];
        (void)src16;
        Ref<Image> img8;
        img8.instantiate();
        img8->set_data((int)w, (int)h, false,
                       alpha ? Image::FORMAT_RGBA8 : Image::FORMAT_RGB8, px);
        avifRGBImageFreePixels(&rgb);
        _apply_avif_orientation(img8, d);
        return img8;
    }
    if (want16) {
        extimg::transform_to_srgb(cs, rgb.pixels,
            alpha ? skcms_PixelFormat_RGBA_16161616LE : skcms_PixelFormat_RGB_161616LE,
            npixels, "AVIF");
    } else {
        extimg::transform_to_srgb(cs, rgb.pixels,
            alpha ? skcms_PixelFormat_RGBA_8888 : skcms_PixelFormat_RGB_888,
            npixels, "AVIF");
    }
    Ref<Image> img;
    if (want16) {
        img = _image_from_16(w, h, rgb.pixels, rgb.rowBytes, alpha ? 4 : 3, false);
    } else {
        size_t bpp = alpha ? 4 : 3;
        size_t rb = (size_t)w * bpp;
        PackedByteArray px; px.resize((int64_t)(rb * h));
        if (rgb.rowBytes == rb) memcpy(px.ptrw(), rgb.pixels, rb * h);
        else { uint8_t *dst = px.ptrw(); for (uint32_t y=0;y<h;y++) memcpy(dst+y*rb, rgb.pixels+y*rgb.rowBytes, rb); }
        img = memnew(Image);
        img->set_data((int)w, (int)h, false, alpha ? Image::FORMAT_RGBA8 : Image::FORMAT_RGB8, px);
    }
    avifRGBImageFreePixels(&rgb);
    _apply_avif_orientation(img, d);
    return img;
}

Ref<Image> decode_avif(const uint8_t *data, size_t size) {
    if (!data || !size) return nullptr;
    if (!extimg::check_file_size("AVIF", size)) return nullptr;
    avifDecoder *dec = avifDecoderCreate();
    if (!dec) return nullptr;
    dec->maxThreads = 0; dec->allowProgressive = AVIF_FALSE;
    dec->ignoreExif = AVIF_TRUE; dec->ignoreXMP = AVIF_TRUE;
    avifResult r = avifDecoderSetIOMemory(dec, data, size);
    if (r != AVIF_RESULT_OK) {
        extimg::print_decode_error(String("extended_images: AVIF: cannot read input: ") + avifResultToString(r));
        avifDecoderDestroy(dec); return nullptr;
    }
    r = avifDecoderParse(dec);
    if (r != AVIF_RESULT_OK) {
        extimg::print_decode_error(String("extended_images: AVIF: parse failed: ") + avifResultToString(r));
        avifDecoderDestroy(dec); return nullptr;
    }
    extimg::ColorSource cs;
    _avif_color_source(dec, cs);
    r = avifDecoderNextImage(dec);
    if (r != AVIF_RESULT_OK) {
        extimg::print_decode_error(String("extended_images: AVIF: no image: ") + avifResultToString(r));
        avifDecoderDestroy(dec); return nullptr;
    }
    Ref<Image> img = _avif_frame_to_image(dec, cs);
    avifDecoderDestroy(dec);
    return img;
}

bool decode_avif_info(const uint8_t *data, size_t size, AnimInfo &out) {
    if (!data || !size) return false;
    if (!extimg::check_file_size("AVIF", size)) return false;
    avifDecoder *dec = avifDecoderCreate();
    if (!dec) return false;
    dec->maxThreads = 0; dec->allowProgressive = AVIF_FALSE;
    dec->ignoreExif = AVIF_TRUE; dec->ignoreXMP = AVIF_TRUE;
    avifResult r = avifDecoderSetIOMemory(dec, data, size);
    if (r != AVIF_RESULT_OK) {
        extimg::print_decode_error(String("extended_images: AVIF: cannot read input: ") + avifResultToString(r));
        avifDecoderDestroy(dec); return false;
    }
    r = avifDecoderParse(dec);
    if (r != AVIF_RESULT_OK) {
        extimg::print_decode_error(String("extended_images: AVIF: parse failed: ") + avifResultToString(r));
        avifDecoderDestroy(dec); return false;
    }
    // A real animation sequence (not a progressive image).
    out.animated = (dec->imageCount > 1) && (dec->progressiveState != AVIF_PROGRESSIVE_STATE_ACTIVE);
    out.loop_count = dec->repetitionCount; // -1 = infinite, n = play n+1 times
    out.total_duration = (float)dec->duration;
    out.icc_profile = _avif_icc_bytes(dec);
    extimg::ColorSource cs;
    _avif_color_source(dec, cs);
    r = avifDecoderNextImage(dec);
    if (r != AVIF_RESULT_OK) {
        extimg::print_decode_error(String("extended_images: AVIF: no image: ") + avifResultToString(r));
        avifDecoderDestroy(dec); return false;
    }
    out.bit_depth = (int)dec->image->depth;
    out.has_alpha = dec->alphaPresent ? true : (dec->image->alphaPlane != nullptr);
    Ref<Image> first = _avif_frame_to_image(dec, cs);
    if (first.is_null()) { avifDecoderDestroy(dec); return false; }
    out.frames.push_back(first);
    out.frame_durations.push_back((float)dec->imageTiming.duration);
    if (out.animated) {
        while (true) {
            r = avifDecoderNextImage(dec);
            if (r != AVIF_RESULT_OK) {
                if (r != AVIF_RESULT_NO_IMAGES_REMAINING && r != AVIF_RESULT_NO_CONTENT) {
                    extimg::print_decode_error(String("extended_images: AVIF: frame ") +
                        String::num_int64((int64_t)(out.frames.size() - 1)) + String(" failed: ") + avifResultToString(r));
                }
                break;
            }
            Ref<Image> frame = _avif_frame_to_image(dec, cs);
            if (frame.is_null()) break;
            out.frames.push_back(frame);
            out.frame_durations.push_back((float)dec->imageTiming.duration);
        }
    }
    avifDecoderDestroy(dec);
    return true;
}

// ============================================================
// JPEG XL (v1.2.0: float16/16-bit output, orientation, animation)
// ============================================================

static String _jxl_status_name(JxlDecoderStatus st) {
    switch (st) {
        case JXL_DEC_SUCCESS: return "SUCCESS";
        case JXL_DEC_ERROR: return "ERROR (corrupt or unsupported stream)";
        case JXL_DEC_NEED_MORE_INPUT: return "NEED_MORE_INPUT (truncated file)";
        case JXL_DEC_BASIC_INFO: return "BASIC_INFO";
        case JXL_DEC_COLOR_ENCODING: return "COLOR_ENCODING";
        case JXL_DEC_NEED_IMAGE_OUT_BUFFER: return "NEED_IMAGE_OUT_BUFFER";
        case JXL_DEC_FULL_IMAGE: return "FULL_IMAGE";
        case JXL_DEC_FRAME: return "FRAME";
        default: return String("status ") + String::num_int64((int64_t)st);
    }
}

// Decodes JXL frames into `out`. first_frame_only stops after the first
// JXL_DEC_FULL_IMAGE (plain decode_avif-style use).
// v1.3.0: captures the file's ICC profile and converts each frame to sRGB
// (integer buffers only; float/HDR frames stay untouched).
static bool _jxl_decode_frames(const uint8_t *data, size_t size, AnimInfo &out, bool first_frame_only) {
    auto dec = JxlDecoderMake(nullptr);
    if (!dec) return false;
    if (JxlDecoderSetInput(dec.get(), data, size) != JXL_DEC_SUCCESS) {
        extimg::print_decode_error("extended_images: JXL: cannot set input.");
        return false;
    }
    if (JxlDecoderSubscribeEvents(dec.get(),
            JXL_DEC_BASIC_INFO | JXL_DEC_COLOR_ENCODING | JXL_DEC_FRAME | JXL_DEC_FULL_IMAGE) != JXL_DEC_SUCCESS) {
        extimg::print_decode_error("extended_images: JXL: cannot subscribe events.");
        return false;
    }
    JxlBasicInfo info; bool have_info = false;
    bool want16 = false;
    JxlPixelFormat pf = {4, JXL_TYPE_UINT8, JXL_NATIVE_ENDIAN, 0};
    PackedByteArray px; bool decoded_any = false;
    JxlFrameHeader fheader;
    bool have_frame_header = false;
    extimg::ColorSource cs; cs.valid = false;
    std::vector<uint8_t> icc;
    bool color_captured = false;
    while (true) {
        JxlDecoderStatus st = JxlDecoderProcessInput(dec.get());
        if (st == JXL_DEC_ERROR || st == JXL_DEC_NEED_MORE_INPUT) {
            extimg::print_decode_error(String("extended_images: JXL: decode failed: ") + _jxl_status_name(st));
            return false;
        }
        if (st == JXL_DEC_BASIC_INFO) {
            if (JxlDecoderGetBasicInfo(dec.get(), &info) != JXL_DEC_SUCCESS) {
                extimg::print_decode_error("extended_images: JXL: cannot read basic info.");
                return false;
            }
            have_info = true;
            out.bit_depth = (int)info.bits_per_sample;
            out.is_float = (info.exponent_bits_per_sample > 0);
            out.has_alpha = (info.alpha_bits > 0);
            // Enforce the pixel cap BEFORE the out-buffer is requested.
            if (!extimg::check_dimensions("JXL", info.xsize, info.ysize)) return false;
            want16 = extimg::get_hdr_output() && (info.bits_per_sample > 8);
            pf.data_type = want16
                ? (out.is_float ? JXL_TYPE_FLOAT16 : JXL_TYPE_UINT16)
                : JXL_TYPE_UINT8;
            pf.num_channels = want16 ? (info.alpha_bits > 0 ? 4 : 3)
                                     : (info.alpha_bits > 0 ? 4 : 3);
            // v2.0.0: request only the channels the source has. An 8-bit
            // opaque image now decodes as RGB8 (was always RGBA8, +33%
            // memory for nothing); the round-trip with the encoder also
            // becomes format-exact.
            continue;
        }
        if (st == JXL_DEC_COLOR_ENCODING) {
            // The pixels we request arrive in the TARGET_DATA profile; grab
            // it as the source for the sRGB transform, and keep the ORIGINAL
            // profile bytes for the ExtendedImageInfo API.
            size_t icc_size = 0;
            if (JxlDecoderGetICCProfileSize(dec.get(), JXL_COLOR_PROFILE_TARGET_DATA,
                                            &icc_size) == JXL_DEC_SUCCESS && icc_size > 0) {
                icc.resize(icc_size);
                if (JxlDecoderGetColorAsICCProfile(dec.get(), JXL_COLOR_PROFILE_TARGET_DATA,
                        icc.data(), icc.size()) == JXL_DEC_SUCCESS) {
                    extimg::color_source_from_icc(icc.data(), icc.size(), cs);
                }
            }
            // v1.4.0: the structured (encoded) profile tells the REAL
            // transfer function even when the ICC bytes are a synthesized
            // identity TRC (libjxl does that for PQ/HLG — pre-ICCv4.4
            // profiles cannot semantically signal HDR). Mark PQ/HLG so the
            // optional tone map can pick them up.
            JxlColorEncoding enc;
            if (JxlDecoderGetColorAsEncodedProfile(dec.get(), JXL_COLOR_PROFILE_TARGET_DATA,
                                                   &enc) == JXL_DEC_SUCCESS) {
                if (enc.transfer_function == JXL_TRANSFER_FUNCTION_PQ ||
                    enc.transfer_function == JXL_TRANSFER_FUNCTION_HLG) {
                    cs.is_hdr = true;
                    cs.hlg = (enc.transfer_function == JXL_TRANSFER_FUNCTION_HLG);
                    cs.valid = false; // never plain-transform an HDR source
                } else {
                    cs.hlg = false;
                }
            }
            color_captured = true;
            continue;
        }
        if (st == JXL_DEC_FRAME) {
            if (JxlDecoderGetFrameHeader(dec.get(), &fheader) != JXL_DEC_SUCCESS) {
                extimg::print_decode_error("extended_images: JXL: cannot read frame header.");
                return false;
            }
            have_frame_header = true;
            if (info.have_animation) out.animated = true;
            continue;
        }
        if (st == JXL_DEC_NEED_IMAGE_OUT_BUFFER) {
            if (!have_info) {
                extimg::print_decode_error("extended_images: JXL: output buffer requested before basic info.");
                return false;
            }
            size_t bs;
            if (JxlDecoderImageOutBufferSize(dec.get(), &pf, &bs) != JXL_DEC_SUCCESS) {
                extimg::print_decode_error("extended_images: JXL: cannot get output buffer size.");
                return false;
            }
            px.resize((int64_t)bs);
            if (JxlDecoderSetImageOutBuffer(dec.get(), &pf, px.ptrw(), bs) != JXL_DEC_SUCCESS) {
                extimg::print_decode_error("extended_images: JXL: cannot set output buffer.");
                return false;
            }
            continue;
        }
        if (st == JXL_DEC_FULL_IMAGE) {
            if (!have_info) return false;
            // Color management (v1.3.0): integer buffers only.
            // v1.4.0: PQ/HLG HDR sources take the optional tone map instead
            // (cs.is_hdr set by color_source_from_icc / the CICP path).
            const size_t npixels = (size_t)info.xsize * (size_t)info.ysize;
            if (cs.is_hdr && want16 && extimg::get_hdr_tone_map()) {
                const int chans = (info.alpha_bits > 0) ? 4 : 3;
                if (out.is_float) {
                    extimg::tonemap_f16_to_u8(px.ptrw(), npixels, chans,
                                               extimg::hdr_source_is_hlg(cs));
                } else {
                    extimg::tonemap_u16_to_u8(px.ptrw(), npixels, chans, 65535,
                                               extimg::hdr_source_is_hlg(cs));
                }
                // compact u8 results out of the u16 slots
                PackedByteArray q; q.resize((int64_t)((size_t)info.xsize * info.ysize * 4));
                const uint8_t *src8 = (const uint8_t *)px.ptr();
                uint8_t *dst = q.ptrw();
                for (size_t i = 0; i < npixels; i++)
                    for (int ch = 0; ch < 3; ch++)
                        dst[i * 4 + ch] = src8[i * chans * 2 + ch];
                // alpha: high byte of the u16 alpha slot
                for (size_t i = 0; i < npixels; i++)
                    dst[i * 4 + 3] = (chans == 4) ? src8[(i * chans + 3) * 2] : 255;
                Ref<Image> img8;
                img8.instantiate();
                // v2.0.0: no synthetic opaque alpha channel.
                img8->set_data((int)info.xsize, (int)info.ysize, false,
                               (chans == 4) ? Image::FORMAT_RGBA8 : Image::FORMAT_RGB8, q);
                if (img8.is_null()) return false;
                _apply_orientation(img8, (int)info.orientation);
                out.frames.push_back(img8);
                if (info.have_animation && have_frame_header) {
                    float tps = (info.animation.tps_denominator > 0)
                        ? (float)info.animation.tps_numerator / (float)info.animation.tps_denominator
                        : 10.0f;
                    float dur = (tps > 0.0f) ? (float)fheader.duration / tps : 0.0f;
                    out.frame_durations.push_back(dur);
                    out.total_duration += dur;
                }
                decoded_any = true;
                if (first_frame_only) return true;
                continue;
            }
            if (color_captured && !out.is_float) {
                if (want16) {
                    extimg::transform_to_srgb(cs, px.ptrw(),
                        (info.alpha_bits > 0) ? skcms_PixelFormat_RGBA_16161616LE
                                              : skcms_PixelFormat_RGB_161616LE,
                        npixels, "JXL");
                } else {
                    extimg::transform_to_srgb(cs, px.ptrw(),
                        (info.alpha_bits > 0) ? skcms_PixelFormat_RGBA_8888
                                              : skcms_PixelFormat_RGB_888,
                        npixels, "JXL");
                }
            }
            Ref<Image> img;
            if (want16) {
                int chans = (info.alpha_bits > 0) ? 4 : 3;
                size_t rb = (size_t)info.xsize * chans * 2;
                img = _image_from_16(info.xsize, info.ysize, px.ptr(), rb, chans, out.is_float);
            } else {
                // v2.0.0: keep the source's channel count (RGB8 vs RGBA8).
                const int chans8 = (info.alpha_bits > 0) ? 4 : 3;
                PackedByteArray q; q.resize((int64_t)((size_t)info.xsize * info.ysize * chans8));
                memcpy(q.ptrw(), px.ptr(), (size_t)info.xsize * info.ysize * chans8);
                img = memnew(Image);
                img->set_data((int)info.xsize, (int)info.ysize, false,
                              (chans8 == 4) ? Image::FORMAT_RGBA8 : Image::FORMAT_RGB8, q);
            }
            if (img.is_null()) return false;
            // JXL orientation 1-8 uses the same EXIF encoding.
            _apply_orientation(img, (int)info.orientation);
            out.frames.push_back(img);
            if (info.have_animation && have_frame_header) {
                // duration is in ticks; tps = ticks per second of a time unit.
                float tps = (info.animation.tps_denominator > 0)
                    ? (float)info.animation.tps_numerator / (float)info.animation.tps_denominator
                    : 10.0f;
                float dur = (tps > 0.0f) ? (float)fheader.duration / tps : 0.0f;
                out.frame_durations.push_back(dur);
                out.total_duration += dur;
            }
            decoded_any = true;
            if (first_frame_only) return true;
            continue;
        }
        if (st == JXL_DEC_SUCCESS) break;
        extimg::print_decode_error(String("extended_images: JXL: unexpected status: ") + _jxl_status_name(st));
        return false;
    }
    if (!icc.empty()) {
        out.icc_profile.resize((int64_t)icc.size());
        memcpy(out.icc_profile.ptrw(), icc.data(), icc.size());
    }
    if (info.have_animation) out.loop_count = (int)info.animation.num_loops;
    return decoded_any;
}

Ref<Image> decode_jxl(const uint8_t *data, size_t size) {
    if (!data || !size) return nullptr;
    if (!extimg::check_file_size("JXL", size)) return nullptr;
    AnimInfo info;
    if (!_jxl_decode_frames(data, size, info, true)) return nullptr;
    if (info.frames.is_empty()) {
        extimg::print_decode_error("extended_images: JXL: stream ended without an image.");
        return nullptr;
    }
    return info.frames[0];
}

bool decode_jxl_info(const uint8_t *data, size_t size, AnimInfo &out) {
    if (!data || !size) return false;
    if (!extimg::check_file_size("JXL", size)) return false;
    return _jxl_decode_frames(data, size, out, false);
}

// ============================================================
// HEIC / HEIF (libheif + libde265) — v1.2.0: irot/imir orientation
// ============================================================

// Orientation from the item's irot/imir properties, as an EXIF 1-8 value.
// irot is anti-clockwise: 90 -> EXIF 8, 180 -> 3, 270 -> 6.
// imir vertical (0) flips top/bottom; horizontal (1) flips left/right.
static int _heif_orientation(heif_context *ctx, heif_item_id item_id) {
    int rot_ccw = heif_item_get_property_transform_rotation_ccw(ctx, item_id, 0);
    enum heif_transform_mirror_direction mir = heif_item_get_property_transform_mirror(ctx, item_id, 0);
    if (rot_ccw < 0 && mir == heif_transform_mirror_direction_invalid) return 1;
    int orient = 1;
    switch (rot_ccw) {
        case 90: orient = 8; break;    // 90 anti-clockwise
        case 180: orient = 3; break;
        case 270: orient = 6; break;  // 270 CCW == 90 CW
        default: break;               // 0 or error -> unchanged
    }
    if (mir == heif_transform_mirror_direction_vertical) {
        static const int with_v[9] = {0, 4, 5, 6, 1, 2, 7, 8, 3}; // rot then vertical flip
        orient = with_v[orient];
    } else if (mir == heif_transform_mirror_direction_horizontal) {
        static const int with_h[9] = {0, 2, 1, 4, 3, 8, 5, 6, 7};
        orient = with_h[orient];
    }
    return orient;
}

Ref<Image> decode_heic(const uint8_t *data, size_t size, PackedByteArray *icc_out) {
    if (!data || !size) return nullptr;
    if (!extimg::check_file_size("HEIC", size)) return nullptr;
    struct heif_context *ctx = heif_context_alloc();
    if (!ctx) return nullptr;
    struct heif_error err = heif_context_read_from_memory(ctx, data, size, nullptr);
    if (err.code != heif_error_Ok) {
        extimg::print_decode_error(String("extended_images: HEIC: cannot read container: ") + err.message);
        heif_context_free(ctx); return nullptr;
    }
    heif_item_id primary_id = 0;
    err = heif_context_get_primary_image_ID(ctx, &primary_id);
    if (err.code != heif_error_Ok) {
        extimg::print_decode_error(String("extended_images: HEIC: no primary image: ") + err.message);
        heif_context_free(ctx); return nullptr;
    }
    int orientation = _heif_orientation(ctx, primary_id);
    struct heif_image_handle *handle = nullptr;
    err = heif_context_get_image_handle(ctx, primary_id, &handle);
    if (err.code != heif_error_Ok) {
        extimg::print_decode_error(String("extended_images: HEIC: cannot get handle: ") + err.message);
        heif_context_free(ctx); return nullptr;
    }
    // Color profile (v1.3.0): embedded ICC first, nclx/CICP second. The nclx
    // struct also carries decoded primaries, so exotic code points still work.
    extimg::ColorSource cs; cs.valid = false;
    PackedByteArray icc;
    heif_color_profile_type cpt = heif_image_handle_get_color_profile_type(handle);
    // 'rICC' and 'prof' both wrap a raw ICC payload; nclx is CICP.
    if (cpt == heif_color_profile_type_rICC || cpt == heif_color_profile_type_prof) {
        size_t isz = heif_image_handle_get_raw_color_profile_size(handle);
        if (isz > 0) {
            std::vector<uint8_t> ibuf(isz);
            err = heif_image_handle_get_raw_color_profile(handle, ibuf.data());
            if (err.code == heif_error_Ok) {
                extimg::color_source_from_icc(ibuf.data(), ibuf.size(), cs);
                icc.resize((int64_t)isz);
                memcpy(icc.ptrw(), ibuf.data(), isz);
            }
        }
    } else if (cpt == heif_color_profile_type_nclx) {
        struct heif_color_profile_nclx *nclx = nullptr;
        err = heif_image_handle_get_nclx_color_profile(handle, &nclx);
        if (err.code == heif_error_Ok && nclx) {
            extimg::color_source_from_primaries(
                nclx->color_primary_red_x, nclx->color_primary_red_y,
                nclx->color_primary_green_x, nclx->color_primary_green_y,
                nclx->color_primary_blue_x, nclx->color_primary_blue_y,
                nclx->color_primary_white_x, nclx->color_primary_white_y,
                (int)nclx->transfer_characteristics, cs);
            heif_nclx_color_profile_free(nclx);
        }
    }
    // Enforce the pixel cap BEFORE heif_decode_image allocates its buffers.
    int pw = heif_image_handle_get_width(handle);
    int ph = heif_image_handle_get_height(handle);
    if (!extimg::check_dimensions("HEIC", (uint32_t)pw, (uint32_t)ph)) {
        heif_image_handle_release(handle); heif_context_free(ctx); return nullptr;
    }
    struct heif_image *img_heif = nullptr;
    err = heif_decode_image(handle, &img_heif, heif_colorspace_RGB, heif_chroma_interleaved_RGBA, nullptr);
    if (err.code != heif_error_Ok) {
        extimg::print_decode_error(String("extended_images: HEIC: decode failed: ") + err.message);
        heif_image_handle_release(handle); heif_context_free(ctx); return nullptr;
    }
    int w = heif_image_get_width(img_heif, heif_channel_interleaved);
    int h = heif_image_get_height(img_heif, heif_channel_interleaved);
    if (!extimg::check_dimensions("HEIC", (uint32_t)w, (uint32_t)h)) {
        heif_image_release(img_heif); heif_image_handle_release(handle); heif_context_free(ctx); return nullptr;
    }
    int stride = 0;
    const uint8_t *plane = heif_image_get_plane_readonly(img_heif, heif_channel_interleaved, &stride);
    if (!plane) {
        extimg::print_decode_error("extended_images: HEIC: no pixel plane returned.");
        heif_image_release(img_heif); heif_image_handle_release(handle); heif_context_free(ctx); return nullptr;
    }
    size_t row_bytes = (size_t)w * 4;
    PackedByteArray px; px.resize((int64_t)(row_bytes * h));
    if (stride == (int)row_bytes) {
        memcpy(px.ptrw(), plane, row_bytes * h);
    } else {
        uint8_t *dst = px.ptrw();
        for (int y = 0; y < h; y++) memcpy(dst + y * row_bytes, plane + y * stride, row_bytes);
    }
    heif_image_release(img_heif);
    heif_image_handle_release(handle);
    heif_context_free(ctx);
    // Color management (v1.3.0): RGBA8 in place, before orientation.
    extimg::transform_to_srgb(cs, px.ptrw(), skcms_PixelFormat_RGBA_8888,
                              (size_t)w * (size_t)h, "HEIC");
    if (icc_out) *icc_out = icc;
    Ref<Image> img = memnew(Image);
    img->set_data(w, h, false, Image::FORMAT_RGBA8, px);
    _apply_orientation(img, orientation);
    return img;
}

// ============================================================
// QOI (Quite OK Image format)
// ============================================================
Ref<Image> decode_qoi(const uint8_t *data, size_t size) {
    if (!data || !size) return nullptr;
    if (!extimg::check_file_size("QOI", size)) return nullptr;
    qoi_desc desc;
    // v2.0.0: request the source's own channel count (3 or 4) instead of
    // always 4 — opaque QOIs decode as RGB8, matching what was encoded.
    const int req_ch = 4;
    void *pixels = qoi_decode(data, (int)size, &desc, req_ch);
    if (!pixels) {
        extimg::print_decode_error("extended_images: QOI: decode failed (corrupt or truncated file).");
        return nullptr;
    }
    if (!extimg::check_dimensions("QOI", desc.width, desc.height)) {
        free(pixels); return nullptr;
    }
    // qoi_decode always returns RGBA regardless of the file's channel
    // count (it fills alpha=255 for 3-channel files); compaction happens
    // right below.
    size_t pixel_count = (size_t)desc.width * desc.height;
    PackedByteArray px; px.resize((int64_t)(pixel_count * 4));
    memcpy(px.ptrw(), pixels, pixel_count * 4);
    free(pixels);
    Ref<Image> img = memnew(Image);
    if (desc.channels == 3) {
        // compact RGBA -> RGB
        PackedByteArray rgb; rgb.resize((int64_t)(pixel_count * 3));
        const uint8_t *s = px.ptr();
        uint8_t *d = rgb.ptrw();
        for (size_t i = 0; i < pixel_count; i++) {
            d[i * 3 + 0] = s[i * 4 + 0];
            d[i * 3 + 1] = s[i * 4 + 1];
            d[i * 3 + 2] = s[i * 4 + 2];
        }
        img->set_data(desc.width, desc.height, false, Image::FORMAT_RGB8, rgb);
    } else {
        img->set_data(desc.width, desc.height, false, Image::FORMAT_RGBA8, px);
    }
    return img;
}
