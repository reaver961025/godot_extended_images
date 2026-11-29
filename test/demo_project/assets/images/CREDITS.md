# Image credits and provenance

All images in this folder are real files from the reference test suites of
each format's reference decoder, plus files encoded with the real libjxl and
QOI reference encoders. Origins and licenses:

| File(s) | Origin | License |
|---|---|---|
| `avif_paris_photo_exif_icc.avif`, `avif_seine_hdr_10bit.avif`, `avif_sofa_grid.avif`, `avif_irot_alpha.avif`, `avif_alpha.avif`, `avif_poc_photo.avif`, `avif_animated_8bit.avif`, `avif_animated_12bit_hdr.avif`, `avif_animated_alpha.avif`, `zz_corrupt.avif` (truncated on purpose) | [AOMediaCodec/libavif](https://github.com/AOMediaCodec/libavif) `tests/data/` (paris.exif.xmp.icc.avif, seine_hdr_srgb.avif, sofa_grid1x5_420.avif, abc_color_irot_alpha_irot.avif, alpha_noispe.avif, poc_b_506387278.avif, colors-animated-8bpc.avif, colors-animated-12bpc-keyframes-0-2-3.avif, colors-animated-8bpc-alpha-exif-xmp.avif) | libavif repo `LICENSE` (AOMediaCodec) |
| `jxl_paris_photo_8bit.jxl`, `jxl_paris_photo_16bit.jxl` | encoded for this test with libjxl (via pillow-jxl-plugin) from the real photo `paris_icc_exif_xmp.png` of libavif `tests/data/` | see rows above |
| `jxl_paris_p3_icc.jxl`, `jxl_paris_2020_icc.jxl` | losslessly encoded for the v1.3.0 color test with the libjxl C encoder from the same real photo, re-expressed in Display-P3 / BT.2020 encodings, with hand-crafted minimal ICC v4 profiles (primaries from chromaticities, Bradford D50 adaptation, parametric sRGB TRC) — see `TEST_REPORT_es.md` v1.3.0 section | photo: see row above; profiles: crafted for this repo (MIT) |
| `jxl_flower_photo_16bit.jxl` | encoded for this test with libjxl from the real 16-bit photo [libjxl/testdata](https://github.com/libjxl/testdata) `jxl/flower/flower_small.g.depth16.pgm`; lossless round-trip verified (samples 6682–64507) | libjxl/testdata `LICENSE` (CC-BY-4.0) |
| `jxl_hdr_pq_gradient.jxl` | [libjxl/testdata](https://github.com/libjxl/testdata) `jxl/pq_gradient.jxl` | libjxl/testdata `LICENSE` (CC-BY-4.0) |
| `jxl_animated_traffic.jxl` | [libjxl/testdata](https://github.com/libjxl/testdata) `jxl/blending/cropped_traffic_light.jxl` (animation) | libjxl/testdata `LICENSE` (CC-BY-4.0) |
| `heic_rainbow.heic`, `heic_alpha_512.heic`, `heif_lightning_photo.heif` | [strukturag/libheif](https://github.com/strukturag/libheif) `tests/data/` (rainbow-451x461.heic, with-alpha-512x512.heic, lightning_mini.heif) | libheif repo `COPYING` (LGPL-3.0) |
| `qoi_paris_photo.qoi` | encoded for this test with the reference `qoiconv` ([phoboslab/qoi](https://github.com/phoboslab/qoi), MIT) from the real photo `paris_icc_exif_xmp.png` (libavif `tests/data/`) | see rows above |

`zz_corrupt.avif` is the first 200 bytes of `avif_paris_photo_exif_icc.avif`:
it deliberately fails to decode and is used to validate the error reporting
path (the gallery shows it as LOAD FAILED on purpose).

The `.import` files next to each image were produced by the Godot editor
import scan and are committed on purpose (standard Godot project practice).
