// Fast SLANG inverse for position-carrying occ records: T + ids + occ(pos) -> body.
// Avoids the 129M-token Segment vector (the 10.96 GB peak) and only keeps the
// exact replacement spans. Falls back to the word path for 13-byte occ.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>

namespace {
struct Token { std::string lower; size_t start, end; int nu; };
bool ReadFile(const char* p, std::string* o) {
  FILE* f = fopen(p, "rb"); if (!f) return false;
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  o->resize((size_t)(n > 0 ? n : 0));
  if (!o->empty() && fread(&(*o)[0], 1, o->size(), f) != o->size()) { fclose(f); return false; }
  fclose(f); return true;
}
bool ReadIds(const std::string& b, std::vector<std::string>* v) {
  if (b.size() < 4) return false; uint32_t n = 0; memcpy(&n, b.data(), 4); size_t p = 4;
  v->reserve(n);
  for (uint32_t k = 0; k < n; ++k) {
    if (p + 4 > b.size()) return false; uint32_t l = 0; memcpy(&l, &b[p], 4); p += 4;
    if (p + l > b.size()) return false; v->emplace_back(&b[p], l); p += l;
  }
  return true;
}
struct Occ { uint32_t group, article, sym; unsigned char flag; uint64_t pos; bool has_pos; };
bool ReadOcc(const std::string& b, std::vector<Occ>* v) {
  size_t rec = (b.size() % 21 == 0) ? 21 : 13;
  if (b.size() % rec != 0) return false; size_t n = b.size() / rec; v->reserve(n);
  const unsigned char* p = (const unsigned char*)b.data();
  for (size_t k = 0; k < n; ++k) {
    Occ o; memcpy(&o.group,p,4); memcpy(&o.article,p+4,4); memcpy(&o.sym,p+8,4); o.flag=p[12];
    o.pos = 0; o.has_pos = (rec == 21); if (rec == 21) memcpy(&o.pos,p+13,8);
    v->push_back(o); p += rec;
  }
  return true;
}
std::string ApplyCase(const std::string& mw, const char* seg, size_t n) {
  bool any=false, allup=true, firstup=(n>0), upper_after_first=false;
  for (size_t i=0;i<n;++i){ unsigned char c=seg[i];
    if(c>='A'&&c<='Z'){any=true; if(i>0)upper_after_first=true;}
    else if(c>='a'&&c<='z'){any=true;allup=false;} }
  for(size_t i=0;i<n;++i){ unsigned char c=seg[i];
    if(c>='a'&&c<='z'){firstup=false;break;} if(c>='A'&&c<='Z')break; }
  std::string o=mw;
  if(any&&allup){ for(char&c:o) if(c>='a'&&c<='z') c=(char)(c-'a'+'A'); }
  else if(firstup&&!upper_after_first){ if(!o.empty()&&o[0]>='a'&&o[0]<='z') o[0]=(char)(o[0]-'a'+'A'); }
  return o;
}
struct ByteRep { uint64_t pos; uint32_t member_id; uint32_t rwlen; };
std::vector<Token> Segment(const std::string& t, size_t maxword) {
  std::vector<Token> out; size_t i=0,n=t.size(),s=(size_t)-1; int nu=0,nl=0; std::string low;
  auto flush=[&](){ if(s!=(size_t)-1) out.push_back({low,s,i,nu}); s=(size_t)-1; nu=0;nl=0;low.clear(); };
  while(i<n){ unsigned char c=(unsigned char)t[i];
    if(low.size()>maxword){ flush(); s=i;
      if(c>='a'&&c<='z'){low.push_back((char)c);nl=1;} else if(c>='A'&&c<='Z'){low.push_back((char)(c+32));nu=1;} ++i; continue; }
    if(c>='a'&&c<='z'){ if(nu>1){flush();s=i;low.push_back((char)c);nl=1;} else {if(s==(size_t)-1)s=i;low.push_back((char)c);++nl;} }
    else if(c>='A'&&c<='Z'){ if(nl>0){flush();s=i;low.push_back((char)(c+32));nu=1;} else {if(s==(size_t)-1)s=i;low.push_back((char)(c+32));++nu;} }
    else flush(); ++i; }
  flush(); return out;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 5) { fprintf(stderr, "usage: %s <T> <out> <ids> <occ> [body]\n", argv[0]); return 2; }
  std::string T, idsb, occb;
  if (!ReadFile(argv[1],&T)||!ReadFile(argv[3],&idsb)||!ReadFile(argv[4],&occb)) { fprintf(stderr,"read fail\n"); return 1; }
  std::vector<std::string> id2word; std::vector<Occ> occ;
  if (!ReadIds(idsb,&id2word)||!ReadOcc(occb,&occ)) { fprintf(stderr,"bad ids/occ\n"); return 1; }
  const bool has_pos = !occ.empty() && occ[0].has_pos;
  std::unordered_map<uint32_t,uint32_t> grep;
  { std::string gb; if (ReadFile("slang_groups.bin",&gb) && gb.size()>=4 && !memcmp(gb.data(),"SLGP",4)) {
      std::vector<uint32_t> frep; size_t p=4;
      while(p+8<=gb.size()){ uint32_t rep,nm; memcpy(&rep,&gb[p],4); memcpy(&nm,&gb[p+4],4); p+=8+8ull*nm; frep.push_back(rep); }
      std::vector<char> has1(occ.empty()?0:0);
      uint32_t maxg=0; for(auto&o:occ) if(o.group>maxg)maxg=o.group;
      std::vector<char> f1((size_t)maxg+1,0); for(auto&o:occ) if(o.flag) f1[o.group]=1;
      size_t fi=0; for(uint32_t g=0; g<=maxg; ++g) if(f1[g] && fi<frep.size()) grep[g]=frep[fi++];
  } }

  std::string out; out.reserve(T.size());
  if (has_pos) {
    std::unordered_map<uint32_t, std::vector<const Occ*>> grp;
    grp.reserve(occ.size());
    for (const Occ& o : occ) grp[o.group].push_back(&o);
    std::vector<ByteRep> breps; breps.reserve(occ.size());
    for (auto& kv : grp) {
      const auto& seq = kv.second;
      uint32_t rep = 0xffffffffu;
      for (const Occ* o : seq) if (o->flag == 0) { rep = o->sym; break; }
      if (rep >= id2word.size()) { auto it=grep.find(kv.first); if(it!=grep.end()) rep=it->second; }
      if (rep >= id2word.size()) continue;
      const size_t rwlen = id2word[rep].size();
      for (const Occ* o : seq)
        if (o->flag == 1 && o->sym < id2word.size())
          breps.push_back({o->pos, o->sym, (uint32_t)rwlen});
    }
    std::sort(breps.begin(), breps.end(), [](const ByteRep&a,const ByteRep&b){return a.pos<b.pos;});
    size_t pos=0, applied=0;
    for (const ByteRep& b : breps) {
      if (b.pos < pos || b.pos + b.rwlen > T.size()) continue;
      out.append(T, pos, b.pos - pos);
      out += ApplyCase(id2word[b.member_id], T.data() + b.pos, b.rwlen);
      pos = b.pos + b.rwlen; ++applied;
    }
    out.append(T, pos, T.size() - pos);
    fprintf(stderr, "slang_restore_fast: groups=%zu replacements=%zu T=%zu out=%zu\n",
        grp.size(), applied, T.size(), out.size());
  } else {
    std::vector<Token> words = Segment(T, 64);
    std::vector<std::string> order; std::unordered_map<std::string,uint32_t> w2rank;
    for (const Token& w : words) if (w2rank.find(w.lower)==w2rank.end()) { w2rank[w.lower]=(uint32_t)order.size(); order.push_back(w.lower); }
    std::vector<uint32_t> id_rank(id2word.size(),0xffffffffu);
    for (size_t i=0;i<id2word.size();++i){ auto it=w2rank.find(id2word[i]); if(it!=w2rank.end()) id_rank[i]=it->second; }
    std::unordered_map<uint32_t,std::vector<const Occ*>> grp;
    for (const Occ& o:occ) grp[o.group].push_back(&o);
    std::unordered_map<std::string,std::vector<uint32_t>> occpos;
    for (uint32_t wi=0; wi<words.size(); ++wi) occpos[words[wi].lower].push_back(wi);
    std::unordered_map<uint32_t,std::string> repl; size_t replacements=0;
    for (auto& kv:grp){ const auto& seq=kv.second; uint32_t rr=0xffffffffu;
      for(const Occ* o:seq) if(o->flag==0&&o->sym<id_rank.size()){rr=id_rank[o->sym];break;}
      if(rr==0xffffffffu||rr>=order.size()) continue; const std::string& rw=order[rr];
      auto it=occpos.find(rw); if(it==occpos.end()||it->second.size()<seq.size()) continue;
      for(size_t k=0;k<seq.size();++k){ const Occ* o=seq[k];
        if(o->flag==1&&o->sym<id2word.size()){ repl[it->second[k]]=id2word[o->sym]; ++replacements; } } }
    size_t pos=0;
    for (uint32_t wi=0; wi<words.size(); ++wi) { const Token& w=words[wi];
      out.append(T,pos,w.start-pos); auto it=repl.find(wi);
      if(it==repl.end()) out.append(T,w.start,w.end-w.start);
      else { std::string mw=it->second; if(w.nu>1){for(char&c:mw)c=(char)(c-'a'+'A');}
             else if(w.nu==1&&!mw.empty()) mw[0]=(char)(mw[0]-'a'+'A'); out+=mw; }
      pos=w.end; }
    out.append(T,pos,T.size()-pos);
    fprintf(stderr,"slang_restore_fast: wordpath groups=%zu replacements=%zu T=%zu out=%zu\n",
        grp.size(),replacements,T.size(),out.size());
  }
  FILE* f=fopen(argv[2],"wb"); if(!f) return 1;
  if(!out.empty()&&fwrite(out.data(),1,out.size(),f)!=out.size()){fclose(f);return 1;}
  fclose(f);
  if(argc>=6){ std::string body; if(ReadFile(argv[5],&body)){ fprintf(stderr,"body %zu %s\n",body.size(),out==body?"PASS":"FAIL"); return out==body?0:3; } }
  return 0;
}
