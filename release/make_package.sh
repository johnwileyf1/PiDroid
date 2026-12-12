#!/bin/bash
# make_package.sh - build the PiDroid installer package from this source tree.
# Lives in <tree>/release/ next to pidroid_setup.sh, README.txt and NOTICE.txt.
# Usage: ./make_package.sh            (version is taken from the tree's folder name)
# Output: ONE file, release/dist/pidroid_v<ver>_package.tar.gz (nothing else is left behind).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$(dirname "$HERE")"
SRC_BASE="$(dirname "$SRC")"
NAME="$(basename "$SRC")"            # e.g. v2.0
VER="${NAME#v}"
OUT="$HERE/dist/pidroid_v${VER}_package"
die() { echo "ERROR: $*" >&2; exit 1; }

case "$NAME" in v[0-9]*) ;; *) die "Run this from <tree>/release/ inside a folder named like v2.0 (found $NAME)";; esac
[ -f "$SRC/CMakeLists.txt" ] || die "No CMakeLists.txt in $SRC"
for f in pidroid_setup.sh README.txt NOTICE.txt; do
    [ -f "$HERE/$f" ] || die "$f missing in $HERE"
done
bash -n "$HERE/pidroid_setup.sh" || die "pidroid_setup.sh has a syntax error"
grep -q "^PIDROID_VER=\"$VER\"" "$HERE/pidroid_setup.sh" \
    || die "PIDROID_VER in pidroid_setup.sh is not $VER"
grep -q "$VER" "$SRC/include/app/Version.h" || die "Version.h does not mention $VER"
grep -q "v$VER" "$HERE/README.txt" || die "README.txt does not mention v$VER"

rm -rf "$OUT"; mkdir -p "$OUT" || die "Cannot create $OUT"
echo "Packing source from $SRC ..."
tar cf "$OUT/pidroid_v$VER.tar" -C "$SRC_BASE" \
    --exclude="$NAME/build" --exclude="$NAME/tests/_build" --exclude="$NAME/release" \
    --exclude='*.bak*' --exclude='*.orig' --exclude='*.log' --exclude='*~' \
    --exclude='patch_*.py' --exclude='trim*.py' --exclude='*.pre-*' \
    --exclude="$NAME/build_output.txt" --exclude='*.png' --exclude='.git' \
    "$NAME" || die "tar failed"
# The *.png exclusion above would also drop the help screenshots and the checkbox
# tick image the build needs (gui/talkgroups.qrc), so add them back.
[ -f "$SRC/docs/QuickStart.html" ] && [ -f "$SRC/docs/UsersManual.html" ] || die "docs/ HTML files missing"
[ -d "$SRC/docs/images" ] || die "docs/images missing"
[ -f "$SRC/gui/check.png" ] || die "gui/check.png missing"
tar rf "$OUT/pidroid_v$VER.tar" -C "$SRC_BASE" "$NAME/docs/images" "$NAME/gui/check.png" || die "adding docs images / gui/check.png failed"
gzip -9 "$OUT/pidroid_v$VER.tar" || die "gzip failed"

cp "$HERE/pidroid_setup.sh" "$HERE/README.txt" "$HERE/NOTICE.txt" "$OUT/" || die "copy failed"
if [ -f /usr/share/common-licenses/GPL-2 ]; then
    cp /usr/share/common-licenses/GPL-2 "$OUT/COPYING" || die "COPYING copy failed"
else
    die "GPL-2 text not found at /usr/share/common-licenses/GPL-2 (needed for COPYING)"
fi
chmod +x "$OUT/pidroid_setup.sh"
( cd "$OUT" && sha256sum "pidroid_v$VER.tar.gz" pidroid_setup.sh README.txt NOTICE.txt COPYING > SHA256SUMS ) \
    || die "checksum failed"

echo "Checking tarball contents ..."
LIST="$(tar tzf "$OUT/pidroid_v$VER.tar.gz")"
n="$(echo "$LIST" | wc -l)"
echo "$LIST" | grep -q "^$NAME/CMakeLists.txt$" || die "CMakeLists.txt not in tarball"
echo "$LIST" | grep -q "^$NAME/build/" && die "build/ leaked into tarball"
echo "$LIST" | grep -q "^$NAME/release/" && die "release/ leaked into tarball"
echo "$LIST" | grep -q '\.bak' && die ".bak files leaked into tarball"
for f in QuickStart.html UsersManual.html images/main_tour.png images/main_quickstart.png; do
    echo "$LIST" | grep -q "^$NAME/docs/$f$" || die "docs/$f missing from tarball"
done
echo "$LIST" | grep -q "^$NAME/gui/check.png$" || die "gui/check.png missing from tarball"
for f in YSFFICH YSFConvolution CRCenc Golay24128; do
    echo "$LIST" | grep -q "/$f\.cpp$" || die "$f.cpp missing from tarball"
done
echo "  $n entries, layout OK"

PKG="$HERE/dist/pidroid_v${VER}_package.tar.gz"
( cd "$HERE/dist" && tar czf "$PKG" "pidroid_v${VER}_package" ) || die "package tar failed"
rm -rf "$OUT" "$HERE/dist/pidroid_v${VER}_package.zip"     # keep just the one file
echo ""
echo "Package ready:"
ls -lh "$PKG" | sed 's/^/  /'
echo "  sha256 $(sha256sum "$PKG" | cut -c1-12)"
echo ""
echo "Give people that one file. They unpack it and run: ./pidroid_setup.sh"
