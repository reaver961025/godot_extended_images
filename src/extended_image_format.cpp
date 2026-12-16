#include "extended_image_format.h"
#include "encoders.h"

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/core/class_db.hpp>

using namespace godot;

PackedByteArray ExtendedImageFormat::encode_jxl_to_buffer(const Ref<Image> &p_img,
                                                          int p_quality, int p_effort) {
    return extimg::encode_jxl(p_img, p_quality, p_effort);
}

PackedByteArray ExtendedImageFormat::encode_qoi_to_buffer(const Ref<Image> &p_img) {
    return extimg::encode_qoi(p_img);
}

Error ExtendedImageFormat::save_jxl(const Ref<Image> &p_img, const String &p_path,
                                    int p_quality, int p_effort) {
    PackedByteArray buf = extimg::encode_jxl(p_img, p_quality, p_effort);
    if (buf.is_empty()) return ERR_CANT_CREATE;
    Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
    if (f.is_null()) return ERR_CANT_OPEN;
    f->store_buffer(buf);
    return OK;
}

Error ExtendedImageFormat::save_qoi(const Ref<Image> &p_img, const String &p_path) {
    PackedByteArray buf = extimg::encode_qoi(p_img);
    if (buf.is_empty()) return ERR_CANT_CREATE;
    Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
    if (f.is_null()) return ERR_CANT_OPEN;
    f->store_buffer(buf);
    return OK;
}

void ExtendedImageFormat::_bind_methods() {
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("encode_jxl_to_buffer", "image", "quality", "effort"),
        &ExtendedImageFormat::encode_jxl_to_buffer, DEFVAL(100), DEFVAL(5));
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("encode_qoi_to_buffer", "image"),
        &ExtendedImageFormat::encode_qoi_to_buffer);
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("save_jxl", "image", "path", "quality", "effort"),
        &ExtendedImageFormat::save_jxl, DEFVAL(100), DEFVAL(5));
    ClassDB::bind_static_method("ExtendedImageFormat", D_METHOD("save_qoi", "image", "path"),
        &ExtendedImageFormat::save_qoi);
}
