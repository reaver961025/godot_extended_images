#ifndef EXTIMG_ENCODERS_H
#define EXTIMG_ENCODERS_H

// v2.1.0 — encoding: the WRITE side of the add-on.
//
// Godot's ImageFormatSaver is not extensible from GDExtension (no
// ImageFormatSaverExtension in the extension API), so saving is exposed
// through this API instead:
//
//   ExtendedImageFormat.encode_jxl_to_buffer(img, quality, effort, icc)
//   ExtendedImageFormat.encode_qoi_to_buffer(img)
//   ExtendedImageFormat.encode_avif_to_buffer(img, quality, speed, icc)
//   ExtendedImageFormat.encode_animated_jxl_to_buffer(frames, durations_ms, loops, quality, effort, icc)
//   ExtendedImageFormat.encode_animated_avif_to_buffer(frames, durations_ms, loops, quality, speed, icc)
//   ExtendedImageFormat.save_jxl / save_qoi / save_avif / save_animated_jxl / save_animated_avif
//
// quality: 0..100 (100 = lossless). effort (JXL 1..9) and speed (AVIF
// 0..10, lower = slower/better) are pace knobs. loops: 0 = infinite,
// N = play N+1 times — matches what ExtendedImageInfo.loop_count reads
// back for both JXL and AVIF. durations_ms[i] is the display time of
// frame i in milliseconds (all encoders run at a 1000 Hz timescale).
// icc: optional ICC profile bytes embedded as the color description
// (JXL: JxlEncoderSetICCProfile; AVIF: the image's icc box).
//
// Formats: JXL accepts RGB8/RGBA8, RGB16/RGBA16 and RGBH/RGBAH (float
// HDR, encoded lossless). AVIF accepts RGB8/RGBA8 (8-bit, YUV 4:4:4
// identity — the AV1 planes ARE the RGB samples, no color shift).
// QOI accepts RGB8/RGBA8.

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>

namespace extimg {

// JPEG XL, single frame.
godot::PackedByteArray encode_jxl(const godot::Ref<godot::Image> &p_img, int quality, int effort,
                                  const godot::PackedByteArray &icc);

// QOI, single frame (always lossless).
godot::PackedByteArray encode_qoi(const godot::Ref<godot::Image> &p_img);

// JPEG XL animation: one frame per Image, durations in ms.
// All frames must share size and pixel format.
godot::PackedByteArray encode_jxl_animated(const godot::TypedArray<godot::Image> &frames,
                                           const godot::PackedFloat64Array &durations_ms,
                                           int loops, int quality, int effort,
                                           const godot::PackedByteArray &icc);

// AVIF (AV1 via vendored libaom), single frame. quality 100 = lossless.
godot::PackedByteArray encode_avif(const godot::Ref<godot::Image> &p_img, int quality, int speed,
                                   const godot::PackedByteArray &icc);

// AVIF animation: per-frame durations in ms, loops per the shared
// semantics above.
godot::PackedByteArray encode_avif_animated(const godot::TypedArray<godot::Image> &frames,
                                            const godot::PackedFloat64Array &durations_ms,
                                            int loops, int quality, int speed,
                                            const godot::PackedByteArray &icc);

} // namespace extimg

#endif // EXTIMG_ENCODERS_H
