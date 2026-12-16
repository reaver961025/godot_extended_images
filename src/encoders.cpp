#include "encoders.h"
#include "image_decoders.h"

#include <godot_cpp/variant/utility_functions.hpp>

#include <jxl/encode.h>
#include <jxl/encode_cxx.h>

#include <cstring>
#include <cstdlib>
#include <cmath>
#include <vector>

// QOI encoder (same vendored single-header the decoder uses).
// qoi.h's implementation is already compiled in image_decoders.cpp with
// QOI_IMPLEMENTATION; here we only call qoi_encode (declared in qoi.h).
#include "qoi.h"

using namespace godot;

namespace extimg {

// ------------------------------------------------------------
// shared helpers
// ------------------------------------------------------------

// Maps a Godot Image format to (channels, jxl data type, bits, is_float).
static bool _jxl_pixel_format(Image::Format fmt, JxlPixelFormat &pf, int &bits,
                               bool &is_float, bool &alpha) {
    switch (fmt) {
        case Image::FORMAT_RGB8:   pf.num_channels = 3; bits = 8;  is_float = false; alpha = false; break;
        case Image::FORMAT_RGBA8:   pf.num_channels = 4; bits = 8;  is_float = false; alpha = true;  break;
        case Image::FORMAT_RGB16:  pf.num_channels = 3; bits = 16; is_float = false; alpha = false; break;
        case Image::FORMAT_RGBA16: pf.num_channels = 4; bits = 16; is_float = false; alpha = true;  break;
        // half-float HDR straight from the decode path
        case Image::FORMAT_RGBH:   pf.num_channels = 3; bits = 16; is_float = true;  alpha = false; break;
        case Image::FORMAT_RGBAH:  pf.num_channels = 4; bits = 16; is_float = true;  alpha = true;  break;
        default: return false;
    }
    if (is_float) {
        pf.data_type = JXL_TYPE_FLOAT16;
    } else {
        pf.data_type = (bits == 8) ? JXL_TYPE_UINT8 : JXL_TYPE_UINT16;
    }
    pf.endianness = JXL_NATIVE_ENDIAN;
    pf.align = 0;
    return true;
}

// Output loop shared by still and animated JXL: start with 64 KiB and
// grow as ProcessOutput requests. Empty buffer on failure.
static PackedByteArray _jxl_collect_output(JxlEncoder *enc) {
    PackedByteArray out;
    std::vector<uint8_t> buf(64 * 1024);
    uint8_t *next_out = buf.data();
    size_t avail_out = buf.size();
    JxlEncoderStatus st = JXL_ENC_NEED_MORE_OUTPUT;
    while (st == JXL_ENC_NEED_MORE_OUTPUT) {
        st = JxlEncoderProcessOutput(enc, &next_out, &avail_out);
        if (st == JXL_ENC_NEED_MORE_OUTPUT) {
            size_t offset = (size_t)(next_out - buf.data());
            buf.resize(buf.size() * 2);
            next_out = buf.data() + offset;
            avail_out = buf.size() - offset;
        }
    }
    if (st != JXL_ENC_SUCCESS) {
        JxlEncoderError e = JxlEncoderGetError(enc);
        UtilityFunctions::printerr("extended_images: JXL encode: ProcessOutput failed (error ",
            String::num_int64((int64_t)e), ").");
        return out;
    }
    size_t final_size = (size_t)(next_out - buf.data());
    out.resize((int64_t)final_size);
    memcpy(out.ptrw(), buf.data(), final_size);
    return out;
}

// Color description: embedded ICC bytes when the caller provided them,
// structured sRGB otherwise. Called once after SetBasicInfo.
static bool _jxl_set_color(JxlEncoder *enc, const PackedByteArray &icc) {
    if (icc.is_empty()) {
        JxlColorEncoding color = {};
        JxlColorEncodingSetToSRGB(&color, /*is_gray=*/JXL_FALSE);
        return JxlEncoderSetColorEncoding(enc, &color) == JXL_ENC_SUCCESS;
    }
    return JxlEncoderSetICCProfile(enc, (const uint8_t *)icc.ptr(), (size_t)icc.size()) == JXL_ENC_SUCCESS;
}

// Frame settings shared by still and animated: lossless (d=0) at
// quality 100, perceptual distance d=(100-q)/10 below that, effort.
static bool _jxl_frame_settings(JxlEncoderFrameSettings *fs, int quality, int effort) {
    if (quality >= 100) {
        // d=0 with uses_original_profile=true: bit-exact round-trip.
        if (JxlEncoderSetFrameLossless(fs, JXL_TRUE) != JXL_ENC_SUCCESS) return false;
    } else {
        float d = (100.0f - (float)quality) / 10.0f;
        if (JxlEncoderSetFrameDistance(fs, d) != JXL_ENC_SUCCESS) return false;
    }
    if (JxlEncoderFrameSettingsSetOption(fs, JXL_ENC_FRAME_SETTING_EFFORT,
                                         (int64_t)effort) != JXL_ENC_SUCCESS) return false;
    return true;
}

// ------------------------------------------------------------
// JPEG XL, single frame
// ------------------------------------------------------------

PackedByteArray encode_jxl(const Ref<Image> &p_img, int quality, int effort,
                           const PackedByteArray &icc) {
    PackedByteArray out;
    if (p_img.is_null()) return out;
    if (effort < 1) effort = 1;
    if (effort > 9) effort = 9;
    if (quality < 0) quality = 0;
    if (quality > 100) quality = 100;

    int w = p_img->get_width(), h = p_img->get_height();
    if (w <= 0 || h <= 0) return out;

    JxlPixelFormat pf;
    int bits = 8; bool is_float = false, alpha = false;
    if (!_jxl_pixel_format(p_img->get_format(), pf, bits, is_float, alpha)) {
        UtilityFunctions::printerr("extended_images: JXL encode: unsupported pixel format (format id ",
            String::num_int64((int64_t)p_img->get_format()), "); convert to RGB8/RGBA8, RGB16/RGBA16 or RGBH/RGBAH first.");
        return out;
    }

    // Raw samples exactly as the encoder wants them: Godot stores 8/16-bit
    // interleaved and RGBH/RGBAH as half-float interleaved, so get_data()
    // can be fed directly for all supported formats.
    PackedByteArray data = p_img->get_data();
    if (data.is_empty()) return out;

    JxlEncoderPtr enc = JxlEncoderMake(nullptr);
    if (!enc) {
        UtilityFunctions::printerr("extended_images: JXL encode: cannot create encoder.");
        return out;
    }

    JxlBasicInfo info;
    JxlEncoderInitBasicInfo(&info);
    info.xsize = (uint32_t)w;
    info.ysize = (uint32_t)h;
    info.bits_per_sample = (uint32_t)bits;
    info.exponent_bits_per_sample = is_float ? 5 : 0;
    info.num_color_channels = 3;
    if (alpha) {
        info.num_extra_channels = 1;
        info.alpha_bits = (uint32_t)bits;
        info.alpha_exponent_bits = is_float ? 5 : 0;
    }
    // ICC always means "keep my colors as authored": original profile, no
    // encoder-side color transform.
    info.uses_original_profile = (quality >= 100 || !icc.is_empty()) ? JXL_TRUE : JXL_FALSE;
    if (JxlEncoderSetBasicInfo(enc.get(), &info) != JXL_ENC_SUCCESS) {
        UtilityFunctions::printerr("extended_images: JXL encode: SetBasicInfo failed.");
        return out;
    }
    if (!_jxl_set_color(enc.get(), icc)) {
        UtilityFunctions::printerr("extended_images: JXL encode: SetColorEncoding/SetICCProfile failed.");
        return out;
    }

    JxlEncoderFrameSettings *fs = JxlEncoderFrameSettingsCreate(enc.get(), nullptr);
    if (!fs || !_jxl_frame_settings(fs, quality, effort)) {
        UtilityFunctions::printerr("extended_images: JXL encode: frame settings failed.");
        return out;
    }

    if (JxlEncoderAddImageFrame(fs, &pf, data.ptr(), (size_t)data.size()) != JXL_ENC_SUCCESS) {
        UtilityFunctions::printerr("extended_images: JXL encode: AddImageFrame failed (",
            String::num_int64((int64_t)data.size()), " bytes for ",
            String::num_int64(w), "x", String::num_int64(h), ").");
        return out;
    }
    JxlEncoderCloseInput(enc.get());
    return _jxl_collect_output(enc.get());
}

// ------------------------------------------------------------
// JPEG XL, animated
// ------------------------------------------------------------

PackedByteArray encode_jxl_animated(const TypedArray<Image> &frames,
                                    const PackedFloat64Array &durations_ms,
                                    int loops, int quality, int effort,
                                    const PackedByteArray &icc) {
    PackedByteArray out;
    int64_t n = frames.size();
    if (n <= 0) return out;
    if ((int64_t)durations_ms.size() != n) {
        UtilityFunctions::printerr("extended_images: JXL animated encode: durations_ms size (",
            String::num_int64(durations_ms.size()), ") must match frames count (",
            String::num_int64(n), ").");
        return out;
    }
    if (effort < 1) effort = 1;
    if (effort > 9) effort = 9;
    if (quality < 0) quality = 0;
    if (quality > 100) quality = 100;
    if (loops < 0) loops = 0;

    // First frame defines the layout; the rest must match it.
    Vector<Ref<Image>> imgs;
    Ref<Image> first = frames[0];
    if (first.is_null()) return out;
    int w = first->get_width(), h = first->get_height();
    Image::Format fmt = first->get_format();
    if (w <= 0 || h <= 0) return out;

    JxlPixelFormat pf;
    int bits = 8; bool is_float = false, alpha = false;
    if (!_jxl_pixel_format(fmt, pf, bits, is_float, alpha)) {
        UtilityFunctions::printerr("extended_images: JXL animated encode: unsupported pixel format (format id ",
            String::num_int64((int64_t)fmt), ").");
        return out;
    }

    for (int64_t i = 0; i < n; i++) {
        Ref<Image> img = frames[i];
        if (img.is_null() || img->get_width() != w || img->get_height() != h ||
            img->get_format() != fmt || img->get_data().is_empty()) {
            UtilityFunctions::printerr("extended_images: JXL animated encode: frame ",
                String::num_int64(i), " is null, resized or in a different format than frame 0.");
            return out;
        }
        imgs.push_back(img);
    }

    JxlEncoderPtr enc = JxlEncoderMake(nullptr);
    if (!enc) {
        UtilityFunctions::printerr("extended_images: JXL animated encode: cannot create encoder.");
        return out;
    }

    JxlBasicInfo info;
    JxlEncoderInitBasicInfo(&info);
    info.xsize = (uint32_t)w;
    info.ysize = (uint32_t)h;
    info.bits_per_sample = (uint32_t)bits;
    info.exponent_bits_per_sample = is_float ? 5 : 0;
    info.num_color_channels = 3;
    if (alpha) {
        info.num_extra_channels = 1;
        info.alpha_bits = (uint32_t)bits;
        info.alpha_exponent_bits = is_float ? 5 : 0;
    }
    info.uses_original_profile = (quality >= 100 || !icc.is_empty()) ? JXL_TRUE : JXL_FALSE;
    info.have_animation = JXL_TRUE;
    // 1000 ticks per second: frame durations are plain milliseconds.
    info.animation.tps_numerator = 1000;
    info.animation.tps_denominator = 1;
    info.animation.num_loops = (uint32_t)loops; // 0 = infinite (JXL spec)
    info.animation.have_timecodes = JXL_FALSE;
    if (JxlEncoderSetBasicInfo(enc.get(), &info) != JXL_ENC_SUCCESS) {
        UtilityFunctions::printerr("extended_images: JXL animated encode: SetBasicInfo failed.");
        return out;
    }
    if (!_jxl_set_color(enc.get(), icc)) {
        UtilityFunctions::printerr("extended_images: JXL animated encode: SetColorEncoding/SetICCProfile failed.");
        return out;
    }

    for (int64_t i = 0; i < n; i++) {
        JxlEncoderFrameSettings *fs = JxlEncoderFrameSettingsCreate(enc.get(), nullptr);
        if (!fs || !_jxl_frame_settings(fs, quality, effort)) {
            UtilityFunctions::printerr("extended_images: JXL animated encode: frame settings failed (frame ",
                String::num_int64(i), ").");
            return out;
        }
        JxlFrameHeader fh;
        JxlEncoderInitFrameHeader(&fh);
        double ms = durations_ms[i];
        if (ms < 1.0) ms = 1.0;
        fh.duration = (uint32_t)llround(ms);
        if (JxlEncoderSetFrameHeader(fs, &fh) != JXL_ENC_SUCCESS) {
            UtilityFunctions::printerr("extended_images: JXL animated encode: SetFrameHeader failed (frame ",
                String::num_int64(i), ").");
            return out;
        }
        PackedByteArray data = imgs[i]->get_data();
        if (JxlEncoderAddImageFrame(fs, &pf, data.ptr(), (size_t)data.size()) != JXL_ENC_SUCCESS) {
            UtilityFunctions::printerr("extended_images: JXL animated encode: AddImageFrame failed (frame ",
                String::num_int64(i), ").");
            return out;
        }
    }
    JxlEncoderCloseInput(enc.get());
    return _jxl_collect_output(enc.get());
}

// ------------------------------------------------------------
// QOI
// ------------------------------------------------------------

PackedByteArray encode_qoi(const Ref<Image> &p_img) {
    PackedByteArray out;
    if (p_img.is_null()) return out;
    int w = p_img->get_width(), h = p_img->get_height();
    if (w <= 0 || h <= 0) return out;

    Image::Format fmt = p_img->get_format();
    bool alpha;
    switch (fmt) {
        case Image::FORMAT_RGB8:  alpha = false; break;
        case Image::FORMAT_RGBA8: alpha = true;  break;
        default:
            UtilityFunctions::printerr("extended_images: QOI encode: unsupported pixel format (format id ",
                String::num_int64((int64_t)fmt), "); QOI is 8-bit, convert to RGB8/RGBA8 first.");
            return out;
    }
    PackedByteArray data = p_img->get_data();
    if (data.is_empty()) return out;

    qoi_desc desc;
    memset(&desc, 0, sizeof desc);
    desc.width = w;
    desc.height = h;
    desc.channels = alpha ? 4 : 3;
    desc.colorspace = QOI_SRGB;
    int sz = 0;
    void *encoded = qoi_encode(data.ptr(), &desc, &sz);
    if (!encoded || sz <= 0) {
        UtilityFunctions::printerr("extended_images: QOI encode: qoi_encode failed.");
        if (encoded) free(encoded);
        return out;
    }
    out.resize((int64_t)sz);
    memcpy(out.ptrw(), encoded, (size_t)sz);
    free(encoded);
    return out;
}

} // namespace extimg
