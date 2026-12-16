#ifndef EXTIMG_ENCODERS_H
#define EXTIMG_ENCODERS_H

// v2.0.0 — encoding: the add-on learns to WRITE, not just read.
//
// Godot's ImageFormatSaver is not extensible from GDExtension (no
// ImageFormatSaverExtension in the extension API), so saving is exposed
// through this API instead:
//
//   ExtendedImageFormat.encode_jxl_to_buffer(img, quality, effort)
//   ExtendedImageFormat.encode_qoi_to_buffer(img)
//   ExtendedImageFormat.save_jxl(img, path, quality, effort)   — helper
//   ExtendedImageFormat.save_qoi(img, path)                   — helper
//
// JXL supports every Godot pixel layout the decoder produces:
// RGB8/RGBA8, RGB16/RGBA16 and RGBH/RGBAH (float HDR, encoded lossless).
// QOI is strictly RGB8/RGBA8 (8-bit); 16-bit inputs are truncated with a
// warning, float inputs are refused.
//
// quality: 0..100 (100 = lossless, d=0). Values below 100 map to the
// perceptual distance d = (100-q)/10 (d≈1.0 ≈ "visually lossless").
// effort: 1 (fastest) .. 9 (best compression, slowest); default 5 —
// matches libjxl's own default.

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

namespace extimg {

// Encodes p_img to a JPEG XL codestream. Returns an empty buffer on
// failure (the error is printed via ERR_PRINT by the callee).
godot::PackedByteArray encode_jxl(const godot::Ref<godot::Image> &p_img, int quality, int effort);

// Encodes p_img to QOI. Returns an empty buffer on failure.
godot::PackedByteArray encode_qoi(const godot::Ref<godot::Image> &p_img);

} // namespace extimg

#endif // EXTIMG_ENCODERS_H
