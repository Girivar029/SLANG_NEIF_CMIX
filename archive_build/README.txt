SLANG self-extracting archive (compact side, direct decode lanes)

Contents:
  decomp/coder_stub           compressed NEIF coder image prefix
  model/weights.c5            transformer weights
  model/.dict                 coder dictionary
  payload/slang_aligned.bin   SLANG payload
  side/mask_runs.bin.xz       expands to aligned_mask_runs.bin
  side/known_clean.bin.xz     expands to aligned_known_clean.bin
  side/slang_memproj.bin.xz   expands to slang_memproj.bin
  side/{ids_patch,group_stream,...}
  tools/restore_onfly, ids_rebuild
  run.sh

Decode:
  NEF_COMPACT_MASK=1 NEF_REPMASK_RUNS=aligned_mask_runs.bin
  NEF_KNOWN_BYTES=aligned_known_clean.bin NEF_KNOWNREP=1
  NEF_WORDFEED=1 NEF_MEMPROJ=slang_memproj.bin
