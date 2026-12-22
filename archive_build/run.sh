#!/bin/bash
# Decode enwik9 from the packaged side_bundle archive.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$(realpath -m "${1:-$PWD/enwik9_uncompressed}")"
cd "$HERE"

echo "archive9-side-bundle: checking packed files"
sha256sum --status -c manifest.sha256

echo "archive9-side-bundle: reconstructing decoder image"
cat decomp/coder_stub model/weights.c5 payload/slang_aligned.bin decomp/archive9_trailer.bin > archive9
chmod +x archive9
[ "$(md5sum archive9 | cut -d' ' -f1)" = "be4d1761801e8cd02d74db74be70c7ce" ]

echo "archive9-side-bundle: expanding compact side"
xz -dc side/mask_runs.bin.xz        > aligned_mask_runs.bin
xz -dc side/known_clean.bin.xz     > aligned_known_clean.bin
xz -dc side/slang_memproj.bin.xz    > slang_memproj.bin
xz -dc side/ids_patch.bin.xz       > ids_patch.bin
: > slang_ids.bin
: > slang_occ.bin


cp model/.dict .dict
cp side/slang_tlen.bin slang_tlen.bin

cat > late_restore.sh <<'RS'
#!/bin/bash
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
"$HERE/side/tools/ids_rebuild" slang_T.bin ids_patch.bin slang_ids.bin
xz -dc side/slang_groups.bin.xz > slang_groups.bin
xz -dc side/occ_corrections.bin.xz > occ_corrections.bin
xz -dc side/occ_flags.bin.xz > occ_flags.bin
xz -dc side/id_full_stream.bin.xz > id_full_stream.bin
exec "$HERE/side/tools/restore_onfly" slang_T.bin slang_Tbody.bin slang_ids.bin occ_corrections.bin occ_flags.bin id_full_stream.bin side/group_rep.bin slang_groups.bin
RS
chmod +x late_restore.sh

echo "archive9-side-bundle: starting coder decode (about 40+ hours, <=10 GiB RAM)"
export NEF_COMPACT_MASK=1
export NEF_REPMASK_RUNS=aligned_mask_runs.bin
export NEF_KNOWN_BYTES=aligned_known_clean.bin
export NEF_KNOWNREP=1
export NEF_WORDFEED=1
export NEF_MEMPROJ=slang_memproj.bin
export NEF_TELEM=progress.txt
export SLANG_RESTORE="$HERE/late_restore.sh"
./archive9

if [ ! -f enwik9_uncompressed ]; then
  echo "archive9-side-bundle: decode finished but enwik9_uncompressed is missing" >&2
  exit 91
fi
cp enwik9_uncompressed "$OUT"
echo "archive9-side-bundle: wrote $OUT ($(stat -c %s "$OUT") B, sha256 $(sha256sum "$OUT" | cut -d' ' -f1))"
