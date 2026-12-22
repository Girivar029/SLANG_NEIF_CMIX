#!/bin/bash
# Assemble the self-extracting SLANG archive from an encoded payload and the
# three decode lanes (mask runs, known bytes, memproj).
# Usage: pack_comp9_archive.sh <payload> <mask_runs> <known_clean> <memproj> <out> [template_build_dir]
set -euo pipefail

if [ "$#" -lt 5 ]; then
  echo "usage: $0 <payload> <mask_runs> <known_clean> <memproj> <out> [template_build_dir]" >&2
  exit 2
fi

PAYLOAD="$(readlink -f "$1")"
MASK="$(readlink -f "$2")"
KNOWN="$(readlink -f "$3")"
MEMPROJ="$(readlink -f "$4")"
OUT="$(realpath -m "$5")"
SELF_DIR="$(cd "$(dirname "$0")" && pwd)"
SRC_DIR="$(cd "$SELF_DIR/.." && pwd)"
TEMPLATE="${6:-${SLANG_ARCHIVE_TEMPLATE:-$SRC_DIR/archive_build}}"

for f in "$PAYLOAD" "$MASK" "$KNOWN" "$MEMPROJ"; do
  [ -f "$f" ] || { echo "pack_comp9_archive: missing input $f" >&2; exit 1; }
done
[ -f "$TEMPLATE/run.sh" ] || { echo "pack_comp9_archive: bad template $TEMPLATE" >&2; exit 1; }

T="$(mktemp -d /tmp/slang_pack.XXXXXX)"
TARXZ="$(mktemp /tmp/slang_pack_payload.XXXXXX)"
trap 'rm -rf "$T" "$TARXZ"' EXIT
cp -a "$TEMPLATE/." "$T/"
rm -f "$T/manifest.sha256"
mkdir -p "$T/payload"

cp -f "$PAYLOAD" "$T/payload/slang_aligned.bin"
put_xz() { # raw out expected_sha relative_template_path
  local raw="$1" out="$2" want="$3" rel="$4"
  local got
  got="$(sha256sum "$raw" | cut -d' ' -f1)"
  if [ "$got" = "$want" ] && [ -s "$TEMPLATE/$rel" ]; then
    cp -f "$TEMPLATE/$rel" "$out"
    echo "pack_comp9_archive: reused cached $rel"
  else
    echo "pack_comp9_archive: compressing $(basename "$raw") -> $rel"
    xz -9e -T2 -c "$raw" > "$out"
  fi
}
echo "pack_comp9_archive: staging payload and side lanes"
put_xz "$MASK"    "$T/side/mask_runs.bin.xz"    9d1a0ef11bd113d1b2406082566502eada57910bea4cc77410801b76bd97a5e9 side/mask_runs.bin.xz
put_xz "$KNOWN"   "$T/side/known_clean.bin.xz"  7f5d58bd16361703455058deafebeca6f9b48edf589b29f31c7f4b03c9fcdbd5 side/known_clean.bin.xz
put_xz "$MEMPROJ" "$T/side/slang_memproj.bin.xz" 70a693dfc8d3f846c6ba934e7ab8ba89c72de83fcbeebe387cbf5f7df41af18d side/slang_memproj.bin.xz

python3 - "$T" <<'PY'
import hashlib, os, sys
B = sys.argv[1]
lines = []
for root, dirs, files in os.walk(B):
    for f in files:
        p = os.path.join(root, f)
        rel = os.path.relpath(p, B)
        if rel == "manifest.sha256":
            continue
        h = hashlib.sha256(open(p, "rb").read()).hexdigest()
        lines.append((rel, h))
lines.sort()
with open(os.path.join(B, "manifest.sha256"), "w") as o:
    for rel, h in lines:
        o.write("%s  %s\n" % (h, rel))
PY

echo "pack_comp9_archive: building archive payload"
( cd "$T" && tar -cf - $(ls -A) ) | xz -6 -T4 > "$TARXZ"

TMP_OUT="$OUT.tmp.$$"
cat > "$TMP_OUT" <<'HDR'
#!/bin/bash
# archive9 — self-extracting SLANG archive. Usage: ./archive9 [output_path]
set -euo pipefail
SELF="$(readlink -f "$0")"
D="$(mktemp -d /tmp/slang_archive9.XXXXXX)"
trap 'rm -rf "$D"' EXIT
MARK="__SLANG_ARCHIVE_PAYLOAD_BELOW__"
OFF="$(awk -v m="$MARK" '$0==m{print NR+1;exit}' "$SELF")"
tail -n +"$OFF" "$SELF" | tar -xJ -C "$D"
if [ "${ARCHIVE9_DRYRUN:-0}" = "1" ]; then
  echo "archive9: extracted to $D"
  find "$D" -maxdepth 4 -type f -printf '%10s  %P\n' | sort -k2
  echo "archive9: dry run only (set ARCHIVE9_DRYRUN=0 to decode)"
  exit 0
fi
"$D/run.sh" "$@"
__SLANG_ARCHIVE_PAYLOAD_BELOW__
HDR
cat "$TARXZ" >> "$TMP_OUT"
chmod +x "$TMP_OUT"
mv -f "$TMP_OUT" "$OUT"
echo "pack_comp9_archive: wrote $OUT ($(stat -c %s "$OUT") B)"
