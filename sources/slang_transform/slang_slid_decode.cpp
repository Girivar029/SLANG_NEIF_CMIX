// Compact SLID/SLGP decoder.
//   slang_slid_decode T groups meta body [orig]
// T-ranks are rebuilt from T; no ids.bin/occ.bin/mask file.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <unordered_set>

namespace {
bool ReadFile(const char* p, std::string* o) {
  FILE* f = fopen(p, "rb"); if (!f) return false;
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  o->resize((size_t)(n > 0 ? n : 0));
  if (!o->empty() && fread(&(*o)[0], 1, o->size(), f) != o->size()) { fclose(f); return false; }
  fclose(f); return true;
}
struct Token { std::string lower; size_t start, end; int nu; uint32_t art; };
std::vector<Token> Segment(const std::string& t, size_t maxword) {
  std::vector<Token> out; size_t i = 0, n = t.size(), s = (size_t)-1;
  int nu = 0, nl = 0; std::string low;
  auto flush = [&]() { if (s != (size_t)-1) out.push_back({low, s, i, nu, 0}); s = (size_t)-1; nu = nl = 0; low.clear(); };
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
    } else flush();
    ++i;
  }
  flush(); return out;
}

template <typename F>
void Walk(const std::string& t, size_t maxword, F f) {
  size_t i = 0, n = t.size(), s = (size_t)-1;
  int nu = 0, nl = 0; std::string low;
  auto flush = [&]() { if (s != (size_t)-1) f(low, s, i, nu); s = (size_t)-1; nu = nl = 0; low.clear(); };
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
    } else flush();
    ++i;
  }
  flush();
}

std::string ApplyCase(const std::string& mw, const char* seg, size_t n) {
  bool any = false, allup = true, firstup = n > 0, upper_after_first = false;
  for (size_t i = 0; i < n; ++i) {
    unsigned char c = (unsigned char)seg[i];
    if (c >= 'A' && c <= 'Z') { any = true; if (i > 0) upper_after_first = true; }
    else if (c >= 'a' && c <= 'z') { any = true; allup = false; }
  }
  for (size_t i = 0; i < n; ++i) {
    unsigned char c = (unsigned char)seg[i];
    if (c >= 'a' && c <= 'z') { firstup = false; break; }
    if (c >= 'A' && c <= 'Z') break;
  }
  firstup = firstup && n > 0;
  std::string o = mw;
  if (any && allup) { for (char& c : o) if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A'); }
  else if (firstup && !upper_after_first) { if (!o.empty() && o[0] >= 'a' && o[0] <= 'z') o[0] = (char)(o[0] - 'a' + 'A'); }
  return o;
}
struct Group { uint32_t rep, nm, off, ln; std::vector<uint32_t> mems, cnt; std::vector<std::string> mw; };
bool ReadGroups(const std::string& b, std::vector<Group>* gs) {
  if (b.size() < 4 || memcmp(b.data(), "SLG2", 4) != 0) return false;
  size_t p = 4;
  auto u32 = [&](uint32_t* v) { if (p + 4 > b.size()) return false; memcpy(v, &b[p], 4); p += 4; return true; };
  while (p < b.size()) {
    Group g;
    if (!u32(&g.rep) || !u32(&g.nm) || !u32(&g.off) || !u32(&g.ln)) return false;
    for (uint32_t k = 0; k < g.nm; ++k) {
      uint32_t l = 0, c = 0;
      if (!u32(&l) || l > b.size() - p) return false;
      std::string w(&b[p], l); p += l;
      if (!u32(&c)) return false;
      g.mems.push_back(k); g.mw.push_back(std::move(w)); g.cnt.push_back(c);
    }
    gs->push_back(std::move(g));
  }
  return true;
}
struct RngDec {
  uint32_t range = 0xFFFFFFFFu, code = 0;
  const unsigned char* in = nullptr; size_t pos = 0, n = 0;
  void init(const unsigned char* p, size_t len) {
    in = p; n = len; pos = 0; code = 0;
    for (int i = 0; i < 5; ++i) code = (code << 8) | nb();
  }
  unsigned char nb() { return pos < n ? in[pos++] : 0; }
  uint32_t getf(uint32_t tot) { return code / (range /= tot); }
  void dec(uint32_t cum, uint32_t freq, uint32_t tot) {
    code -= cum * range; range *= freq;
    while (range < (1u << 24)) { code = (code << 8) | nb(); range <<= 8; }
  }
};
}  // namespace

int main(int argc, char** argv) {
  if (argc < 5) {
    fprintf(stderr, "usage: %s T groups meta body [orig]\n", argv[0]);
    return 2;
  }
  std::string T, gb, mb;
  if (!ReadFile(argv[1], &T) || !ReadFile(argv[2], &gb) || !ReadFile(argv[3], &mb)) {
    fprintf(stderr, "read fail\n"); return 1;
  }
  if (mb.size() < 4 || memcmp(mb.data(), "SLID", 4) != 0) {
    fprintf(stderr, "bad SLID\n"); return 1;
  }
  std::vector<Group> groups;
  if (!ReadGroups(gb, &groups)) { fprintf(stderr, "bad SLGP\n"); return 1; }

  std::vector<std::string> order;
  std::unordered_map<std::string, uint32_t> w2rank;
  Walk(T, 58, [&](const std::string& low, size_t, size_t, int) {
    if (w2rank.find(low) == w2rank.end()) {
      w2rank[low] = (uint32_t)order.size();
      order.push_back(low);
    }
  });
  std::unordered_set<uint32_t> reps;
  for (const Group& G : groups) if (G.rep < order.size()) reps.insert(G.rep);
  std::vector<std::vector<uint32_t>> occpos(order.size());
  { uint32_t ti = 0;
    Walk(T, 58, [&](const std::string& low, size_t, size_t, int) {
      auto it = w2rank.find(low);
      if (it != w2rank.end() && reps.count(it->second)) occpos[it->second].push_back(ti);
      ++ti;
    });
  }

  std::unordered_map<uint32_t, std::string> repl;   // token index -> member spelling
  size_t repl_n = 0, free_n = 0, multi_n = 0;
  for (const Group& G : groups) {
    if (G.rep >= order.size() || G.mems.empty()) continue;
    const auto& occ = occpos[G.rep];
    if (occ.empty()) continue;
    std::unordered_map<uint32_t, uint32_t> rem;
    std::unordered_map<uint32_t, size_t> idx;
    std::vector<char> seen(G.mems.size(), 0);
    for (size_t i = 0; i < G.mems.size(); ++i) {
      rem[G.mems[i]] = G.cnt[i];
      idx[G.mems[i]] = i;
    }
    RngDec rd;
    if ((size_t)G.off + G.ln > mb.size()) { fprintf(stderr, "segment oob\n"); return 1; }
    rd.init((const unsigned char*)mb.data() + G.off, G.ln);

    size_t p = 0, prev = 0;
    while (p < occ.size()) {
      uint32_t g0 = rd.getf(2); rd.dec(g0, 1, 2);
      uint32_t gap = 0;
      if (g0) {
        uint32_t tot = (uint32_t)(occ.size() - prev);
        gap = rd.getf(tot); rd.dec(gap, 1, tot);
        gap += 1;
      }
      p = prev + gap;
      if (p >= occ.size()) break;
      uint32_t md = rd.getf(2); rd.dec(md, 1, 2);
      uint32_t member = 0xffffffffu;
      size_t rl = 1;
      if (md == 1) {
        size_t u = 0; uint32_t um = 0xffffffffu;
        for (auto& kv : rem) if (kv.second == 1) { ++u; um = kv.first; }
        if (u != 1) { fprintf(stderr, "free unique fail g\n"); return 1; }
        member = um; ++free_n;
      } else {
        uint32_t sv = rd.getf(2); rd.dec(sv, 1, 2);
        if (sv == 1) {
          std::vector<uint32_t> cand;
          for (size_t k = 0; k < G.mems.size(); ++k) if (seen[k]) cand.push_back(G.mems[k]);
          if (cand.empty()) { fprintf(stderr, "seen empty\n"); return 1; }
          uint32_t r = rd.getf((uint32_t)cand.size()); rd.dec(r, 1, (uint32_t)cand.size());
          member = cand[r];
        } else {
          std::vector<uint32_t> cand;
          for (size_t k = 0; k < G.mems.size(); ++k) if (!seen[k]) cand.push_back(G.mems[k]);
          if (cand.empty()) { fprintf(stderr, "unseen empty\n"); return 1; }
          uint32_t r = rd.getf((uint32_t)cand.size()); rd.dec(r, 1, (uint32_t)cand.size());
          member = cand[r];
          seen[idx[member]] = 1;
        }
        uint32_t l0 = rd.getf(2); rd.dec(l0, 1, 2);
        if (l0) {
          uint32_t tot = (uint32_t)(occ.size() - p - 1);
          uint32_t r = rd.getf(tot); rd.dec(r, 1, tot);
          rl = 2 + r;
        }
        ++multi_n;
      }
      if (member >= G.mw.size() || !rem.count(member)) { fprintf(stderr, "bad member\n"); return 1; }
      if (p + rl > occ.size()) { fprintf(stderr, "run oob\n"); return 1; }
      for (size_t k = 0; k < rl; ++k) repl[occ[p + k]] = G.mw[member];
      rem[member] = rem[member] > rl ? rem[member] - (uint32_t)rl : 0;
      repl_n += rl;
      p += rl;
      prev = p;
    }
  }

  std::string out; out.reserve(T.size());
  size_t pos = 0; uint32_t ti = 0;
  Walk(T, 58, [&](const std::string& low, size_t start, size_t end, int) {
    (void)low;
    out.append(T, pos, start - pos);
    auto it = repl.find(ti);
    if (it == repl.end()) out.append(T, start, end - start);
    else out += ApplyCase(it->second, T.data() + start, end - start);
    pos = end; ++ti;
  });
  out.append(T, pos, T.size() - pos);

  FILE* f = fopen(argv[4], "wb");
  if (!f) return 1;
  fwrite(out.data(), 1, out.size(), f);
  fclose(f);
  fprintf(stderr, "SLID decode: free=%zu multi=%zu repl=%zu T=%zu out=%zu\n",
          free_n, multi_n, repl_n, T.size(), out.size());
  if (argc >= 6) {
    std::string body;
    if (ReadFile(argv[5], &body)) {
      fprintf(stderr, "SLID: body %zu %s\n", body.size(), out == body ? "PASS" : "FAIL");
      return out == body ? 0 : 3;
    }
  }
  return 0;
}
