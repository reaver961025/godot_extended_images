#ifndef EXTENDED_IMAGE_FORMAT_H
#define EXTENDED_IMAGE_FORMAT_H

// v2.1.0 — the write side of the add-on, exposed to GDScript.
//
// Godot's ImageFormatSaver cannot be extended from a GDExtension (the
// extension API exposes loaders only), so encoding/saving is offered
// here as a static utility class:
//
//   ExtendedImageFormat.encode_jxl_to_buffer(img, quality := 100, effort := 5, icc := PackedByteArray())
//   ExtendedImageFormat.encode_qoi_to_buffer(img)
//   ExtendedImageFormat.encode_avif_to_buffer(img, quality := 90, speed := 6, icc := PackedByteArray())
//   ExtendedImageFormat.encode_animated_jxl_to_buffer(frames, durations_ms, loops := 0, quality := 100, effort := 5, icc := ...)
//   ExtendedImageFormat.encode_animated_avif_to_buffer(frames, durations_ms, loops := 0, quality := 90, speed := 6, icc := ...)
//   ExtendedImageFormat.save_jxl / save_qoi / save_avif / save_animated_jxl / save_animated_avif
//
// quality: 0..100, 100 = lossless. effort: JXL 1..9 (default 5); speed:
// AVIF 0..10, lower = slower/better (default 6). loops: 0 = infinite,
// N = play N+1 times (what ExtendedImageInfo.loop_count reads back).
// durations_ms[i] = display time of frame i in ms. icc: optional ICC
// profile bytes embedded as the color description.
//
// Formats: JXL accepts RGB8/RGBA8, RGB16/RGBA16 and RGBH/RGBAH (HDR
// float, encoded lossless). AVIF and QOI accept RGB8/RGBA8.

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_float64_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace godot {
class ExtendedImageFormat : public Object {
    GDCLASS(ExtendedImageFormat, Object)

public:
    static PackedByteArray encode_jxl_to_buffer(const Ref<Image> &p_img,
                                                 int p_quality = 100, int p_effort = 5,
                                                 const PackedByteArray &p_icc = PackedByteArray());
    static PackedByteArray encode_qoi_to_buffer(const Ref<Image> &p_img);
    static PackedByteArray encode_avif_to_buffer(const Ref<Image> &p_img,
                                                  int p_quality = 90, int p_speed = 6,
                                                  const PackedByteArray &p_icc = PackedByteArray());
    static PackedByteArray encode_animated_jxl_to_buffer(const TypedArray<Image> &p_frames,
                                                          const PackedFloat64Array &p_durations_ms,
                                                          int p_loops = 0, int p_quality = 100,
                                                          int p_effort = 5,
                                                          const PackedByteArray &p_icc = PackedByteArray());
    static PackedByteArray encode_animated_avif_to_buffer(const TypedArray<Image> &p_frames,
                                                           const PackedFloat64Array &p_durations_ms,
                                                           int p_loops = 0, int p_quality = 90,
                                                           int p_speed = 6,
                                                           const PackedByteArray &p_icc = PackedByteArray());
    static Error save_jxl(const Ref<Image> &p_img, const String &p_path,
                          int p_quality = 100, int p_effort = 5,
                          const PackedByteArray &p_icc = PackedByteArray());
    static Error save_qoi(const Ref<Image> &p_img, const String &p_path);
    static Error save_avif(const Ref<Image> &p_img, const String &p_path,
                           int p_quality = 90, int p_speed = 6,
                           const PackedByteArray &p_icc = PackedByteArray());
    static Error save_animated_jxl(const TypedArray<Image> &p_frames, const String &p_path,
                                   const PackedFloat64Array &p_durations_ms, int p_loops = 0,
                                   int p_quality = 100, int p_effort = 5,
                                   const PackedByteArray &p_icc = PackedByteArray());
    static Error save_animated_avif(const TypedArray<Image> &p_frames, const String &p_path,
                                    const PackedFloat64Array &p_durations_ms, int p_loops = 0,
                                    int p_quality = 90, int p_speed = 6,
                                    const PackedByteArray &p_icc = PackedByteArray());

protected:
    static void _bind_methods();
};
} // namespace godot

#endif // EXTENDED_IMAGE_FORMAT_H
