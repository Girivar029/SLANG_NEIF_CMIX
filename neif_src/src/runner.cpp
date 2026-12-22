#include "meld.h"
#include "slang_gate.h"
#include <string>
#include <ctime>
#include <stdio.h>
#include <cstdlib>
#include <vector>
#include <string.h>
#include <sys/stat.h>
#include <malloc.h>

#include "preprocess/preprocessor.h"
#include "coder/encoder.h"
#include "coder/decoder.h"
#include "predictor.h"

#include "readalike_prepr/article_reorder.h"
#include "readalike_prepr/self_extract.h"
#include "readalike_prepr/phda9_preprocess.h"
#include "readalike_prepr/misc.h"
#include "readalike_prepr/komm_transform.h"
#include "r1_reorder_transform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "isa_floor.h"
#include "page_contexts.h"
#include "word_recency.h"
#include "simd_scan.h"
#include "invariants.h"
#include "huge_pages.h"
#include "mixer_lr.h"
#include "mixer_decay.h"
#include "fx_mixer_lr.h"
#include "mixer_bank.h"
#include "logit_table.h"
#include "mixer_weights.h"
#include "vocab_frozen.h"
#include "run_mode.h"
#include "slang_align.h"

static_assert(54857 <= 65360,
    "exceeds the capacity of the code plan "
    "(dictionary.cpp kBoundary4 or kBoundary5): the words above it "
    "would get NO code word and be skipped silently.  Use a smaller "
    "dictionary, or open the fifth band and update EVERY reader of the "
    "band plan.");

static_assert(54857 <= run_mode::kBand4,
    "exceeds the bands the grammar automaton knows (kBand4): "
    "Idx3() would return a negative index for the fifth band and "
    "BuildMasks() would reject its second byte.  The grammar automaton "
    "needs a fifth band first.");

static_assert(54857 <= (80 + 3840 + 40960 + 20480),
    "exceeds the bands the PPMd warm-up knows "
    "(Code(), kBandKap4): its last branch would write a wrong code word for "
    "the fifth band and Material() would drop the words above.  Add the "
    "fifth band there first.");

// Run-time parameters: each one returns its compiled default.  The
// manifest writer is empty in this build (see its call in main()).
namespace run_options {
static double ParamD(const char* name, double def) {
  (void)name;
  return def;
}
static long ParamI(const char* name, long def) {
  double v = ParamD(name, (double)def);
  return (long)(v < 0 ? v - 0.5 : v + 0.5);
}
static void WriteManifest(const char* path, int argc, char** argv) {
  (void)path; (void)argc; (void)argv;
}
}

#include "attributes.h"

#include "run_mode.h"

#include "transformer.h"

#include "alias_context.h"
#include "alias_title_subst.h"
#include "author_block.h"
#include "metablock.h"
#include "census_block.h"
#include "computed_values.h"
static bool census_block_active = false;

#include "ip_pack.h"
#include "isbn_check.h"
#include "metablock_form.h"
#include "text_start_pack.h"
#include "rule_stages_file.h"
#include "ts_progress.h"


#include "no_args.h"


#include <malloc.h>
#ifndef AUX_BUILD
#define AUX_BUILD 0
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>

namespace {
  constexpr long io_buffer_kb = 256;
  long progress_steps = 10000;  // progress ticks per run (they also drive the huge-page collapse)
}

#if 1
static bool provide_dict_file(const char* src) {
  FILE* in = fopen(src, "rb");
  if (!in) return false;
  FILE* out = fopen(".dict", "wb");
  if (!out) { fclose(in); return false; }
  char buf[1 << 16];
  size_t n;
  bool ok = true;
  while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
    if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
  }
  fclose(in);
  if (fclose(out) != 0) ok = false;
  return ok;
}
#endif

int Help() {
  msg_note(256);
  return -1;
}

size_t getFileSize(const char* path) {
  FILE *f = fopen(path, "rb");
  if (f == NULL) {
    msg_note(170);
    return 0;
  }
  fseek(f, 0, SEEK_END);
  size_t output_size = ftell(f);
  fclose(f);
  return output_size;
}

void WriteStorageHeader(FILE* out, bool dictionary_used) {
  for (int i = 4; i >= 0; --i) {
    char c = 0;
    if (i == 4 && dictionary_used) c = 0x80;
    putc(c, out);
  }
}

void ClearOutput() {

}

// Start of the main text in the preprocessed body: the first page-form end
// marker.  The SLANG transform must leave the metadata block and the text
// start slots untouched; only the article text is worth replacing.
static std::string SlangParams() {
  const char* mf = getenv("SLANG_MAXFREQ"); if (!mf) mf = "500";
  const char* rm = getenv("SLANG_REPMODE"); if (!rm) rm = "0";
  const char* tk = getenv("SLANG_TOPK"); if (!tk) tk = "0";
  const char* kk = getenv("SLANG_K"); if (!kk) kk = "1000";
  return std::string(mf) + " " + rm + " " + tk + " slang_meta.bin " + kk;
}

static unsigned long long SlangTextStart(const char* path) {
  FILE* f = fopen(path, "rb");
  if (!f) return 0;
  const size_t cap = (size_t)64 << 20;
  std::string b;
  b.resize(cap);
  const size_t n = fread(&b[0], 1, cap, f);
  fclose(f);
  b.resize(n);
  const char pat[] = "  </page>\n";
  const size_t p = b.find(pat);
  if (p == std::string::npos) return 0;
  return (unsigned long long)(p + sizeof(pat) - 1);
}

// SLANG rep mask: one byte per coder-stream byte, 1 = the transformer must not
// see this position (a replaced token or its margin).  Loaded once.
namespace { std::vector<unsigned char> g_rep_mask; }
// Compact mask: (gap,length) varint runs over the packed stream.  This is the
// shipped form for the full body; the 540 MB byte array is never built.
namespace {
std::vector<unsigned int> g_mask_start;
std::vector<unsigned short> g_mask_len;
bool g_mask_runs = false;
size_t g_mask_i = 0;
}
// Streaming side inputs for the compact (NEF_COMPACT_MASK) path: the mask runs,
// the known bytes and the memproj pairs are read from their files in order
// through small stdio buffers instead of being loaded whole.  The sequence of
// values is identical to the loaded form; only the RAM differs.
namespace {
bool g_runs_stream = false;          // compact runs are read as a stream
FILE* g_runs_fp = nullptr;
unsigned long long g_runs_prev_end = 0, g_runs_cur_s = 0, g_runs_cur_e = 0;
bool g_runs_valid = false;
FILE* g_known_fp = nullptr;          // compact known bytes are read as a stream
FILE* g_proj_fp = nullptr;           // compact memproj pairs are read as a stream
}
static bool ReadMaskVar(const unsigned char* b, size_t n, size_t& p,
                        unsigned long long& v) {
  v = 0; int sh = 0;
  while (p < n) {
    unsigned char c = b[p++];
    v |= (unsigned long long)(c & 0x7f) << sh;
    if (!(c & 0x80)) return true;
    sh += 7;
  }
  return false;
}
static unsigned long long SideShiftFromEnv() {
  if (getenv("NEF_ALIGNED_MASK") || getenv("NEF_COMPACT_MASK")) return 0;
  const char* s = getenv("NEF_SIDE_SHIFT");
  if (s) return strtoull(s, nullptr, 10);
  const char* f = getenv("NEF_SIDE_SHIFT_FILE");
  if (!f) f = ".side_shift";
  FILE* fp = fopen(f, "rb");
  if (!fp) return 0;
  unsigned long long v = 0;
  if (fscanf(fp, "%llu", &v) != 1) v = 0;
  fclose(fp);
  return v;
}

// One varint from a stdio stream; false at end of file or on a cut varint.
static bool FileMaskVar(FILE* f, unsigned long long& v) {
  v = 0;
  int s = 0;
  for (;;) {
    int c = getc(f);
    if (c == EOF) return false;
    v |= (unsigned long long)(c & 0x7f) << s;
    if (!(c & 0x80)) return true;
    s += 7;
  }
}
// Next (gap,len) run of the stream, with the same breaks as the loaded form.
static bool RunNextStream() {
  unsigned long long gap = 0, len = 0;
  if (!FileMaskVar(g_runs_fp, gap)) return false;
  if (!FileMaskVar(g_runs_fp, len)) return false;
  const unsigned long long start = g_runs_prev_end + gap + SideShiftFromEnv();
  if (start > 0xffffffffULL || len > 0xffffULL) return false;
  g_runs_cur_s = start;
  g_runs_cur_e = start + len;
  g_runs_prev_end = g_runs_cur_e;
  return true;
}
static void LoadRepMaskRuns() {
  if (g_mask_runs) return;
  const char* p = getenv("NEF_REPMASK_RUNS");
  if (!p) return;
  if (getenv("NEF_COMPACT_MASK")) {
    // Streaming: pass 1 counts the runs as the loaded form does, pass 2 reads
    // them in order.  The RAM is the stdio buffer, not 6 bytes per run.
    FILE* c = fopen(p, "rb");
    if (!c) return;
    unsigned long long nruns = 0, ones = 0, prev = 0;
    const unsigned long long side_shift = SideShiftFromEnv();
    for (;;) {
      unsigned long long gap = 0, len = 0;
      if (!FileMaskVar(c, gap)) break;
      if (!FileMaskVar(c, len)) break;
      const unsigned long long start = prev + gap + side_shift;
      if (start > 0xffffffffULL || len > 0xffffULL) break;
      prev = start + len;
      ones += len;
      ++nruns;
    }
    fclose(c);
    g_runs_fp = fopen(p, "rb");
    if (!g_runs_fp) return;
    setvbuf(g_runs_fp, nullptr, _IOFBF, 1 << 16);
    g_runs_stream = true;
    g_runs_prev_end = 0;
    g_runs_valid = nruns > 0 && RunNextStream();
    g_mask_runs = g_runs_valid;
    fprintf(stderr, "SLANG mask runs: %llu runs, %llu ones\n", nruns, ones);
    return;
  }
  FILE* f = fopen(p, "rb");
  if (!f) return;
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  std::vector<unsigned char> b((size_t)(n > 0 ? n : 0));
  if (!b.empty() && fread(b.data(), 1, b.size(), f) != b.size()) {
    fclose(f); return;
  }
  fclose(f);
  size_t q = 0; unsigned long long prev_end = 0, ones = 0;
  const unsigned long long side_shift = SideShiftFromEnv();
  while (q < b.size()) {
    unsigned long long gap = 0, len = 0;
    if (!ReadMaskVar(b.data(), b.size(), q, gap)) break;
    if (!ReadMaskVar(b.data(), b.size(), q, len)) break;
    unsigned long long start = prev_end + gap + side_shift;
    if (start > 0xffffffffULL || len > 0xffffULL) break;
    g_mask_start.push_back((unsigned int)start);
    g_mask_len.push_back((unsigned short)len);
    prev_end = start + len;
    ones += len;
  }
  g_mask_runs = !g_mask_start.empty();
  fprintf(stderr, "SLANG mask runs: %zu runs, %llu ones\n",
          g_mask_start.size(), ones);
}
static inline bool RepPeek(unsigned long long pos) {
  if (g_mask_runs && g_runs_stream) {
    // pos only grows along the stream, so the current run only moves forward
    while (g_runs_valid && pos >= g_runs_cur_e) g_runs_valid = RunNextStream();
    return g_runs_valid && pos >= g_runs_cur_s;
  }
  if (g_mask_runs) {
    while (g_mask_i < g_mask_start.size() &&
           pos >= (unsigned long long)g_mask_start[g_mask_i] + g_mask_len[g_mask_i])
      ++g_mask_i;
    return g_mask_i < g_mask_start.size() && pos >= g_mask_start[g_mask_i];
  }
  return pos < g_rep_mask.size() && g_rep_mask[(size_t)pos];
}
static void LoadRepMask() {
  LoadRepMaskRuns();
  if (g_mask_runs) return;
  if (!g_rep_mask.empty()) return;
  const char* p = getenv("NEF_REPMASK");
  if (!p) return;
  FILE* f = fopen(p, "rb");
  if (!f) return;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n > 0) {
    g_rep_mask.resize((size_t)n);
    if (fread(g_rep_mask.data(), 1, (size_t)n, f) != (size_t)n)
      g_rep_mask.clear();
  }
  fclose(f);
}

// Original member codewords per replacement, to restore the transformer's
// context: at the end of each rep run the member's codeword bytes are fed to
// the transformer only (never coded), so its input is the stream it was trained
// on while the coder still codes the SLANG stream.
namespace {
// Flat lane: one contiguous byte buffer plus offsets/lengths.  The member feed
// walks the buffer in lane order, so this removes ~18M std::string allocations
// and keeps the full-feed data cache-contiguous.
struct ByteLane {
  std::vector<unsigned char> data;
  std::vector<unsigned int> off;
  std::vector<unsigned short> len;
  size_t size() const { return off.size(); }
  bool empty() const { return off.empty(); }
  unsigned int at_len(size_t i) const { return len[i]; }
  const unsigned char* at(size_t i) const { return data.data() + off[i]; }
  void reserve_entries(size_t n) {
    off.reserve(n); len.reserve(n); data.reserve(n * 4 + 1);
  }
  void add(const unsigned char* p, size_t n) {
    off.push_back((unsigned int)data.size());
    len.push_back((unsigned short)n);
    data.insert(data.end(), p, p + n);
  }
};
ByteLane g_memwrt;
size_t g_memwrt_i = 0;
bool g_in_rep = false;
bool g_nogate = false;
bool g_wordfeed = false;
size_t g_feedmax = 0;
}
extern bool g_suppress_words;
static void LoadMemwrt() {
  if (getenv("NEF_COMPACT_MASK")) return;
  if (!g_memwrt.empty()) return;
  const char* p = getenv("NEF_MEMWRT");
  if (!p) return;
  FILE* f = fopen(p, "rb");
  if (!f) return;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n > 0) {
    std::vector<unsigned char> b((size_t)n);
    if (fread(b.data(), 1, (size_t)n, f) == (size_t)n) {
      g_memwrt.reserve_entries(b.size() / 4 + 1);
      size_t i = 0;
      while (i < b.size()) {
        size_t len = b[i++];
        if (i + len > b.size()) break;
        g_memwrt.add(&b[i], len);
        i += len;
      }
    }
  }
  fclose(f);
}
namespace { std::vector<std::pair<unsigned char, unsigned char>> g_memproj; size_t g_proj_i = 0; }
static void LoadMemproj() {
  if (getenv("NEF_COMPACT_MASK") && !getenv("NEF_MEMPROJ")) return;
  if (!g_memproj.empty()) return;
  const char* p = getenv("NEF_MEMPROJ");
  if (!p) return;
  if (getenv("NEF_COMPACT_MASK")) {
    // Streaming: pairs are read in order from a stdio buffer when used.
    g_proj_fp = fopen(p, "rb");
    if (g_proj_fp) setvbuf(g_proj_fp, nullptr, _IOFBF, 1 << 16);
    return;
  }
  FILE* f = fopen(p, "rb");
  if (!f) return;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n > 0) {
    std::vector<unsigned char> b((size_t)n);
    if (fread(b.data(), 1, (size_t)n, f) == (size_t)n) {
      g_memproj.reserve(b.size() / 2 + 1);
      for (size_t i = 0; i + 1 < b.size(); i += 2)
        g_memproj.emplace_back((unsigned char)b[i], (unsigned char)b[i + 1]);
    }
  }
  fclose(f);
}
// Next memproj pair (member byte, rep byte), in file order.  Loaded form: the
// pairs of the vector; streamed form: the next two bytes of the file.
static bool NextProj(unsigned char& pm, unsigned char& pr) {
  if (g_proj_fp) {
    const int a = getc(g_proj_fp);
    if (a == EOF) return false;
    const int b = getc(g_proj_fp);
    if (b == EOF) return false;
    pm = (unsigned char)a;
    pr = (unsigned char)b;
    return true;
  }
  if (g_proj_i < g_memproj.size()) {
    pm = g_memproj[g_proj_i].first;
    pr = g_memproj[g_proj_i].second;
    ++g_proj_i;
    return true;
  }
  return false;
}
// Exact rep codewords per replacement occurrence, in stream order.  One
// [len][bytes] record per occurrence, same framing as memwrt.  This is what
// lets us split a *merged* mask run (two adjacent replacements with no
// separator between their representative codewords, e.g. "AchillEus") into its
// constituent occurrences instead of feeding a single member per run.
namespace { ByteLane g_memrep; }
static void LoadMemrep() {
  if (getenv("NEF_COMPACT_MASK")) return;
  if (!g_memrep.empty()) return;
  const char* p = getenv("NEF_MEMREP");
  if (!p) return;
  FILE* f = fopen(p, "rb");
  if (!f) return;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n > 0) {
    std::vector<unsigned char> b((size_t)n);
    if (fread(b.data(), 1, (size_t)n, f) == (size_t)n) {
      g_memrep.reserve_entries(b.size() / 4 + 1);
      size_t i = 0;
      while (i < b.size()) {
        size_t len = b[i++];
        if (i + len > b.size()) break;
        g_memrep.add(&b[i], len);
        i += len;
      }
    }
  }
  fclose(f);
}

// Per rep-word member counts (NEF_MEMGRP): normally 1; 2+ when a single rep
// codeword stands for several replacement occurrences (adjacent reps merged by
// the WRT tokenizer).  Optional: absent means every rep word covers one member.
namespace { std::vector<unsigned char> g_memgrp; }
namespace { std::vector<unsigned char> g_identity; bool g_bundle_loaded = false; }
static bool ReadU64(FILE* f, unsigned long long* v) {
  unsigned char b[8]; if (fread(b,1,8,f)!=8) return false;
  unsigned long long x=0; for (int i=7;i>=0;--i) x=(x<<8)|b[i]; *v=x; return true;
}
// Single bundled meta: magic "SLNM", six u64 lengths (mask, memwrt, memrep,
// memproj, memgrp, identity), then the six blobs.  One file replaces all NEF
// lane files; decode needs nothing else.
static void LoadBundle(bool fallback) {
  if (getenv("NEF_COMPACT_MASK")) return;
  if (!g_rep_mask.empty() || !g_memwrt.empty()) return;
  const char* p = getenv("NEF_META");
  if (!p) {
    if (!fallback) return;
    p = "meta.slnm";   // decode fallback: side bundle in the run directory
  }
  FILE* f = fopen(p, "rb");
  if (!f) return;
  char magic[4];
  if (fread(magic,1,4,f)!=4 || memcmp(magic,"SLNM",4)!=0) { fclose(f); return; }
  unsigned long long L[6];
  for (int i=0;i<6;++i) if (!ReadU64(f,&L[i])) { fclose(f); return; }
  std::vector<unsigned char> mask,mw,mr,mp,mg,id;
  auto rv=[&](unsigned long long n, std::vector<unsigned char>& v)->bool{
    if (n==0) return true; v.resize((size_t)n);
    return fread(v.data(),1,(size_t)n,f)==(size_t)n; };
  if (!rv(L[0],mask)||!rv(L[1],mw)||!rv(L[2],mr)||!rv(L[3],mp)||!rv(L[4],mg)||!rv(L[5],id)) { fclose(f); return; }
  fclose(f);
  g_rep_mask.swap(mask);
  if (const char* am = getenv("NEF_ALIGNED_MASK")) {
    FILE* af = fopen(am, "rb");
    if (af) {
      fseek(af, 0L, SEEK_END);
      const long an = ftell(af);
      fseek(af, 0L, SEEK_SET);
      g_rep_mask.resize((size_t)(an > 0 ? an : 0));
      if (!g_rep_mask.empty() && fread(g_rep_mask.data(), 1, g_rep_mask.size(), af) != g_rep_mask.size())
        g_rep_mask.clear();
      fclose(af);
    }
  }
  {
    const unsigned long long k = SideShiftFromEnv();
    if (k) g_rep_mask.insert(g_rep_mask.begin(), (size_t)k, 0);
  }
  auto ps=[&](const std::vector<unsigned char>& b, ByteLane& out){
    size_t i=0; while(i<b.size()){ size_t len=b[i++]; if(i+len>b.size())break;
      out.add(&b[i],len); i+=len; } };
  ps(mw,g_memwrt); ps(mr,g_memrep);
  for (size_t i=0;i+1<mp.size();i+=2)
    g_memproj.emplace_back((unsigned char)mp[i],(unsigned char)mp[i+1]);
  g_memgrp=mg; g_identity.swap(id);
  g_bundle_loaded = true;
  // The -e step always codes with the word feed and this confirmation weight;
  // a decoder that only found meta.slnm uses the same defaults.
  if (!getenv("NEF_CONFIRM")) setenv("NEF_CONFIRM", "0", 0);
}

static void LoadMemgrp() {
  if (getenv("NEF_COMPACT_MASK")) return;
  if (!g_memgrp.empty()) return;
  const char* p = getenv("NEF_MEMGRP");
  if (!p) return;
  FILE* f = fopen(p, "rb");
  if (!f) return;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n > 0) {
    g_memgrp.resize((size_t)n);
    if (fread(g_memgrp.data(), 1, (size_t)n, f) != (size_t)n) g_memgrp.clear();
  }
  fclose(f);
}

// One replacement occurrence group: its byte span in the packed coder stream and
// the range of member entries it restores.  Built by partitioning each mask run
// with the rep codeword lengths and the member-group counts, so mask-run
// boundaries are never equated with occurrence boundaries.
struct RepOcc {
  unsigned int start; unsigned int len;
  unsigned int first_member; unsigned int nmembers;
  unsigned int rep_lane;
};
namespace {
std::vector<RepOcc> g_occ;
size_t g_occ_i = 0;
size_t g_proj_scan = 0;
size_t g_feed_occ = 0;
size_t g_known_scan = 0;
std::vector<unsigned char> g_known_bytes;
size_t g_known_bytes_i = 0;
bool g_knownrep = false;
bool g_occ_built = false;
}

static void LangFatal(const char* msg) {
  fprintf(stderr, "\nSLANG side-lane error: %s\n", msg);
  fflush(stderr);
  exit(2);
}

static void BuildOccurrences() {
  if (g_occ_built) return;
  g_occ_built = true;
  // No SLANG machinery: pristine path.
  if (g_memwrt.empty() && g_memrep.empty()) return;
  if (g_memrep.empty()) {
    // Explicit opt-in to the old (defective) one-member-per-run feed, for A/B
    // attribution only.  Without it a missing rep lane is a hard error, so a
    // desynchronizing configuration can never run silently.
    if (getenv("NEF_LEGACY_FEED")) {
      fprintf(stderr, "SLANG warning: NEF_LEGACY_FEED set; using the legacy "
                      "one-member-per-run feed (desynchronizes on merged runs)\n");
      return;
    }
    LangFatal("NEF_MEMREP is required to map replacement occurrences to members");
  }
  if (!g_memproj.empty() && g_memproj.size() != g_memwrt.size())
    LangFatal("memproj/memwrt occurrence count mismatch");
  if (!g_memgrp.empty() && g_memgrp.size() != g_memrep.size())
    LangFatal("memgrp/memrep rep-word count mismatch");
  if (!g_mask_runs && g_rep_mask.empty())
    LangFatal("NEF_REPMASK/NEF_REPMASK_RUNS is required together with NEF_MEMREP");
  size_t rep_i = 0, mem_i = 0;
  if (g_mask_runs) {
    for (size_t ri = 0; ri < g_mask_start.size(); ++ri) {
      unsigned long long pos = g_mask_start[ri];
      unsigned long long end = pos + g_mask_len[ri];
      while (pos < end) {
        if (rep_i >= g_memrep.size()) LangFatal("memrep lane exhausted mid-run");
        unsigned rl = g_memrep.at_len(rep_i);
        if (rl == 0) LangFatal("zero-length rep codeword");
        if (pos + rl > end) LangFatal("rep codeword overshoots its mask run");
        unsigned nm = g_memgrp.empty() ? 1u : (unsigned)g_memgrp[rep_i];
        if (nm == 0) LangFatal("zero member count in memgrp");
        if (mem_i + nm > g_memwrt.size()) LangFatal("memwrt lane exhausted mid-run");
        g_occ.push_back({(unsigned int)pos, rl, (unsigned int)mem_i, nm,
                         (unsigned int)rep_i});
        ++rep_i; mem_i += nm; pos += rl;
      }
    }
    if (rep_i != g_memrep.size()) LangFatal("memrep lane has trailing entries");
    if (mem_i != g_memwrt.size()) LangFatal("memwrt lane has trailing entries");
    return;
  }
  const size_t N = g_rep_mask.size();
  size_t i = 0;
  while (i < N) {
    if (!g_rep_mask[i]) { ++i; continue; }
    size_t s = i;
    while (i < N && g_rep_mask[i]) ++i;
    size_t e = i - 1;
    unsigned long long pos = s;
    while (pos <= (unsigned long long)e) {
      if (rep_i >= g_memrep.size()) LangFatal("memrep lane exhausted mid-run");
      unsigned rl = g_memrep.at_len(rep_i);
      if (rl == 0) LangFatal("zero-length rep codeword");
      if (pos + rl - 1 > (unsigned long long)e)
        LangFatal("rep codeword overshoots its mask run");
      unsigned nm = g_memgrp.empty() ? 1u : (unsigned)g_memgrp[rep_i];
      if (nm == 0) LangFatal("zero member count in memgrp");
      if (mem_i + nm > g_memwrt.size()) LangFatal("memwrt lane exhausted mid-run");
      g_occ.push_back({(unsigned int)pos, rl, (unsigned int)mem_i, nm,
                       (unsigned int)rep_i});
      ++rep_i; mem_i += nm; pos += rl;
    }
    if (pos != (unsigned long long)e + 1)
      LangFatal("mask run not exactly partitioned by rep codewords");
  }
  if (rep_i != g_memrep.size()) LangFatal("memrep lane has trailing entries");
  if (mem_i != g_memwrt.size()) LangFatal("memwrt lane has trailing entries");
}

// Feed every member occurrence that ends at `nextpos` (all members of the
// group, so a merged run and a merged rep word both feed every original word).
template <typename E>
static void FeedOccurrencesEndingAt(E& e, unsigned long long nextpos) {
  while (g_occ_i < g_occ.size()
         && nextpos >= g_occ[g_occ_i].start + g_occ[g_occ_i].len) {
    const size_t first = g_occ[g_occ_i].first_member;
    const size_t last = first + g_occ[g_occ_i].nmembers;
    rep_gate::masked = false;
    size_t total = 0;
    for (size_t mi = first; mi < last; ++mi) {
      const size_t ml = g_memwrt.at_len(mi);
      total += (g_feedmax && g_feedmax < ml) ? g_feedmax : ml;
    }
    if (rep_gate::prompt_feed) slang_prompt::Beginn((int)total);
    for (size_t mi = first; mi < last; ++mi) {
      const unsigned char* mb = g_memwrt.at(mi);
      const size_t ml = g_memwrt.at_len(mi);
      const size_t fn = (g_feedmax && g_feedmax < ml) ? g_feedmax : ml;
      for (size_t k = 0; k < fn; ++k) {
        e.ObserveTfOnlyByte((unsigned char)mb[k]);
        if (g_wordfeed) e.ObserveWordByte((unsigned char)mb[k]);
      }
    }
    if (rep_gate::prompt_feed) slang_prompt::Ende();
    ++g_occ_i;
  }
  g_feed_occ = g_occ_i;
}

// Legacy path (no NEF_MEMREP): one member per mask run.  Kept only so the
// historical decode command keeps working; it is the defect that desynchronizes
// the member lane on merged runs, so a run that needs it prints a warning.
template <typename E>
static void FeedMemberAfterRep(E& e, unsigned long long nextpos) {
  bool nxt = RepPeek(nextpos);
  if (g_in_rep && !nxt) {
    g_in_rep = false;
    if (g_memwrt_i < g_memwrt.size()) {
      const unsigned char* mb = g_memwrt.at(g_memwrt_i);
      const size_t ml = g_memwrt.at_len(g_memwrt_i++);
      rep_gate::masked = false;
      const size_t fn = (g_feedmax && g_feedmax < ml) ? g_feedmax : ml;
      if (rep_gate::prompt_feed) slang_prompt::Beginn((int)fn);
      for (size_t k = 0; k < fn; ++k) {
        e.ObserveTfOnlyByte((unsigned char)mb[k]);
        if (g_wordfeed) e.ObserveWordByte((unsigned char)mb[k]);
      }
      if (rep_gate::prompt_feed) slang_prompt::Ende();
    }
  } else if (!g_in_rep && nxt) {
    g_in_rep = true;
  }
}

// Incremental SLANG member feed: after the rep byte at `pos` has been coded,
// feed the corresponding original (member) byte to the transformer as a
// prompt row and to the online word contexts.  This keeps the transformer on
// the un-substituted stream while the coder emits the shorter rep codeword.
template <typename E>
static void FeedOneMember(E& e, unsigned char b) {
  if (g_feedmax == 0) {
    rep_gate::masked = false;
    if (rep_gate::prompt_feed) slang_prompt::Beginn(1);
    e.ObserveTfOnlyByte(b);
    if (rep_gate::prompt_feed) slang_prompt::Ende();
    if (g_wordfeed) e.ObserveWordByte(b);
    rep_gate::masked = true;
  }
}

template <typename E>
static void SlangFeedStep(E& e, unsigned long long pos) {
  while (g_feed_occ < g_occ.size()) {
    const RepOcc& o = g_occ[g_feed_occ];
    const unsigned long long end = (unsigned long long)o.start + o.len;
    if (pos < (unsigned long long)o.start) break;
    if (o.nmembers != 1) {
      if (pos + 1 < end) break;
      rep_gate::masked = false;
      if (rep_gate::prompt_feed) {
        size_t total = 0;
        for (unsigned mi = o.first_member; mi < o.first_member + o.nmembers; ++mi)
          total += g_memwrt.at_len(mi);
        slang_prompt::Beginn((int)total);
      }
      for (unsigned mi = o.first_member; mi < o.first_member + o.nmembers; ++mi) {
        const unsigned char* mb = g_memwrt.at(mi);
        const size_t ml = g_memwrt.at_len(mi);
        for (size_t k = 0; k < ml; ++k) {
          e.ObserveTfOnlyByte(mb[k]);
          if (g_wordfeed) e.ObserveWordByte(mb[k]);
        }
      }
      if (rep_gate::prompt_feed) slang_prompt::Ende();
      rep_gate::masked = true;
      ++g_feed_occ;
      continue;
    }
    const unsigned ml = g_memwrt.at_len(o.first_member);
    if (pos < end) {
      const unsigned k = (unsigned)(pos - (unsigned long long)o.start);
      if (k < ml) FeedOneMember(e, g_memwrt.at(o.first_member)[k]);
      if (pos + 1 == end) {
        for (unsigned j = (k + 1 < ml ? k + 1 : ml); j < ml; ++j)
          FeedOneMember(e, g_memwrt.at(o.first_member)[j]);
        ++g_feed_occ;
      }
      break;
    }
    // occurrence already finished (defensive): feed anything left
    for (unsigned j = 0; j < ml; ++j)
      FeedOneMember(e, g_memwrt.at(o.first_member)[j]);
    ++g_feed_occ;
  }
}

// Rep byte at `pos`, from the shipped memrep lane.  With NEF_KNOWNREP the
// coder does not code this byte at all: both sides know it from the side info
// and feed it as a known bit.
static void LoadKnownBytes() {
  if (!g_known_bytes.empty() || g_known_fp) return;
  const char* p = getenv("NEF_KNOWN_BYTES");
  if (!p) return;
  if (getenv("NEF_COMPACT_MASK")) {
    // Streaming: the repword bytes are read in order from a stdio buffer.
    g_known_fp = fopen(p, "rb");
    if (g_known_fp) setvbuf(g_known_fp, nullptr, _IOFBF, 1 << 16);
    return;
  }
  FILE* f = fopen(p, "rb");
  if (!f) return;
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  if (n > 0) {
    g_known_bytes.resize((size_t)n);
    if (fread(g_known_bytes.data(), 1, (size_t)n, f) != (size_t)n)
      g_known_bytes.clear();
  }
  fclose(f);
}

static unsigned char KnownRepByte(unsigned long long pos) {
  if (g_known_fp) {
    const int c = getc(g_known_fp);
    return c == EOF ? 0 : (unsigned char)c;   // same value as the loaded form past its end
  }
  if (!g_known_bytes.empty()) {
    if (g_known_bytes_i < g_known_bytes.size())
      return g_known_bytes[g_known_bytes_i++];
    return 0;
  }
  while (g_known_scan < g_occ.size() &&
         pos >= (unsigned long long)g_occ[g_known_scan].start + g_occ[g_known_scan].len)
    ++g_known_scan;
  if (g_known_scan < g_occ.size()) {
    const RepOcc& o = g_occ[g_known_scan];
    if (pos >= (unsigned long long)o.start) {
      const unsigned k = (unsigned)(pos - (unsigned long long)o.start);
      if (k < g_memrep.at_len(o.rep_lane)) return g_memrep.at(o.rep_lane)[k];
    }
  }
  return 0;
}

// Project the transformer's member-byte prediction onto the rep byte that is
// about to be coded.  Both bytes come from the side lanes, so encoder and
// decoder agree before the byte is coded.
static inline void SetRepProjection(unsigned long long pos) {
  rep_proj::active = false;
  rep_proj::member_byte = -1;
  rep_proj::rep_byte = -1;
  static const bool no_proj = getenv("NEF_NOPROJ") != nullptr;
  if (no_proj) return;
  while (g_proj_scan < g_occ.size() &&
         pos >= (unsigned long long)g_occ[g_proj_scan].start + g_occ[g_proj_scan].len)
    ++g_proj_scan;
  if (g_proj_scan >= g_occ.size()) return;
  const RepOcc& o = g_occ[g_proj_scan];
  if (pos < (unsigned long long)o.start) return;
  if (o.nmembers != 1) return;
  const unsigned k = (unsigned)(pos - (unsigned long long)o.start);
  const unsigned ml = g_memwrt.at_len(o.first_member);
  const unsigned rl = g_memrep.at_len(o.rep_lane);
  if (k >= ml || k >= rl) return;
  rep_proj::member_byte = g_memwrt.at(o.first_member)[k];
  rep_proj::rep_byte = g_memrep.at(o.rep_lane)[k];
  rep_proj::active = true;
}

#include "preprocess/dict_derive.h"
#include "huge_pages.h"
#include "vocab_frozen.h"
#include "console_progress.h"

#include "selfx_clean.h"

void WriteHeaderVocfix(unsigned long long length, bool dictionary_used,
    FILE* os) {
  for (int i = 4; i >= 0; --i) {
    char c = length >> (8*i);
    if (i == 4) {
      c &= 0x7F;
      if (dictionary_used) c |= 0x80;
      if (vocab_frozen::g_aux) c |= 0x40;
    }
    putc(c, os);
  }
}

void ReadHeaderVocfix(FILE* is, unsigned long long* length,
    bool* dictionary_used, std::vector<bool>* vocab) {
  *length = 0;
  for (int i = 0; i <= 4; ++i) {
    *length <<= 8;
    unsigned char c = getc(is);
    if (i == 0) {
      if (c&0x80) *dictionary_used = true;
      else *dictionary_used = false;
      c &= 0x7F;
      vocab_frozen::g_aux = (c & 0x40) != 0;
      c &= 0x3F;
    }
    *length += c;
  }
  vocab_frozen::FillVocab(vocab);
}

static inline bool AuthorBlockInert() {
  if (transformer::BlobForm()) return true;
  if (vocab_frozen::g_aux) return true;
  return false;
}

static inline bool MetablockInert() {
  if (getenv("NEF_NO_METABLOCK")) return true;
  if (transformer::BlobForm()) return true;
  if (vocab_frozen::g_aux) return true;
  return false;
}

static inline bool TimestampProgressInert() {
  if (transformer::BlobForm()) return true;
  if (vocab_frozen::g_aux) return true;
  return false;
}

// The known bytes b[0..n) of the model side, coder and decoder alike: every
// model observes their bits, none is coded.  One function for both
// directions, so the hooks below need no coder object.
__attribute__((noinline)) static void ObserveKnownBytes(Predictor* p, const unsigned char* b, int n) {
  invariants::g_injected_byte = 1;
  for (int k = 0; k < n; ++k)
    for (int bit = 7; bit >= 0; --bit) p->ObserveKnownBit((b[k] >> bit) & 1);
  invariants::g_injected_byte = 0;
}

__attribute__((noinline)) static void CensusBlockByte(Predictor* p, unsigned char c) {
  if (MetablockInert()) return;
  if (metablock::mk.TaByte()) {
    // slot 3 is the pseudo article: at its end mark the automaton takes it
    if (metablock::mk.TaSlot() == 4 && metablock::mk.TaSlotEndet()) {
      size_t n = 0;
      const unsigned char* q = metablock::mk.TaPuffer(4, &n);
      census_block::aut.Slot3(q, n);
    }
    return;
  }
  census_block::aut.Observe(c);
  const unsigned char* zb = nullptr;
  const int zn = census_block::aut.TakeBlock(&zb);
  if (!zn) return;
  // of the census injections the transformer sees only the computed text (TfSieht)
  const bool tf = census_block::aut.TfSieht();
  if (!tf) timestamp_skip::Beginn();
  if (tf) tf_author_prompt::Beginn(zn);
  {
    const int kn = census_block::aut.EndeNach(zn);
    tf_copy_end::g_nach = tf ? kn : 0;
  }
  ObserveKnownBytes(p, zb, zn);
  tf_copy_end::g_nach = 0;
  if (tf) tf_author_prompt::Ende();
  if (!tf) timestamp_skip::Ende();
  (void)tf;
}

__attribute__((noinline)) static void TextStartHead(Predictor* p, int slot) {
  static const char kKopf2[] = "neif\tpre authors\n";
  static const char kKopf3[] = "neif\tpre census\n";
  static const char kKopf1[] = "neif\tpre dictionary\n";
  const char* k = slot == 2 ? kKopf2 : (slot == 4 ? kKopf3 : (slot == 1 ? kKopf1 : ""));
  const int n = (int)strlen(k);
  if (!n) return;
  tf_author_prompt::Beginn(n);
  ObserveKnownBytes(p, (const unsigned char*)k, n);
  tf_author_prompt::Ende();
}

static_assert(54857 == 54857, "must equal DICT_WORDS");
namespace fxcmv1 { int DictNachladen(); }
__attribute__((noinline)) static void DictArticleSlotEnd() {
  size_t n = 0;
  const unsigned char* b = metablock::mk.TaPuffer(1, &n);
  dict_article::Schreiben(b, n);
  const int w = fxcmv1::DictNachladen();
  if (dict_article::wrt) {
    run_mode::gram.Init(NULL, dict_article::strom, 0);
    run_mode::gram.ZoneSperren();
  }
  computed_values::g_dict_da = true;
  (void)w;
}

namespace dict_runs {
constexpr bool kRegel = 1 == 1;
// fixed bounds, checked against ./.dict by the coder (E551)
constexpr unsigned kTxt = dict_codes::kLaufTxt, kWort = dict_codes::kLaufWort;
struct RunState {                      // static (.bss), lives for the run
  size_t gez;                         // bytes of b followed
  unsigned nt, nw, nc;                // letters in txt, words finished, letters of the current word
  int np;                             // bytes of an open code word
  bool hinter;                        // a run mark in front of the current word
  unsigned char pend[3];              // the open code word
  unsigned char cur[kWort];           // the current word decoded so far
  unsigned ab[54857 + 1];       // start of word r in txt
  unsigned char txt[kTxt];            // the decoded words back to back
};
static RunState z;
static const unsigned char* Text(unsigned r, size_t* l) {
  *l = (r + 1 < z.nw ? z.ab[r + 1] : z.nt) - z.ab[r];
  return z.txt + z.ab[r];
}
// the rank intervals [lo[q], hi[q]] of the code words that begin with pre[0..k)
static int Intervalle(const unsigned char* pre, int k, unsigned* lo, unsigned* hi) {
  const unsigned b0 = pre[0];
  if (k == 1) {
    if (b0 <= 0xCF) { lo[0] = hi[0] = b0 - 0x80; return 1; }
    lo[0] = 80 + (b0 - 0xD0) * 80; hi[0] = lo[0] + 79;
    if (b0 < 0xF0) return 1;
    lo[1] = 3920 + (b0 - 0xF0) * 2560; hi[1] = lo[1] + 2559;
    lo[2] = 44880 + (b0 - 0xF0) * 1280; hi[2] = lo[2] + 1279;
    return 3;
  }
  const unsigned b1 = pre[1];
  if (b1 <= 0xCF) { lo[0] = hi[0] = 80 + (b0 - 0xD0) * 80 + (b1 - 0x80); return 1; }
  lo[0] = b1 <= 0xEF ? 3920 + ((b0 - 0xF0) * 32 + (b1 - 0xD0)) * 80
                     : 44880 + ((b0 - 0xF0) * 16 + (b1 - 0xF0)) * 80;
  if (k == 2) { hi[0] = lo[0] + 79; return 1; }
  lo[0] += pre[2] - 0x80; hi[0] = lo[0];
  return 1;
}
static void Add(const unsigned char* t, size_t l) {   // to the current word
  if (l > kWort - z.nc) l = kWort - z.nc;
  memcpy(z.cur + z.nc, t, l);
  z.nc += (unsigned)l;
}
static void Folge(unsigned char c) {  // the state behind byte c
  if (c == 0x0B) return;
  if (z.np || c >= 0x80) {
    z.pend[z.np++] = c;
    const int L = z.pend[0] <= 0xCF ? 1 : z.np < 2 ? 0 : z.pend[1] <= 0xCF ? 2 : 3;
    if (L && z.np == L) {
      size_t k = 0;
      const long r = dict_codes::Rang(z.pend, (size_t)L, &k);
      if (r >= 0 && (size_t)r < z.nw) {
        size_t l = 0;
        const unsigned char* t = Text((unsigned)r, &l);
        Add(t, l);
      }
      z.np = 0;
    }
    return;
  }
  if (c == 0x0A) {
    if (!z.nc) {
      z.hinter = true;
    } else if (z.nw <= 54857) {   // the current word is finished
      z.ab[z.nw++] = z.nt;
      const unsigned lc = z.nc < kTxt - z.nt ? z.nc : kTxt - z.nt;
      memcpy(z.txt + z.nt, z.cur, lc);
      z.nt += lc;
      z.nc = 0;
      z.hinter = false;
    }
    return;
  }
  Add(&c, 1);
}
// some code word beginning with pre[0..k) names a rank < i; with genau (exact)
// (inside an open code word, k >= 2: at most 80 ranks) one of them names a
// word T that keeps the order, S[0..ls) the rest of the previous word (equal
// so far): behind a mark T < S, in a run T >= S or T a proper prefix of S
static bool CodeOk(const unsigned char* pre, int k, unsigned long long i, bool genau,
                   const unsigned char* S, size_t ls) {
  unsigned lo[3], hi[3];
  const int n = Intervalle(pre, k, lo, hi);
  for (int q = 0; q < n; ++q) {
    if (lo[q] >= i) continue;
    if (!genau) return true;
    const unsigned e = hi[q] < i - 1 ? hi[q] : (unsigned)(i - 1);
    for (unsigned r = lo[q]; r <= e; ++r) {
      size_t lt = 0;
      const unsigned char* t = Text(r, &lt);
      const int c = memcmp(t, S, lt < ls ? lt : ls);
      if (z.hinter ? (c < 0 || (!c && lt < ls)) : c >= 0) return true;
    }
  }
  return false;
}
__attribute__((noinline)) static int Menge(const unsigned char* b, size_t m, unsigned char* v, int* art) {
  if (m < z.gez) z.gez = z.nt = z.nw = z.nc = 0, z.np = 0, z.hinter = false;   // a new slot 1
  for (; z.gez < m; ++z.gez) Folge(b[z.gez]);
  int n = 0;
  *art = 3;
  if (m && b[m - 1] == 0x0B) {
    v[n++] = 0x0B;
    return n;
  }
  const unsigned long long i = z.nw;             // index of the current word
  const bool regel = kRegel && i > dict_codes::kLaufAb;
  size_t lp = 0;
  const unsigned char* p = i ? Text((unsigned)(i - 1), &lp) : nullptr;
  const size_t k = z.nc;
  const bool eq = regel && k <= lp && (!k || !memcmp(z.cur, p, k));
  int lo = 0x61, hi = 0x7A, clo = 0x80, chi = 0xFF;
  bool lf = false, ende = false, genau = false;
  if (z.np) {
    lo = 1, hi = 0;                              // inside a code word: no letter
    chi = (z.np == 1 && z.pend[0] >= 0xF0) ? 0xFF : 0xCF;
    if (eq) genau = true, *art = 4;
  } else if (!m) {
  } else if (!k && b[m - 1] == 0x0A) {           // the start of a word
    if (z.hinter) {
      if (regel) hi = lp > 1 ? p[0] : p[0] - 1, *art = 4;
    } else {
      ende = true;
      lf = i > dict_codes::kLaufAb;           // a run mark
      if (regel) lo = p[0], *art = 4;
    }
  } else {
    // inside a word: no code word (the prefix rule); the line feed only
    // behind a letter
    clo = 1, chi = 0;
    lf = b[m - 1] < 0x80;
    if (eq && !z.hinter) {
      lf = false, *art = 4;
      if (k < lp) lo = p[k];
    } else if (eq && k < lp) {
      hi = k + 1 < lp ? p[k] : p[k] - 1, *art = 4;
    }
  }
  if (lf) v[n++] = 0x0A;
  if (ende) v[n++] = 0x0B;
  for (int c = lo; c <= hi; ++c) v[n++] = (unsigned char)c;
  unsigned char pre[3] = {z.pend[0], z.pend[1], 0};
  for (int c = clo; c <= chi; ++c) {
    pre[z.np] = (unsigned char)c;
    if (kRegel && !CodeOk(pre, z.np + 1, i, genau, p + k, lp - k)) continue;
    v[n++] = (unsigned char)c;
  }
  return n;
}
}  // namespace dict_runs
__attribute__((noinline)) static bool DictArticleSep() {
  unsigned char v[156];
  int n = 0;
  if (metablock::mk.TaNaechsterSlot() == 1) {
    n = dict_runs::Menge(nullptr, 0, v, &metablock::zw::art);
  } else if (metablock::mk.TaByte() && metablock::mk.TaSlot() == 1 &&
             !metablock::mk.TaSlotEndet()) {
    size_t m = 0;
    const unsigned char* b = metablock::mk.TaPuffer(1, &m);
    n = dict_runs::Menge(b, m, v, &metablock::zw::art);
  } else {
    return false;
  }
  return metablock::zw::Setze(v, n);
}

__attribute__((noinline)) static void TextStartByte(Predictor* p) {
  if (MetablockInert()) return;
  metablock::zw::an = false;
  if (!metablock::mk.Endet() && !metablock::mk.TaByte()) return;
  {
    bool jetzt = metablock::mk.TaSlotEndet() && metablock::mk.TaSlot() == 1;
    if (jetzt) DictArticleSlotEnd();
    if (jetzt) p->PpmdWaermen();
  }
  if (metablock::mk.TaSlotEndet() && metablock::mk.TaSlot() == 2) {
    p->WordlblBlockEnde();
  }
  const int s = metablock::mk.TaNaechsterSlot();
  if (s) TextStartHead(p, s);
  const int j = metablock::mk.TaZeileFolgt();
  if (j >= 0) {
    const unsigned char* q = nullptr;
    const int n = metablock::mk.TaOkb(j, &q);
    // the transformer gets the context as well - an author
    // prompt block like the slot head (fed, not predicted, masked in the dump)
    if (n) tf_author_prompt::Beginn(n);
    ObserveKnownBytes(p, q, n);
    if (n) tf_author_prompt::Ende();
  }
  // stage 2: a byte of a repetition line follows - its known bits
  metablock::zw::an = metablock::mk.TaZwSetze();
  if (!metablock::zw::an) metablock::zw::an = DictArticleSep();   // slot 1
  if (metablock::mk.TaFertig()) {
    // the transform grammar holds from the first byte of page 0 on (the slots
    // carry text outside it: the dictionary in plain text, the census texts)
    run_mode::gram.ZoneOeffnen(metablock::mk.Pos());
    p->MetalrBlockEnde();
  }
  (void)p;
}

ENC_ONLY static void TextStartSepEnc(Encoder& e, unsigned int c, unsigned long long pos) {
  unsigned int ctx = 1;
  const int a = metablock::zw::art;
  for (int j = 7; j >= 0; --j) {
    const int bit = (int)((c >> j) & 1u);
    const int f = metablock::zw::line_buf[ctx & 255u];
    if (f < 0) {
      e.Encode(bit);
    } else {
      if (f != bit) {
        msg_stop(542);
        exit(3);
      }
      e.ObserveKnownBit(bit);
    }
    ctx += ctx + (unsigned int)bit;
  }
}
__attribute__((noinline)) static int TextStartSepDec(Decoder& d) {
  int byte = 1;
  while (byte < 256) {
    const int f = metablock::zw::line_buf[byte];
    int bit;
    if (f < 0) {
      bit = d.Decode();
    } else {
      bit = f;
      d.ObserveKnownBit(bit);
    }
    byte += byte + bit;
  }
  return byte;
}

// After every coded (Compress) or decoded (Decompress) stream byte c: the
// units and automata that read the stream, and the bytes they inject.  ONE
// function for both directions, so coder and decoder run the same code in
// the same order; noinline keeps it out of the two byte loops.
__attribute__((noinline)) static void AfterStreamByte(Predictor* p, unsigned char c) {
  if (!MetablockInert()) {
    metablock::mk.Byte(c);
    if (metablock::mk.MetaEndet()) {
      ppmd_meta::block_fertig = true;
    }
    if (metablock::mk.Endet()) {
      p->WordlblBlockEnde();
    }
  }
  // The byte is fully coded, so it is fixed on both sides.  If it closed a
  // title span, the alias rows of this article are pushed through the
  // transformer here, and through no other model: observed, never coded.
  // Beginn/Ende (begin/end) bracket them for it.  Mirrored in Decompress().
  alias_context::aut.Observe(c);
  {
    const unsigned char* blk = nullptr;
    const int n = alias_context::aut.TakeBlock(&blk);
    if (n) alias_prompt::Beginn(n);
    if (n) alias_title_subst::Beginn(alias_context::aut.PraefixLen());
    for (int k = 0; k < n; ++k) p->ObserveTfOnlyByte(blk[k]);
    alias_prompt::Ende();
    alias_title_subst::Ende();
  }
  if (!AuthorBlockInert()) author_block::aut.Observe(c);
  {
    const unsigned char* ab = nullptr;
    const int an = author_block::aut.TakeBlock(&ab);
    // The transformer must classify these bytes as a PROMPT block (feed 1
    // / predict 0), exactly as the alias prompt form does - mirrored, or
    // the archive is unreadable.
    if (an) tf_author_prompt::Beginn(an);
    ObserveKnownBytes(p, ab, an);
    tf_author_prompt::Ende();
  }
  CensusBlockByte(p, c);
  if (census_block::aut.ZeileEndet() && !metablock::mk.TaByte()) {
    p->MetalrBlockEnde();
    ppmd_meta::zeile_fertig = true;
  }
  if (!TimestampProgressInert()) {
    ts_progress::aut.Observe(c);
    const unsigned char* tb = nullptr;
    const int tn = ts_progress::aut.TakeBlock(&tb);
    if (tn) timestamp_skip::Beginn();
    ObserveKnownBytes(p, tb, tn);
    timestamp_skip::Ende();
  }
  TextStartByte(p);
  (void)p; (void)c;
}

void Compress(unsigned long long input_bytes, FILE* is,
    FILE* os, unsigned long long* output_bytes, Predictor* p) {
  Encoder e(os, p);
  LoadBundle(false);
  LoadRepMask();
  LoadMemwrt();
  LoadMemproj();
  LoadMemrep();
  LoadMemgrp();
  g_knownrep = getenv("NEF_KNOWNREP") != nullptr
      || getenv("NEF_KNOWN_BYTES") != nullptr
      || getenv("NEF_ALIGNED_MASK") != nullptr
      || getenv("NEF_COMPACT_MASK") != nullptr;
  LoadKnownBytes();
  if (getenv("NEF_ALIGNED_MASK") || getenv("NEF_COMPACT_MASK")) { g_occ.clear(); g_occ_built = true; }
  else BuildOccurrences();
  g_occ_i = 0;
  g_proj_scan = 0;
  g_feed_occ = 0;
  if (g_knownrep) g_feed_occ = g_occ.size();
  g_mask_i = 0;
  g_nogate = getenv("NEF_NOGATE") != nullptr;
  g_known_scan = 0;
  rep_gate::prompt_feed = getenv("NEF_OLD_FEED") == nullptr;
  g_wordfeed = getenv("NEF_WORDFEED") != nullptr
      || (g_bundle_loaded && getenv("NEF_NOWORDFEED") == nullptr);
  g_feedmax = getenv("NEF_FEEDMAX") ? (size_t)strtoull(getenv("NEF_FEEDMAX"), nullptr, 10) : 0;
  rep_gate::slang_active =
      getenv("NEF_REPMASK") != nullptr || getenv("NEF_REPMASK_RUNS") != nullptr
      || g_bundle_loaded || getenv("NEF_WORDFEED") != nullptr;
  if (rep_gate::slang_active && g_occ.empty())
    fprintf(stderr, "SLANG warning: no NEF_MEMREP; using the legacy feed\n");

  unsigned long long percent =
      1 + (input_bytes / (unsigned long long)progress_steps);
  unsigned long long prog_left = 1;
  ClearOutput();
  // the read block (BSS, one coder at a time per process)
  static char buffer[(size_t)io_buffer_kb * 1024];
  const size_t buffer_size = sizeof buffer;
  unsigned long long pos = 0;
  int sem_pb = 0;   // the previous stream byte (0 before the first)
  while (pos < input_bytes) {
    const size_t chunk = static_cast<size_t>(
        std::min<unsigned long long>(buffer_size, input_bytes - pos));
    const size_t got = fread(buffer, 1, chunk, is);
    if (got == 0) break;
    for (size_t i = 0; i < got; ++i) {
      unsigned char c = static_cast<unsigned char>(buffer[i]);
      const bool now_rep = RepPeek(pos);
      rep_gate::masked = !g_nogate && now_rep && !g_knownrep;
      slang_ctx::rep = now_rep;
      slang_ctx::active = !g_rep_mask.empty() || rep_gate::slang_active;
      g_suppress_words = g_wordfeed && now_rep;
      const bool nxt_rep = RepPeek(pos + 1);
      if (!g_occ.empty()) {
        SetRepProjection(pos);
      } else if (nxt_rep && !rep_proj::active) {
        unsigned char pm = 0, pr = 0;
        if (NextProj(pm, pr)) {
          rep_proj::member_byte = pm;
          rep_proj::rep_byte = pr;
          rep_proj::active = true;
        }
      } else if (!nxt_rep) {
        rep_proj::active = false;
      }
      p->SemByteStart(sem_pb);
      sem_pb = c;
      if (g_knownrep && now_rep) {
        for (int j = 7; j >= 0; --j) e.ObserveKnownBit((c >> j) & 1);
        if (run_mode::gram.ByteActive(pos)) run_mode::gram.NextByte(c);
        AfterStreamByte(p, c);
        ++pos;
        continue;
      }
      const int zw = p->Tf1ZwangByte();
      if (zw >= 0) {
        for (int j = 7; j >= 0; --j) e.ObserveKnownBit((zw >> j) & 1);
        if (run_mode::gram.ByteActive(pos)) run_mode::gram.NextByte((unsigned int)zw);
      } else
      if (metablock::zw::an) TextStartSepEnc(e, c, pos);
      else
      if (run_mode::gram.ByteActive(pos)) {
        unsigned int ctx = 1;
        for (int j = 7; j >= 0; --j) {
          const int bit = (c >> j) & 1;
          const int f = run_mode::gram.Forced(ctx);
          if (f < 0) {
            run_mode::gram.CountFree(ctx);
            e.Encode(bit);
          } else {
            run_mode::gram.CountKnown(ctx);
            if (f != bit) run_mode::gram.Violation(pos, ctx, f, bit);
            e.ObserveKnownBit(bit);
          }
          ctx += ctx + bit;
        }
        run_mode::gram.NextByte(c);
      } else
      {
      for (int j = 7; j >= 0; --j) {
        e.Encode((c>>j)&1);
      }
      }
      AfterStreamByte(p, c);   // the readers of the stream, mirrored in Decompress()
      if (--prog_left == 0) {
        prog_left = percent;
        double frac = 100.0 * pos / input_bytes;

        HUGEPAGE_TICK(pos);
        console_progress::Tick(pos, input_bytes);
        console_progress::Telem(pos, input_bytes,
            (unsigned long long)e.OutputSize());
      }
      static const bool no_incfeed = getenv("NEF_NOINCFEED") != nullptr;
      if (!g_knownrep && !g_occ.empty() && !no_incfeed) SlangFeedStep(e, pos);
      ++pos;
      if (!g_knownrep && !g_occ.empty() && no_incfeed) FeedOccurrencesEndingAt(e, pos);
      else if (!g_knownrep && g_occ.empty()) FeedMemberAfterRep(e, pos);
    }
  }
  if (!g_occ.empty() && g_feed_occ != g_occ.size())
    LangFatal("compress: not all replacement occurrences were consumed");
  e.Flush();
  run_mode::gram.Report("compress");
  if (!MetablockInert()) {
    metablock::mk.Report("compress");
    census_block::aut.Report("compress");
    metablock::mk.ByteWacht("compress", pos);
  }
  redirect_table::tab.Schluss();
  alias_table::tab.Schluss();
  alias_context::aut.Finish();
  alias_context::aut.Report("compress");
  if (!AuthorBlockInert()) {
    author_block::aut.Finish();
    author_block::aut.Report("compress");
  }
  if (!TimestampProgressInert()) {
    ts_progress::aut.Finish();
    ts_progress::aut.Report("compress");
  }
  *output_bytes = ftell(os);
}

void Decompress(unsigned long long output_length, FILE* is,
                FILE* os, Predictor* p) {
  Decoder d(is, p);
  LoadBundle(true);
  LoadRepMask();
  LoadMemwrt();
  LoadMemproj();
  LoadMemrep();
  LoadMemgrp();
  g_knownrep = getenv("NEF_KNOWNREP") != nullptr
      || getenv("NEF_KNOWN_BYTES") != nullptr
      || getenv("NEF_ALIGNED_MASK") != nullptr
      || getenv("NEF_COMPACT_MASK") != nullptr;
  if (getenv("NEF_BITDUMP")) bitdump::open_path(getenv("NEF_BITDUMP"));
  LoadKnownBytes();
  if (getenv("NEF_ALIGNED_MASK") || getenv("NEF_COMPACT_MASK")) { g_occ.clear(); g_occ_built = true; }
  else BuildOccurrences();
  g_occ_i = 0;
  g_proj_scan = 0;
  g_feed_occ = 0;
  if (g_knownrep) g_feed_occ = g_occ.size();
  g_mask_i = 0;
  g_nogate = getenv("NEF_NOGATE") != nullptr;
  g_known_scan = 0;
  rep_gate::prompt_feed = getenv("NEF_OLD_FEED") == nullptr;
  g_wordfeed = getenv("NEF_WORDFEED") != nullptr
      || (g_bundle_loaded && getenv("NEF_NOWORDFEED") == nullptr);
  g_feedmax = getenv("NEF_FEEDMAX") ? (size_t)strtoull(getenv("NEF_FEEDMAX"), nullptr, 10) : 0;
  rep_gate::slang_active =
      getenv("NEF_REPMASK") != nullptr || getenv("NEF_REPMASK_RUNS") != nullptr
      || g_bundle_loaded || getenv("NEF_WORDFEED") != nullptr;
  if (rep_gate::slang_active && g_occ.empty())
    fprintf(stderr, "SLANG warning: no NEF_MEMREP; using the legacy feed\n");
  unsigned long long percent = 1 + (output_length / 10000);
  unsigned long long prog_left = 1;
  ClearOutput();
  int sem_pb = 0;   // the previous stream byte (0 before the first)
  for(unsigned long long pos = 0; pos < output_length; ++pos) {
    const bool now_rep = RepPeek(pos);
    rep_gate::masked = !g_nogate && now_rep && !g_knownrep;
    slang_ctx::rep = now_rep;
    slang_ctx::active = !g_rep_mask.empty() || rep_gate::slang_active;
    g_suppress_words = g_wordfeed && now_rep;
    const bool nxt_rep = RepPeek(pos + 1);
    if (!g_occ.empty()) {
      SetRepProjection(pos);
    } else if (nxt_rep && !rep_proj::active) {
      unsigned char pm = 0, pr = 0;
      if (NextProj(pm, pr)) {
        rep_proj::member_byte = pm;
        rep_proj::rep_byte = pr;
        rep_proj::active = true;
      }
    } else if (!nxt_rep) {
      rep_proj::active = false;
    }
    int byte = 1;
    if (g_knownrep && now_rep) {
      p->SemByteStart(sem_pb);
      byte = (int)KnownRepByte(pos);
      bitdump::want = (bitdump::fp != nullptr);
      for (int j = 7; j >= 0; --j) d.ObserveKnownBit((byte >> j) & 1);
      bitdump::want = false;
      if (run_mode::gram.ByteActive(pos)) run_mode::gram.NextByte((unsigned int)byte & 255);
      putc(byte, os);
      sem_pb = byte & 255;
      AfterStreamByte(p, (unsigned char)(byte & 255));
      continue;
    }
    p->SemByteStart(sem_pb);
    const int zw = p->Tf1ZwangByte();
    if (zw >= 0) {
      for (int j = 7; j >= 0; --j) d.ObserveKnownBit((zw >> j) & 1);
      byte = 256 + zw;
      if (run_mode::gram.ByteActive(pos)) run_mode::gram.NextByte((unsigned int)zw);
    } else
    if (metablock::zw::an) byte = TextStartSepDec(d);
    else
    if (run_mode::gram.ByteActive(pos)) {
      while (byte < 256) {
        const int f = run_mode::gram.Forced((unsigned int)byte);
        int bit;
        if (f < 0) {
          run_mode::gram.CountFree((unsigned int)byte);
          bit = d.Decode();
        } else {
          run_mode::gram.CountKnown((unsigned int)byte);
          bit = f;
          d.ObserveKnownBit(bit);
        }
        byte += byte + bit;
      }
      run_mode::gram.NextByte((unsigned int)byte & 255);
    } else
    {
    while (byte < 256) {
      byte += byte + d.Decode();
    }
    }
    putc(byte, os);
    sem_pb = byte & 255;   // the stream byte for the next SemByteStart, as in Compress()
    AfterStreamByte(p, (unsigned char)(byte & 255));   // as in Compress()
    if (--prog_left == 0) {
      prog_left = percent;
      double frac = 100.0 * pos / output_length;
      HUGEPAGE_TICK(pos);
      console_progress::Tick(pos, output_length);
      console_progress::Telem(pos, output_length,
          (unsigned long long)ftell(os));
    }
    static const bool no_incfeed_d = getenv("NEF_NOINCFEED") != nullptr;
    if (!g_knownrep && !g_occ.empty() && !no_incfeed_d) SlangFeedStep(d, pos);
    else if (!g_knownrep && !g_occ.empty()) FeedOccurrencesEndingAt(d, pos + 1);
    else if (!g_knownrep) FeedMemberAfterRep(d, pos + 1);
  }
  if (!g_occ.empty() && g_feed_occ != g_occ.size())
    LangFatal("decompress: not all replacement occurrences were consumed");
  run_mode::gram.Report("decompress");
  if (!MetablockInert()) {
    metablock::mk.Report("decompress");
    census_block::aut.Report("decompress");
    metablock::mk.ByteWacht("decompress", output_length);
  }
  redirect_table::tab.Schluss();
  alias_table::tab.Schluss();
  alias_context::aut.Finish();
  alias_context::aut.Report("decompress");
  if (!AuthorBlockInert()) {
    author_block::aut.Finish();
    author_block::aut.Report("decompress");
  }
  if (!TimestampProgressInert()) {
    ts_progress::aut.Finish();
    ts_progress::aut.Report("decompress");
  }
}

bool Store(const std::string& input_path, const std::string& temp_path,
    const std::string& output_path, FILE* dictionary,
    unsigned long long* input_bytes, unsigned long long* output_bytes) {
  FILE* data_in = fopen(input_path.c_str(), "rb");
  if (!data_in) return false;
  FILE* data_out = fopen(output_path.c_str(), "wb");
  if (!data_out) return false;
  fseek(data_in, 0L, SEEK_END);
  *input_bytes = ftell(data_in);
  fseek(data_in, 0L, SEEK_SET);
  WriteStorageHeader(data_out, dictionary != NULL);
  preprocessor::Encode(data_in, data_out, *input_bytes, dictionary);
  fseek(data_out, 0L, SEEK_END);
  *output_bytes = ftell(data_out);
  fclose(data_in);
  fclose(data_out);
  return true;
}

// With NEF_KNOWN_BYTES the coder does not code the mask positions; both sides
// take the bytes from this file instead.  Write it from the same final stream
// the coder will read, so encoder and decoder are exact by construction.  The
// mask blob of NEF_META is body-relative; `shift` is the body offset in the
// final stream.
static void WriteKnownBytes(const std::string& temp_path,
                            unsigned long long shift) {
  if (getenv("NEF_ALIGNED_MASK")) return;
  const char* outp = getenv("NEF_KNOWN_BYTES");
  const char* metap = getenv("NEF_META");
  if (!outp || !metap) return;
  FILE* mf = fopen(metap, "rb");
  if (!mf) return;
  char magic[4];
  if (fread(magic, 1, 4, mf) != 4 || memcmp(magic, "SLNM", 4) != 0) { fclose(mf); return; }
  unsigned long long L[6];
  for (int i = 0; i < 6; ++i) if (!ReadU64(mf, &L[i])) { fclose(mf); return; }
  std::vector<unsigned char> mask((size_t)L[0]);
  if (!mask.empty() && fread(mask.data(), 1, mask.size(), mf) != mask.size()) mask.clear();
  fclose(mf);
  if (mask.empty()) return;
  FILE* sf = fopen(temp_path.c_str(), "rb");
  if (!sf) return;
  FILE* of = fopen(outp, "wb");
  if (!of) { fclose(sf); return; }
  for (size_t i = 0; i < mask.size(); ++i) {
    if (!mask[i]) continue;
    const unsigned long long off = shift + (unsigned long long)i;
    if (fseeko(sf, (off_t)off, SEEK_SET) != 0) break;
    const int c = fgetc(sf);
    if (c == EOF) break;
    putc(c, of);
  }
  fclose(of);
  fclose(sf);
}

bool RunCompression(bool enable_preprocess, const std::string& input_path,
    const std::string& temp_path, const std::string& output_path,
    FILE* dictionary, unsigned long long* input_bytes,
    unsigned long long* output_bytes,
    const char* post_wrt_side_path = nullptr) {
  // In internal-align mode the known lane is produced from the final stream by
  // the aligner below; do not let the legacy builder overwrite it here.
  if (getenv("NEF_SLANG_INTERNAL_ALIGN") && !getenv("NEF_ALIGNED_MASK"))
    unsetenv("NEF_KNOWN_BYTES");
  FILE* data_in = fopen(input_path.c_str(), "rb");
  if (!data_in) return false;
  FILE* temp_out = fopen(temp_path.c_str(), "wb");
  if (!temp_out) return false;

  fseek(data_in, 0L, SEEK_END);
  *input_bytes = ftell(data_in);
  fseek(data_in, 0L, SEEK_SET);

  if (enable_preprocess) {
    preprocessor::Encode(data_in, temp_out, *input_bytes, dictionary);
  } else {
    preprocessor::NoPreprocess(data_in, temp_out, *input_bytes);
  }
  fclose(data_in);
  fseek(temp_out, 0L, SEEK_END);
  const unsigned long long wrt_bytes = (unsigned long long)ftell(temp_out);
  fclose(temp_out);

  if (census_block_active && !census_block::Einfuegen(temp_path, ".censblock", dictionary)) {
    msg_note(407);
    return false;
  }
  if (!metablock_form::Pack(temp_path)) {
    msg_note(171);
    return false;
  }

  if (!ip_pack::Pack(temp_path)) {
    msg_note(172);
    return false;
  }
  if (!MetablockInert() && !dict_article::SlotDatei()) {
    msg_note(547);
    return false;
  }
  if (!MetablockInert() && !rule_stages::DateiEnc(temp_path)) {
    msg_note(553);
    return false;
  }
  if (!text_start::Pack(temp_path, !MetablockInert(), !enable_preprocess)) {
    msg_note(536);
    return false;
  }
  {
    FILE* ff = fopen(temp_path.c_str(), "rb");
    if (ff) {
      fseek(ff, 0L, SEEK_END);
      const unsigned long long final_bytes = (unsigned long long)ftell(ff);
      fclose(ff);
      if (final_bytes >= wrt_bytes) {
        char buf[32];
        snprintf(buf, sizeof buf, "%llu", final_bytes - wrt_bytes);
        const unsigned long long shift = final_bytes - wrt_bytes;
        setenv("NEF_SIDE_SHIFT", buf, 1);
        if (const char* sf = getenv("NEF_SIDE_SHIFT_FILE")) {
          FILE* fs = fopen(sf, "wb");
          if (fs) { fputs(buf, fs); fclose(fs); }
        }
        WriteKnownBytes(temp_path, shift);
        if (const char* df = getenv("NEF_DUMP_ENC_FINAL")) {
          FILE* a = fopen(temp_path.c_str(), "rb");
          FILE* b = fopen(df, "wb");
          if (a && b) { int ch; while ((ch = fgetc(a)) != EOF) putc(ch, b); }
          if (a) fclose(a); if (b) fclose(b);
        }
      }
    }
  }

  // SLANG_FINAL: transform the FINAL pre-coder stream (after census/metablock/
  // ip_pack/text_start).  The side lanes therefore index the same bytes the
  // coder sees; no pre/post-pack offset correction is needed.
  if (getenv("SLANG_FINAL")) {
    const char* tenv = getenv("SLANG_TRANSFORM");
    const std::string tool = tenv ? tenv
        : std::string("/home/girivar029/Downloads/NEIF_SLANG_BUNDLE/slang-transform/slang_transform");
    const std::string tdir = tool.substr(0, tool.rfind('/'));
    const char* denv = getenv("SLANG_DICT");
    const std::string dic = denv ? denv : tdir + "/english.dic";
    const char* penv = getenv("SLANG_PACK");
    const std::string pack = penv ? penv : tdir + "/pack_meta.py";
    unsigned long long tstart = 0;
    if (const char* ts = getenv("SLANG_TEXT_START"))
      tstart = strtoull(ts, nullptr, 10);
    else
      tstart = SlangTextStart(temp_path.c_str());
    const std::string tsarg = tstart ? "TEXT_START=" + std::to_string(tstart) + " " : "";
    const std::string xf = "env WRITE_META=1 WRITE_ART=1 ARTREM=1 ANCHOR=1 ALLTOK=1 "
        + tsarg
        + "NEF_WRT=slang_encT.bin NEF_MASK=slang_emask.bin "
          "NEF_MEMWRT=slang_memwrt.bin NEF_MEMREP=slang_memrep.bin "
          "NEF_MEMPROJ=slang_memproj.bin NEF_MEMGRP=slang_memgrp.bin "
          "NEF_DUMP_ART=slang_occ.bin NEF_DUMP_IDS=slang_ids.bin "
        + tool + " " + temp_path + " " + dic + " " + SlangParams() + " > slang_final.log 2>&1";
    if (system(xf.c_str()) != 0) { msg_note(406); return false; }
    const std::string maskruns = tdir + "/maskruns";
    if (false && fopen(maskruns.c_str(), "rb") != nullptr) {
      if (system((maskruns + " slang_emask.bin slang_mask_runs.bin > /dev/null 2>&1").c_str()) != 0)
        return false;
      if (system(": > slang_empty.bin") != 0) return false;
      if (system(("python3 " + pack + " slang_empty.bin slang_memwrt.bin slang_memrep.bin "
                  "slang_memproj.bin slang_memgrp.bin slang_meta.bin meta.slnm > /dev/null 2>&1").c_str()) != 0)
        return false;
      setenv("NEF_REPMASK_RUNS", "slang_mask_runs.bin", 1);
    } else {
      if (system(("python3 " + pack + " slang_emask.bin slang_memwrt.bin slang_memrep.bin "
                  "slang_memproj.bin slang_memgrp.bin slang_meta.bin meta.slnm > /dev/null 2>&1").c_str()) != 0)
        return false;
    }
    setenv("NEF_META", "meta.slnm", 1);
    setenv("NEF_WORDFEED", "1", 0);
    setenv("NEF_CONFIRM", "0", 0);
    setenv("NEF_NPAGES", "243425", 0);
    if (!getenv("NEF_NOKNOWNREP")) setenv("NEF_KNOWNREP", "1", 0);
    setenv("NEF_SIDE_SHIFT_FILE", ".side_shift", 0);
    setenv("NEF_KNOWN_BYTES", "slang_known.bin", 0);
    if (rename("rr_T.bin", temp_path.c_str()) != 0) return false;
  }

  // Internal aligned-mask derivation: the transform already produced
  // slang_encT.bin / slang_emask.bin / slang_memrep.bin; align them onto the
  // final pre-arithmetic stream (temp_path) exactly as the reference align2.
  if (getenv("NEF_SLANG_INTERNAL_ALIGN") && !getenv("SLANG_FINAL") &&
      !getenv("NEF_ALIGNED_MASK") && !getenv("NEF_COMPACT_MASK")) {
    // Derive the aligned mask as compact runs (no 477 MB byte-mask file) and
    // use the SAME side-info path the decoder uses: COMPACT_MASK + runs +
    // known + member lanes from env.  This is byte-identical in effect to the
    // reference byte-mask feed (same positions) and keeps the encode RAM low.
    if (!slang_align::DeriveMask(temp_path.c_str(), "slang_encT.bin",
                                 "slang_emask.bin", "slang_memrep.bin",
                                 "slang_aligned_runs.bin",
                                 "slang_aligned_known.bin")) {
      fprintf(stderr, "SLANG internal align failed\n");
      return false;
    }
    setenv("NEF_COMPACT_MASK", "1", 1);
    setenv("NEF_REPMASK_RUNS", "slang_aligned_runs.bin", 1);
    setenv("NEF_KNOWN_BYTES", "slang_aligned_known.bin", 1);
    setenv("NEF_KNOWNREP", "1", 0);
    setenv("NEF_WORDFEED", "1", 0);
    setenv("NEF_CONFIRM", "0", 0);
    // The coder model only consumes memproj at rep positions; memrep/memwrt/
    // memgrp are not used once g_occ is cleared (COMPACT_MASK).  Load only
    // memproj, exactly like the decoder, to keep the anonymous footprint small.
    setenv("NEF_MEMPROJ", "slang_memproj.bin", 0);
  }

  console_progress::PhaseEnd();   // "preprocessing" ends here

  FILE* temp_in = fopen(temp_path.c_str(), "rb");
  if (!temp_in) return false;

  FILE* data_out = fopen(output_path.c_str(), "wb");
  if (!data_out) return false;

  fseek(temp_in, 0L, SEEK_END);
  unsigned long long temp_bytes = ftell(temp_in);
  fseek(temp_in, 0L, SEEK_SET);

  std::vector<bool> vocab(256, false);
#if AUX_BUILD
  vocab_frozen::g_aux = true;
#endif
  vocab_frozen::FillVocab(&vocab);
  WriteHeaderVocfix(temp_bytes, dictionary != NULL, data_out);

  dict_article::strom = temp_bytes;
  dict_article::wrt = dictionary != NULL;
  if (!MetablockInert()) dict_article::Verbergen();
  Predictor p(vocab);
  HUGEPAGE_COLLAPSE("c-init");
  malloc_trim(0);
  console_progress::PhaseEnd();   // "pretraining ..." ends here
  Compress(temp_bytes, temp_in, data_out, output_bytes, &p);
  if (!MetablockInert()) dict_article::Pruefen();
  fclose(temp_in);
  fclose(data_out);
  remove(temp_path.c_str());
  return true;
}

static bool SlangRestorePending() {
  if (getenv("NEF_NO_SLANG_RESTORE")) return false;
  FILE* f = fopen("slang_tlen.bin", "rb");
  if (!f) return false;
  fclose(f);
  return true;
}

// Inverse SLANG step: the coder-level decode produced T + tail (intro/coda).
// Restore the T prefix with the shipped ids/occ lanes, keep the tail, and write
// the result back over the same file.  Gated by the presence of slang_tlen.bin;
// NEF_NO_SLANG_RESTORE disables it.
static bool SlangRestore(const std::string& path) {
  if (getenv("NEF_NO_SLANG_RESTORE")) return true;
  FILE* tf = fopen("slang_tlen.bin", "rb");
  if (!tf) return true;
  unsigned long long tlen = 0;
  if (fscanf(tf, "%llu", &tlen) != 1) { fclose(tf); return true; }
  fclose(tf);
  FILE* chk = fopen("slang_ids.bin", "rb");
  if (!chk) return true;
  fclose(chk);
  chk = fopen("slang_occ.bin", "rb");
  if (!chk) return true;
  fclose(chk);
  FILE* in = fopen(path.c_str(), "rb");
  if (!in) return false;
  fseek(in, 0L, SEEK_END);
  const unsigned long long n = (unsigned long long)ftell(in);
  fseek(in, 0L, SEEK_SET);
  std::vector<unsigned char> buf((size_t)n);
  if (!buf.empty() && fread(buf.data(), 1, buf.size(), in) != buf.size()) {
    fclose(in); return false;
  }
  fclose(in);
  if (tlen > n) return false;
  FILE* t = fopen("slang_T.bin", "wb");
  FILE* tail = fopen("slang_Ttail.bin", "wb");
  if (!t || !tail) { if (t) fclose(t); if (tail) fclose(tail); return false; }
  if (tlen && fwrite(buf.data(), 1, (size_t)tlen, t) != tlen) { fclose(t); fclose(tail); return false; }
  if (n > tlen && fwrite(buf.data() + tlen, 1, (size_t)(n - tlen), tail) != (size_t)(n - tlen)) { fclose(t); fclose(tail); return false; }
  fclose(t); fclose(tail);
  const char* rr = getenv("SLANG_RESTORE");
  std::string tool = rr ? rr : "slang_restore";
  if (system((tool + " slang_T.bin slang_Tbody.bin slang_ids.bin slang_occ.bin > /dev/null 2>&1").c_str()) != 0)
    return false;
  FILE* body = fopen("slang_Tbody.bin", "rb");
  FILE* out = fopen(path.c_str(), "wb");
  if (!body || !out) { if (body) fclose(body); if (out) fclose(out); return false; }
  int c;
  while ((c = fgetc(body)) != EOF) putc(c, out);
  fclose(body);
  FILE* tl2 = fopen("slang_Ttail.bin", "rb");
  if (tl2) { while ((c = fgetc(tl2)) != EOF) putc(c, out); fclose(tl2); }
  fclose(out);
  remove("slang_T.bin"); remove("slang_Tbody.bin"); remove("slang_Ttail.bin");
  return true;
}

bool RunDecompression(const std::string& input_path,
    const std::string& temp_path, const std::string& output_path,
    FILE* dictionary, unsigned long long* input_bytes,
    unsigned long long* output_bytes,
    const char* post_wrt_side_path = nullptr) {
  FILE* data_in = fopen(input_path.c_str(), "rb");
  if (!data_in) return false;

  fseek(data_in, 0L, SEEK_END);
  *input_bytes = ftell(data_in);
  fseek(data_in, 0L, SEEK_SET);
  std::vector<bool> vocab(256, false);
  bool dictionary_used;
  ReadHeaderVocfix(data_in, output_bytes, &dictionary_used, &vocab);
  if (!dictionary_used && dictionary != NULL) return false;

  {
    dict_article::strom = *output_bytes;
    dict_article::wrt = dictionary_used;
    if (!MetablockInert()) dict_article::Verbergen();
    Predictor p(vocab);
    HUGEPAGE_COLLAPSE("d-init");

    FILE* temp_out = fopen(temp_path.c_str(), "wb");
    if (!temp_out) return false;

    console_progress::PhaseEnd();   // "pretraining ..." ends here
    Decompress(*output_bytes, data_in, temp_out, &p);
    // the inverse transforms of the main run take some minutes
    if (dictionary_used) console_progress::Phase("postprocessing");
    p.FreeFxcmMemory();
    p.FreeFxcmRest();
    fclose(data_in);
    fclose(temp_out);
    if (const char* df = getenv("NEF_DUMP_DEC_FINAL")) {
      FILE* a = fopen(temp_path.c_str(), "rb");
      FILE* b = fopen(df, "wb");
      if (a && b) { int ch; while ((ch = fgetc(a)) != EOF) putc(ch, b); }
      if (a) fclose(a); if (b) fclose(b);
    }
  }
  malloc_trim(0);
  if (!text_start::Unpack(temp_path, !MetablockInert())) {
    msg_note(537);
    return false;
  }
  if (!MetablockInert()) {
    if (!dict_article::DateiAusSlot()) {
      msg_note(548);
      return false;
    }
    if (dict_article::wrt) {
      if (dictionary) fclose(dictionary);
      dictionary = fopen(".dict", "rb");
    }
  }
  if (!MetablockInert() && !rule_stages::DateiDec(temp_path)) {
    msg_note(554);
    return false;
  }

  if (!ip_pack::Unpack(temp_path)) {
    msg_note(173);
    return false;
  }

  if (!metablock_form::Unpack(temp_path)) {
    msg_note(174);
    return false;
  }
  if (census_block_active && !census_block::Entnehmen(temp_path, ".censblock", dictionary)) {
    msg_note(408);
    return false;
  }

  FILE* temp_in = fopen(temp_path.c_str(), "rb");
  if (!temp_in) return false;
  FILE* data_out = fopen(output_path.c_str(), "wb");
  if (!data_out) return false;

  preprocessor::Decode(temp_in, data_out, dictionary);
  if (!SlangRestorePending()) isbn_check::after_at.Put(-1, data_out);
  fseek(data_out, 0L, SEEK_END);
  *output_bytes = ftell(data_out);
  fclose(temp_in);
  fclose(data_out);
  remove(temp_path.c_str());
  return true;
}

namespace ppmd_page { extern int hilfs; }
int main(int argc, char** argv) {
  console_progress::Begin();
  // Helper invocations for the embedded dictionary-hint / article-order
  // blocks must never use SLANG side info.
  if (argc > 1 && argv[1] && argv[1][0] == '-' &&
      (argv[1][1] == 'D' || argv[1][1] == 'C')) {
    unsetenv("NEF_ALIGNED_MASK");
    unsetenv("NEF_KNOWN_BYTES");
    unsetenv("NEF_KNOWNREP");
    unsetenv("NEF_META");
    unsetenv("NEF_REPMASK");
    unsetenv("NEF_REPMASK_RUNS");
    unsetenv("NEF_WORDFEED");
  }
  if (argc == 1 && no_args::IsCompressor()) {
    argc = 4;
    argv = (char**)no_args::kArgVector.argv;
  }
#if !AUX_BUILD
  if (argc > 1 && argv[1][0] == '-' && (argv[1][1] | 0x20) == 'd')   // -d or -D
#else
  if (argc > 1 && argv[1][0] == '-' && (argv[1][1] == 'c' || argv[1][1] == 'd'
      || argv[1][1] == 'C' || argv[1][1] == 'D'))
#endif
    ppmd_page::hilfs = 1;
  mallopt(M_MMAP_THRESHOLD, 1 << 20);
  if (PredictorLayoutTagFast() != ((unsigned long long)sizeof(Predictor) * 4ULL + (unsigned long long)(1) * 2ULL + (unsigned long long)(0))) {
    msg_note(175)

;
    fflush(stderr);
    return -1;
  }
#if !AUX_BUILD
  // The release form takes -e (compress), -d (decompress; a fifth argument, a
  // dictionary path, is accepted and not read) and -D (an embedded block of
  // the self-extraction).  Builds without this restriction, the build helper
  // among them, also take -c/-n/-s/-x and -C.
  if ((argc != 1) && (argc < 4 || argc > 5 || strlen(argv[1]) != 2 || argv[1][0] != '-' ||
      (argv[1][1] != 'd' && argv[1][1] != 'e'
      && argv[1][1] != 'D' && argv[1][1] != 'c'
      ))) {
    return Help();
  }
#else
  if ((argc != 1) && (argc < 4 || argc > 5 || strlen(argv[1]) != 2 || argv[1][0] != '-' ||
      (argv[1][1] != 'c' && argv[1][1] != 'd' && argv[1][1] != 'x' && argv[1][1] != 's' &&
      argv[1][1] != 'n' && argv[1][1] != 'e'
      && argv[1][1] != 'C' && argv[1][1] != 'D'
      ))) {
    return Help();
  }
#endif
#if !AUX_BUILD
  if (argc > 1 && argv[1][1] == 'D') {
#else
  if (argc > 1 && (argv[1][1] == 'C' || argv[1][1] == 'D')) {
#endif
    // The embedded dictionary-hint / article-order blocks are decoded by a
    // helper invocation of this same binary.  They must not go through the
    // SLANG side-info path.
    unsetenv("NEF_ALIGNED_MASK");
    unsetenv("NEF_KNOWN_BYTES");
    unsetenv("NEF_KNOWNREP");
    unsetenv("NEF_META");
    unsetenv("NEF_REPMASK");
    unsetenv("NEF_REPMASK_RUNS");
    unsetenv("NEF_WORDFEED");
    transformer::SetBlobForm();
#if !AUX_BUILD
    argv[1][1] = 'd';
#else
    argv[1][1] = (argv[1][1] == 'C') ? 'c' : 'd';
#endif
  }
  srand((unsigned int)run_options::ParamI("seed", SEED));
  progress_steps = run_options::ParamI("progress_steps", 10000);
  if (progress_steps < 1) progress_steps = 10000;

#if !1 || AUX_BUILD
  clock_t start = clock();   // only for the end line of the build helper
#endif

  bool enable_preprocess = true;
  std::string input_path ;
  std::string output_path;
  FILE* dictionary = NULL;

  if (argc > 1)  {
#if !AUX_BUILD
    // the last two arguments; the dictionary of the archive travels as slot 1
    // of the stream.  A fifth argument (the -d test form) is used when given.
    input_path = argv[argc - 2];
    output_path = argv[argc - 1];
    if (argc == 5 && argv[1][1] == 'd') {
      dictionary = fopen(argv[2], "rb");
      if (!dictionary) return Help();
    }
#else
    input_path = argv[2];
    output_path = argv[3];
    if (argc == 5) {
      if (argv[1][1] == 'n') return Help();
      dictionary = fopen(argv[2], "rb");
      if (!dictionary) return Help();
      input_path = argv[3];
      output_path = argv[4];
    }
#endif
  }

  std::string temp_path = output_path + ".cmix.temp";
  const bool progress_encoding = argc > 1 && (argv[1][1] == 'c' || argv[1][1] == 'e');
  console_progress::Start(progress_encoding, output_path.c_str());

  // Offline check of the internal aligner: derive mask/known for an existing
  // final stream from the transform lanes in the current directory.
  if (const char* ap = getenv("NEF_ALIGN_SCAN")) {
    if (!slang_align::DeriveMask(ap, "slang_encT.bin", "slang_emask.bin",
                                 "slang_memrep.bin", "slang_aligned_runs.bin",
                                 "slang_aligned_known.bin"))
      return Help();
    return 0;
  }

  unsigned long long input_bytes = 0, output_bytes = 0;

  if (argc == 1) {
    //Decompress enwik9
    // unpack a) header b) cmix dictionary, c) new order of articles, d) actual cmix binary
    census_block_active = true;
    if (selfextract_decomp() != 0) {
      return Help();
    }

    // run compression
    input_path = ".ready4cmix_decomp";
    output_path = ".input_decomp" ;
    dictionary = fopen(".dict", "rb");
    isbn_check::after_at.an = true;

    if (!RunDecompression(input_path, temp_path, output_path, dictionary,
        &input_bytes, &output_bytes,
        nullptr
        )) {
      return Help();
    }

    if (!SlangRestore(".input_decomp")) {
      msg_note(256);
      return Help();
    }
    split4Decomp();

    // apply phda9 preprocessor
    phda9_resto();
    if (!census_block::Setze(".main_decomp_restored", ".censblock")) {
      msg_note(409);
      return Help();
    }
    if (!comment_form::Dekodiere(".main_decomp_restored")) {
      msg_note(484);
      return Help();
    }

    // change the order of articles in the input
    sort();

    if (!cmtidx_inplace<0>(".main_decomp_restored_sorted", ".cmtidx_resto")) {
      msg_note(176);
      return Help();
    }

    // merge all input parts after preprocessing; the census inverse transform
    // follows as the last step - mirror image of compression, where it ran first.
    {
      static const char* const teile[] = {".intro_decomp", ".main_decomp_restored_sorted",
                                          ".coda_decomp", nullptr};
      if (!cat(".census_resto", teile)) return Help();
    }
    if (!census_file<0>(".census_resto", "enwik9_uncompressed")) {
      msg_note(177);
      return Help();
    }
    remove(".census_resto");

    selfx_clean::AfterDecompress();

    goto print_end_message;
  }

#if 1   // -c/-C forms are kept so the workaround can be driven without the archive
  if (argv[1][1] == 'c') {
      if (argv[1][1] == 'c' && argc == 5) {
        if (!provide_dict_file(argv[2])) return Help();
        dictionary = fopen(".dict", "rb");
        if (!dictionary) return Help();
      }
    if (!RunCompression(enable_preprocess, input_path, temp_path, output_path,
        dictionary, &input_bytes, &output_bytes)) {
      return Help();
    }
  } else
#endif
  if (argv[1][1] == 'e') {
#define ENC_FAIL return Help()

    if (!getenv("NEF_SKIP_SELFEXTRACT")) {
      if (selfextract_comp() != 0) {
        ENC_FAIL;
      }
    }

    {
      console_progress::Phase("dictionary");
      bool derived = false;
      if (const char* df = getenv("NEF_DICT_FILE")) {
        derived = provide_dict_file(df);
      } else {
        derived = dict_derive::BuildDictFromInput(
            input_path.c_str(), ".hints", ".dict");
      }
      console_progress::PhaseEnd();
      if (!derived) {
        msg_note(178);
        ENC_FAIL;
      }
      remove(".hints");
      remove(".hints.comp");
    }

    console_progress::Phase("preprocessing");
    if (!census_file_enc(input_path.c_str(), ".census_prepr")) {
      msg_note(181);
      ENC_FAIL;
    }
    split4Comp(".census_prepr");
    remove(".census_prepr");
    if (!cmtidx_inplace_enc(".main", ".cmtidx_main")) {
      msg_note(182);
      ENC_FAIL;
    }

    // change the order of articles in the input
    if (!getenv("NEF_NO_REORDER")) {
      reorder();
    } else {
      static const char* const reorder_teile[] = {".main", nullptr};
      if (!cat(".main_reordered", reorder_teile)) ENC_FAIL;
    }
    if (!comment_form::Kodiere(".main_reordered")) {
      msg_note(483);
      ENC_FAIL;
    }
    if (!census_block::Zerlege(".main_reordered", ".censblock")) {
      msg_note(406);
      ENC_FAIL;
    }
    census_block_active = true;

    // apply phda9 preprocessor
    phda9_prepr();

    // SLANG step (post phda9): transform the preprocessed body, derive the
    // workaround side files, and point the coder at the transformed text.
    if (!getenv("NEF_NO_SLANG")) {
      const char* tenv = getenv("SLANG_TRANSFORM");
      const std::string tool = tenv ? tenv
          : std::string("/home/girivar029/Downloads/NEIF_SLANG_BUNDLE/slang-transform/slang_transform");
      const std::string tdir = tool.substr(0, tool.rfind('/'));
      const char* denv = getenv("SLANG_DICT");
      const std::string dic = denv ? denv : tdir + "/english.dic";
      const char* penv = getenv("SLANG_PACK");
      const std::string pack = penv ? penv : tdir + "/pack_meta.py";
      auto run = [](const std::string& c) {
        if (system(c.c_str()) != 0) { fprintf(stderr, "SLANG step failed: %s\n", c.c_str()); return false; }
        return true;
      };
      // Global-anchor mode only: this is the transform mode that produced the
      // reference payload.  The per-article anchor (ARTANCH) mode is gone.
      unsigned long long tstart = 0;
      if (const char* ts = getenv("SLANG_TEXT_START")) {
        tstart = strtoull(ts, nullptr, 10);
      } else {
        tstart = SlangTextStart(".main_phda9prepr");
      }
      const std::string tsarg = tstart
          ? "TEXT_START=" + std::to_string(tstart) + " " : "";
      const std::string xf = "env WRITE_META=1 WRITE_ART=1 ARTREM=1 ANCHOR=1 "
          "ALLTOK=1 " + tsarg +
          "NEF_WRT=slang_encT.bin NEF_MASK=slang_emask.bin "
          "NEF_MEMWRT=slang_memwrt.bin NEF_MEMREP=slang_memrep.bin "
          "NEF_MEMPROJ=slang_memproj.bin NEF_MEMGRP=slang_memgrp.bin "
          "NEF_DUMP_ART=slang_occ.bin NEF_DUMP_IDS=slang_ids.bin " +
          tool + " .main_phda9prepr " + dic + " " + SlangParams() + " > slang.log 2>&1";
      if (!run(xf)) ENC_FAIL;
      {
        FILE* rf = fopen("rr_T.bin", "rb");
        if (rf) {
          fseek(rf, 0L, SEEK_END);
          const unsigned long long tl = (unsigned long long)ftell(rf);
          fclose(rf);
          FILE* wf = fopen("slang_tlen.bin", "wb");
          if (wf) { fprintf(wf, "%llu", tl); fclose(wf); }
        }
      }
      // Default: the aligned mask is derived internally (compact runs) and
      // the member lanes are fed from files, exactly like the decoder.  No
      // 597/123 MB bundle is built.  If an external aligned mask was supplied,
      // keep the legacy bundle path for compatibility.
      const bool internal_align = getenv("NEF_ALIGNED_MASK") == nullptr
          && getenv("NEF_COMPACT_MASK") == nullptr;
      if (internal_align) {
        setenv("NEF_SLANG_INTERNAL_ALIGN", "1", 1);
      } else {
        if (!run(": > slang_empty_mask.bin")) ENC_FAIL;
        if (!run("python3 " + pack + " slang_empty_mask.bin slang_memwrt.bin slang_memrep.bin "
                 "slang_memproj.bin slang_memgrp.bin slang_meta.bin meta.slnm > /dev/null 2>&1")) ENC_FAIL;
        setenv("NEF_META", "meta.slnm", 1);
      }
      setenv("NEF_WORDFEED", "1", 0);
      setenv("NEF_CONFIRM", "0", 0);
      setenv("NEF_NPAGES", "243425", 0);
      if (!getenv("NEF_NOKNOWNREP")) setenv("NEF_KNOWNREP", "1", 0);
      setenv("NEF_SIDE_SHIFT_FILE", ".side_shift", 0);
      setenv("NEF_KNOWN_BYTES", "slang_known.bin", 0);
    }
    // transformed body replaces the untransformed one
    {
      static const char* const teile_slang[] = {"rr_T.bin", ".intro", ".coda", nullptr};
      static const char* const teile_plain[] = {".main_phda9prepr", ".intro", ".coda", nullptr};
      const char* const* teile = getenv("NEF_NO_SLANG") ? teile_plain : teile_slang;
      if (!cat(".ready4cmix", teile)) ENC_FAIL;
    }
    if (getenv("NEF_NO_SLANG")) isbn_check::Pack();

    // run compression
    input_path = ".ready4cmix";
    dictionary = fopen(".dict", "rb");
    if (!RunCompression(enable_preprocess, input_path, temp_path, output_path,
        dictionary, &input_bytes, &output_bytes,
        nullptr
        )) {
      ENC_FAIL;
    }
    if (getenv("NEF_STOP_AFTER_COMPRESS")) {
      printf("coded %s: %llu bytes\n", output_path.c_str(), output_bytes);
      return 0;
    }

    // construct a selfextracting decompressor binary; in the release
    // configuration
    //   archive9 = [decoder][container][payload][trailer]
    // (the dictionary travels as slot 1 of the stream; a build without the
    // dictionary article puts .dict.comp behind the decoder, one without the
    // embedded container leaves the container out).
    // It is written under the temporary name first: the payload may be the
    // file archive9 itself (the jury form writes its output there).
    {
      ArchivKopf header;
      header.weights_size = (int)getFileSize("weights-poc8m_w2048_tf2t3_pruned_v5k_np2.c5");
      header.decomp_input_size = (int)getFileSize(output_path.c_str());
      const char* const teile[] = {".decomp_bin",
                                   "weights-poc8m_w2048_tf2t3_pruned_v5k_np2.c5",
                                   output_path.c_str(), nullptr};
      if (!cat(temp_path.c_str(), teile, &header, sizeof(header)) ||
          rename(temp_path.c_str(), "archive9") != 0)
        ENC_FAIL;
    }
    // make the decompressor binary executable
    chmod("archive9", 0777);

    selfx_clean::AfterCompress();

#undef ENC_FAIL
  }
  else
  {
#if !(1 && !AUX_BUILD)
    if (argc == 5) {
      if (!provide_dict_file(argv[2])) return Help();
    }
#endif
    census_block_active = true;
    if (!RunDecompression(input_path, temp_path, output_path, dictionary,
        &input_bytes, &output_bytes)) {
      return Help();
    }
    if (!SlangRestore(output_path)) {
      msg_note(256);
      return Help();
    }
  }

print_end_message:
#if !AUX_BUILD
  {
    const double progress_s = console_progress::End(progress_encoding);
    printf("%lld bytes -> %lld bytes in %1.2f s.\n", input_bytes, output_bytes,
           progress_s);
  }
#else
  printf("\r%lld bytes -> %lld bytes in %1.2f s.\n",
      input_bytes, output_bytes,
      ((double)clock() - start) / CLOCKS_PER_SEC);
#endif

  return 0;
}
