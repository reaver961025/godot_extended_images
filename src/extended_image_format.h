#ifndef EXTENDED_IMAGE_FORMAT_H
#define EXTENDED_IMAGE_FORMAT_H

// v2.0.0 — the write side of the add-on, exposed to GDScript.
//
// Godot's ImageFormatSaver cannot be extended from a GDExtension (the
// extension API exposes loaders only), so encoding/saving is offered
// here as a static utility class:
//
//   ExtendedImageFormat.encode_jxl_to_buffer(img, quality := 100, effort := 5)
//   ExtendedImageFormat.encode_qoi_to_buffer(img)
//   ExtendedImageFormat.save_jxl(img, path, quality := 100, effort := 5)
//   ExtendedImageFormat.save_qoi(img, path)
//
// quality: 0..100, 100 = lossless (default). effort: 1..9, default 5.
// JXL accepts RGB8/RGBA8, RGB16/RGBA16 and RGBH/RGBAH (HDR float,
// always encoded lossless). QOI accepts RGB8/RGBA8 only.

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/ref.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>

namespace godot {
class ExtendedImageFormat : public Object {
    GDCLASS(ExtendedImageFormat, Object)

public:
    static PackedByteArray encode_jxl_to_buffer(const Ref<Image> &p_img,
                                                 int p_quality = 100, int p_effort = 5);
    static PackedByteArray encode_qoi_to_buffer(const Ref<Image> &p_img);
    static Error save_jxl(const Ref<Image> &p_img, const String &p_path,
                          int p_quality = 100, int p_effort = 5);
    static Error save_qoi(const Ref<Image> &p_img, const String &p_path);

protected:
    static void _bind_methods();
};
} // namespace godot

#endif // EXTENDED_IMAGE_FORMAT_H
