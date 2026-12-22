// Article-local SLANG identity codec.
//
//   slang_article -e <T> <groups> <occ> <stream> [ids]
//   slang_article -d <T> <groups> <occ> <stream> <body> [orig] [ids]
//
// The candidate set for (group, article) is:
//   anchored: group members whose first occurrence in T is in that article
//   extra   : members used in that article but anchored elsewhere (mapping)
// The mapping is written first; occurrence indices are written for candidate
// sets with >1 member.  A one-member article is free.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <map>
#include <algorithm>

namespace {

bool ReadFile(const char* p, std::string* o) {
  FILE* f = fopen(p, "rb"); if (!f) return false;
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  o->resize((size_t)(n > 0 ? n : 0));
  if (!o->empty() && fread(&(*o)[0], 1, o->size(), f) != o->size()) { fclose(f); return false; }
  fclose(f); return true;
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
void PutVar(std::string* o, uint64_t v) {
  while (v >= 128) { o->push_back((char)((v & 0x7f) | 0x80)); v >>= 7; }
  o->push_back((char)v);
}
bool GetVar(const std::string& b, size_t* p, uint64_t* v) {
  uint64_t x = 0; int s = 0;
  while (*p < b.size()) {
    unsigned char c = (unsigned char)b[(*p)++];
    x |= (uint64_t)(c & 0x7f) << s;
    if (!(c & 0x80)) { *v = x; return true; }
    s += 7; if (s > 63) return false;
  }
  return false;
}
uint64_t Key(uint32_t g, uint32_t a) { return ((uint64_t)g << 32) | a; }

}  // namespace

int main(int argc, char** argv) {
  if (argc < 6) {
    fprintf(stderr, "usage: %s -e T groups occ stream [ids] | -d T groups occ stream body [orig] [ids]\n", argv[0]);
    return 2;
  }
  const bool enc = strcmp(argv[1], "-e") == 0;
  std::string T, gb, ob, sb;
  if (!ReadFile(argv[2], &T) || !ReadFile(argv[3], &gb) || !ReadFile(argv[4], &ob)) { fprintf(stderr, "read fail\n"); return 1; }
  if (!enc && !ReadFile(argv[5], &sb)) { fprintf(stderr, "stream read fail\n"); return 1; }

  std::vector<Group> file_groups; std::vector<Occ> occ;
  if (!ReadGroups(gb, &file_groups) || !ReadOcc(ob, &occ)) { fprintf(stderr, "bad groups/occ\n"); return 1; }

  std::vector<Token> words = Segment(T, 64);
  std::vector<std::string> order; std::unordered_map<std::string, uint32_t> w2rank;
  for (const Token& w : words) if (!w2rank.count(w.lower)) { w2rank[w.lower] = (uint32_t)order.size(); order.push_back(w.lower); }
  std::vector<uint32_t> page_pos;
  for (size_t i = 0; i < T.size(); ++i) if ((unsigned char)T[i] == 3) page_pos.push_back((uint32_t)i);
  for (Token& w : words) w.art = (uint32_t)(std::upper_bound(page_pos.begin(), page_pos.end(), (uint32_t)w.start) - page_pos.begin());

  std::vector<std::string> id2word; std::vector<uint32_t> id2rank;
  if (const char* ip = getenv("SLANG_IDS")) {
    std::string ib;
    if (ReadFile(ip, &ib) && ReadIds(ib, &id2word)) {
      id2rank.assign(id2word.size(), 0xffffffffu);
      for (size_t i = 0; i < id2word.size(); ++i) { auto it = w2rank.find(id2word[i]); if (it != w2rank.end()) id2rank[i] = it->second; }
    }
  }
  auto trank = [&](uint32_t id) -> uint32_t { if (id2rank.empty()) return id; return id < id2rank.size() ? id2rank[id] : 0xffffffffu; };

  uint32_t maxg = 0; for (const Occ& o : occ) if (o.g > maxg) maxg = o.g;
  std::unordered_map<uint32_t, uint32_t> g_of_rep;
  for (const Occ& o : occ) if (o.flag == 0 && !g_of_rep.count(o.sym)) g_of_rep[o.sym] = o.g;
  std::vector<Group> groups((size_t)maxg + 1); std::vector<char> gused(groups.size(), 0);
  for (const Group& fg : file_groups) { auto it = g_of_rep.find(fg.rep); if (it != g_of_rep.end()) { groups[it->second] = fg; gused[it->second] = 1; } }
  for (size_t gi = 0; gi < groups.size(); ++gi) {
    if (!gused[gi]) continue;
    Group& G = groups[gi]; G.rep = trank(G.rep);
    std::vector<uint32_t> nm, nc;
    for (size_t i = 0; i < G.mems.size(); ++i) { uint32_t r = trank(G.mems[i]); if (r == 0xffffffffu) continue; nm.push_back(r); nc.push_back(G.cnt[i]); }
    G.mems.swap(nm); G.cnt.swap(nc);
    std::sort(G.mems.begin(), G.mems.end()); G.mems.erase(std::unique(G.mems.begin(), G.mems.end()), G.mems.end());
    if (G.rep == 0xffffffffu) { G.mems.clear(); G.cnt.clear(); }
  }

  std::vector<uint32_t> first_tok(order.size(), 0xffffffffu);
  for (uint32_t i = 0; i < words.size(); ++i) { uint32_t r = w2rank[words[i].lower]; if (first_tok[r] == 0xffffffffu) first_tok[r] = i; }
  std::vector<std::vector<uint32_t>> occpos(order.size());
  for (uint32_t i = 0; i < words.size(); ++i) occpos[w2rank[words[i].lower]].push_back(i);
  std::vector<std::vector<const Occ*>> gocc(groups.size());
  for (const Occ& o : occ) if (o.g < gocc.size()) gocc[o.g].push_back(&o);

  // used members per (group, article)
  std::unordered_map<uint64_t, std::unordered_set<uint32_t>> used;
  for (const Occ& o : occ) if (o.flag == 1) { uint32_t m = trank(o.sym); if (m != 0xffffffffu) used[Key(o.g, o.art)].insert(m); }
  // anchored members per (group, article): first occurrence of the member in T
  // ANCHOR is per article: the first occurrence of a member *inside each
  // article* is kept in T.  Build that from T; no member identity is shipped.
  std::unordered_map<uint64_t, uint32_t> first_art_tok;
  for (uint32_t i = 0; i < words.size(); ++i) {
    uint32_t r = w2rank[words[i].lower];
    uint64_t k = Key(r, words[i].art);
    if (!first_art_tok.count(k)) first_art_tok[k] = i;
  }
  const bool GROUPFREE = getenv("GROUPFREE") != nullptr;
  const bool ADAPT = getenv("ADAPT") != nullptr;
  std::unordered_map<uint32_t, std::unordered_set<uint32_t>> anch_all;
  if (GROUPFREE || ADAPT) for (auto& kv : first_art_tok)
    anch_all[(uint32_t)(kv.first & 0xffffffffu)].insert((uint32_t)(kv.first >> 32));
  std::vector<std::vector<uint32_t>> memgroups(order.size());
  for (uint32_t g = 0; g < groups.size(); ++g)
    if (gused[g]) for (uint32_t m : groups[g].mems) if (m < memgroups.size()) memgroups[m].push_back(g);
  std::unordered_map<uint64_t, std::unordered_set<uint32_t>> anch;
  for (auto& kv : first_art_tok) {
    uint32_t r = (uint32_t)(kv.first >> 32), art = (uint32_t)(kv.first & 0xffffffffu);
    for (uint32_t g : memgroups[r]) anch[Key(g, art)].insert(r);
  }
  // mapping = used - anchored
  auto anch_union = [&](uint32_t g, uint32_t art) {
    std::vector<uint32_t> c;
    uint32_t lo = art > 1 ? art - 1 : 0;
    for (uint32_t a = lo; a <= art + 2; ++a) {
      auto ia = anch.find(Key(g, a));
      if (ia != anch.end()) c.insert(c.end(), ia->second.begin(), ia->second.end());
    }
    std::sort(c.begin(), c.end());
    c.erase(std::unique(c.begin(), c.end()), c.end());
    return c;
  };
  std::map<uint64_t, std::vector<uint32_t>> diff;
  size_t map_entries = 0;
  for (auto& kv : used) {
    if (GROUPFREE || ADAPT) continue;
    std::vector<uint32_t> c = anch_union((uint32_t)(kv.first >> 32), (uint32_t)(kv.first & 0xffffffffu));
    std::vector<uint32_t> d;
    for (uint32_t m : kv.second) if (!std::binary_search(c.begin(), c.end(), m)) d.push_back(m);
    if (!d.empty()) { std::sort(d.begin(), d.end()); diff[kv.first] = d; map_entries += d.size(); }
  }
  auto cand_for = [&](uint32_t g, uint32_t art) {
    if (GROUPFREE || ADAPT) {
      std::vector<uint32_t> c;
      uint32_t lo = art > 1 ? art - 1 : 0;
      for (uint32_t a = lo; a <= art + 2; ++a) {
        auto it = anch_all.find(a);
        if (it != anch_all.end()) c.insert(c.end(), it->second.begin(), it->second.end());
      }
      std::sort(c.begin(), c.end());
      c.erase(std::unique(c.begin(), c.end()), c.end());
      return c;
    }
    std::vector<uint32_t> c = anch_union(g, art);
    auto id = diff.find(Key(g, art));
    if (id != diff.end()) c.insert(c.end(), id->second.begin(), id->second.end());
    std::sort(c.begin(), c.end());
    c.erase(std::unique(c.begin(), c.end()), c.end());
    return c;
  };

  std::string stream;
  if (enc) {
    PutVar(&stream, (uint64_t)diff.size());
    for (auto& kv : diff) {
      PutVar(&stream, (uint64_t)(kv.first >> 32));
      PutVar(&stream, (uint64_t)(kv.first & 0xffffffffu));
      PutVar(&stream, (uint64_t)kv.second.size());
      for (uint32_t m : kv.second) PutVar(&stream, (uint64_t)m);
    }
    uint64_t free_n = 0, multi_n = 0, repl_n = 0, mism = 0;
    std::unordered_map<uint32_t, std::vector<uint32_t>> derived;
    for (uint32_t g = 0; g < groups.size(); ++g) {
      if (!gused[g]) continue;
      size_t kk = 0;
      for (const Occ* o : gocc[g]) {
        if (o->flag == 0) continue;
        ++repl_n;
        uint32_t m = trank(o->sym);
        if (m == 0xffffffffu) { ++mism; continue; }
        if (ADAPT) {
          auto& D = derived[g];
          auto dit = std::find(D.begin(), D.end(), m);
          if (dit != D.end()) { PutVar(&stream, (uint64_t)(dit - D.begin()) + 1); ++multi_n; continue; }
          std::vector<uint32_t> c = cand_for(g, o->art);
          auto it = std::lower_bound(c.begin(), c.end(), m);
          PutVar(&stream, 0);
          if (it == c.end() || *it != m) { PutVar(&stream, 0); PutVar(&stream, (uint64_t)m); ++mism; }
          else PutVar(&stream, (uint64_t)(it - c.begin()) + 1);
          D.push_back(m); ++multi_n; continue;
        }
        std::vector<uint32_t> c = cand_for(g, o->art);
        auto it = std::lower_bound(c.begin(), c.end(), m);
        if (it == c.end() || *it != m) {
          ++mism; PutVar(&stream, 0); PutVar(&stream, (uint64_t)m); continue;
        }
        if (c.size() == 1) { ++free_n; continue; }
        PutVar(&stream, (uint64_t)(it - c.begin()) + 1); ++multi_n;
      }
    }
    FILE* f = fopen(argv[5], "wb");
    if (f) { fwrite(stream.data(), 1, stream.size(), f); fclose(f); }
    fprintf(stderr, "article: mapkeys=%zu mapentries=%zu free=%llu multi=%llu repl=%llu mism=%llu stream=%zu (%.3f MB)\n",
        diff.size(), map_entries, (unsigned long long)free_n, (unsigned long long)multi_n,
        (unsigned long long)repl_n, (unsigned long long)mism, stream.size(), stream.size() / 1048576.0);
    return mism ? 3 : 0;
  }

  // decode: read mapping, then occurrence indices
  size_t sp = 0; uint64_t nkeys = 0;
  if (!GetVar(sb, &sp, &nkeys)) { fprintf(stderr, "stream short\n"); return 1; }
  for (uint64_t i = 0; i < nkeys; ++i) {
    uint64_t g = 0, a = 0, n = 0;
    if (!GetVar(sb, &sp, &g) || !GetVar(sb, &sp, &a) || !GetVar(sb, &sp, &n)) { fprintf(stderr, "map short\n"); return 1; }
    std::vector<uint32_t> d;
    for (uint64_t k = 0; k < n; ++k) { uint64_t m = 0; if (!GetVar(sb, &sp, &m)) return 1; d.push_back((uint32_t)m); }
    std::sort(d.begin(), d.end()); diff[Key((uint32_t)g, (uint32_t)a)] = std::move(d);
  }
  std::unordered_map<uint32_t, uint32_t> repl;  // token index -> member T rank
  std::unordered_map<uint32_t, std::vector<uint32_t>> derived;
  uint64_t free_n = 0, multi_n = 0, repl_n = 0, mism = 0;
  for (uint32_t g = 0; g < groups.size(); ++g) {
    if (!gused[g]) continue;
    size_t kk = 0;
    for (const Occ* o : gocc[g]) {
      if (kk >= occpos[groups[g].rep].size()) break;
      uint32_t wi = occpos[groups[g].rep][kk++];
      if (o->flag == 0) continue;
      ++repl_n;
      if (ADAPT) {
        uint64_t v = 0;
        if (!GetVar(sb, &sp, &v)) { fprintf(stderr, "stream short at repl\n"); return 1; }
        uint32_t m = 0xffffffffu;
        if (v == 0) {
          uint64_t iv = 0;
          if (!GetVar(sb, &sp, &iv)) return 1;
          if (iv == 0) { uint64_t gv = 0; if (!GetVar(sb, &sp, &gv)) return 1; m = (uint32_t)gv; ++mism; }
          else {
            std::vector<uint32_t> c = cand_for(g, o->art);
            size_t idx = (size_t)(iv - 1);
            if (idx >= c.size()) { fprintf(stderr, "bad new index\n"); return 1; }
            m = c[idx];
          }
          derived[g].push_back(m);
        } else {
          auto& D = derived[g];
          size_t idx = (size_t)(v - 1);
          if (idx >= D.size()) { fprintf(stderr, "bad derived index\n"); return 1; }
          m = D[idx];
        }
        ++multi_n;
        if (m == 0xffffffffu || m >= order.size()) { ++mism; continue; }
        repl[wi] = m; continue;
      }
      std::vector<uint32_t> c = cand_for(g, o->art);
      uint32_t m = 0xffffffffu;
      if (c.size() == 1) { m = c[0]; ++free_n; }
      else {
        uint64_t v = 0;
        if (!GetVar(sb, &sp, &v)) { fprintf(stderr, "stream short at repl\n"); return 1; }
        if (v == 0) { uint64_t gv = 0; if (!GetVar(sb, &sp, &gv)) return 1; m = (uint32_t)gv; ++mism; }
        else {
          size_t idx = (size_t)(v - 1);
          if (idx >= c.size()) { fprintf(stderr, "bad index g=%u art=%u c=%zu idx=%zu\n", g, o->art, c.size(), idx); return 1; }
          m = c[idx]; ++multi_n;
        }
      }
      if (m == 0xffffffffu || m >= order.size()) { ++mism; continue; }
      repl[wi] = m;
    }
  }
  std::string out; out.reserve(T.size()); size_t pos = 0;
  for (uint32_t i = 0; i < words.size(); ++i) {
    const Token& w = words[i]; out.append(T, pos, w.start - pos);
    auto it = repl.find(i);
    if (it == repl.end()) out.append(T, w.start, w.end - w.start);
    else {
      std::string mw = order[it->second];
      if (w.nu > 1) { for (char& c : mw) if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A'); }
      else if (w.nu == 1 && !mw.empty() && mw[0] >= 'a' && mw[0] <= 'z') mw[0] = (char)(mw[0] - 'a' + 'A');
      out += mw;
    }
    pos = w.end;
  }
  out.append(T, pos, T.size() - pos);
  FILE* f = fopen(argv[6], "wb");
  if (f) { fwrite(out.data(), 1, out.size(), f); fclose(f); }
  fprintf(stderr, "article: free=%llu multi=%llu repl=%llu mism=%llu T=%zu out=%zu\n",
      (unsigned long long)free_n, (unsigned long long)multi_n,
      (unsigned long long)repl_n, (unsigned long long)mism, T.size(), out.size());
  if (argc >= 8) {
    std::string body;
    if (ReadFile(argv[7], &body)) {
      fprintf(stderr, "article: body %zu %s\n", body.size(), out == body ? "PASS" : "FAIL");
      return out == body ? 0 : 3;
    }
  }
  return 0;
}
