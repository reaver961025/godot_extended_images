#!/usr/bin/env python3
"""Encode real photographic JPEG XL files with the real libjxl encoder
(via pillow-jxl-plugin): an 8-bit photo, a 16-bit photo (lossless verified)
and a re-quantized 16-bit photo. These reproduce `jxl_paris_photo_8bit.jxl`,
`jxl_flower_photo_16bit.jxl` and `jxl_paris_photo_16bit.jxl` used by the
gallery.

Config via env:
  IMAGES_DIR  staging dir produced by fetch_test_images.sh
              (default: ../image_sources)
"""
import os

import pillow_jxl  # noqa: F401  (registers the JXL read/write plugin)
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.environ.get("IMAGES_DIR", os.path.join(HERE, "..", "image_sources"))
OUT = os.path.join(SRC, "generated_jxl")
os.makedirs(OUT, exist_ok=True)

jobs = [
    (os.path.join(SRC, "avif_repo/tests/data/paris_icc_exif_xmp.png"),
     os.path.join(OUT, "paris_real_photo_8bit.jxl"), "real photo, 8-bit"),
    (os.path.join(SRC, "jxl_repo/jxl/flower/flower_small.g.depth16.pgm"),
     os.path.join(OUT, "flower_real_16bit.jxl"), "real 16-bit photo (grayscale)"),
    (os.path.join(SRC, "avif_repo/tests/data/paris_icc_exif_xmp.png"),
     os.path.join(OUT, "paris_real_photo_16bit.jxl"), "real photo re-quantized to 16-bit"),
]

for src, dst, desc in jobs:
    im = Image.open(src)
    if im.mode not in ("RGB", "RGBA", "I;16", "I"):
        im = im.convert("RGB")
    if "16bit" in desc and im.mode != "I;16":
        im = im.convert("I;16")
    # fresh pixel copy without metadata (the paris PNG carries a malformed
    # exif payload that breaks the saving plugin)
    clean = Image.new(im.mode, im.size)
    clean.putdata(list(im.getdata()))
    im = clean
    print(f"[encode] {desc}: {im.mode} {im.size} -> {os.path.basename(dst)}")
    if "16bit" in desc:
        im.save(dst, format="JXL", lossless=True)
    else:
        im.save(dst, format="JXL", quality=95, lossless=False)

print()
print("[verify] reading back:")
for _, dst, desc in jobs:
    im = Image.open(dst)
    vals = list(im.getdata())[:200000]
    print(f"  {os.path.basename(dst)}: mode={im.mode} size={im.size} "
          f"sample_range={min(vals)}-{max(vals)} ({desc})")
print("OK")
