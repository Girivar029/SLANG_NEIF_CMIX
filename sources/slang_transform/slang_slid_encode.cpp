// Compact SLID/SLGP writer.
//   slang_slid_encode -e T groups occ ids out_groups out_meta
// T-rank side: groups carry rep/member T-ranks; meta is the SLID run stream.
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
bool ReadIds(const std::string& b, std::vector<std::string>* v) {
  if (b.size() < 4) return false;
  uint32_t n = 0; memcpy(&n, b.data(), 4); size_t p = 4; v->reserve(n);
  for (uint32_t k = 0; k < n; ++k) {
    if (p + 4 > b.size()) return false;
    uint32_t l = 0; memcpy(&l, &b[p], 4); p += 4;
    if (p + l > b.size()) return false;
    v->emplace_back(&b[p], l); p += l;
  }
  return true;
}
struct Group { uint32_t rep; std::vector<uint32_t> mems; std::vector<uint32_t> cnt; };
bool ReadGroups(const std::string& b, std::vector<Group>* gs) {
  if (b.size() < 4 || memcmp(b.data(), "SLGP", 4) != 0) return false;
  size_t p = 4;
  auto u32 = [&](uint32_t* v) { if (p + 4 > b.size()) return false; memcpy(v, &b[p], 4); p += 4; return true; };
  while (p < b.size()) {
    Group g; uint32_t nm = 0;
    if (!u32(&g.rep) || !u32(&nm)) return false;
    for (uint32_t k = 0; k < nm; ++k) {
      uint32_t m = 0, c = 0;
      if (!u32(&m) || !u32(&c)) return false;
      g.mems.push_back(m); g.cnt.push_back(c);
    }
    gs->push_back(std::move(g));
  }
  return true;
}
struct Occ { uint32_t g, art, sym; unsigned char flag; uint64_t pos; bool has_pos; };
bool ReadOcc(const std::string& b, std::vector<Occ>* out) {
  size_t rec = (b.size() % 21 == 0) ? 21 : 13;
  if (b.size() % rec != 0) return false;
  const unsigned char* p = (const unsigned char*)b.data();
  for (size_t i = 0; i < b.size() / rec; ++i) {
    Occ o; memcpy(&o.g, p, 4); memcpy(&o.art, p + 4, 4); memcpy(&o.sym, p + 8, 4);
    o.flag = p[12]; o.pos = 0; o.has_pos = (rec == 21);
    if (o.has_pos) memcpy(&o.pos, p + 13, 8);
    out->push_back(o); p += rec;
  }
  return true;
}
struct RngEnc {
  uint64_t low = 0; uint32_t range = 0xFFFFFFFFu; uint8_t cache = 0; int64_t csz = 1; std::string out;
  void shl() {
    if ((uint32_t)(low >> 32) != 0 || low < (uint64_t)0xFF000000ULL) {
      uint8_t carry = (uint8_t)(low >> 32);
      do { out.push_back((char)(cache + carry)); cache = 0xFF; } while (--csz);
      cache = (uint8_t)(low >> 24);
    }
    csz++; low = (uint32_t)low << 8;
  }
  void enc(uint32_t cum, uint32_t freq, uint32_t tot) {
    range /= tot; low += (uint64_t)cum * range; range *= freq;
    while (range < (1u << 24)) { range <<= 8; shl(); }
  }
  void flush() { for (int i = 0; i < 5; i++) shl(); }
};
void W32(std::string* o, uint32_t v) {
  o->push_back((char)(v & 0xff)); o->push_back((char)((v >> 8) & 0xff));
  o->push_back((char)((v >> 16) & 0xff)); o->push_back((char)((v >> 24) & 0xff));
}
}  // namespace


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

int main(int argc, char** argv) {
  if (argc != 8) {
    fprintf(stderr, "usage: %s -e T groups occ ids out_groups out_meta\n", argv[0]);
    return 2;
  }
  std::string T, gb, ob, ib;
  if (!ReadFile(argv[2], &T) || !ReadFile(argv[3], &gb) ||
      !ReadFile(argv[4], &ob) || !ReadFile(argv[5], &ib)) return 1;

  std::vector<Group> groups;
  std::vector<Occ> occ;
  std::vector<std::string> id2word;
  if (!ReadGroups(gb, &groups) || !ReadOcc(ob, &occ) || !ReadIds(ib, &id2word)) return 1;

  std::vector<std::string> order;
  std::unordered_map<std::string, uint32_t> w2rank;
  Walk(T, 58, [&](const std::string& low, size_t, size_t, int) {
    if (w2rank.find(low) == w2rank.end()) {
      w2rank[low] = (uint32_t)order.size();
      order.push_back(low);
    }
  });
  std::vector<uint32_t> id2rank(id2word.size(), 0xffffffffu);
  for (size_t i = 0; i < id2word.size(); ++i) {
    auto it = w2rank.find(id2word[i]);
    if (it != w2rank.end()) id2rank[i] = it->second;
  }
  auto trank = [&](uint32_t id) -> uint32_t {
    return id < id2rank.size() ? id2rank[id] : 0xffffffffu;
  };

  uint32_t maxg = 0;
  for (const Occ& o : occ) if (o.g > maxg) maxg = o.g;
  std::unordered_map<uint32_t, uint32_t> g_of_rep;
  for (const Occ& o : occ) if (o.flag == 0 && !g_of_rep.count(o.sym)) g_of_rep[o.sym] = o.g;
  std::vector<Group> gs((size_t)maxg + 1);
  std::vector<char> used(gs.size(), 0);
  for (const Group& fg : groups) {
    auto it = g_of_rep.find(fg.rep);
    if (it == g_of_rep.end()) continue;
    gs[it->second] = fg; used[it->second] = 1;
  }
  std::vector<std::vector<const Occ*>> gocc(gs.size());
  for (const Occ& o : occ) if (o.g < gocc.size()) gocc[o.g].push_back(&o);

  for (size_t g = 0; g < gs.size(); ++g) {
    if (!used[g]) continue;
    Group& G = gs[g];
    G.rep = trank(G.rep);
    std::vector<uint32_t> nm, nc;
    for (size_t i = 0; i < G.mems.size(); ++i) {
      uint32_t r = trank(G.mems[i]);
      if (r == 0xffffffffu) continue;
      nm.push_back(r); nc.push_back(G.cnt[i]);
    }
    G.mems.swap(nm); G.cnt.swap(nc);
    std::sort(G.mems.begin(), G.mems.end());
  }

  std::unordered_set<uint32_t> reps;
  for (size_t g = 0; g < gs.size(); ++g) if (used[g] && gs[g].rep != 0xffffffffu) reps.insert(gs[g].rep);
  std::unordered_map<uint32_t, size_t> rep_count;
  Walk(T, 58, [&](const std::string& low, size_t, size_t, int) {
    auto it = w2rank.find(low);
    if (it != w2rank.end() && reps.count(it->second)) rep_count[it->second]++;
  });
  std::string groups_out("SLG2", 4);
  std::string meta_out("SLID", 4);
  for (size_t g = 0; g < gs.size(); ++g) {
    if (!used[g]) continue;
    const Group& G = gs[g];
    if (G.rep == 0xffffffffu || G.rep >= order.size() || G.mems.empty()) continue;
    const auto& seq = gocc[g];
    if (seq.empty()) continue;

    std::unordered_map<uint32_t, uint32_t> O;
    for (auto* o : seq) if (o->flag) { uint32_t m = trank(o->sym); if (m != 0xffffffffu) O[m]++; }
    if (O.empty()) continue;
    std::vector<uint32_t> mems;
    for (auto& kv : O) mems.push_back(kv.first);
    std::sort(mems.begin(), mems.end());

    std::vector<uint32_t> sym; sym.reserve(seq.size());
    for (auto* o : seq) {
      if (o->flag) { uint32_t m = trank(o->sym); sym.push_back(m == 0xffffffffu ? G.rep : m); }
      else sym.push_back(G.rep);
    }

    std::unordered_map<uint32_t, uint32_t> rem = O;
    std::unordered_map<uint32_t, size_t> idx;
    std::vector<char> seen(mems.size(), 0);
    for (size_t i = 0; i < mems.size(); ++i) idx[mems[i]] = i;
    size_t nseen = 0;

    RngEnc enc;
    size_t p = 0, prev = 0;
    while (p < sym.size()) {
      size_t gap = 0;
      while (p < sym.size() && sym[p] == G.rep) { ++p; ++gap; }
      if (p >= sym.size()) {
        if (gap > 0) {
          enc.enc(1, 1, 2);
          enc.enc((uint32_t)(gap - 1), 1, (uint32_t)(sym.size() - prev));
        }
        break;
      }
      const uint32_t m = sym[p];
      size_t j = p; while (j < sym.size() && sym[j] == m) ++j;
      size_t rl = j - p;
      const size_t slots_left = sym.size() - p;
      enc.enc((uint32_t)(gap > 0 ? 1 : 0), 1, 2);
      if (gap > 0) enc.enc((uint32_t)(gap - 1), 1, (uint32_t)(sym.size() - prev));
      bool implied = false;
      if (rl == 1) {
        size_t u = 0; uint32_t um = 0xffffffffu;
        for (auto& kv : rem) if (kv.second == 1) { ++u; um = kv.first; }
        if (u == 1 && um == m) implied = true;
      }
      enc.enc(implied ? 1 : 0, 1, 2);
      if (!implied) {
        bool is_seen = idx.count(m) && seen[idx[m]];
        enc.enc(is_seen ? 1 : 0, 1, 2);
        if (is_seen) {
          std::vector<uint32_t> sv;
          for (size_t k = 0; k < mems.size(); ++k) if (seen[k]) sv.push_back(mems[k]);
          size_t r = 0; while (r < sv.size() && sv[r] != m) ++r;
          if (sv.empty()) { fprintf(stderr, "bad seen\n"); return 1; }
          enc.enc((uint32_t)r, 1, (uint32_t)sv.size());
        } else {
          std::vector<uint32_t> uv;
          for (size_t k = 0; k < mems.size(); ++k) if (!seen[k]) uv.push_back(mems[k]);
          size_t r = 0; while (r < uv.size() && uv[r] != m) ++r;
          if (uv.empty()) { fprintf(stderr, "bad unseen\n"); return 1; }
          enc.enc((uint32_t)r, 1, (uint32_t)uv.size());
          seen[idx[m]] = 1; ++nseen;
        }
        enc.enc(rl > 1 ? 1 : 0, 1, 2);
        if (rl > 1) enc.enc((uint32_t)(rl - 2), 1, (uint32_t)(slots_left - 1));
      }
      if (rem.count(m)) rem[m] = rem[m] > rl ? rem[m] - (uint32_t)rl : 0;
      p = j;
      prev = p;
    }
    enc.flush();
    uint32_t off = (uint32_t)meta_out.size();
    meta_out += enc.out;
    uint32_t ln = (uint32_t)enc.out.size();

    W32(&groups_out, G.rep);
    W32(&groups_out, (uint32_t)G.mems.size());
    W32(&groups_out, off);
    W32(&groups_out, ln);
    for (size_t i = 0; i < G.mems.size(); ++i) {
      uint32_t mr = G.mems[i];
      const std::string& mw = mr < order.size() ? order[mr] : std::string();
      W32(&groups_out, (uint32_t)mw.size());
      groups_out += mw;
      auto oi = O.find(G.mems[i]);
      W32(&groups_out, oi == O.end() ? 0u : oi->second);
    }
  }

  FILE* fg = fopen(argv[6], "wb");
  if (!fg) return 1;
  fwrite(groups_out.data(), 1, groups_out.size(), fg);
  fclose(fg);
  FILE* fm = fopen(argv[7], "wb");
  if (!fm) return 1;
  fwrite(meta_out.data(), 1, meta_out.size(), fm);
  fclose(fm);
  fprintf(stderr, "SLID: groups=%zu meta=%zu groups_bytes=%zu meta_bytes=%zu\n",
          gs.size(), (size_t)0, groups_out.size(), meta_out.size());
  return 0;
}
