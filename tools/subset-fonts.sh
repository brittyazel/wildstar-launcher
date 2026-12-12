#!/bin/sh
# Regenerate assets/fonts/Inter-<weight>-latinsubset.ttf from an Inter release.
# Usage: tools/subset-fonts.sh /path/to/Inter-4.1   (requires fonttools: pyftsubset)
set -eu

src="${1:?usage: $0 /path/to/Inter-release}"
out="$(dirname "$0")/../assets/fonts"

for weight in Regular SemiBold Bold; do
    # Basic Latin only; keep kerning and every name record so the family stays "Inter".
    pyftsubset "$src/extras/ttf/Inter-$weight.ttf" \
        --unicodes=U+0020-007E \
        --layout-features=kern \
        --name-IDs='*' \
        --output-file="$out/Inter-$weight-latinsubset.ttf"
done
