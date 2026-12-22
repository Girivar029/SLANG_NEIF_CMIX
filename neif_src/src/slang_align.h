// Internal SLANG aligned-mask derivation.
//
// This is the exact algorithm the reference encode used as the external
// `align2` tool: align every transformer rep codeword in the packed transform
// stream (encT) onto the final pre-arithmetic coder stream (temp), and emit
// the byte mask + the known rep bytes in coder-stream order.
//
// Inputs (all in the run directory):
//   final_path  final coder stream (.cmix.temp, the pre-arithmetic stream)
//   encT_path   transformer packed stream (slang_encT.bin)
//   emask_path  transformer rep mask, 1 byte per encT byte (slang_emask.bin)
//   memrep_path transformer rep codewords, u8 len + bytes (slang_memrep.bin)
// Outputs:
//   out_mask    byte mask over final_path, 1 = known rep byte
//   out_known   the rep bytes at the mask, in stream order
#pragma once
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

extern "C" void* memmem(const void*, size_t, const void*, size_t);

namespace slang_align {

struct Occ { size_t tp; uint32_t off, len; };

static inline unsigned char* mapro(const char* p, size_t* n) {
  int fd = open(p, O_RDONLY);
  if (fd < 0) { perror(p); return nullptr; }
  struct stat st;
  if (fstat(fd, &st) != 0) { close(fd); return nullptr; }
  *n = (size_t)st.st_size;
  if (*n == 0) { close(fd); return nullptr; }
  void* m = mmap(nullptr, *n, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (m == MAP_FAILED) { perror("mmap"); return nullptr; }
  return (unsigned char*)m;
}

static inline bool read_vec(const char* p, std::vector<unsigned char>& o) {
  FILE* f = fopen(p, "rb");
  if (!f) { perror(p); return false; }
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  o.resize(n > 0 ? (size_t)n : 0);
  bool ok = o.empty() || fread(o.data(), 1, o.size(), f) == o.size();
  fclose(f);
  return ok;
}

// Context agreement on the bytes around a candidate, 0..16.
static inline int ctxscore(const unsigned char* fin, size_t F, size_t fp,
                           const unsigned char* enc, size_t Ep, size_t tp,
                           size_t rl) {
  int s = 0, n = 0;
  for (size_t k = 1; k <= 8; ++k) {
    if (tp < k || fp < k) break;
    ++n;
    if (enc[tp - k] == fin[fp - k]) ++s;
  }
  for (size_t k = 0; k < 8; ++k) {
    if (tp + rl + k >= Ep || fp + rl + k >= F) break;
    ++n;
    if (enc[tp + rl + k] == fin[fp + rl + k]) ++s;
  }
  return n ? s * 16 / n : 16;
}

static bool DeriveMask(const char* final_path, const char* encT_path,
                       const char* emask_path, const char* memrep_path,
                       const char* out_runs, const char* out_known) {
  size_t F = 0, E = 0;
  unsigned char* fin = mapro(final_path, &F);
  unsigned char* enc = mapro(encT_path, &E);
  auto unmap_all = [&]() {
    if (fin && F) munmap(fin, F);
    if (enc && E) munmap(enc, E);
    fin = nullptr; enc = nullptr;
  };
  if (!fin || !enc) { unmap_all(); return false; }
  std::vector<unsigned char> emask, mr;
  if (!read_vec(emask_path, emask) || !read_vec(memrep_path, mr)) { unmap_all(); return false; }
  if (emask.size() < E) {
    fprintf(stderr, "SLANG align: emask %zu < encT %zu\n", emask.size(), E);
    unmap_all();
    return false;
  }

  // Occurrences: every run of ones in the transform rep mask, split by the
  // rep-codeword lengths (same partition the coder/decoder use).
  std::vector<Occ> occ;
  occ.reserve(mr.size() / 3 + 1);
  size_t q = 0;
  for (size_t i = 0; i < E;) {
    if (!emask[i]) { ++i; continue; }
    size_t s = i;
    while (i < E && emask[i]) ++i;
    size_t end = i;
    size_t pos = s;
    while (pos < end) {
      if (q >= mr.size()) break;
      uint32_t l = mr[q++];
      if (q + l > mr.size()) break;
      occ.push_back({pos, (uint32_t)q, l});
      q += l;
      pos += l;
    }
  }
  fprintf(stderr, "SLANG align: F=%zu encT=%zu occ=%zu\n", F, E, occ.size());
  if (occ.empty()) { unmap_all(); return false; }

  // Phase 1: offset samples every STEP transform bytes.
  const size_t STEP = 50000;
  std::vector<std::pair<size_t, long long>> samp;
  long long off = 0;
  bool have = false;
  for (size_t i = 0; i < occ.size();) {
    size_t tp = occ[i].tp;
    const unsigned char* r = &mr[occ[i].off];
    size_t rl = occ[i].len;
    size_t pre = std::min<size_t>(16, tp);
    size_t al = pre + rl + 16;
    if (tp - pre + al > E) al = E - (tp - pre);
    const unsigned char* a = enc + (tp - pre);
    long long pred = have ? (long long)tp + off : 0;
    bool found = false;
    size_t fp = 0;
    for (unsigned long long W = have ? 262144 : 0; W <= (1ull << 26);
         W = (W ? W * 4 : (1ull << 24))) {
      long long lo, hi;
      if (!have) {
        lo = 0;
        hi = (long long)F - (long long)al;
      } else {
        lo = pred - (long long)W;
        if (lo < 0) lo = 0;
        hi = pred + (long long)W;
        if (hi + (long long)al > (long long)F) hi = (long long)F - (long long)al;
        if (hi < lo) break;
      }
      if (hi >= lo) {
        void* f = memmem(fin + lo, (size_t)(hi - lo) + al, a, al);
        if (f) { fp = (unsigned char*)f - fin + pre; found = true; break; }
      }
      if (!have) break;
    }
    if (found) {
      off = (long long)fp - (long long)tp;
      have = true;
      samp.push_back({tp, off});
    }
    size_t nxt = tp + STEP;
    while (i < occ.size() && occ[i].tp < nxt) ++i;
  }
  fprintf(stderr, "SLANG align: samples=%zu off_first=%lld off_last=%lld\n",
          samp.size(), samp.empty() ? 0 : samp.front().second,
          samp.empty() ? 0 : samp.back().second);
  if (samp.empty()) { unmap_all(); return false; }

  // Phase 2: exact placement with context scoring.
  FILE* om = fopen(out_runs, "wb");
  FILE* ok = fopen(out_known, "wb");
  if (!om || !ok) { perror("SLANG align: output"); unmap_all(); return false; }
  std::vector<unsigned char> mask(F, 0);
  size_t si = 0, matched = 0, fail = 0, last_end = 0;
  unsigned long long ones = 0;
  int worst = 16;
  for (size_t i = 0; i < occ.size(); ++i) {
    size_t tp = occ[i].tp;
    const unsigned char* r = &mr[occ[i].off];
    size_t rl = occ[i].len;
    while (si + 1 < samp.size() && samp[si + 1].first <= tp) ++si;
    long long o;
    if (tp < samp[0].first) o = samp[0].second;
    else if (si + 1 >= samp.size()) o = samp.back().second;
    else {
      double f = (double)(tp - samp[si].first) /
                 (double)(samp[si + 1].first - samp[si].first);
      o = (long long)(samp[si].second +
                      (samp[si + 1].second - samp[si].second) * f);
    }
    long long pred = (long long)tp + o;
    size_t bestp = (size_t)-1;
    int bestsc = 16;
    long long bestd = 0;
    size_t pre = std::min<size_t>(16, tp);
    size_t post = 16;
    if (tp + rl + post > E) post = E - (tp + rl);
    size_t al = pre + rl + post;
    const unsigned char* a = enc + (tp - pre);
    for (unsigned long long W = 512; W <= 262144; W *= 4) {
      long long lo = pred - (long long)W;
      if (lo < 0) lo = 0;
      long long hi = pred + (long long)W;
      if (hi + (long long)al > (long long)F) hi = (long long)F - (long long)al;
      if (hi < lo) break;
      void* f = memmem(fin + lo, (size_t)(hi - lo) + al, a, al);
      if (f) { bestp = (unsigned char*)f - fin + pre; break; }
    }
    if (bestp == (size_t)-1) {
      long long lo = pred - 65536;
      if (lo < 0) lo = 0;
      long long hi = pred + 65536;
      if (hi + (long long)rl > (long long)F) hi = (long long)F - (long long)rl;
      int bsc = -1;
      for (long long p = lo; p <= hi; ++p) {
        if (memcmp(fin + p, r, rl)) continue;
        int sc = ctxscore(fin, F, (size_t)p, enc, E, tp, rl);
        long long d = p - pred;
        if (d < 0) d = -d;
        if (sc >= 12 && (bsc < 0 || sc > bsc || (sc == bsc && d < bestd))) {
          bestp = (size_t)p;
          bestd = d;
          bsc = sc;
        }
      }
    }
    if (bestp == (size_t)-1) { ++fail; continue; }
    if (bestp < last_end) { ++fail; continue; }
    if (bestp + rl > F) { ++fail; continue; }
    if (bestsc < worst) worst = bestsc;
    memset(mask.data() + bestp, 1, rl);
    ones += rl;
    ++matched;
    last_end = bestp + rl;
    fwrite(fin + bestp, 1, rl, ok);
  }
  {
    auto putv = [&](unsigned long long v) {
      while (v >= 128) { unsigned char c = (unsigned char)((v & 0x7f) | 0x80); fwrite(&c, 1, 1, om); v >>= 7; }
      unsigned char c = (unsigned char)v; fwrite(&c, 1, 1, om);
    };
    size_t i = 0; unsigned long long prev = 0, nruns = 0;
    while (i < F) {
      while (i < F && !mask[i]) ++i;
      if (i >= F) break;
      size_t s = i;
      while (i < F && mask[i]) ++i;
      putv((unsigned long long)s - prev);
      putv((unsigned long long)(i - s));
      prev = (unsigned long long)i;
      ++nruns;
    }
    fprintf(stderr, "SLANG align: runs=%llu\n", nruns);
  }
  fclose(om);
  fclose(ok);
  fprintf(stderr, "SLANG align: matched=%zu fail=%zu ones=%llu worst_ctx=%d\n",
          matched, fail, ones, worst);
  unmap_all();
  return matched > 0;
}

}  // namespace slang_align
