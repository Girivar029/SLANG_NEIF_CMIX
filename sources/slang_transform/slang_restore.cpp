// SLANG inverse restore: T + ids + occ -> original body.
// Port of tools/restore_trank.py (the verified 1 MB restore).
//
//   slang_restore <T> <out> <ids> <occ> [body]
//
// ids:  u32 n, then n x (u32 len, bytes)        (transform intern id -> word)
// occ:  records of (u32 group, u32 article, u32 sym, u8 flag), 13 bytes
//
// The decoder rebuilds rank -> word from T itself (first occurrence order), so
// no vocabulary is shipped.  For every group the first genuine occurrence
// (flag 0) names the representative; the group's rep occurrences in T are
// aligned with the occ records and the flag=1 slots are replaced by the member
// word with the occurrence's case.

#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>

namespace {

bool ReadFile(const char* path, std::string* out) {
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  out->resize((size_t)(n > 0 ? n : 0));
  if (!out->empty() && fread(&(*out)[0], 1, out->size(), f) != out->size()) {
    fclose(f); return false;
  }
  fclose(f);
  return true;
}

struct Token { std::string lower; size_t start, end; int nu; uint32_t article; };

// The transform's case-aware segmentation (same rules as restore_trank.py).
std::vector<Token> Segment(const std::string& t, size_t maxword) {
  std::vector<Token> out;
  size_t i = 0, n = t.size(), s = (size_t)-1;
  int nu = 0, nl = 0;
  uint32_t article = 0;
  std::string low;
  auto flush = [&]() {
    if (s != (size_t)-1) out.push_back({low, s, i, nu, article});
    s = (size_t)-1; nu = 0; nl = 0; low.clear();
  };
  while (i < n) {
    unsigned char c = (unsigned char)t[i];
    if (low.size() > maxword) {
      flush(); s = i;
      if (c >= 'a' && c <= 'z') { low.push_back((char)c); nl = 1; }
      else if (c >= 'A' && c <= 'Z') { low.push_back((char)(c + 32)); nu = 1; }
      ++i; continue;
    }
    if (c >= 'a' && c <= 'z') {
      if (nu > 1) { flush(); s = i; low.push_back((char)c); nl = 1; }
      else { if (s == (size_t)-1) s = i; low.push_back((char)c); ++nl; }
    } else if (c >= 'A' && c <= 'Z') {
      if (nl > 0) { flush(); s = i; low.push_back((char)(c + 32)); nu = 1; }
      else { if (s == (size_t)-1) s = i; low.push_back((char)(c + 32)); ++nu; }
    } else {
      flush();
      if (c == 3) ++article;
    }
    ++i;
  }
  flush();
  return out;
}

bool ReadIds(const std::string& b, std::vector<std::string>* id2word) {
  if (b.size() < 4) return false;
  uint32_t n = 0; memcpy(&n, b.data(), 4);
  size_t p = 4;
  id2word->reserve(n);
  for (uint32_t k = 0; k < n; ++k) {
    if (p + 4 > b.size()) return false;
    uint32_t len = 0; memcpy(&len, &b[p], 4); p += 4;
    if (p + len > b.size()) return false;
    id2word->emplace_back(&b[p], len); p += len;
  }
  return true;
}

struct Occ { uint32_t group, article, sym; unsigned char flag; uint64_t pos; bool has_pos; };

bool ReadOcc(const std::string& b, std::vector<Occ>* occ) {
  size_t rec = (b.size() % 21 == 0) ? 21 : 13;
  if (b.size() % rec != 0) return false;
  size_t n = b.size() / rec;
  occ->reserve(n);
  const unsigned char* p = (const unsigned char*)b.data();
  for (size_t k = 0; k < n; ++k) {
    Occ o;
    memcpy(&o.group, p, 4); memcpy(&o.article, p + 4, 4);
    memcpy(&o.sym, p + 8, 4); o.flag = p[12];
    o.pos = 0; o.has_pos = (rec == 21);
    if (rec == 21) memcpy(&o.pos, p + 13, 8);
    occ->push_back(o); p += rec;
  }
  return true;
}

// The transform flushes a word only when it exceeds the dictionary's longest
// word.  The full corpus contains words longer than the old hardcoded 64, so
// the decoder must use the same bound.
size_t DictMax(const std::string& b) {
  size_t m = 1;
  std::string w;
  for (char c : b) {
    if (c >= 'a' && c <= 'z') w.push_back(c);
    else { if (w.size() > m) m = w.size(); w.clear(); }
  }
  if (w.size() > m) m = w.size();
  return m;
}

struct ByteRep { uint64_t pos; std::string member; size_t rwlen; };

std::string ApplyCase(const std::string& mw, const char* seg, size_t n) {
  bool any = false, allup = true, firstup = n > 0;
  bool upper_after_first = false;
  for (size_t i = 0; i < n; ++i) {
    unsigned char c = (unsigned char)seg[i];
    if (c >= 'A' && c <= 'Z') {
      any = true;
      if (i > 0) upper_after_first = true;
    } else if (c >= 'a' && c <= 'z') {
      any = true; allup = false;
    }
  }
  for (size_t i = 0; i < n; ++i) {
    unsigned char c = (unsigned char)seg[i];
    if (c >= 'a' && c <= 'z') { firstup = false; break; }
    if (c >= 'A' && c <= 'Z') break;
  }
  firstup = firstup && n > 0;
  std::string o = mw;
  if (any && allup) {
    for (char& c : o) if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
  } else if (firstup && !upper_after_first) {
    if (!o.empty() && o[0] >= 'a' && o[0] <= 'z') o[0] = (char)(o[0] - 'a' + 'A');
  }
  return o;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 5) {
    fprintf(stderr, "usage: %s <T> <out> <ids> <occ> [body] [dict]\n", argv[0]);
    return 2;
  }
  std::string T, idsb, occb;
  if (!ReadFile(argv[1], &T) || !ReadFile(argv[3], &idsb) ||
      !ReadFile(argv[4], &occb)) {
    fprintf(stderr, "slang_restore: cannot read input\n");
    return 1;
  }
  std::vector<std::string> id2word;
  std::vector<Occ> occ;
  if (!ReadIds(idsb, &id2word) || !ReadOcc(occb, &occ)) {
    fprintf(stderr, "slang_restore: bad ids/occ\n");
    return 1;
  }
  size_t maxword = 64;
  if (argc >= 7) {
    std::string dictb;
    if (ReadFile(argv[6], &dictb)) {
      maxword = DictMax(dictb);
      if (maxword < 64) maxword = 64;
      fprintf(stderr, "slang_restore: dict maxword=%zu\n", maxword);
    }
  }
  // Fast path: the occ dump carries exact T positions (21-byte records).
  // Then we need neither Segment() (129M Tokens with strings) nor occpos.
  {
    size_t rec0 = (occb.size() % 21 == 0) ? 21 : 13;
    if (rec0 == 21 && !occb.empty()) {
      struct BR { uint64_t pos; uint32_t sym; uint32_t rwlen; };
      std::vector<BR> br;
      const unsigned char* p = (const unsigned char*)occb.data();
      size_t nrec = occb.size() / 21, k = 0;
      while (k < nrec) {
        uint32_t g; memcpy(&g, p + k * 21, 4);
        size_t e = k;
        while (e < nrec) { uint32_t gg; memcpy(&gg, p + e * 21, 4); if (gg != g) break; ++e; }
        uint32_t rwlen = 0;
        for (size_t j = k; j < e; ++j) {
          if (p[j * 21 + 12] == 0) {
            uint32_t sym; memcpy(&sym, p + j * 21 + 8, 4);
            if (sym < id2word.size()) rwlen = (uint32_t)id2word[sym].size();
            break;
          }
        }
        if (rwlen) for (size_t j = k; j < e; ++j) {
          if (p[j * 21 + 12] == 1) {
            uint32_t sym; memcpy(&sym, p + j * 21 + 8, 4);
            uint64_t pos; memcpy(&pos, p + j * 21 + 13, 8);
            if (sym < id2word.size()) br.push_back({pos, sym, rwlen});
          }
        }
        k = e;
      }
      std::sort(br.begin(), br.end(), [](const BR& a, const BR& b){ return a.pos < b.pos; });
      std::string out; out.reserve(T.size());
      size_t pos = 0, applied = 0;
      for (const BR& b : br) {
        if (b.pos < pos || b.pos + b.rwlen > T.size()) continue;
        out.append(T, pos, b.pos - pos);
        out += ApplyCase(id2word[b.sym], T.data() + b.pos, b.rwlen);
        pos = b.pos + b.rwlen; ++applied;
      }
      out.append(T, pos, T.size() - pos);
      FILE* f = fopen(argv[2], "wb");
      if (!f) return 1;
      if (!out.empty() && fwrite(out.data(), 1, out.size(), f) != out.size()) { fclose(f); return 1; }
      fclose(f);
      fprintf(stderr, "slang_restore(fast): records=%zu replacements=%zu T=%zu out=%zu\n",
          nrec, applied, T.size(), out.size());
      if (argc >= 6) {
        std::string body;
        if (ReadFile(argv[5], &body)) {
          fprintf(stderr, "slang_restore: body %zu %s\n", body.size(), out == body ? "PASS" : "FAIL");
          return out == body ? 0 : 3;
        }
      }
      return 0;
    }
  }

  std::vector<Token> words = Segment(T, maxword);

  // T-rank -> word (first occurrence order) and word -> rank.
  std::vector<std::string> order;
  std::unordered_map<std::string, uint32_t> w2rank;
  for (const Token& w : words) {
    if (w2rank.find(w.lower) == w2rank.end()) {
      w2rank[w.lower] = (uint32_t)order.size();
      order.push_back(w.lower);
    }
  }
  // intern id -> T-rank
  std::vector<uint32_t> id_rank(id2word.size(), 0xffffffffu);
  for (size_t i = 0; i < id2word.size(); ++i) {
    auto it = w2rank.find(id2word[i]);
    if (it != w2rank.end()) id_rank[i] = it->second;
  }

  std::unordered_map<uint32_t, std::vector<const Occ*>> grp;
  grp.reserve(occ.size());
  for (const Occ& o : occ) grp[o.group].push_back(&o);

  std::unordered_map<std::string, std::vector<uint32_t>> occpos;
  for (uint32_t wi = 0; wi < words.size(); ++wi)
    occpos[words[wi].lower].push_back(wi);

  std::unordered_map<uint32_t, std::string> repl;  // word index -> member word
  std::vector<ByteRep> breps;  // exact T spans from the new occ dump
  size_t mismatched_groups = 0, replacements = 0;
  for (auto& kv : grp) {
    const std::vector<const Occ*>& seq = kv.second;
    uint32_t rep_rank = 0xffffffffu;
    for (const Occ* o : seq) {
      if (o->flag == 0 && o->sym < id_rank.size()) { rep_rank = id_rank[o->sym]; break; }
    }
    if (rep_rank == 0xffffffffu || rep_rank >= order.size()) continue;
    const std::string& rw = order[rep_rank];
    for (const Occ* o : seq) {
      if (o->has_pos && o->flag == 1 && o->sym < id2word.size()) {
        breps.push_back({o->pos, id2word[o->sym], rw.size()});
      }
    }
    auto it = occpos.find(rw);
    // The rep word can also occur as ordinary text (anchor/saving filter).
    // Those occurrences are not in the identity stream; the stream order is a
    // prefix of the T occurrences, so take the first seq.size() positions.
    if (it == occpos.end() || it->second.size() < seq.size()) {
      if (getenv("SLANG_DEBUG_MISMATCH") && mismatched_groups < 30) {
        fprintf(stderr,
            "MM g=%u rep_rank=%u rw=<%s> seq=%zu occpos=%zu "
            "flag0=%u sym0=%u art0=%u\n",
            kv.first, rep_rank, rw.c_str(), seq.size(),
            it == occpos.end() ? 0 : it->second.size(),
            seq[0]->flag, seq[0]->sym, seq[0]->article);
      }
      ++mismatched_groups;
      continue;
    }
    for (size_t k = 0; k < seq.size(); ++k) {
      const Occ* o = seq[k];
      if (o->flag == 1 && o->sym < id2word.size()) {
        repl[it->second[k]] = id2word[o->sym]; ++replacements;
      }
    }
  }

  std::string out;
  out.reserve(T.size());
  if (!breps.empty()) {
    std::sort(breps.begin(), breps.end(),
        [](const ByteRep& a, const ByteRep& b) { return a.pos < b.pos; });
    size_t pos = 0, applied = 0;
    for (const ByteRep& b : breps) {
      if (b.pos < pos || b.pos + b.rwlen > T.size()) continue;
      out.append(T, pos, b.pos - pos);
      out += ApplyCase(b.member, T.data() + b.pos, b.rwlen);
      pos = b.pos + b.rwlen;
      ++applied;
    }
    out.append(T, pos, T.size() - pos);
    replacements = applied;
  } else {
    size_t pos = 0;
    for (uint32_t wi = 0; wi < words.size(); ++wi) {
      const Token& w = words[wi];
      out.append(T, pos, w.start - pos);
      auto it = repl.find(wi);
      if (it == repl.end()) {
        out.append(T, w.start, w.end - w.start);
      } else {
        std::string mw = it->second;
        if (w.nu > 1) {
          for (char& c : mw) c = (char)(c - 'a' + 'A');
        } else if (w.nu == 1 && !mw.empty()) {
          mw[0] = (char)(mw[0] - 'a' + 'A');
        }
        out += mw;
      }
      pos = w.end;
    }
    out.append(T, pos, T.size() - pos);
  }

  FILE* f = fopen(argv[2], "wb");
  if (!f) return 1;
  if (!out.empty() && fwrite(out.data(), 1, out.size(), f) != out.size()) {
    fclose(f); return 1;
  }
  fclose(f);

  fprintf(stderr, "slang_restore: groups=%zu mismatched=%zu replacements=%zu "
      "T=%zu out=%zu\n", grp.size(), mismatched_groups, replacements,
      T.size(), out.size());
  if (argc >= 6) {
    std::string body;
    if (ReadFile(argv[5], &body)) {
      fprintf(stderr, "slang_restore: body %zu %s\n", body.size(),
          out == body ? "PASS" : "FAIL");
      return out == body ? 0 : 3;
    }
  }
  return 0;
}
