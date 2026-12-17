# Roadmap

High-level status only. Historical details: `docs/PLAN_LIMITACIONES_v2.md`,
`docs/P5_GLIBC_COMPAT.md`, and the CHANGELOG.

## Released

- **v1.0.0** — AVIF / JXL / HEIC / QOI loading, editor previews,
  Linux/Windows CI builds with releases.
- **v1.2.x** — fidelity: 16-bit/HDR output (RGB16/RGBAH), EXIF orientation,
  animations exposed via `ExtendedImageInfo`; decode limits + real errors.
- **v1.3.x** — color management (ICC/CICP → sRGB via skcms) and the
  universal Linux build (glibc 2.29 floor: symver shim + post-link retag,
  gated by `scripts/check-linux-compat.sh`).
- **v1.4.0** — optional HDR tone mapping; release .so −15 % via
  function-level sections + `--gc-sections`.
- **v2.0.0** — the add-on learns to WRITE: JPEG XL + QOI encoders
  (bit-exact lossless incl. float HDR), `ExtendedImageFormat` class,
  `get_animated_texture()`, opaque sources decode as RGB8.
- **v2.1.0** — all the encoders: **AVIF encode** (vendored libaom 3.15.3,
  still + animated, YUV 4:4:4 identity so q=100 is pixel-exact), **animated
  JXL encode** (frames + durations + loops) and **ICC passthrough** on
  encode for JXL and AVIF. `ExtendedImageFormat` grows from 4 to 10 methods
  (`encode_avif_to_buffer`, `encode_animated_{jxl,avif}_to_buffer`, and the
  matching `save_*` helpers). glibc 2.29 floor kept with libaom in.
- **v2.2.0** — minimal export surface: both binaries export only the
  GDExtension entry point (Windows DLL 295 → 1; Linux .so dynamic table
  318 thirdparty symbols → 0 via version script). Root cause on Windows:
  libheif's PUBLIC `LIBHEIF_EXPORTS` baked `__declspec(dllexport)` into
  the static objects; fixed with the upstream `LIBHEIF_STATIC_BUILD` knob
  + `src/module.def` + `src/exports.map`. Release .so −1.5 MB. Suites
  16/16 + 21/21 re-verified; glibc 2.29 floor intact.

## Next (v2.3.0)

- [ ] HEIC encode — blocked on x265 (GPL/commercial dual-license;
      incompatible with this add-on's permissive-BSD dependency set unless
      the maintainer buys a commercial license or ships it as a separate
      download).
- [ ] 16-bit AVIF encode (10/12-bit AV1 path for RGB16/RGBAH sources).
- [ ] EXIF/metadata embedding on encode (orientation round-trip).
- [ ] Godot Asset Library submission (needs a godotengine.org account from
      the maintainer).

## Deferred / ideas

- SVT-AV1 as an alternative AV1 encoder (faster, larger binary; aom covers
  correctness today).
- OpenEXR/EXR and other Godot-unsupported formats (decode-only).
