// v2.1.0 — AVIF encoding via the vendored libavif 1.4.2 + libaom 3.15.3
// (AVIF_CODEC_AOM_ENCODE; decode stays on dav1d).
//
// 8-bit RGB8/RGBA8 only, YUV 4:4:4 with the IDENTITY matrix and full
// range: the AV1 planes ARE the RGB samples, so no color transform is
// applied and lossless (quality 100) round-trips pixel-exact. ICC bytes
// provided by the caller are embedded in the image's icc box.
//
// Animations: timescale 1000 (durations are milliseconds), loops follow
// the AVIF/JXL shared semantics (0 = infinite, N = play N+1 times →
// encoder->repetitionCount = N), which is what ExtendedImageInfo reads
// back after decode.

#include "encoders.h"

#include <godot_cpp/variant/utility_functions.hpp>

#include <avif/avif.h>

#include <cmath>
#include <cstring>

using namespace godot;

namespace extimg {

// Builds one ready-to-encode avifImage from a Godot Image. Returns null
// (and prints) on unsupported input.
static avifImage *_avif_image_from_godot(const Ref<Image> &p_img, const PackedByteArray &icc) {
    Image::Format fmt = p_img->get_format();
    bool alpha;
    switch (fmt) {
        case Image::FORMAT_RGB8:  alpha = false; break;
        case Image::FORMAT_RGBA8: alpha = true;  break;
        default:
            UtilityFunctions::printerr("extended_images: AVIF encode: unsupported pixel format (format id ",
                String::num_int64((int64_t)fmt), "); AVIF encoding is 8-bit, convert to RGB8/RGBA8 first.");
            return nullptr;
    }
    int w = p_img->get_width(), h = p_img->get_height();
    if (w <= 0 || h <= 0) return nullptr;

    PackedByteArray data = p_img->get_data();
    if (data.is_empty()) return nullptr;

    avifImage *image = avifImageCreate((uint32_t)w, (uint32_t)h, 8, AVIF_PIXEL_FORMAT_YUV444);
    if (!image) {
        UtilityFunctions::printerr("extended_images: AVIF encode: avifImageCreate failed.");
        return nullptr;
    }
    // Identity 4:4:4 + full range: YUV planes hold raw RGB samples.
    // colorPrimaries/transferCharacteristics stay "unspecified"; callers
    // who care about exact colors embed an ICC profile.
    image->yuvRange = AVIF_RANGE_FULL;
    image->matrixCoefficients = AVIF_MATRIX_COEFFICIENTS_IDENTITY;
    if (!icc.is_empty()) {
        avifResult r = avifRWDataSet(&image->icc, icc.ptr(), (size_t)icc.size());
        if (r != AVIF_RESULT_OK) {
            UtilityFunctions::printerr("extended_images: AVIF encode: cannot set ICC profile (",
                avifResultToString(r), ").");
            avifImageDestroy(image);
            return nullptr;
        }
    }

    avifRGBImage rgb;
    avifRGBImageSetDefaults(&rgb, image);
    rgb.depth = 8;
    rgb.format = alpha ? AVIF_RGB_FORMAT_RGBA : AVIF_RGB_FORMAT_RGB;
    rgb.pixels = (uint8_t *)data.ptr();
    rgb.rowBytes = (uint32_t)(w * (alpha ? 4 : 3));
    avifResult r = avifImageAllocatePlanes(image, alpha ? AVIF_PLANES_ALL : AVIF_PLANES_YUV);
    if (r != AVIF_RESULT_OK) {
        UtilityFunctions::printerr("extended_images: AVIF encode: AllocatePlanes failed (",
            avifResultToString(r), ").");
        avifImageDestroy(image);
        return nullptr;
    }
    r = avifImageRGBToYUV(image, &rgb);
    if (r != AVIF_RESULT_OK) {
        UtilityFunctions::printerr("extended_images: AVIF encode: RGBToYUV failed (",
            avifResultToString(r), ").");
        avifImageDestroy(image);
        return nullptr;
    }
    return image;
}

static void _avif_report(avifEncoder *enc, avifResult res, const char *where) {
    UtilityFunctions::printerr("extended_images: AVIF encode: ", where, " failed (",
        avifResultToString(res));
    if (enc && enc->diag.error[0] != '\0') {
        UtilityFunctions::printerr("; diag: ", enc->diag.error);
    }
    UtilityFunctions::printerr(").");
}

// Finish + flush + free. Empty buffer on failure.
static PackedByteArray _avif_finish(avifEncoder *enc) {
    PackedByteArray out;
    avifRWData raw = AVIF_DATA_EMPTY;
    avifResult res = avifEncoderFinish(enc, &raw);
    if (res != AVIF_RESULT_OK) {
        _avif_report(enc, res, "Finish");
        avifRWDataFree(&raw);
        return out;
    }
    if (raw.size > 0) {
        out.resize((int64_t)raw.size);
        memcpy(out.ptrw(), raw.data, raw.size);
    }
    avifRWDataFree(&raw);
    return out;
}

PackedByteArray encode_avif(const Ref<Image> &p_img, int quality, int speed,
                            const PackedByteArray &icc) {
    PackedByteArray out;
    if (p_img.is_null()) return out;
    if (quality < 0) quality = 0;
    if (quality > 100) quality = 100;
    if (speed < 0) speed = 0;
    if (speed > 10) speed = 10;

    avifImage *image = _avif_image_from_godot(p_img, icc);
    if (!image) return out;

    avifEncoder *enc = avifEncoderCreate();
    if (!enc) {
        avifImageDestroy(image);
        return out;
    }
    enc->quality = quality; // 100 = lossless (AVIF_QUALITY_LOSSLESS)
    enc->qualityAlpha = quality;
    enc->speed = speed;
    avifResult res = avifEncoderAddImage(enc, image, /*durationInTimescales=*/0,
                                         AVIF_ADD_IMAGE_FLAG_SINGLE);
    if (res == AVIF_RESULT_OK) {
        out = _avif_finish(enc);
    } else {
        _avif_report(enc, res, "AddImage");
    }
    avifEncoderDestroy(enc);
    avifImageDestroy(image);
    return out;
}

PackedByteArray encode_avif_animated(const TypedArray<Image> &frames,
                                     const PackedFloat64Array &durations_ms,
                                     int loops, int quality, int speed,
                                     const PackedByteArray &icc) {
    PackedByteArray out;
    int64_t n = frames.size();
    if (n <= 0) return out;
    if ((int64_t)durations_ms.size() != n) {
        UtilityFunctions::printerr("extended_images: AVIF animated encode: durations_ms size (",
            String::num_int64(durations_ms.size()), ") must match frames count (",
            String::num_int64(n), ").");
        return out;
    }
    if (quality < 0) quality = 0;
    if (quality > 100) quality = 100;
    if (speed < 0) speed = 0;
    if (speed > 10) speed = 10;

    // All frames must share size and format (the first frame decides).
    Ref<Image> first = frames[0];
    if (first.is_null()) return out;
    for (int64_t i = 0; i < n; i++) {
        Ref<Image> img = frames[i];
        if (img.is_null() || img->get_width() != first->get_width() ||
            img->get_height() != first->get_height() || img->get_format() != first->get_format()) {
            UtilityFunctions::printerr("extended_images: AVIF animated encode: frame ",
                String::num_int64(i), " is null, resized or in a different format than frame 0.");
            return out;
        }
    }

    avifEncoder *enc = avifEncoderCreate();
    if (!enc) return out;
    enc->quality = quality;
    enc->qualityAlpha = quality;
    enc->speed = speed;
    // 1000 Hz timescale: durations are plain milliseconds.
    enc->timescale = 1000;
    // loops = 0 → infinite; loops = N → play N+1 times (AVIF semantics).
    enc->repetitionCount = (loops <= 0) ? AVIF_REPETITION_COUNT_INFINITE : loops;

    bool failed = false;
    for (int64_t i = 0; i < n && !failed; i++) {
        Ref<Image> img = frames[i];
        avifImage *image = _avif_image_from_godot(img, i == 0 ? icc : PackedByteArray());
        if (!image) { failed = true; break; }
        double ms = durations_ms[i];
        if (ms < 1.0) ms = 1.0;
        avifResult res = avifEncoderAddImage(enc, image, (uint64_t)llround(ms),
                                             /*flags=*/0);
        avifImageDestroy(image);
        if (res != AVIF_RESULT_OK) {
            _avif_report(enc, res, "AddImage (animation)");
            failed = true;
        }
    }
    if (!failed) {
        out = _avif_finish(enc);
    }
    avifEncoderDestroy(enc);
    return out;
}

} // namespace extimg
