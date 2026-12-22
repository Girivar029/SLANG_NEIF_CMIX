# SLANG 

This folder contains the payload, the encoder inputs, the archive template, the
decoder source and the SLANG-specific source code behind the current working
`comp9 -e` -> `archive9` build.

## Layout

```
SLANG_RELEASE/
  comp9                       wrapper: run encoder, then build archive9
  archive9                    prebuilt self-extracting archive (119 MB)

  src/
    README.md                 this file
    payload/
      slang_aligned.bin       80,023,103 B payload, md5 aade1304ff292d71f6025247e3f04ef5
    encoder/
      comp9_aligned.bin       original encoder binary (4,048,685 B)
      aligned_mask_runs.bin   gap,len varint mask runs (16,411,522 B)
      aligned_known_clean.bin repword bytes at masked positions (21,800,962 B)
      slang_memproj.bin       (member first byte, rep first byte) pairs (17,771,226 B)
      english.dic, weights-poc8m_w2048_tf2t3_pruned_v5k_np2.c5,
      .new_article_order, expand_runs.py, ENCODE_MODE.txt, .hints
    archive_build/            archive template consumed by the packager
      decomp/                 coder_stub + 8-byte trailer
      model/                  .dict + weights.c5
      side/                   compressed decode side lanes
      tools_src/              restore tool sources
      run.sh                  decode driver
    pipeline/
      pack_comp9_archive.sh   post-compression archive assembler
    sources/                  SLANG lane/tool sources and experiments
      neif_patch/             runner patches (streaming loaders, internal align)
      slang_transform/        SLANG transform sources, binaries, pack_meta.py
      group_id/, case_identity/, known_lane/, restore/, tools_src/
      small_pipeline/         earlier build scripts
    neif_src/                 NEIF 2.0 coder/encoder source tree (cmix-neif-2)
```

## Basis: NEIF 2.0

SLANG is not a separate entropy coder: it is a side-lane workaround on top of
NEIF 2.0. The arithmetic coder, predictor/model, weight container loading, WRT
dictionary handling and the preprocessing/unpreprocessing chain all come from
the NEIF 2.0 source tree in `src/neif_src/` (the `cmix-neif-2` tree), using
`weights-poc8m_w2048_tf2t3_pruned_v5k_np2.c5` and `english.dic`.

SLANG adds only:

- the transform step that substitutes group representative words and emits
  the occurrence/identity/mask lanes (`src/sources/slang_transform/`);
- side-lane hooks in the NEIF runner (`src/sources/neif_patch/` and the same
  changes in `src/neif_src/src/runner.cpp`):
  `NEF_COMPACT_MASK`, `NEF_REPMASK_RUNS`, `NEF_KNOWN_BYTES`, `NEF_KNOWNREP`,
  `NEF_WORDFEED`, `NEF_MEMPROJ`, `NEF_META`;
- the post-decode restore hook `SLANG_RESTORE` invoked before the NEIF
  unpreprocessing chain;
- the archive wrapper that concatenates `coder_stub + weights + payload +
  trailer`, packages the side lanes and runs the NEIF decoder.

So the decode pipeline is NEIF 2.0 decode -> SLANG restore -> NEIF 2.0 inverse
preprocessing (split, phda9 inverse, census inverse, comment inverse, article
sort inverse, cmtidx inverse, census_file) -> `enwik9_uncompressed`.

**The goal of the slang transform is to reduce the expensive tail and replace them with the most semantically similar common word to improve prediction. SLANG transform is compatible with all versions of CMIX and requires retraining of any and all offline models like transformer. The restore information of SLANG transform is relatively cheap compared to its gains and requires storing of only the mapping to the original word at every position with the repword. The group table is derived using a small membership stream which looks at the one occurance of said repword(99% non dictionary words) and gives a mapping of them to a group and identity(stream for restoring the original text) should use this mapping and give the local id within the group table for each member. The best version so far of said version has been 350kb(membership) and 270kb(identity), contributing only 0.5mb of restore information compared to its savings.**

SLANG does this by replacing the least common words with less than 5000 occurrences in enwik9 which mostly fail to gain a dictionary position and is often the issue due to Zipf's law and the long tail. SLANG takes words with occurrences more than 1 and less than 5000 and does the transform to them. The current transform works with the only issue being retraining for the transformer, as I do not posess the resources to retrain the transformer.

## Projected size: ~90 MB total(without retraining - using correct compression of the workaround and speed improvements)

The current `archive9` is 119,066,840 B:

- core NEIF payload + model: `80,023,103` payload + `3,744,629` weights +
  `520,804` dictionary + `189,309` coder stub + `8` trailer = **84,477,853 B**
- SLANG side data: about **34.5 MB** of compressed workaround lanes
  (`known_clean` 10.63 MB, `mask_runs` 9.31 MB, `slang_memproj` 5.52 MB,
  restore identity/order streams ~9 MB)
- restore tools: **1.79 MB** (`restore_onfly`, `ids_rebuild`)

The workaround side lanes are the removable part. Once they are replaced by
the model-derived/compact lanes described below and compressed to about 2 MB
total, the archive is:

```
84,477,853 B core + ~2,000,000 B side + ~1.8 MB tools/overhead
= ~88 MB total (under the ~90 MB target)
```

or about 86.5 MB if the restore tools are compressed or folded into the coder
image. The 80 MB payload itself does not shrink in this plan; the entire size
reduction comes from removing the ~34.5 MB direct workaround side data.

## How `comp9 -e` works

`comp9` does not alter compression. It runs

```
"$SRC_DIR/encoder/comp9_aligned.bin" "$@"
```

with the caller's arguments, environment and working directory. Only after
that process exits 0 does it package the result.

For `comp9 -e <input> <output>`:

1. The original encoder writes the payload to `<output>`.
2. The wrapper moves the payload to a temporary file and selects the three
   decode lanes:
   - mask runs: `COMP9_MASK_RUNS`, else `aligned_mask_runs.bin`,
     `slang_aligned_runs.bin` in cwd, else `src/encoder/aligned_mask_runs.bin`
   - known bytes: `COMP9_KNOWN_CLEAN`, else `aligned_known_clean.bin`,
     `slang_aligned_known.bin` in cwd, else `src/encoder/aligned_known_clean.bin`
   - memproj: `COMP9_MEMPROJ`, else `slang_memproj.bin` in cwd, else
     `src/encoder/slang_memproj.bin`
3. `src/pipeline/pack_comp9_archive.sh` copies `src/archive_build`, replaces the
   payload and the three side streams, rewrites `manifest.sha256`, produces a
   tar.xz and prepends the self-extracting shell header.
4. The archive is written to `<output>`.

If packaging fails, the raw payload is moved back to `<output>`.

`archive9` is self-extracting:

```
./archive9 [output_path]
ARCHIVE9_DRYRUN=1 ./archive9     # list contents only
```

## SLANG method

### 1. NEIF preprocessing

The input is preprocessed before arithmetic coding: census, split, article
reordering, comment transform, census block, and phda9 preprocessing. The body
is `.main_phda9prepr`; short header/footer pieces are `.intro` and `.coda`.
The coder's own preprocessing produces the final pre-arithmetic stream.

### 2. SLANG transform

The transform runs on `.main_phda9prepr` with the global anchor configuration:

```
SLANG_GLOBAL_ANCHOR=1 SLANG_MAXFREQ=500 SLANG_REPMODE=1 SLANG_TOPK=0 SLANG_K=5000
WRITE_META=1 WRITE_ART=1 ARTREM=1 ANCHOR=1 ALLTOK=1
```

Frequent words are grouped. A group representative word is substituted for
member words in the transformed text `rr_T`. The transform emits the lanes:

- `slang_encT.bin`: WRT-encoded transformed stream
- `slang_emask.bin`: rep mask over `encT`
- `slang_memrep.bin`: representative codeword bytes for each replacement
- `slang_memwrt.bin`: member word bytes for each replacement
- `slang_memgrp.bin`: number of member occurrences merged into one representative
- `slang_memproj.bin`: pairs (first member byte, first representative byte)
- `slang_occ.bin`: occurrence table (group/article/offset/count)
- `slang_ids.bin`: word id table
- `slang_groups.bin`: group and member frequency table
- `rr_T.bin`, `.intro`, `.coda`: the stream the coder actually encodes

### 3. Aligned mask and known lane

The mask over the final coder stream is derived by aligning the rep mask over
`slang_encT.bin` onto the final pre-arithmetic stream (the align2/internal
align algorithm). It produces:

- `aligned_mask_runs.bin`: `(gap, len)` varints for every contiguous masked span
- `aligned_known_clean.bin`: the repword byte at every masked byte position

The current archive stores those two files directly, plus `slang_memproj.bin`.

### 4. Coder decode

`archive9/run.sh` expands the side streams and launches the NEIF coder with:

```
NEF_COMPACT_MASK=1
NEF_REPMASK_RUNS=aligned_mask_runs.bin
NEF_KNOWN_BYTES=aligned_known_clean.bin
NEF_KNOWNREP=1
NEF_WORDFEED=1
NEF_MEMPROJ=slang_memproj.bin
```

At masked positions the coder does not code the repword byte; it feeds the
known byte and observes it as known bits in the model. `memproj` supplies the
transformer projection hint at replacement positions.

### 5. Restore and unpreprocess

The coder writes the decoded transformed stream (T) plus tail. `SlangRestore`
splits T using `slang_tlen.bin` (788,254,104 for this payload), keeps the tail,
and invokes `SLANG_RESTORE`. The current `late_restore.sh` does:

- `ids_rebuild`: rebuilds `slang_ids.bin` from T plus `ids_patch.bin`
- expands `slang_groups.bin`, `occ_corrections.bin`, `occ_flags.bin`,
  `id_full_stream.bin`
- `restore_onfly`: scans T, identifies replacement spans from `group_rep.bin`
  and `slang_groups.bin`, applies occurrence corrections/flags, decodes the
  member index stream (`id_full_stream`) with a frequency model and run-length
  symbols, replaces each repword with the member word, and applies case

The coder then runs the inverse preprocessing chain: article split, phda9
inverse, census block inverse, comment inverse, article sort inverse, comment
index inverse, concatenation with intro/coda, and census file inverse, writing
`enwik9_uncompressed`.

## Current workarounds and inefficiencies

The working archive is 119,066,840 B. The payload is 80,023,103 B; the model
and dictionary are about 4.26 MB; the side data is about 34.5 MB and dominates
everything beyond the payload.

Largest current side lanes (`archive_build/side`):

| lane | compressed bytes | note |
|---|---:|---|
| `known_clean.bin.xz` | 10,629,888 | direct repword bytes at all 21,800,962 masked positions |
| `mask_runs.bin.xz` | 9,314,848 | 7,827,615 `(gap,len)` runs |
| `slang_memproj.bin.xz` | 5,522,840 | 8,885,613 two-byte projection pairs |
| `id_full_stream.bin.xz` | 4,981,164 | per-occurrence member identity stream |
| `occ_flags.bin.xz` | 2,036,692 | replacement markers in group/article order |
| `slang_groups.bin.xz` | 1,492,724 | group member/frequency table |
| `ids_patch.bin.xz` | 521,156 | correction patch to rebuild ids from decoded T |
| restore tools | 1,790,480 | `restore_onfly`, `ids_rebuild` |
| `group_rep.bin` + misc | 20,781 | group representative ids, corrections, tlen |

Specific problems:

1. **Known lane is stored directly even though it is derivable.**
   `aligned_known_clean.bin` is determined by the mask, the group sequence,
   the group representative table, the dictionary and the case streams. The
   earlier `known_gen` pipeline regenerated the exact file (md5
   `1ad6e5303f3d103b4e6aa8d4de11cd90`) from those side lanes. Storing it
   directly costs 10.63 MB.

2. **Mask positions are stored rather than predicted.**
   The mask is 7,827,615 runs / 21,800,962 masked bytes. The `mask_match_ind`
   experiment reconstructs the next replacement position by searching the
   already-decoded text for the next group's representative word, with a
   one-bit hit flag and a gap escape. Its measured stream is 293,664 B
   (verified decode diffs = 0 there), about 32x smaller than the current xz
   mask runs.

3. **`memproj` is a large side lane for a model hint.**
   `slang_memproj.bin` is 17,771,226 B raw and still 5,522,840 B compressed.
   It stores two first-byte values per replacement occurrence. At decode time
   both values are recoverable from the repword table and the reconstructed
   member identity (or can be dropped if the projection is removed). The
   compact-mask path consumes projection pairs sequentially per run, so a
   run-level projection is sufficient, not per-occurrence.

4. **Restore lanes duplicate information.**
   `id_full_stream` (4.98 MB), `occ_flags` (2.04 MB), `slang_groups` (1.49 MB)
   and `ids_patch` (0.52 MB) encode overlapping facts about the same
   occurrence/group/member stream. Earlier measured compact lanes include
   `membership.mpc` (316,341 B for word -> group, 503,116 words, 0
   mismatches), `identity.bin` (273,652 B), and `groupid_stream.bin`
   (25,892 B compressed, 7,835,000 group ids exact). They have not been wired
   into this archive.

5. **The encoder-to-archive path is still fixed for enwik9.**
   `comp9_aligned.bin` is the original binary; it does not contain the newer
   internal-align code. Its reference encode needs external
   `aligned_mask.bin` (477 MB) plus `aligned_known_clean.bin`, and the archive
   template still carries fixed enwik9 restore streams
   (`id_full_stream`, `occ_flags`, `slang_groups`, `ids_patch`, ...). A fresh
   input would need matching side files generated alongside the payload.

6. **No shared entropy coder across lanes.**
   Each side lane was range-coded or xz-coded independently. Re-compressing
   the already arithmetic-coded files with xz/zstd does not reduce them;
   measured xz -9e and zstd -19 produced output equal to or larger than several
   original coded streams. The remaining compression requires better
   conditional models, not a stronger container.

7. **Decode cost.**
   A full decode is about 40+ hours and up to ~10 GiB RAM. The coder loads
   the mask/known/memproj streams and the model runs sequentially.

## How to fix

Priority order, by measured savings:

1. **Build the encoder from the current source tree.**
   `src/neif_src/src/runner.cpp` already has `NEF_SLANG_INTERNAL_ALIGN`,
   streaming loaders for mask runs/known/memproj, and compact-mask support.
   Rebuilding `comp9_aligned.bin` from this tree and invoking it without
   `NEF_ALIGNED_MASK` makes it derive `slang_aligned_runs.bin` and
   `slang_aligned_known.bin` internally and use the same
   `COMPACT_MASK + REPMASK_RUNS + KNOWN_BYTES + KNOWNREP + WORDFEED + MEMPROJ`
   contract as the decoder. This removes the external 477 MB mask dependency.

2. **Replace raw mask runs with the match-based mask codec.**
   Integrate `mask_match_ind`-style decoding: the decoder already has the
   decoded text prefix and the representative-word sequence, so it finds the
   next expected repword occurrence directly; only misses need an escape gap.
   Measured size: ~294 KB vs 9.31 MB, a ~9.0 MB saving.

3. **Eliminate the direct known lane.**
   Either:
   - reconstruct `aligned_known_clean` on the fly from group order +
     representative table + mask + case (the verified `known_gen` route), or
   - feed the repword bytes from the representative table at mask positions
     directly into the coder, storing only exceptions/case corrections.
   This removes the 10.63 MB `known_clean.bin.xz`; keep a small exception
   residual.

4. **Remove or derive `memproj`.**
   At each replacement, compute `(member first byte, rep first byte)` from the
   reconstructed identity and representative word already available to the
   decoder. Store only an exception list if any. This removes the 5.52 MB
   stream (or reduces it to a tiny residual).

5. **Unify restore/membership/order lanes.**
   Encode the occurrence stream once with shared models:
   - membership (`word -> group`) with `membership.mpc` (316 KB verified),
   - group presence/order with a joint conditional model over counts and
     presence (small compact streams measured earlier),
   - member identity per occurrence conditioned on group/article/case/context
     (the `identity.bin`/`artmeta` work is in the 274 KB-5 MB range; it can be
     much smaller once member choice is predicted from article context rather
     than stored as a frequency table).
   Target side total is under ~6-8 MB, which puts the final archive near
   84-88 MB instead of 119 MB.

6. **Generate restore lanes during `-e`.**
   Run the compact lane encoders from the transform outputs in the same
   working directory as the encoder, and pass their output to
   `pack_comp9_archive.sh`. Then `comp9 -e` works for arbitrary input rather
   than reusing the fixed enwik9 template.

7. **Keep xz only for transport of raw tools/model.**
   Do not wrap arithmetic-coded lane files in xz when it does not shrink them;
   use the lane streams directly or range-code them with their own models.

## What is verified here

- `comp9` wrapper syntax and the full post-compression packaging path were
  tested with the existing payload/side files and a stub encoder. The wrapper
  delegates compression unchanged to `src/encoder/comp9_aligned.bin`.
- The packaging pipeline was run end-to-end from `SLANG_RELEASE/src` using the
  current payload and the three side files; it produced
  `SLANG_RELEASE/archive9` (119,066,840 B, sha256
  `2e3b758f236abe6d08995cceede72a67277fe2acdced0c592f889c855b5878a6`).
- The archive manifest verifies after extraction. Expanded lane hashes match
  the reference files:
  - `aligned_mask_runs.bin` md5 `f8ad4468ae976a5cfe23ca3c06a2c9f9`
  - `aligned_known_clean.bin` md5 `1ad6e5303f3d103b4e6aa8d4de11cd90`
  - `slang_memproj.bin` md5 `406459b6d4137c851a9775d0ad153b19`
  - reassembled coder image md5 `be4d1761801e8cd02d74db74be70c7ce`
- The full 40+ hour coder decode and final `enwik9` hash were not rerun in
  this folder. Prior partial decodes matched the working image and the decode
  prelude reaches the coder cleanly.
