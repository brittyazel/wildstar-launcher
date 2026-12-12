#!/bin/sh
# Regenerate assets/images/wildstar-logo.ico from assets/images/wildstar-logo.svg.
# Each size is rendered straight from the vector so small sizes stay crisp, and is
# stored PNG-compressed in the ICO (supported by Windows Vista and later).
# Requires: rsvg-convert (librsvg) and python3.
set -eu

root="$(dirname "$0")/.."
svg="$root/assets/images/wildstar-logo.svg"
ico="$root/assets/images/wildstar-logo.ico"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

sizes="16 24 32 48 64 128 256"
for size in $sizes; do
    rsvg-convert -w "$size" -h "$size" "$svg" -o "$tmp/$size.png"
done

python3 - "$tmp" "$ico" $sizes <<'PY'
import struct, sys
tmp, out, sizes = sys.argv[1], sys.argv[2], [int(x) for x in sys.argv[3:]]
images = [(s, open(f"{tmp}/{s}.png", "rb").read()) for s in sizes]

# ICONDIR, then one ICONDIRENTRY per image, then the PNG data.
data = struct.pack("<HHH", 0, 1, len(images))
offset = 6 + 16 * len(images)
for size, png in images:
    dim = 0 if size >= 256 else size          # 0 means 256 in an ICONDIRENTRY
    data += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(png), offset)
    offset += len(png)
data += b"".join(png for _, png in images)
open(out, "wb").write(data)
PY
