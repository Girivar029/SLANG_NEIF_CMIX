#!/bin/bash
# comp9 (aligned) encode LAST STEP: assemble archive9 from the fixed slang_aligned
# payload + the SMALL side (lane_group + mask_gaps + case_split) + model.
# No re-encode: SLANG_BASE_PAYLOAD is the verified 80,023,103 B payload.
set -euo pipefail
IN="${1:-/home/girivar029/Downloads/enwik9}"
ARC="${2:-/tmp/opencode/final_archive/archive9_small}"
BASE="${SLANG_BASE_PAYLOAD:-/tmp/opencode/a9build/payload.bin}"
SIDE="${SLANG_SMALL_SIDE:-/tmp/opencode/a9build}"
CASE="${SLANG_CASE_SPLIT:-/tmp/opencode/casework/case_split.bin}"
M="${SLANG_MODEL:-/home/girivar029/slang_project/_keep/fullbody}"
SLUR="${SLANG_SLUR:-/tmp/opencode/final_archive/tools/slur_fix}"
RUNSH="${SLANG_RUNSH:-/tmp/opencode/final_archive/archive9/run.sh}"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mkdir -p "$T/side" "$T/model"
cp "$BASE" "$T/payload.bin"
cp "$SIDE/lane_group.bin" "$SIDE/mask_gaps.bin" "$T/side/"
cp "$CASE" "$T/side/case_split.bin"
cp "$M/english.dic" "$T/model/english.dic"
cp "$M/weights-poc8m_w2048_tf2t3_pruned_v5k_np2.c5" "$T/model/weights.c5"
cp "$M/.new_article_order" "$T/model/"
cp "$M/.intro" "$T/model/.intro"
cp "$M/.coda" "$T/model/.coda"
cp "$SLUR" "$T/slur_fix"; cp "$RUNSH" "$T/run.sh"; chmod +x "$T/run.sh"
tar -C "$T" -czf "$T.tgz" .
cat > "$ARC.tmp" <<'EOF'
#!/bin/bash
set -euo pipefail
SELF="$(readlink -f "$0")"; OUT="$(pwd)/enwik9_uncompressed"
D="$(mktemp -d /tmp/slang-archive9.XXXXXX)"; trap 'rm -rf "$D"' EXIT
MARK="__SLANG_ARCHIVE_PAYLOAD_BELOW__"
OFF="$(awk -v m="$MARK" '$0==m{print NR+1;exit}' "$SELF")"
tail -n +"$OFF" "$SELF" | tar -xz -C "$D"
if [ "${ARCHIVE9_DRYRUN:-0}" = "1" ]; then echo "archive9: extracted to $D"; find "$D" -maxdepth 2 -type f -printf '%10s %p\n' | head -40; exit 0; fi
"$D/run.sh" "$OUT"
exit 0
__SLANG_ARCHIVE_PAYLOAD_BELOW__
EOF
cat "$T.tgz" >> "$ARC.tmp"; mv "$ARC.tmp" "$ARC"; chmod +x "$ARC"
SIDE_BYTES=$(( $(stat -c %s "$SIDE/lane_group.bin") + $(stat -c %s "$SIDE/mask_gaps.bin") + $(stat -c %s "$CASE") ))
A=$(stat -c %s "$ARC"); C=${COMP9_SIZE:-4048685}
echo "payload $(stat -c %s "$BASE")  side $SIDE_BYTES  archive9 $A  comp9 $C  S $((A+C))"
python3 -c "a=$A;c=$C;print('S = %.3f MB  side = %.3f MB'%( (a+c)/1e6, $SIDE_BYTES/1e6 ))"
