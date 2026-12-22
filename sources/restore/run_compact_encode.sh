#!/bin/bash
# comp9 encode using the 50 MB side (mask runs + known + memproj) instead of
# loading meta.slnm (597 MB) and the memwrt/memrep/memgrp lanes.
# This mirrors the archive9 decode path:
#   NEF_COMPACT_MASK=1
#   NEF_REPMASK_RUNS=aligned_mask_runs.bin
#   NEF_KNOWN_BYTES=aligned_known_clean.bin
#   NEF_KNOWNREP=1
#   NEF_MEMPROJ=slang_memproj.bin
# The transformer workaround lanes are not loaded by the coder.
cd /tmp/opencode/full_aligned
echo "start $(date -Is)" > status_compact_encode.txt
env NEF_SKIP_SELFEXTRACT=1 NEF_DICT_FILE=/tmp/opencode/full_aligned/english.dic \
 NEF_STOP_AFTER_COMPRESS=1 NEF_TELEM=progress_compact_encode.txt \
 NEF_COMPACT_MASK=1 \
 NEF_REPMASK_RUNS=aligned_mask_runs.bin \
 NEF_KNOWN_BYTES=aligned_known_clean.bin NEF_KNOWNREP=1 \
 NEF_MEMPROJ=slang_memproj.bin \
 SLANG_GLOBAL_ANCHOR=1 SLANG_MAXFREQ=500 SLANG_REPMODE=1 SLANG_TOPK=0 SLANG_K=5000 \
 SLANG_TRANSFORM=/home/girivar029/Downloads/NEIF_SLANG_BUNDLE/slang-transform/slang_transform \
 SLANG_DICT=/tmp/opencode/full_aligned/english.dic \
 SLANG_PACK=/tmp/opencode/full_aligned/pack_noop.py \
 SLANG_RESTORE=/home/girivar029/work/final/tools/slang_restore \
 ./comp9_aligned -e enwik9 slang_compact_encode.bin > run_compact_encode.log 2>&1
echo "end $(date -Is) rc=$?" >> status_compact_encode.txt
