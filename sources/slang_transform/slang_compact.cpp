// Article-local SLANG identity codec (proof tool).
//
//   slang_compact -e <T> <groups> <occ> <stream>
//   slang_compact -d <T> <groups> <occ> <stream> <body> [orig]
//
// T       : transformed text (rr_T)
// groups  : "SLGP" + per group: rep(u32) nm(u32) (member(u32) count(u32))*
// occ     : 13B (g,art,sym,flag) or 21B (+ u64 pos) replacement records
// stream  : article-local member indices; a single-member article is free
//
// The member set for (group, article) is causal: members whose ANCHOR (first
// occurrence in T) is in the same article and before the current rep occurrence.
// If that set has one member, no bits are stored; otherwise the stream carries
// the member's index in the sorted set.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>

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
  uint32_t n = 0; memcpy(&n, b.data(), 4); size_t p = 4;
  v->reserve(n);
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

}  // namespace

int main(int argc, char** argv) {
  if (argc < 6) {
    fprintf(stderr, "usage: %s -e T groups occ stream | -d T groups occ stream body [orig]\n", argv[0]);
    return 2;
  }
  const bool enc = strcmp(argv[1], "-e") == 0;
  std::string T, gb, ob, sb;
  if (!ReadFile(argv[2], &T) || !ReadFile(argv[3], &gb) || !ReadFile(argv[4], &ob)) {
    fprintf(stderr, "read fail\n"); return 1;
  }
  if (!enc && !ReadFile(argv[5], &sb)) { fprintf(stderr, "stream read fail\n"); return 1; }

  std::vector<Group> file_groups;
  std::vector<Occ> occ;
  if (!ReadGroups(gb, &file_groups) || !ReadOcc(ob, &occ)) { fprintf(stderr, "bad groups/occ\n"); return 1; }
  // The current SLGP writer omits the group id and skips empty groups.  Recover
  // the id from the occ records (the flag=0 symbol is the group representative).
  uint32_t maxg = 0; for (const Occ& o : occ) if (o.g > maxg) maxg = o.g;
  std::unordered_map<uint32_t, uint32_t> g_of_rep;
  for (const Occ& o : occ) if (o.flag == 0 && !g_of_rep.count(o.sym)) g_of_rep[o.sym] = o.g;
  std::vector<Group> groups((size_t)maxg + 1);
  std::vector<char> gused(groups.size(), 0);
  for (const Group& fg : file_groups) {
    auto it = g_of_rep.find(fg.rep);
    if (it == g_of_rep.end()) continue;
    groups[it->second] = fg; gused[it->second] = 1;
  }

  std::vector<Token> words = Segment(T, 64);
  std::vector<std::string> order; std::unordered_map<std::string, uint32_t> w2rank;
  for (const Token& w : words) {
    if (w2rank.find(w.lower) == w2rank.end()) { w2rank[w.lower] = (uint32_t)order.size(); order.push_back(w.lower); }
  }
  std::vector<std::string> id2word;
  std::vector<uint32_t> id2rank;
  if (const char* ip = getenv("SLANG_IDS")) {
    std::string ib;
    if (ReadFile(ip, &ib) && ReadIds(ib, &id2word)) {
      id2rank.assign(id2word.size(), 0xffffffffu);
      for (size_t i = 0; i < id2word.size(); ++i) {
        auto it = w2rank.find(id2word[i]);
        if (it != w2rank.end()) id2rank[i] = it->second;
      }
    }
  }
  auto trank = [&](uint32_t id) -> uint32_t {
    if (id2rank.empty()) return id;
    return id < id2rank.size() ? id2rank[id] : 0xffffffffu;
  };

  for (size_t gi = 0; gi < groups.size(); ++gi) {
    if (!gused[gi]) continue;
    Group& G = groups[gi];
    G.rep = trank(G.rep);
    std::vector<uint32_t> nm, nc;
    for (size_t i = 0; i < G.mems.size(); ++i) {
      uint32_t r = trank(G.mems[i]);
      if (r == 0xffffffffu) continue;
      nm.push_back(r); nc.push_back(G.cnt[i]);
    }
    G.mems.swap(nm); G.cnt.swap(nc);
    if (G.rep == 0xffffffffu) { G.mems.clear(); G.cnt.clear(); }
  }

  std::vector<uint32_t> page_pos;
  { const char* p = T.data(); for (size_t i = 0; i < T.size(); ++i) if ((unsigned char)p[i] == 3) page_pos.push_back((uint32_t)i); }
  for (Token& w : words) w.art = (uint32_t)(std::upper_bound(page_pos.begin(), page_pos.end(), (uint32_t)w.start) - page_pos.begin());

  // word rank -> first token index (the ANCHOR)
  std::vector<uint32_t> first_tok(order.size(), 0xffffffffu);
  for (uint32_t i = 0; i < words.size(); ++i) {
    uint32_t r = w2rank[words[i].lower];
    if (first_tok[r] == 0xffffffffu) first_tok[r] = i;
  }
  // word rank -> token indices
  std::vector<std::vector<uint32_t>> occpos(order.size());
  for (uint32_t i = 0; i < words.size(); ++i) occpos[w2rank[words[i].lower]].push_back(i);

  // occ by group, file order
  std::vector<std::vector<const Occ*>> gocc(groups.size());
  for (const Occ& o : occ) if (o.g < gocc.size()) gocc[o.g].push_back(&o);

  std::string stream;
  size_t sp = 0;
  uint64_t free_n = 0, multi_n = 0, repl_n = 0, mismatch = 0;
  std::string out; out.reserve(T.size());
  size_t pos = 0;

  if (enc) {
  for (uint32_t g = 0; g < groups.size(); ++g) {
    const Group& G = groups[g];
    if (G.rep >= order.size()) continue;
    const std::string& rw = order[G.rep];
    auto it = occpos[G.rep].begin();
    const auto& seq = gocc[g];
    // Align the occ sequence with the rep word occurrences in T.
    for (size_t k = 0; k < seq.size(); ++k) {
      if (it == occpos[G.rep].end()) break;
      uint32_t wi = *it++;
      const Occ* o = seq[k];
      repl_n += (o->flag != 0);
      if (o->flag == 0) continue;
      // causal member set: anchors in the same article before this occurrence
      std::vector<uint32_t> cand;
      for (uint32_t m : G.mems) {
        if (m >= order.size()) continue;
        uint32_t ft = first_tok[m];
        if (ft == 0xffffffffu || ft >= wi) continue;
        cand.push_back(m);
      }
      std::sort(cand.begin(), cand.end());
      cand.erase(std::unique(cand.begin(), cand.end()), cand.end());
      if (cand.empty()) { ++mismatch; continue; }
      uint32_t osym = trank(o->sym); if (osym >= order.size()) { ++mismatch; continue; }
      if (enc) {
        if (cand.size() == 1) {
          if (cand[0] != osym) ++mismatch;
          ++free_n;
        } else {
          auto jt = std::lower_bound(cand.begin(), cand.end(), osym);
          if (jt == cand.end() || *jt != osym) { ++mismatch; PutVar(&stream, 0); }
          else { uint64_t idxw=(uint64_t)(jt - cand.begin()) + 1; PutVar(&stream, idxw); ++multi_n; }
        }
      } else {
        uint32_t m = 0xffffffffu;
        if (cand.size() == 1) { m = cand[0]; ++free_n; }
        else {
          uint64_t v = 0;
          if (!GetVar(sb, &sp, &v)) { fprintf(stderr, "stream short\n"); return 1; }
          if (v == 0) { ++mismatch; continue; }
          size_t idx = (size_t)(v - 1);
          if (idx >= cand.size()) { fprintf(stderr, "bad index g=%u k=%zu wi=%u cand=%zu idx=%zu v=%llu\n", g, k, wi, cand.size(), idx, (unsigned long long)v); return 1; }
          m = cand[idx]; ++multi_n;
        }
        if (m >= order.size()) { ++mismatch; continue; }
        // replacement is applied later during the output walk
        o = o;  // keep
        // store member for this token: reuse an unordered_map token->member
        // (handled below via a per-token map)
        // This branch is filled after the loop; see repl map.
      }
    }
  }

  }

  // Decode needs token -> member; redo the deterministic walk once, applying.
  if (!enc) {
    sp = 0;
    std::unordered_map<uint32_t, uint32_t> repl;  // token index -> member id
    free_n = multi_n = repl_n = mismatch = 0;
    for (uint32_t g = 0; g < groups.size(); ++g) {
      const Group& G = groups[g];
      if (G.rep >= order.size()) continue;
      const auto& seq = gocc[g];
      size_t kk = 0;
      for (size_t k = 0; k < seq.size(); ++k) {
        if (kk >= occpos[G.rep].size()) break;
        uint32_t wi = occpos[G.rep][kk++];
        const Occ* o = seq[k];
        repl_n += (o->flag != 0);
        if (o->flag == 0) continue;
        std::vector<uint32_t> cand;
        for (uint32_t m : G.mems) {
          if (m >= order.size()) continue;
          uint32_t ft = first_tok[m];
          if (ft == 0xffffffffu || ft >= wi) continue;
            cand.push_back(m);
        }
        std::sort(cand.begin(), cand.end());
        cand.erase(std::unique(cand.begin(), cand.end()), cand.end());
        if (cand.empty()) { ++mismatch; continue; }
        uint32_t m = 0xffffffffu;
        if (cand.size() == 1) { m = cand[0]; ++free_n; }
        else {
          uint64_t v = 0;
          if (!GetVar(sb, &sp, &v)) { fprintf(stderr, "stream short\n"); return 1; }
          if (v == 0) { ++mismatch; continue; }
          size_t idx = (size_t)(v - 1);
          if (idx >= cand.size()) { fprintf(stderr, "bad index g=%u k=%zu wi=%u cand=%zu idx=%zu v=%llu\n", g, k, wi, cand.size(), idx, (unsigned long long)v); return 1; }
          m = cand[idx]; ++multi_n;
        }
        if (m >= order.size()) { ++mismatch; continue; }
        repl[wi] = m;
      }
    }
    pos = 0;
    for (uint32_t i = 0; i < words.size(); ++i) {
      const Token& w = words[i];
      out.append(T, pos, w.start - pos);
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
    fprintf(stderr, "compact: free=%llu multi=%llu repl=%llu mismatch=%llu T=%zu out=%zu\n",
        (unsigned long long)free_n, (unsigned long long)multi_n,
        (unsigned long long)repl_n, (unsigned long long)mismatch, T.size(), out.size());
    if (argc >= 8) {
      std::string body;
      if (ReadFile(argv[7], &body)) {
        fprintf(stderr, "compact: body %zu %s\n", body.size(), out == body ? "PASS" : "FAIL");
        return out == body ? 0 : 3;
      }
    }
    return 0;
  }

  FILE* f = fopen(argv[5], "wb");
  if (f) { fwrite(stream.data(), 1, stream.size(), f); fclose(f); }
  fprintf(stderr, "compact: free=%llu multi=%llu repl=%llu mismatch=%llu stream=%zu (%.3f MB)\n",
      (unsigned long long)free_n, (unsigned long long)multi_n,
      (unsigned long long)repl_n, (unsigned long long)mismatch,
      stream.size(), stream.size() / 1048576.0);
  return mismatch ? 3 : 0;
}
