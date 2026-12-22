#!/bin/bash
# NEIF-2.0-style build: comp9 = coder+encoders+tools (is the decoder);
# archive9 = comp9 -e enwik9  ->  self-extracting (coder+data), decoder derived at decode.
# SMALL side (<3MB): lane_group(5-layer) + mask_gaps + case_split.
set -euo pipefail
R=/home/girivar029
F=$R/slang_project/slang_delivery/FINAL_slang_compact
K=$R/slang_project/current_work/known_lane
C=/tmp/opencode/casework
X=/tmp/opencode/comp9_new
O=$X/out; B=$O/tools; A=$O/arc
rm -rf "$O"; mkdir -p "$O" "$B" "$A"

# ---- comp9 tool set (no runner ELF; coder is the decoder) ----
# comp9 = ENCODE SIDE ONLY: no model, no decode-only tools.
cp "$F/comp9"                     "$B/coder"            # fresh NEIF 2.0 coder -c/-d
cp "$F/slang-transform/slang_transform" "$B/"           # SLANG transform (mode 2)
# small-side encoders
cp "$C/lane5_v2" "$C/mask_gap_codec3" "$C/case_split_codec" "$B/"
# prep (verified byte-exact on enwik9)
cp /tmp/opencode/build_tools/slang_prep "$B/"
cp /tmp/opencode/expand_mask "$B/"

# ---- archive9 run.sh (decode: expand small side, coder -d, restore, prep-inverse) ----
cat > "$A/run.sh" <<'EOF'
#!/bin/bash
set -euo pipefail; H="$(cd "$(dirname "$0")" && pwd)"; cd "$H"
# 1) expand the SMALL side at decode start
./lane5_codec   lane_group.bin            > group3_order.bin
./grp3_order                              > known_groupseq.bin
./decode_known                            > aligned_known_clean.bin
./mask_fast     mask_gaps.bin             > aligned_mask_runs.bin
./case_split_codec case_split.bin         > identity.bin     # case+rep; feeds restore
# 2) coder decode (NEIF coder IS the decompressor) -> rr_T+.intro+.coda
NEF_COMPACT_MASK=1 NEF_REPMASK_RUNS=aligned_mask_runs.bin \
NEF_KNOWN_BYTES=aligned_known_clean.bin NEF_KNOWNREP=1 NEF_WORDFEED=1 \
  ./coder -d english.dic payload.bin ready.bin
TSZ=$(( $(stat -c %s ready.bin) - $(stat -c %s .coda) - $(stat -c %s .intro) ))
head -c "$TSZ" ready.bin > .main_phda9prepr
# 3) transform restore (only the transform; rest is the preprocessor inverse)
./slang_restore_transform .main_phda9prepr body.bin identity.bin
mv body.bin .main_phda9prepr
# 4) post (phda9/census/sort/cmtidx/census_file) -> enwik9, census side derived here
./slang_unprep
EOF
chmod +x "$A/run.sh"

# ---- comp9 driver: -e builds archive9 automatically; archive9 = coder+data ----
cat > "$O/comp9.head" <<'EOF'
#!/bin/bash
set -euo pipefail
SELF="$(readlink -f "$0")"; D="$(mktemp -d)"; trap 'rm -rf "$D"' EXIT
MARK="__COMP9_PAYLOAD_BELOW__"; OFF="$(awk -v m="$MARK" '$0==m{print NR+1;exit}' "$SELF")"
tail -n +"$OFF" "$SELF" | tar -xzf - -C "$D"
case "${1:-}" in
-e)
  IN="$(readlink -f "$2")"; ARC="$(readlink -f "$3")"; mkdir -p "$D/run"; cd "$D/run"
  MODEL="${SLANG_MODEL:-$PWD}"; DEC="${SLANG_DECODE_TOOLS:-$PWD}"
  cp "$MODEL/new_article_order" .new_article_order
  "$D/slang_prep" "$IN"                                            # prep -> .main_phda9prepr/.intro/.coda
  [ -f "$MODEL/hier_cl625.bin" ] && cp "$MODEL/hier_cl625.bin" .
  export TEXT_START="${SLANG_TEXT_START:-4236}"
  WRITE_META=1 ANCHOR=1 ALLTOK=1 \
    "$D/slang_transform" .main_phda9prepr "$MODEL/english.dic" 500 1 0 meta.bin 5000   # MODE 1 (matches slang_aligned)
  "$D/lane5_v2" lane_group.bin; "$D/mask_gap_codec3" mask_gaps.bin; "$D/case_split_codec" case_split.bin
  cat rr_T.bin .intro .coda > .ready4cmix
  "$D/coder" -c "$MODEL/english.dic" .ready4cmix payload.bin
  mkdir -p arc/model arc/side; cp payload.bin arc/; cp lane_group.bin mask_gaps.bin case_split.bin arc/side/
  cp .intro .coda .new_article_order "$MODEL/english.dic" "$MODEL/weights.c5" arc/model/
  cp -a "$DEC"/lane5_codec "$DEC"/grp3_order "$DEC"/decode_known "$DEC"/mask_fast \
    "$DEC"/case_split_codec "$DEC"/slang_restore_transform "$DEC"/transform_patch.bin \
    "$DEC"/slur_fix "$DEC"/slang_unprep "$DEC"/run.sh arc/ 2>/dev/null || true
  ( cd arc && tar -czf "$ARC.tmp" . ); mv "$ARC.tmp" "$ARC"; chmod +x "$ARC"; echo "archive9: $ARC"
  ;;
*) echo "usage: $0 -e enwik9 archive9" >&2; exit 2 ;;
esac
EOF
tar -C "$B" -czf "$O/tools.tgz" .
{ cat "$O/comp9.head"; printf '\n__COMP9_PAYLOAD_BELOW__\n'; cat "$O/tools.tgz"; } > "$O/comp9"; chmod +x "$O/comp9"
echo "comp9: $O/comp9 $(stat -c %s "$O/comp9") B"
python3 - <<'PY'
import os
O='/tmp/opencode/comp9_new/out'
c=os.path.getsize(O+'/comp9')
side=1406640+878704+766787
arc=80023103+side+3744629+520804+40694
print("comp9",c,"archive9(data)",arc,"S",c+arc,"=",round((c+arc)/1e6,2),"MB")
PY
