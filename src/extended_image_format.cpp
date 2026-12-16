#include "extended_image_format.h"
#include "encoders.h"

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/core/class_db.hpp>

using namespace godot;

// Shared buffer→file helper for all save_* methods.
static Error _store_buffer(const PackedByteArray &p_buf, const String &p_path) {
    if (p_buf.is_empty()) return ERR_CANT_CREATE;
    Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
    if (f.is_null()) return ERR_CANT_OPEN;
    f->store_buffer(p_buf);
    return OK;
}

PackedByteArray ExtendedImageFormat::encode_jxl_to_buffer(const Ref<Image> &p_img,
                                                          int p_quality, int p_effort,
                                                          const PackedByteArray &p_icc) {
    return extimg::encode_jxl(p_img, p_quality, p_effort, p_icc);
}

PackedByteArray ExtendedImageFormat::encode_qoi_to_buffer(const Ref<Image> &p_img) {
    return extimg::encode_qoi(p_img);
}

PackedByteArray ExtendedImageFormat::encode_avif_to_buffer(const Ref<Image> &p_img,
                                                           int p_quality, int p_speed,
                                                           const PackedByteArray &p_icc) {
    return extimg::encode_avif(p_img, p_quality, p_speed, p_icc);
}

PackedByteArray ExtendedImageFormat::encode_animated_jxl_to_buffer(const TypedArray<Image> &p_frames,
                                                                   const PackedFloat64Array &p_durations_ms,
                                                                   int p_loops, int p_quality, int p_effort,
                                                                   const PackedByteArray &p_icc) {
    return extimg::encode_jxl_animated(p_frames, p_durations_ms, p_loops, p_quality, p_effort, p_icc);
}

PackedByteArray ExtendedImageFormat::encode_animated_avif_to_buffer(const TypedArray<Image> &p_frames,
                                                                    const PackedFloat64Array &p_durations_ms,
                                                                    int p_loops, int p_quality, int p_speed,
                                                                    const PackedByteArray &p_icc) {
    return extimg::encode_avif_animated(p_frames, p_durations_ms, p_loops, p_quality, p_speed, p_icc);
}

Error ExtendedImageFormat::save_jxl(const Ref<Image> &p_img, const String &p_path,
                                    int p_quality, int p_effort, const PackedByteArray &p_icc) {
    return _store_buffer(extimg::encode_jxl(p_img, p_quality, p_effort, p_icc), p_path);
}

Error ExtendedImageFormat::save_qoi(const Ref<Image> &p_img, const String &p_path) {
    return _store_buffer(extimg::encode_qoi(p_img), p_path);
}

Error ExtendedImageFormat::save_avif(const Ref<Image> &p_img, const String &p_path,
                                     int p_quality, int p_speed, const PackedByteArray &p_icc) {
    return _store_buffer(extimg::encode_avif(p_img, p_quality, p_speed, p_icc), p_path);
}

Error ExtendedImageFormat::save_animated_jxl(const TypedArray<Image> &p_frames, const String &p_path,
                                             const PackedFloat64Array &p_durations_ms, int p_loops,
                                             int p_quality, int p_effort, const PackedByteArray &p_icc) {
    return _store_buffer(extimg::encode_jxl_animated(p_frames, p_durations_ms, p_loops,
                                                     p_quality, p_effort, p_icc), p_path);
}

Error ExtendedImageFormat::save_animated_avif(const TypedArray<Image> &p_frames, const String &p_path,
                                              const PackedFloat64Array &p_durations_ms, int p_loops,
                                              int p_quality, int p_speed, const PackedByteArray &p_icc) {
    return _store_buffer(extimg::encode_avif_animated(p_frames, p_durations_ms, p_loops,
                                                      p_quality, p_speed, p_icc), p_path);
}

void ExtendedImageFormat::_bind_methods() {
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("encode_jxl_to_buffer", "image", "quality", "effort", "icc_profile"),
        &ExtendedImageFormat::encode_jxl_to_buffer, DEFVAL(100), DEFVAL(5), DEFVAL(PackedByteArray()));
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("encode_qoi_to_buffer", "image"),
        &ExtendedImageFormat::encode_qoi_to_buffer);
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("encode_avif_to_buffer", "image", "quality", "speed", "icc_profile"),
        &ExtendedImageFormat::encode_avif_to_buffer, DEFVAL(90), DEFVAL(6), DEFVAL(PackedByteArray()));
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("encode_animated_jxl_to_buffer", "frames", "durations_ms", "loops", "quality", "effort", "icc_profile"),
        &ExtendedImageFormat::encode_animated_jxl_to_buffer, DEFVAL(0), DEFVAL(100), DEFVAL(5), DEFVAL(PackedByteArray()));
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("encode_animated_avif_to_buffer", "frames", "durations_ms", "loops", "quality", "speed", "icc_profile"),
        &ExtendedImageFormat::encode_animated_avif_to_buffer, DEFVAL(0), DEFVAL(90), DEFVAL(6), DEFVAL(PackedByteArray()));
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("save_jxl", "image", "path", "quality", "effort", "icc_profile"),
        &ExtendedImageFormat::save_jxl, DEFVAL(100), DEFVAL(5), DEFVAL(PackedByteArray()));
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("save_qoi", "image", "path"),
        &ExtendedImageFormat::save_qoi);
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("save_avif", "image", "path", "quality", "speed", "icc_profile"),
        &ExtendedImageFormat::save_avif, DEFVAL(90), DEFVAL(6), DEFVAL(PackedByteArray()));
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("save_animated_jxl", "frames", "path", "durations_ms", "loops", "quality", "effort", "icc_profile"),
        &ExtendedImageFormat::save_animated_jxl, DEFVAL(0), DEFVAL(100), DEFVAL(5), DEFVAL(PackedByteArray()));
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("save_animated_avif", "frames", "path", "durations_ms", "loops", "quality", "speed", "icc_profile"),
        &ExtendedImageFormat::save_animated_avif, DEFVAL(0), DEFVAL(90), DEFVAL(6), DEFVAL(PackedByteArray()));
}
