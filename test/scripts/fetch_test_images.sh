#!/usr/bin/env bash
# Re-download the source image material used by the addon test (real files
# from each format's reference repo). Run once before make_real_jxl.py.
#
#   IMAGES_DIR=./image_sources ./fetch_test_images.sh
set -euo pipefail
IMAGES_DIR="${IMAGES_DIR:-$(cd "$(dirname "$0")" && pwd)/../image_sources}"
mkdir -p "$IMAGES_DIR"
cd "$IMAGES_DIR"

echo "── AVIF: libavif tests/data (photos, HDR, irot, alpha, animated) ──"
git clone --depth 1 --filter=blob:none --sparse https://github.com/AOMediaCodec/libavif avif_repo
(cd avif_repo && git sparse-checkout set tests/data)

echo "── JXL: libjxl/testdata (16-bit photo, PQ HDR, animation) ──"
git clone --depth 1 --filter=blob:none --sparse https://github.com/libjxl/testdata jxl_repo
(cd jxl_repo && git sparse-checkout set jxl)

echo "── HEIC/HEIF: libheif tests ──"
git clone --depth 1 --filter=blob:none --sparse https://github.com/strukturag/libheif heif_repo
(cd heif_repo && git sparse-checkout set tests)

echo
echo "Available files:"
ls avif_repo/tests/data/*.avif | head -20
find jxl_repo/jxl -name '*.jxl' | head -10
find heif_repo/tests/data -name '*.heic' -o -name '*.heif' | head -10
echo
echo "Done. Now run: python3 make_real_jxl.py   (needs pip install pillow-jxl-plugin)"
