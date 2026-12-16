# Roadmap

This file tracks the high-level roadmap. For the detailed analysis and plan
of the v1.0.0 known limitations, see
[`PLAN_LIMITACIONES_v2.md`](PLAN_LIMITACIONES_v2.md).

## v1.0.0 (2026-11-22) — released

- Initial public release. AVIF / JXL / HEIC / QOI loading, editor previews,
  CMake build for Linux / Windows / macOS, CI with releases.

## v2.0.0 (2026-12-15) — released

- Encoding: JPEG XL (lossless bit-exact incl. float HDR, or perceptual
  quality 0..99 with effort 1..9) and QOI, via the `ExtendedImageFormat`
  class (Godot exposes no saver extension point to GDExtensions).
- `ExtendedImageInfo.get_animated_texture()`.
- JXL/QOI opaque sources decode as RGB8 (no synthetic alpha channel).
- Linux release .so stays on the glibc 2.29 floor with the encoder in.

## v2.1.0 (planned) — write side, deeper

- [ ] AVIF encoding (needs a real AV1 encoder: libaom or SVT-Av1;
      size trade-off to be measured before bundling).
- [ ] Animated JXL encoding (frames + durations + loops in one file).
- [ ] ICC profile passthrough on encode (embed the Image's profile when
      the caller provides one).

## v1.1.0 (planned) — security & robustness

Focus: harden the decoding path so untrusted images can be processed
safely.

- [ ] Configurable pixel-count cap (default ~268 MP, matching Godot's
      WebP limit) enforced **before** the decoder allocates the output
      buffer.
- [ ] Configurable file-size cap enforced before reading the file into
      memory.
- [ ] Surface the underlying library error string via `ERR_PRINT` when a
      decode fails (avifResultToString, heif_error_get_string,
      `JxlDecoderStatus`).
- [ ] Fuzz harness feeding crafted files to each decoder (libFuzzer or
      cargo-fuzz via a small C wrapper).

## v1.2.0 (planned) — fidelity

Focus: stop throwing away information the formats can carry.

- [ ] 16-bit (and float HDR) path for AVIF and JXL when the host Godot
      Image format supports it; fall back to 8-bit otherwise.
- [ ] Apply EXIF orientation during decode (AVIF, JXL, HEIC).
- [ ] Carry the ICC profile onto the Godot Image so color management is
      not lost.
- [ ] Animated AVIF and animated JXL: expose frames as an array or
      `AnimatedTexture`.

## v1.4.0 (2026-12-15) — released

- [x] Reduce binary size: function-level sections + linker
      garbage-collection — release .so 8.9 MB → 7.6 MB (−15 %), zero pixel
      regression, glibc gate unchanged (max GLIBC_2.29). (libsharpyuv stays
      as-is: AVIF_LIBSHARPYUV=OFF is not a supported static path in this
      libavif version.)
- [x] Optional HDR tone mapping (`extended_images/hdr_tone_map`, default
      false): PQ/HLG → 8-bit display-referred sRGB. Verified 0.4/255 worst
      deviation on the PQ gradient (criterion ≤ 3/255).
- [x] Universal Linux build — done in v1.3.1 (glibc 2.31 compat, see
      docs/P5_GLIBC_COMPAT.md).
- [ ] Submit to the Godot Asset Library (requires a godotengine.org
      account from the maintainer — data prepared in the v1.4.0 release
      notes).

## v1.3.0 (planned) — packaging

- [ ] Reduce binary size (strip unused libjxl encoder paths, build
      libsharpyuv statically instead of dlopen-ing the system one).
- [x] **Universal Linux build (glibc 2.31+, Debian 11 / Ubuntu 20.04)** —
  resuelto: el .so requería GLIBC_2.32-2.38 (referencias de
  libstdc++.a/dav1d y headers nuevos). Fix de 3 partes: shim de
  compatibilidad (`src/glibc_compat.c`), redirects de versiones al
  compilar (`src/glibc_symver.h` con `-include`) y repunteo post-link
  (`scripts/retag_glibc.py` integrado en `scripts/build-linux.sh`).
  Gate: `scripts/check-linux-compat.sh`. Detalles y diagnóstico completo
  (incluye el caso Windows) en `docs/P5_GLIBC_COMPAT.md`.
- [ ] Submit to the Godot Asset Library.
