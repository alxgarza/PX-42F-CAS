#!/bin/bash
# Fetches Giac (Bernard Parisse's CAS, GPL3) and libtommath 0.39 into
# third_party/giac (not in git), and applies the PX-42F's changes
# (giac_patches): what the CAS program builds from.
#   tools/fetch_giac.sh            (again: starts over from the downloads)
# Giac's "stable" tarball moves with each release: this stops if it isn't
# 2.1.0, the version the patches were made for.
set -euo pipefail
cd "$(dirname "$0")/.."
GIAC_URL=https://www-fourier.univ-grenoble-alpes.fr/~parisse/giac/giac_stable.tgz
GIAC_VERSION=giac-2.1.0
TOMMATH_URL=https://github.com/libtom/libtommath/archive/refs/tags/0.39.tar.gz
DEST=third_party/giac
DL=$DEST/download

mkdir -p "$DL"
[ -s "$DL/giac_stable.tgz" ] || curl -fL -A "Mozilla/5.0" -o "$DL/giac_stable.tgz" "$GIAC_URL"
[ -s "$DL/libtommath-0.39.tgz" ] || curl -fL -o "$DL/libtommath-0.39.tgz" "$TOMMATH_URL"

top=$(tar tzf "$DL/giac_stable.tgz" | head -1 | cut -d/ -f1)
if [ "$top" != "$GIAC_VERSION" ]; then
    echo "The tarball is $top, not $GIAC_VERSION: the patches (giac_patches) may not apply." >&2
    echo "Remove $DL/giac_stable.tgz to download again, or update the patches." >&2
    exit 1
fi

rm -rf "$DEST/src" "$DEST/libtommath-0.39" "$DL/x"
mkdir -p "$DEST/src" "$DL/x"
tar xzf "$DL/giac_stable.tgz" -C "$DL/x" "$GIAC_VERSION/src" "$GIAC_VERSION/COPYING"
# Only the files of the source folder itself (not its FLTK and Java subfolders).
find "$DL/x/$GIAC_VERSION/src" -maxdepth 1 -type f -exec cp {} "$DEST/src/" \;
cp "$DL/x/$GIAC_VERSION/COPYING" "$DEST/COPYING"
# libtommath instead of GMP, as Giac's own NumWorks build can.
cp "$DEST/src/config.h.numworks.tommath" "$DEST/src/config.h"
for p in giac_patches/*.patch; do
    patch -s -d "$DEST/src" -p1 < "$p"
done
tar xzf "$DL/libtommath-0.39.tgz" -C "$DEST"
# The downloads go: 150 MB in a folder Dropbox syncs (fetched again if run again).
rm -rf "$DL"
echo "Giac ($GIAC_VERSION) and libtommath 0.39 are in $DEST: build as usual."
