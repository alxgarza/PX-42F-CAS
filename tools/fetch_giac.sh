#!/bin/bash
# Fetches Giac (Bernard Parisse's CAS, GPL3) and his libtommath 0.39 into
# third_party/giac (not in git), and applies the PX-42F's changes
# (giac_patches): what the CAS program builds from.
#   tools/fetch_giac.sh            (again: starts over from the downloads)
# Giac's "stable" tarball moves with each release: this stops if it isn't
# 2.1.0, the version the patches were made for.
set -euo pipefail
cd "$(dirname "$0")/.."
GIAC_URL=https://www-fourier.univ-grenoble-alpes.fr/~parisse/giac/giac_stable.tgz
GIAC_VERSION=giac-2.1.0
# Parisse's libtommath 0.39 (public domain), the one Giac's own builds use:
# it has alloc_mp_div() (mp_div with the caller's temporaries), which
# Giac's ifactor.cc calls and the published 0.39 lacks, and small fixes to
# mp_div_2d, mp_div_d, mp_mul_d. Its name has no version, so its checksum
# is pinned: a new one stops here for a person to look at.
TOMMATH_URL=https://www-fourier.univ-grenoble-alpes.fr/~parisse/giac/libtommath.tgz
TOMMATH_SHA256=33be157badf834b5cc07fb5e7730fd4a5a9083de61481df2651897397deb3383
DEST=third_party/giac
DL=$DEST/download

mkdir -p "$DL"
[ -s "$DL/giac_stable.tgz" ] || curl -fL -A "Mozilla/5.0" -o "$DL/giac_stable.tgz" "$GIAC_URL"
[ -s "$DL/libtommath.tgz" ] || curl -fL -A "Mozilla/5.0" -o "$DL/libtommath.tgz" "$TOMMATH_URL"
if ! echo "$TOMMATH_SHA256  $DL/libtommath.tgz" | shasum -a 256 -c --status; then
    echo "$DL/libtommath.tgz isn't the libtommath this was tried with (its checksum changed)." >&2
    echo "Look at what changed, then update TOMMATH_SHA256." >&2
    exit 1
fi

top=$(tar tzf "$DL/giac_stable.tgz" | head -1 | cut -d/ -f1)
if [ "$top" != "$GIAC_VERSION" ]; then
    echo "The tarball is $top, not $GIAC_VERSION: the patches (giac_patches) may not apply." >&2
    echo "Remove $DL/giac_stable.tgz to download again, or update the patches." >&2
    exit 1
fi

# Extracted with today's dates (tar -m): with the tarballs' own (2012 for
# libtommath) a build already made would keep its objects of the old files.
rm -rf "$DEST/src" "$DEST/libtommath-0.39" "$DL/x"
mkdir -p "$DEST/src" "$DL/x"
tar xzmf "$DL/giac_stable.tgz" -C "$DL/x" "$GIAC_VERSION/src" "$GIAC_VERSION/COPYING"
# Only the files of the source folder itself (not its FLTK and Java subfolders).
find "$DL/x/$GIAC_VERSION/src" -maxdepth 1 -type f -exec cp {} "$DEST/src/" \;
cp "$DL/x/$GIAC_VERSION/COPYING" "$DEST/COPYING"
# libtommath instead of GMP, as Giac's own NumWorks build can.
cp "$DEST/src/config.h.numworks.tommath" "$DEST/src/config.h"
for p in giac_patches/*.patch; do
    patch -s -d "$DEST/src" -p1 < "$p"
done
tar xzmf "$DL/libtommath.tgz" -C "$DEST" --exclude CVS
# The downloads go: 150 MB in a folder Dropbox syncs (fetched again if run again).
rm -rf "$DL"
echo "Giac ($GIAC_VERSION) and Parisse's libtommath 0.39 are in $DEST: build as usual."
