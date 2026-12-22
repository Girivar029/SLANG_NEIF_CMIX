// Semantic RR transform — end-to-end implementation with exact reconstruction.
//   semantic clusters -> per-cluster representative (an existing WRT codeword)
//   -> raw-text substitution -> real WRT encode -> WRT decode -> restore -> cmp
// No CMIX/RATA. Metadata (the per-occurrence member reference) is not charged.
//
// Build: clang++ -O2 -std=c++17 slang_rr_transform.cpp -o slang_rr_transform
// Usage: slang_rr_transform <enwik9> <english.dic> [outdir]

#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <array>
#include <functional>
#include <deque>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <cmath>
#include <chrono>

typedef uint8_t  u8;
typedef uint32_t u32;
typedef uint64_t u64;

namespace wrt {
const u8 kCapitalized=0x40,kUppercase=0x07,kEndUpper=0x06,kEscape=0x0C;
inline int remap_c(int c){
  if(c>='{'&&c<127)c+='P'-'{'; else if(c>='P'&&c<'T')c-='P'-'{';
  else if((c>=':'&&c<='?')||(c>='J'&&c<='O'))c^=0x70;
  if(c=='X'||c=='`')c^='X'^'`'; return c; }
struct Dict {
  std::unordered_map<std::string,u32> byte_map;
  std::unordered_map<u32,std::string> reverse_map;
  std::unordered_map<std::string,u32> rank;
  u32 longest_word=0;
  void build(const std::string& dic){ int lc=0; const int B1=80,B2=B1+3840,B3=B2+40960,B4=B3+20480; std::string line;
    auto emit=[&](const std::string& w){ if(w.size()>longest_word)longest_word=(u32)w.size(); u32 b=0;
      if(lc<B1)b=0x80+lc; else if(lc<B2){b=0xD0+((lc-B1)/80);b+=(0x80+((lc-B1)%80))<<8;}
      else if(lc<B3){b=0xF0+(((lc-B2)/80)/32);b+=(0xD0+(((lc-B2)/80)%32))<<8;b+=(0x80+((lc-B2)%80))<<16;}
      else if(lc<B4){int j=lc-B3;b=0xF0+(j/1280);b+=(0xF0+((j/80)%16))<<8;b+=(0x80+(j%80))<<16;}
      byte_map[w]=b; reverse_map[b]=w; rank[w]=(u32)lc; ++lc; };
    for(size_t i=0;i<dic.size();++i){ unsigned char c=(unsigned char)dic[i];
      if(c>='a'&&c<='z')line+=(char)c; else if(!line.empty()){emit(line);line.clear();} }
    if(!line.empty())emit(line); }
  static void enc_bytes(u32 b,std::string&o){ o.push_back((char)(b&0xFF));
    if(b&0xFF00)o.push_back((char)((b&0xFF00)>>8)); else return;
    if(b&0xFF0000)o.push_back((char)((b&0xFF0000)>>16)); }
  static void enc_byte(u8 c,std::string&o){ if(c==kEndUpper||c==kEscape||c==kUppercase||c==kCapitalized||c>=0x80)o.push_back((char)kEscape); o.push_back((char)c); }
  bool enc_sub(const std::string&w,std::string&o)const{ if(w.size()<=7)return false;
    u32 size=(u32)w.size()-1; if(size>longest_word)size=longest_word;
    std::string suf=w.substr(w.size()-size,size);
    while(suf.size()>=7){ auto it=byte_map.find(suf); if(it!=byte_map.end()){
      for(size_t i=0;i<w.size()-suf.size();++i)o.push_back(w[i]); enc_bytes(it->second,o); return true;} suf.erase(0,1);}
    std::string pre=w.substr(0,size);
    while(pre.size()>=7){ auto it=byte_map.find(pre); if(it!=byte_map.end()){
      enc_bytes(it->second,o); for(size_t i=pre.size();i<w.size();++i)o.push_back(w[i]); return true;} pre.erase(pre.size()-1,1);}
    return false; }
  void enc_word(const std::string&w,int nu,bool nl,std::string&o)const{
    if(nu>1)o.push_back((char)kUppercase); else if(nu==1)o.push_back((char)kCapitalized);
    auto it=byte_map.find(w); if(it!=byte_map.end())enc_bytes(it->second,o);
    else if(!enc_sub(w,o))for(size_t i=0;i<w.size();++i)o.push_back(w[i]);
    if(nu>1&&nl)o.push_back((char)kEndUpper); }
  bool in_dict(const std::string&w)const{ return byte_map.count(w)>0; }
  u32 base_len(const std::string&w)const{ std::string o; enc_word(w,0,false,o); return (u32)o.size(); }
};
inline void remap(std::string&s){ for(size_t i=0;i<s.size();++i) s[i]=(char)remap_c((unsigned char)s[i]); }
}  // namespace wrt

static bool read_file(const char* p,std::string&o){ FILE*f=fopen(p,"rb"); if(!f){fprintf(stderr,"cannot open %s\n",p);return false;}
  fseek(f,0,SEEK_END); long long n=ftell(f); fseek(f,0,SEEK_SET); o.resize((size_t)n);
  size_t g=fread(&o[0],1,(size_t)n,f); fclose(f); return (long long)g==n; }
static inline u64 hsh(u64 x){ x^=x>>33;x*=0xff51afd7ed558ccdULL;x^=x>>33;x*=0xc4ceb9fe1a85ec53ULL;return x^(x>>33); }
static const std::unordered_set<std::string>& stopwords(){ static const std::unordered_set<std::string> s={
 "the","a","an","and","or","but","if","then","than","as","of","at","by","for","with","about","against","between","into","through","during","before","after","above","below","to","from","up","down","in","out","on","off","over","under","again","further","once","here","there","when","where","why","how","all","any","both","each","few","more","most","other","some","such","no","nor","not","only","own","same","so","too","very","can","will","just","don","should","now","i","me","my","myself","we","our","ours","ourselves","you","your","yours","yourself","yourselves","he","him","his","himself","she","her","hers","herself","it","its","itself","they","them","their","theirs","themselves","what","which","who","whom","this","that","these","those","am","is","are","was","were","be","been","being","have","has","had","having","do","does","did","doing","would","could","may","might","must","shall","us","also","however","therefore","thus","hence","while","because","although","though","since","until","unless","whether","either","neither","one","two","three","four","five","six","seven","eight","nine","ten","first","second","third","new","old","many","much","little","less","least","well","back","still","even","ever","never","always","often","sometimes","usually","generally","particularly","especially","including","included","include","includes","eg","ie","etc","ap","ref","ndash","mdash","http","https","www","com","org","html","htm","png","jpg","jpeg","gif","svg","pdf","url","cite","id","px","thumb","none","quot","lt","gt","amp","nbsp","br","hr","sub","sup","big","div","span","class","style","align","width","height","colspan","rowspan","valign","font","color","center","file","image","category","template","wikipedia","redirect","disambig","stub","birth","death","bda","bca","isbn","doi","pmid","txt","xml","css","js","json","wiki","mediawiki","en","de","fr","es","it","ru","zh","ja","s","t","d","ll","ve","re","m" }; return s; }
static const std::unordered_set<std::string>& noun_left(){ static const std::unordered_set<std::string> s={
 "the","a","an","this","that","these","those","his","her","its","their","our","your","my","some","any","no","every","each","all","both","such","another","other","one","two","three","four","five","six","seven","eight","nine","ten","many","few","several","various","numerous","of","in","on","at","to","for","with","by","from","into","about","over","under","between","among","through","during","after","before","against","within","without","across","behind","beyond","near","toward","towards","upon","per","via","despite","except","inside","outside","alongside","throughout","than","like","as","whose","which" }; return s; }
struct Occ{ u32 tok; u32 end; };

// LZMA-style range coder (used only for the metadata measurement)
struct RngEnc {
  uint64_t low=0, range=0xFFFFFFFFu, cache=0, cache_size=1; std::string out;
  void shift_low(){ if(low < 0xFF000000u){ out.push_back((unsigned char)cache);
      for(int i=0;i<(int)cache_size-1;i++) out.push_back(0xFF);
      cache=(low>>24)&0xFF; cache_size=0; } cache_size++; low=(low<<8)&0xFFFFFFFFULL; }
  void enc(uint32_t cum,uint32_t freq,uint32_t tot){ uint64_t r=range/tot; low+=r*cum; range=r*freq;
    while(range<(1u<<24)){ range<<=8; shift_low(); } }
  void flush(){ for(int i=0;i<5;i++) shift_low(); }
};
struct RngDec {
  uint32_t range=0xFFFFFFFFu, code=0; std::string in; size_t pos=0;
  void init(const std::string&s){ in=s; pos=0; code=0; for(int i=0;i<5;i++) code=(code<<8)|(uint8_t)in[pos++]; }
  uint8_t nb(){ return pos<in.size()?(uint8_t)in[pos++]:(uint8_t)0; }
  uint32_t getf(uint32_t tot){ return code/(range/=tot); }
  void dec(uint32_t cum,uint32_t freq,uint32_t tot){ code-=cum*range; range*=freq;
    while(range<(1u<<24)){ code=(code<<8)|nb(); range<<=8; } }
};

// WRT decode: inverse of remap(dict.Encode(text)) for a single TEXT block.
static std::string wrt_decode(const std::string& enc, const wrt::Dict& d){
  std::string out; out.reserve(enc.size()*3/2);
  std::string buf; size_t bi=0, i=0;
  auto nextc=[&]()->int{ int c=(unsigned char)enc[i++]; return wrt::remap_c(c); };
  bool up=false, cap=false;
  while(i<enc.size() || bi<buf.size()){
    if(bi>=buf.size()){ buf.clear(); bi=0;
      // read codes until the buffer holds at least one character (case/flag
      // codes emit no character, exactly like Dictionary::Decode's loop)
      while(buf.empty() && i<enc.size()){
        unsigned char c=(unsigned char)nextc();
        if(c==wrt::kEscape){ up=false; buf.push_back((char)nextc()); }
        else if(c==wrt::kUppercase) up=true;
        else if(c==wrt::kCapitalized) cap=true;
        else if(c==wrt::kEndUpper) up=false;
        else if(c>=0x80){ unsigned int bytes=c;
          if(c>0xCF){ c=(unsigned char)nextc(); bytes+=c<<8; if(c>0xCF){ c=(unsigned char)nextc(); bytes+=c<<16; } }
          auto it=d.reverse_map.find(bytes); if(it==d.reverse_map.end()){ fprintf(stderr,"decode: bad codeword %u\n",bytes); exit(2);} 
          std::string w=it->second;
          for(size_t k=0;k<w.size();++k){ char ch=w[k]; if(k==0&&cap){ch=(char)(ch-'a'+'A');cap=false;} if(up)ch=(char)(ch-'a'+'A'); buf.push_back(ch); } }
        else { if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z'))) up=false;
          if(cap||up) c=(c-'a')+'A'; if(cap) cap=false; buf.push_back((char)c); }
      }
    }
    if(bi<buf.size()) out.push_back(buf[bi++]); else break;
  }
  return out;
}

static void run_kmeans(const std::vector<float>& sig,int D,size_t K,const std::vector<u32>& train,std::vector<float>& C){
  C.assign((size_t)K*D,0.f);
  for(size_t k=0;k<K;++k){ u32 id=train[(size_t)((double)k*train.size()/K)]; memcpy(&C[k*D],&sig[(size_t)id*D],sizeof(float)*D); }
  std::vector<int> as(train.size(),0);
  for(int it=0;it<3;++it){ for(size_t ti=0;ti<train.size();++ti){ const float* v=&sig[(size_t)train[ti]*D]; float best=-1e30f; int bk=0;
      for(size_t k=0;k<K;++k){ const float* c=&C[k*D]; float dot=0; for(int d=0;d<D;++d)dot+=v[d]*c[d]; if(dot>best){best=dot;bk=(int)k;} } as[ti]=bk; }
    std::fill(C.begin(),C.end(),0.f);
    for(size_t ti=0;ti<train.size();++ti){ const float* v=&sig[(size_t)train[ti]*D]; float* c=&C[(size_t)as[ti]*D]; for(int d=0;d<D;++d)c[d]+=v[d]; }
    for(size_t k=0;k<K;++k){ float* c=&C[k*D]; double n2=0; for(int d=0;d<D;++d)n2+=(double)c[d]*c[d];
      if(n2>0){float inv=1.f/std::sqrt((float)n2); for(int d=0;d<D;++d)c[d]*=inv;} } }
}

int main(int argc,char**argv){
  if(argc<3){fprintf(stderr,
    "usage: %s <enwik9> <english.dic> [maxfreq] [rep_mode]\n"
    "  maxfreq   transform only identities with corpus frequency < maxfreq\n"
    "            (0 = no limit; default 250)\n"
    "  rep_mode  0 = representative is the cheapest existing WRT codeword\n"
    "            1 = representative is the most common member (default 1)\n"
    "  topk      members transformed per group, by total WRT saving\n"
    "            (1 = member identity is free; 0 = no limit; default 1)\n"
    "  metapath  metadata stream output path (default rr_metadata.bin)\n",argv[0]);return 1;}
  const u32 MAXFREQ = (argc>=4)? (u32)strtoul(argv[3],nullptr,10) : 100;
  const int REPMODE = (argc>=5)? atoi(argv[4]) : 1;
  const int TOPK = (argc>=6)? atoi(argv[5]) : 0;
  const std::string METAPATH = (argc>=7)? std::string(argv[6]) : std::string("rr_metadata.bin");
  size_t K = (argc>=8)? (size_t)strtoul(argv[7],nullptr,10) : 5000;
  std::string corpus,dicbuf; if(!read_file(argv[1],corpus))return 1; if(!read_file(argv[2],dicbuf))return 1;
  wrt::Dict dict; dict.build(dicbuf);
  auto t0=std::chrono::steady_clock::now();

  // --- self-test: encode/decode the first 5000 bytes
  { std::string s=corpus.substr(0,5000), e; e.reserve(4000);
    std::string w; int wu=0,wl=0; size_t n=s.size();
    for(size_t pos=0;pos<n;++pos){ unsigned char c=(unsigned char)s[pos]; bool adv=false;
      if(w.size()>dict.longest_word)adv=true;
      else if(c>='a'&&c<='z'){ if(wu>1)adv=true; else {++wl;w+=(char)c;} }
      else if(c>='A'&&c<='Z'){ if(wl>0)adv=true; else {++wu;w+=(char)(c-'A'+'a');} }
      else adv=true;
      if(pos==n-1&&!adv)dict.enc_word(w,wu,false,e);
      if(adv){ if(w.empty())wrt::Dict::enc_byte(c,e);
        else { bool nxt=(c>='a'&&c<='z'); dict.enc_word(w,wu,nxt,e); wl=0;wu=0;w.clear();
          if(nxt){++wl;w+=(char)c;} else if(c>='A'&&c<='Z'){++wu;w+=(char)(c-'A'+'a');} else wrt::Dict::enc_byte(c,e);
          if(pos==n-1&&!w.empty())dict.enc_word(w,wu,false,e); } } }
    wrt::remap(e);
    std::string d=wrt_decode(e,dict);
    fprintf(stderr,"SELFTEST %s\n", d==s?"PASS":"FAIL");
  }

  std::vector<u32> page_pos;
  { const char* p=corpus.data(); size_t n=corpus.size();
    for(size_t i=0;i<n;++i) if((unsigned char)p[i]==3) page_pos.push_back((u32)i); }

  std::string out; out.reserve(corpus.size()*6/10+16);
  std::vector<u32> tok_id; tok_id.reserve(corpus.size()/7);
  std::unordered_map<std::string,u32> intern; std::vector<std::string> id2word; std::vector<u32> freq; std::vector<u8> nflag;
  std::vector<Occ> occ; occ.reserve(corpus.size()/40);
  std::string word,prev_word; int nu=0,nl=0; u32 wstart=0;
  const auto&SW=stopwords(); const auto&NL=noun_left();
  // Default configuration (best measured at the true pipeline position):
  //   all content words (not just nouns), every word < MAXFREQ replaced
  //   (TOPK=0), group table stored as ranks. NOALLTOK reverts to noun-only.
  const bool ALLTOK=std::getenv("NOALLTOK")==nullptr;
  auto intern_id=[&](const std::string&w)->u32{ auto it=intern.find(w); if(it!=intern.end())return it->second;
    u32 id=(u32)id2word.size(); id2word.push_back(w); freq.push_back(0); nflag.push_back(0); intern.emplace(w,id); return id; };
  auto add_tok=[&](const std::string&w,u32 rs){ u32 id=intern_id(w); ++freq[id]; tok_id.push_back(id);
    if(NL.count(prev_word)) nflag[id]=1;
    if(w.size()>=2&&!SW.count(w)&&(ALLTOK||NL.count(prev_word))){ occ.push_back({(u32)tok_id.size()-1,(u32)out.size()}); } prev_word=w; };
  { size_t n=corpus.size();
    for(size_t pos=0;pos<n;++pos){ unsigned char c=(unsigned char)corpus[pos]; bool adv=false;
      if(word.size()>dict.longest_word)adv=true;
      else if(c>='a'&&c<='z'){ if(nu>1)adv=true; else {++nl;word+=(char)c;} }
      else if(c>='A'&&c<='Z'){ if(nl>0)adv=true; else {++nu;word+=(char)(c-'A'+'a');} }
      else adv=true;
      if(pos==n-1&&!adv){ dict.enc_word(word,nu,false,out); add_tok(word,wstart); }
      if(adv){ if(word.empty())wrt::Dict::enc_byte(c,out);
        else { bool nxt=(c>='a'&&c<='z'); dict.enc_word(word,nu,nxt,out); add_tok(word,wstart);
          nl=0;nu=0;word.clear();
          if(nxt){++nl;word+=(char)c;wstart=(u32)pos;}
          else if(c>='A'&&c<='Z'){++nu;word+=(char)(c-'A'+'a');wstart=(u32)pos;}
          else wrt::Dict::enc_byte(c,out);
          if(pos==n-1&&!word.empty()){ dict.enc_word(word,nu,false,out); add_tok(word,wstart); } } } } }
  wrt::remap(out);
  size_t N=id2word.size();
  size_t WRT_ORIG=out.size();
  std::vector<u32> nocc(N,0); for(auto&o:occ)++nocc[tok_id[o.tok]];
  fprintf(stderr,"scan: WRT=%zu tokens=%zu distinct=%zu noun_occ=%zu (%.1fs)\n",
          WRT_ORIG,tok_id.size(),N,occ.size(),std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count());
  out.clear(); out.shrink_to_fit();

  // ---- semantic clusters (existing method) with on-disk cache
  const int W=10,D=128;
  std::vector<int> cls(N,-1);
  char CACHE[64]; snprintf(CACHE,sizeof CACHE,"rr_cls_%zu.bin",K);
  std::vector<float> C;
  {
    FILE* cf=fopen(CACHE,"rb"); bool loaded=false;
    if(cf){ fseek(cf,0,SEEK_END); long long sz=ftell(cf); fseek(cf,0,SEEK_SET);
      if(sz==(long long)N*4 && fread(cls.data(),4,N,cf)==(size_t)N) loaded=true; fclose(cf); }
    if(loaded) fprintf(stderr,"loaded cls cache (rr_cls.bin)\n");
    else {
      std::vector<u32> gcnt(N,0); size_t totalwin=0;
      auto is_ctx=[&](u32 id){ return !SW.count(id2word[id]); };
      for(size_t oi=0;oi<occ.size();++oi){ long i=(long)occ[oi].tok;
        for(int d=-W;d<=W;++d){ if(!d)continue; long j=i+d; if(j<0||j>=(long)tok_id.size())continue;
          u32 c=tok_id[j]; if(!is_ctx(c))continue; ++gcnt[c]; ++totalwin; } }
      std::vector<float> idf(N,0); for(u32 c=0;c<N;++c) if(gcnt[c]) idf[c]=(float)std::log((double)(totalwin+1)/(gcnt[c]+1));
      std::vector<float> sig((size_t)N*D,0.f);
      for(size_t oi=0;oi<occ.size();++oi){ u32 id=tok_id[occ[oi].tok]; float* v=&sig[(size_t)id*D]; long i=(long)occ[oi].tok;
        for(int d=-W;d<=W;++d){ if(!d)continue; long j=i+d; if(j<0||j>=(long)tok_id.size())continue;
          u32 c=tok_id[j]; if(!is_ctx(c))continue; u64 h=hsh(c); v[(int)(h%D)]+=((h>>63)&1)?-idf[c]:idf[c]; } }
      for(u32 id=0;id<N;++id){ float* v=&sig[(size_t)id*D]; double n2=0; for(int k=0;k<D;++k)n2+=(double)v[k]*v[k];
        if(n2>0){float inv=1.f/std::sqrt((float)n2); for(int k=0;k<D;++k)v[k]*=inv;} }
      std::vector<u32> train; for(u32 id=0;id<N;++id) if(nocc[id]>=5) train.push_back(id);
      run_kmeans(sig,D,K,train,C);
      for(u32 id=0;id<N;++id){ if(!nocc[id])continue; const float* v=&sig[(size_t)id*D]; float best=-1e30f; int bk=0;
        for(size_t k=0;k<K;++k){ const float* c=&C[k*D]; float dot=0; for(int d=0;d<D;++d)dot+=v[d]*c[d]; if(dot>best){best=dot;bk=(int)k;} } cls[id]=bk; }
      if(const char* sp=std::getenv("SPLIT")){ size_t TH=atoi(sp); size_t splitK=0;
        std::unordered_map<int,std::vector<u32>> cm; for(u32 id=0;id<N;++id) if(nocc[id]) cm[cls[id]].push_back(id);
        std::vector<std::pair<int,std::vector<u32>>> big; for(auto&kv:cm) if(kv.second.size()>=TH) big.push_back(kv);
        size_t newK=K+big.size();
        std::vector<float> C2((size_t)newK*D,0.f); std::copy(C.begin(),C.end(),C2.begin());
        std::vector<int> map2(K,0); std::vector<int> newIds;
        for(size_t k=0;k<K;++k) map2[k]=(int)k;
        size_t slot=K;
        for(auto&b:big){ // pick two far-apart members as seeds
          u32 s0=b.second[0], s1=b.second[0]; float worst=1e30f;
          for(u32 x:b.second){ float dot=0; const float* a=&sig[(size_t)s0*D],*v=&sig[(size_t)x*D]; for(int d=0;d<D;++d)dot+=a[d]*v[d]; if(dot<worst){worst=dot;s1=x;} }
          memcpy(&C2[slot*D],&sig[(size_t)s1*D],sizeof(float)*D); map2[b.first]=(int)slot; ++slot;
        }
        // reassign the big clusters' members to their nearer seed (orig vs new)
        for(auto&b:big){ int orig=b.first; int nw=map2[orig];
          for(u32 id:b.second){ const float* v=&sig[(size_t)id*D];
            float d0=0,d1=0; for(int d=0;d<D;++d){d0+=v[d]*C[orig*D+d]; d1+=v[d]*C2[nw*D+d];} cls[id]=(d1>d0)?nw:orig; } }
        K=newK; fprintf(stderr,"SPLIT: %zu clusters split, K=%zu\n",big.size(),(size_t)K);
      }
      FILE* of=fopen(CACHE,"wb"); if(of){ fwrite(cls.data(),4,N,of); fclose(of); fprintf(stderr,"saved cls cache\n"); }
    }
  }

  // ---- representative per cluster (must be an existing dictionary word)
  //   REPMODE 1: most common member (ties -> shortest existing codeword)
  //   REPMODE 0: member with the shortest existing codeword (ties -> most common)
  std::vector<int> rep(K,-1);
  for(u32 id=0;id<N;++id){ if(!nocc[id])continue; int c=cls[id]; if(c<0)continue; const std::string&w=id2word[id];
    if(!dict.in_dict(w))continue;
    // REPMODE 2: representative must itself be a retained (rare) member, so it
    // has few genuine slots in the transformed text (cheap run boundary bits).
    // REPMODE 3: like 2 but the most frequent retained member (maximises the
    // default's share, i.e. the number of free run continuations).
    if((REPMODE==2 || REPMODE==3) && MAXFREQ && freq[id]>=MAXFREQ) continue;
    if(rep[c]<0){rep[c]=(int)id;continue;}
    u32 la=dict.base_len(w),lb=dict.base_len(id2word[rep[c]]);
    bool better;
    if(REPMODE==1 || REPMODE==3) better = (freq[id]>freq[rep[c]] || (freq[id]==freq[rep[c]] && la<lb));
    else                         better = (la<lb || (la==lb && freq[id]>freq[rep[c]]));
    if(better) rep[c]=(int)id; }
  size_t groups=0, groups_with_rep=0, groups_empty=0;
  { std::vector<char> has(K,0); for(u32 id=0;id<N;++id) if(nocc[id]&&cls[id]>=0) has[cls[id]]=1;
    for(size_t k=0;k<K;++k){ if(has[k])++groups; else ++groups_empty; if(rep[k]>=0)++groups_with_rep; } }
  // group that a representative word belongs to (a representative is unique to
  // its cluster, so this maps every representative token back to its group)
  std::vector<int> group_of_rep(N,-1);
  for(size_t g=0;g<K;++g) if(rep[g]>=0) group_of_rep[(u32)rep[g]]=(int)g;

  // ---- transform decision: up to TOPK members per group, chosen by total WRT
  // saving. TOPK == 1 makes the member identity free: the group has exactly one
  // transformed member, so no per-occurrence member code is needed.
  std::vector<int> repl_id(N,-1);   // identity -> representative identity
  {
    std::vector<std::vector<std::pair<long long,u32>>> cand(K);
    u64 drop_nocc=0,drop_cls=0,drop_rep=0,drop_repme=0,drop_freq=0,drop_len=0,pass=0;
    for(u32 id=0;id<N;++id){ if(!nocc[id]){++drop_nocc;continue;} int c=cls[id]; if(c<0){++drop_cls;continue;} int r=rep[c];
      if(r<0){++drop_rep;continue;} if(r==(int)id){++drop_repme;continue;}
      if(MAXFREQ && freq[id]>=MAXFREQ){++drop_freq;continue;}
      long long sr=dict.base_len(id2word[r]), sm=dict.base_len(id2word[id]); if(sm<=sr){++drop_len;continue;}
      ++pass; cand[c].push_back(std::make_pair((sm-sr)*(long long)freq[id], id)); }
    fprintf(stderr,"FUNNEL: nocc=%llu cls=%llu rep=%llu repme=%llu freq=%llu len=%llu PASS=%llu (distinct=%zu)\n",
      (unsigned long long)drop_nocc,(unsigned long long)drop_cls,(unsigned long long)drop_rep,(unsigned long long)drop_repme,
      (unsigned long long)drop_freq,(unsigned long long)drop_len,(unsigned long long)pass,N);
    for(size_t g=0; g<K; ++g){ auto& v=cand[g]; if(v.empty())continue;
      std::sort(v.begin(),v.end(),[&](const std::pair<long long,u32>&a,const std::pair<long long,u32>&b){
        if(a.first!=b.first)return a.first>b.first; return a.second<b.second; });
      size_t lim=(TOPK==0)?v.size():std::min((size_t)TOPK,v.size());
      for(size_t i=0;i<lim;++i) repl_id[v[i].second]=rep[g]; }
  }
  // SINGLETON mode: 1-occurrence words are not table members; their lone
  // occurrence *is* the table entry, placed right there in the text.
  const bool SINGLE=std::getenv("SINGLE")!=nullptr;
  size_t singleton_transformed=0, singleton_occ=0;
  if(SINGLE){ for(u32 id=0;id<N;++id) if(repl_id[id]>=0 && freq[id]==1){ ++singleton_transformed; ++singleton_occ; } }
  if(SINGLE){ for(u32 id=0;id<N;++id) if(repl_id[id]>=0 && freq[id]==1) repl_id[id]=-1; }
  size_t transformed_ids=0, transformed_noun_occ=0, transformed_occ=0;
  for(u32 id=0;id<N;++id) if(repl_id[id]>=0){ ++transformed_ids; transformed_occ+=freq[id]; transformed_noun_occ+=nocc[id]; }
  // per-group UNIQUE token: a dictionary word absent from the corpus, cheapest WRT codeword first
  std::vector<std::string> token_word(K);
  { std::unordered_set<std::string> present; std::string w;
    for(size_t pos=0;pos<=corpus.size();++pos){ unsigned char c=pos<corpus.size()?(unsigned char)corpus[pos]:0;
      if(c>='a'&&c<='z')w+=(char)c; else if(c>='A'&&c<='Z')w+=(char)(c-'A'+'a');
      else { if(!w.empty()){present.insert(w);w.clear();} } }
    struct TW{size_t len; std::string w;}; std::vector<TW> cand;
    for(auto&kv:dict.byte_map){ const std::string&ww=kv.first; if(present.count(ww))continue; std::string o; dict.enc_word(ww,0,false,o); cand.push_back({o.size(),ww}); }
    std::sort(cand.begin(),cand.end(),[](const TW&a,const TW&b){return a.len<b.len||(a.len==b.len&&a.w<b.w);});
    size_t idx=0; for(size_t g=0;g<K;++g){ if(rep[g]>=0){ if(idx<cand.size()) token_word[g]=cand[idx++].w; else token_word[g]=id2word[rep[g]]; } }
    fprintf(stderr,"unique tokens assigned=%zu of %zu absent candidates\n",idx,cand.size()); }
  { // contribution of noun-candidate vs non-noun members to the WRT saving
    long long sav_noun=0, sav_non=0, occ_noun=0, occ_non=0, ids_noun=0, ids_non=0;
    for(u32 id=0;id<N;++id) if(repl_id[id]>=0){ int r=repl_id[id];
      long long d=(long long)dict.base_len(id2word[id])-(long long)dict.base_len(id2word[r]); long long s=d*(long long)freq[id];
      if(nflag[id]){ sav_noun+=s; occ_noun+=freq[id]; ++ids_noun; } else { sav_non+=s; occ_non+=freq[id]; ++ids_non; } }
    fprintf(stderr,"CONTRIB: noun ids=%lld occ=%lld saving=%lld (%.2f MB) | non-noun ids=%lld occ=%lld saving=%lld (%.2f MB)\n",
      ids_noun,occ_noun,sav_noun,sav_noun/8.0/1048576.0, ids_non,occ_non,sav_non,sav_non/8.0/1048576.0);
  }

  // ---- build transformed text + record per-occurrence restoration info
  struct Repl{ size_t off; u32 len; std::string orig; };
  std::vector<Repl> repl; repl.reserve(transformed_occ);
  std::string T; T.reserve(corpus.size());
  // Original member codeword (WRT bytes) per replacement, to feed the frozen
  // transformer the stream it was trained on.  One uint8 length then the bytes.
  std::string memwrt;
  // Per replacement, two bytes: the member's first codeword byte and the rep's
  // first codeword byte.  Lets the coder project the transformer's output row
  // (which predicts the original word) onto the rep.
  std::string memproj;
  // Per replacement, the EXACT rep codeword emitted into the transformed WRT
  // stream: one uint8 length then the bytes (same framing as memwrt).  This is
  // what lets the consumer split a merged mask run into its constituent
  // replacement occurrences: a run is the concatenation, in order, of the rep
  // codewords of its occurrences.  Recorded at emit time so the optional
  // end-of-uppercase bit (nu>1 && nl) is captured, which a re-encode with
  // nl=false would miss.
  std::string memrep;
  // One byte per memrep entry: the number of replacement occurrences that the
  // rep codeword covers.  Normally 1; it is 2+ when two adjacent replacements
  // (no separator) are re-tokenized into a single WRT word, so a single rep
  // codeword stands for several member codewords.  Without this the member lane
  // would lose the extra occurrences (observed 3 times on the 10 MB sample).
  std::string memgrp;
  // per-group streams for metadata measurement:
  //   flagseq[g] = for each occurrence of the group's representative token in
  //                the transformed stream, 1 if it is a replacement, else 0
  //   memseq[g]  = original member identity for each replacement slot
  std::vector<std::vector<u8>> flagseq(K);
  std::vector<std::vector<u32>> memseq(K);
  std::vector<std::vector<u32>> artseq(K);   // article id per replacement
  std::vector<std::vector<u32>> slotart(K);  // article id per slot (genuine too)
  std::vector<std::vector<u64>> slotpos(K);  // T byte offset per slot
  {
    std::string w,prev; int wu=0,wl=0; size_t n=corpus.size(); u32 wstart=0;
    // ANCHOR mode: leave the FIRST occurrence of each member word unreplaced, so
    // the decoder reads the word from the text itself instead of a group table.
    // Only words that would then have no in-text anchor (freq==1 left whole too)
    // need a table entry.
    const bool ANCHOR=std::getenv("ANCHOR")!=nullptr;
    std::unordered_set<u64> anchored_art;
    std::vector<u8> anchored(N,0);
    const bool ARTANCH=std::getenv("ARTANCH")!=nullptr;
    const bool HYBRID=std::getenv("HYBRID")!=nullptr;
    u32 HFREQ=getenv("HFREQ")?(u32)strtoul(getenv("HFREQ"),nullptr,10):50;
    auto emit_orig=[&](const std::string& lw,int wnu){ std::string o=lw; if(wnu>1)for(auto&ch:o)ch=(char)(ch-'a'+'A'); else if(wnu==1)o[0]=(char)(o[0]-'a'+'A'); T+=o; };
    // NOTE on `nl` (investigated, deliberately not applied): using the original
    // word's next-lowercase flag here would reproduce the raw stream's codeword
    // exactly (including kEndUpper for all-caps runs), making the transformer
    // feed byte-identical to the raw run.  Measured, that costs 4 coded bytes
    // (117,714 vs 117,710): exact feed equivalence is not the compression
    // objective.  The member lane therefore keeps nl=false.
    const u64 RANKSTART = getenv("RANKSTART") ? strtoull(getenv("RANKSTART"),nullptr,10) : 0;
    auto handle=[&](const std::string& lw,int wnu,u32 rs){
      if((u64)rs<RANKSTART){ emit_orig(lw,wnu); return; }
      u32 id=intern_id(lw); int r=repl_id[id];
      u32 art=(u32)(std::upper_bound(page_pos.begin(),page_pos.end(),rs)-page_pos.begin());
      u64 akey=((u64)art<<32)|(u64)id;
      bool perart = HYBRID ? (freq[id]>=HFREQ) : ARTANCH;
      bool take = perart ? !anchored_art.count(akey) : !anchored[id];
      if(ANCHOR && r>=0 && freq[id]>=1 && take){
        if(perart) anchored_art.insert(akey); else anchored[id]=1;
        emit_orig(lw,wnu); return; }
      if(r>=0){ int g=cls[id]; flagseq[g].push_back(1); memseq[g].push_back(id); artseq[g].push_back(art); slotart[g].push_back(art); slotpos[g].push_back((u64)T.size());
        std::string o=lw; if(wnu>1)for(auto&ch:o)ch=(char)(ch-'a'+'A'); else if(wnu==1)o[0]=(char)(o[0]-'a'+'A');
        std::string t = token_word[g].empty()? id2word[r] : token_word[g];
        repl.push_back({T.size(),(u32)t.size(),o}); T+=t;
        { std::string mw; dict.enc_word(id2word[id], wnu, false, mw);
          memwrt.push_back((char)(unsigned char)mw.size()); memwrt += mw;
          std::string rw; dict.enc_word(id2word[r], wnu, false, rw);
          memproj.push_back(mw.empty() ? (char)0 : mw[0]);
          memproj.push_back(rw.empty() ? (char)0 : rw[0]); } }
      else { int g2=group_of_rep[id]; if(g2>=0){ flagseq[g2].push_back(0); slotart[g2].push_back(art); slotpos[g2].push_back((u64)T.size()); } emit_orig(lw,wnu); } };
    for(size_t pos=0;pos<n;++pos){ unsigned char c=(unsigned char)corpus[pos]; bool adv=false;
      if(w.size()>dict.longest_word)adv=true;
      else if(c>='a'&&c<='z'){ if(wu>1)adv=true; else {++wl;w+=(char)c;} }
      else if(c>='A'&&c<='Z'){ if(wl>0)adv=true; else {++wu;w+=(char)(c-'A'+'a');} }
      else adv=true;
      if(pos==n-1&&!adv){ handle(w,wu,wstart); w.clear(); wu=0; wl=0; }
      if(adv){ if(w.empty())T+=(char)c;
        else { bool nxt=(c>='a'&&c<='z'); handle(w,wu,wstart); wl=0;wu=0;w.clear();
          if(nxt){++wl;w+=(char)c;wstart=(u32)pos;} else if(c>='A'&&c<='Z'){++wu;w+=(char)(c-'A'+'a');wstart=(u32)pos;} else T+=(char)c;
          if(pos==n-1&&!w.empty()){ handle(w,wu,wstart); w.clear(); wu=0; wl=0; } } } }
  }
  size_t RAW_ORIG=corpus.size(), RAW_RR=T.size();
  { FILE* ef=fopen("rr_T.bin","wb"); if(ef){ fwrite(T.data(),1,T.size(),ef); fclose(ef); fprintf(stderr,"wrote rr_T.bin early (%zu)\n",T.size()); } }

  // ---- roundtrip: invert the raw substitution from the recorded repl list
  { std::string R; R.reserve(corpus.size()); size_t ti=0, ri=0; bool ok=true;
    while(ti<T.size() || ri<repl.size()){
      if(ri<repl.size() && repl[ri].off==ti){ R+=repl[ri].orig; ti+=repl[ri].len; ++ri; }
      else if(ti<T.size()){ R+=T[ti]; ++ti; }
      else { ok=false; break; } }
    printf("ROUNDTRIP %s  (corpus=%zu reconstructed=%zu substitutions=%zu)\n",
      (ok&&R==corpus)?"PASS":"FAIL", corpus.size(), R.size(), repl.size()); }

  // ---- real WRT encode of the transformed text (+ rep mask over encT)
  std::vector<u8> tflag(T.size(),0);
  for(auto&r:repl) for(u32 i=0;i<r.len;++i) tflag[r.off+i]=1;
  std::string encT; encT.reserve(T.size()*6/10+16);
  std::vector<u8> emask;
  { std::string w; int wu=0,wl=0; size_t n=T.size(); size_t wt0=0; size_t rp=0;
    auto isrep=[&](){ bool rep=false; for(size_t i=wt0;i<wt0+w.size()&&i<tflag.size();++i) if(tflag[i]){rep=true;break;} return rep; };
    auto mark=[&](size_t o0){ emask.resize(encT.size(),0);
      if(isrep()) for(size_t i=o0;i<encT.size();++i) emask[i]=1; };
    auto emitw=[&](bool nl){ size_t o0=encT.size(); dict.enc_word(w,wu,nl,encT);
      if(isrep()){
        size_t nm=0;
        while(rp<repl.size() && (size_t)repl[rp].off+(size_t)repl[rp].len<=wt0) ++rp;
        for(size_t rq=rp; rq<repl.size() && (size_t)repl[rq].off<wt0+w.size(); ++rq) ++nm;
        if(nm==0) nm=1;
        memgrp.push_back((char)(unsigned char)nm);
        size_t cl=encT.size()-o0; memrep.push_back((char)(unsigned char)cl); memrep.append(encT,o0,cl); }
      mark(o0); };
    for(size_t pos=0;pos<n;++pos){ unsigned char c=(unsigned char)T[pos]; bool adv=false;
      if(w.size()>dict.longest_word)adv=true;
      else if(c>='a'&&c<='z'){ if(wu>1)adv=true; else { if(w.empty()&&wl==0)wt0=pos; ++wl;w+=(char)c;} }
      else if(c>='A'&&c<='Z'){ if(wl>0)adv=true; else { if(w.empty()&&wu==0)wt0=pos; ++wu;w+=(char)(c-'A'+'a');} }
      else adv=true;
      if(pos==n-1&&!adv){ emitw(false); }
      if(adv){ if(w.empty()){ size_t o0=encT.size(); wrt::Dict::enc_byte(c,encT); emask.resize(encT.size(),0); }
        else { bool nxt=(c>='a'&&c<='z'); emitw(nxt);
          wl=0;wu=0;w.clear();
          if(nxt){++wl;w+=(char)c; wt0=pos;} else if(c>='A'&&c<='Z'){++wu;w+=(char)(c-'A'+'a'); wt0=pos;} else { size_t o0=encT.size(); wrt::Dict::enc_byte(c,encT); emask.resize(encT.size(),0); }
          if(pos==n-1&&!w.empty())emitw(false); } } } }
  wrt::remap(encT);
  { const char* mp=std::getenv("NEF_MASK");
    if(mp){ FILE* f=fopen(mp,"wb"); if(f){ fwrite(emask.data(),1,emask.size(),f); fclose(f);
      size_t nr=0; for(u8 v:emask) nr+=v; fprintf(stderr,"wrote rep mask %s (%zu bytes, %zu rep)\n",mp,emask.size(),nr); } } }
  size_t WRT_RR=encT.size();
  { const char* mp=std::getenv("NEF_MEMWRT");
    if(mp){ FILE* f=fopen(mp,"wb"); if(f){ fwrite(memwrt.data(),1,memwrt.size(),f); fclose(f);
      fprintf(stderr,"wrote member lane %s (%zu bytes)\n",mp,memwrt.size()); } } }
  { const char* pp=std::getenv("NEF_MEMPROJ");
    if(pp){ FILE* f=fopen(pp,"wb"); if(f){ fwrite(memproj.data(),1,memproj.size(),f); fclose(f);
      fprintf(stderr,"wrote proj lane %s (%zu bytes)\n",pp,memproj.size()); } } }
  { const char* rp=std::getenv("NEF_MEMREP");
    if(rp){ FILE* f=fopen(rp,"wb"); if(f){ fwrite(memrep.data(),1,memrep.size(),f); fclose(f);
      size_t cnt=0; for(size_t i=0;i<memrep.size();){ size_t L=(unsigned char)memrep[i++]; i+=L; ++cnt; }
      fprintf(stderr,"wrote rep lane %s (%zu bytes, %zu rep words)\n",rp,memrep.size(),cnt); } } }
  { const char* gp=std::getenv("NEF_MEMGRP");
    if(gp){ FILE* f=fopen(gp,"wb"); if(f){ fwrite(memgrp.data(),1,memgrp.size(),f); fclose(f);
      size_t occ=0; for(unsigned char v:memgrp) occ+=v;
      fprintf(stderr,"wrote group lane %s (%zu rep words, %zu occurrences)\n",gp,memgrp.size(),occ); } } }
  { const char* wp=getenv("NEF_WRT");
    if(wp){ FILE*f=fopen(wp,"wb"); if(f){ fwrite(encT.data(),1,encT.size(),f); fclose(f);
      fprintf(stderr,"wrote WRT stream %s (%zu bytes)\n",wp,encT.size()); } } }
  // ---- WRITE_META: identity stream + DERIVED group table -------------------
  // The group table carries only each member's first-occurrence RANK (the
  // transform's intern order).  The decoder rebuilds rank->word from the text
  // it decodes, so the group membership is DERIVED, never shipped.
  if(std::getenv("WRITE_META")){
    RngEnc enc;
    FILE* grp=fopen("slang_groups.bin","wb");
    if(grp) fwrite("SLGP",1,4,grp);
    auto w32=[&](FILE*f,u32 v){ if(!f)return; putc((int)(v&0xff),f);putc((int)((v>>8)&0xff),f);putc((int)((v>>16)&0xff),f);putc((int)((v>>24)&0xff),f); };
    const bool USE_ART = getenv("NEF_META_NOART")==nullptr;   // article-autofill free case
    u64 runs=0, art_pairs=0, art_single=0, art_multi=0; double art_bits=0, occ_bits=0;
    for(size_t g=0;g<K;++g){
      const auto& fs=flagseq[g]; const auto& ms=memseq[g]; const auto& sa=slotart[g];
      std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:(u32)rep[g]); }
      { std::unordered_map<u32,std::unordered_set<u32>> am;
        for(size_t k=0;k<sym.size() && k<sa.size();++k){ u32 m=sym[k]; if(m!=(u32)rep[g]) am[sa[k]].insert(m); }
        for(auto&kv:am){ ++art_pairs; size_t n=kv.second.size(); if(n==1)++art_single; else ++art_multi; art_bits+=std::log2((double)n); }
        u32 pm=0xffffffffu, pa=0xffffffffu;
        for(size_t k=0;k<sym.size() && k<sa.size() && k<fs.size();++k){ if(fs[k]==0) continue; u32 a=sa[k], m=sym[k]; size_t n=am[a].size();
          if(n>1 && !(a==pa && m==pm)) occ_bits+=std::log2((double)n); pm=m; pa=a; } }
      if (const char* dp=getenv("NEF_DUMP_ART")) {
        static FILE* af=nullptr; if(!af) af=fopen(dp,"wb");
        if(af) for(size_t k=0;k<sym.size();++k){ u32 gv=(u32)g, av=(k<sa.size()?sa[k]:0), sv=sym[k]; unsigned char fl=(k<fs.size()?fs[k]:0);
          u64 pv=(k<slotpos[g].size()?slotpos[g][k]:0);
          fwrite(&gv,4,1,af); fwrite(&av,4,1,af); fwrite(&sv,4,1,af); fwrite(&fl,1,1,af); fwrite(&pv,8,1,af); }
      }
      std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=(u32)rep[g]) O[m]++;
      if(O.empty()) continue;
      std::vector<u32> mems; for(auto&kv:O) mems.push_back(kv.first);
      std::sort(mems.begin(),mems.end());              // == anchor order == intern order
      if(grp){ w32(grp,(u32)rep[g]); w32(grp,(u32)mems.size()); for(u32 m:mems){ w32(grp,m); w32(grp,O[m]); } }
      std::unordered_map<u32,u32> rem=O,lid;
      for(size_t i=0;i<mems.size();++i) lid[mems[i]]=(u32)i;
      u32 nextid=(u32)mems.size();
      std::unordered_map<u32,u32> at; for(size_t k=0;k<sa.size();++k) at[sa[k]]++;
      std::unordered_map<u32,u32> ad, ac; u32 ca=0xffffffffu; size_t i=0;
      while(i<sym.size()){
        if(sa[i]!=ca) ca=sa[i];
        u32 m=sym[i];
        if(m==(u32)rep[g]){ ++ad[ca]; ++i; continue; }
        if(i>0 && sym[i]==sym[i-1]){ rem[m]--; ++ad[ca]; ++i; continue; }
        size_t j=i; while(j<sym.size()&&sym[j]==m) ++j; size_t rl=j-i;
        u32 ar=at[ca]-ad[ca];
        if(rem[m]==rl || (USE_ART && rem[m]==ar)){ /* free: 0 bits, decoder-derivable */ }
        else { enc.enc(lid[m],1,nextid); }
        rem[m]=(rem[m]>rl?rem[m]-rl:0); ad[ca]+=(u32)rl; ++runs; i=j;
      }
    }
    enc.flush();
    if(grp) fclose(grp);
    FILE* bf=fopen("slang_meta.bin","wb");
    if(bf){ fwrite(enc.out.data(),1,enc.out.size(),bf); fclose(bf); }
    printf("WRITE_META: runs=%llu  bytes=%zu (%.3f MB)  artfill=%d\n",
      (unsigned long long)runs, enc.out.size(), enc.out.size()/1048576.0, (int)USE_ART);
    printf("ARTMETA: pairs=%llu single=%llu multi=%llu mapMB=%.3f occMB=%.3f totalMB=%.3f\n",
      (unsigned long long)art_pairs,(unsigned long long)art_single,(unsigned long long)art_multi,
      art_bits/8.0/1048576.0, occ_bits/8.0/1048576.0, (art_bits+occ_bits)/8.0/1048576.0);
  }
  if (const char* ip=getenv("NEF_DUMP_IDS")) {
    FILE* f=fopen(ip,"wb"); if(f){ u32 n=(u32)id2word.size(); fwrite(&n,4,1,f);
      for(u32 i=0;i<n;++i){ u32 l=(u32)id2word[i].size(); fwrite(&l,4,1,f); fwrite(id2word[i].data(),1,l,f);} fclose(f);} }
  if(std::getenv("WRITE_ART")){
    RngEnc enc; u64 dep=0;
    const bool ARTREM=std::getenv("ARTREM")!=nullptr;
    for(size_t g=0; g<K; ++g){
      const auto& fs=flagseq[g]; const auto& ms=memseq[g]; const auto& sa=slotart[g];
      std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:(u32)rep[g]); }
      if(sym.empty()) continue;
      std::unordered_map<u32,u32> O; for(u32 m:sym) O[m]++;
      std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){ gp0[kv.first]=(double)kv.second; gt+=kv.second; }
      std::unordered_map<u32,u32> rem=O; std::unordered_map<u32,u32> artCnt; u32 curArt=0xffffffffu; u32 state=(u32)rep[g];
      std::unordered_map<u32,std::unordered_map<u32,u32>> artO;
      if(ARTREM){ for(size_t i=0;i<sym.size()&&i<sa.size();++i) if(sym[i]!=(u32)rep[g]) artO[sa[i]][sym[i]]++; rem.clear(); }
      for(size_t i=0;i<sym.size();++i){
        if(i<sa.size() && sa[i]!=curArt){ curArt=sa[i]; artCnt.clear(); if(ARTREM){ rem=artO[curArt]; state=(u32)rep[g]; } }
        u32 m=sym[i];
        if(m==state){ if(rem.count(m)) rem[m]--; continue; }
        std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
        std::sort(C.begin(),C.end());
        double artTot=0; for(auto&kv:artCnt) artTot+=kv.second;
        std::vector<std::pair<u32,u32>> cf; uint64_t tot=0;
        for(u32 x:C){
          double pg=gp0.count(x)?gp0[x]/(gt>0?gt:1):0.0;
          double pa=((artCnt.count(x)?artCnt[x]:0)+1.0*pg)/(artTot+1.0);
          double pm=0.5*pg+0.5*pa;
          uint32_t f=(uint32_t)std::max<double>(1.0, std::floor(pm*1000000.0+0.5));
          cf.push_back({x,f}); tot+=f;
        }
        uint32_t cl=0,ch=0; bool found=false;
        for(auto&p:cf){ if(p.first==m){ cl=ch; ch+=p.second; found=true; break;} ch+=p.second; }
        if(found) enc.enc(cl,ch-cl,(uint32_t)std::min<uint64_t>(tot,4294967295ULL));
        artCnt[m]++; state=m; if(rem.count(m)&&rem[m]>0) rem[m]--; ++dep;
      }
    }
    enc.flush();
    FILE* f=fopen("slang_meta_art.bin","wb"); if(f){ fwrite(enc.out.data(),1,enc.out.size(),f); fclose(f); }
    fprintf(stderr,"WRITE_ART: dep=%llu bytes=%zu (%.3f MB)\n",(unsigned long long)dep,enc.out.size(),enc.out.size()/1048576.0);
  }
  if(std::getenv("WRITE_META") && !std::getenv("META_FAST")) return 0;
  if(std::getenv("WRT_ONLY")){
    printf("maxfreq=%u repmode=%d\nunique_words_transformed=%zu\nall_occurrences=%zu\nnoun_occurrences=%zu\n",
      MAXFREQ,REPMODE,(size_t)transformed_ids,(size_t)transformed_occ,(size_t)transformed_noun_occ);
    printf("WRT_before=%zu WRT_after=%zu WRT_saving=%lld (%.4f%%)\n",
      WRT_ORIG,WRT_RR,(long long)WRT_ORIG-(long long)WRT_RR,
      100.0*((double)WRT_ORIG-(double)WRT_RR)/(double)WRT_ORIG);
    // dump the group table (word-per-member text, most compressible form)
    FILE* tf=fopen("rr_group_table.txt","w");
    if(tf){ for(u32 id=0; id<N; ++id) if(repl_id[id]>=0) fprintf(tf,"%d %s %u\n", cls[id], id2word[id].c_str(), freq[id]); fclose(tf); }
    // dump only the member word IDs (dictionary rank), for a compact variant
    { FILE* bf=fopen("rr_group_ids.bin","wb");
      if(bf){ for(u32 id=0; id<N; ++id) if(repl_id[id]>=0){ u32 v=id; fwrite(&v,4,1,bf);} fclose(bf);} }
    // table information content
    { u64 mem=0, ind=0, spell=0, wrtb=0; FILE* wf=fopen("rr_group_words.txt","w");
      for(u32 id=0; id<N; ++id) if(repl_id[id]>=0){ ++mem; const std::string& w=id2word[id];
        spell+=w.size(); wrtb+=dict.base_len(w); if(dict.in_dict(w))++ind;
        if(wf) fprintf(wf,"%s\n",w.c_str()); }
      if(wf) fclose(wf);
      printf("table_info: members=%llu dict_members=%llu spelling_bytes=%llu wrt_bytes=%llu\n",
        (unsigned long long)mem,(unsigned long long)ind,(unsigned long long)spell,(unsigned long long)wrtb); }
    { std::unordered_map<u32,std::unordered_set<u32>> am;
      for(size_t g=0; g<K; ++g) for(size_t k=0;k<memseq[g].size();++k) am[artseq[g][k]].insert(memseq[g][k]);
      u64 h[9]={0,0,0,0,0,0,0,0,0}; for(auto&kv:am) ++h[std::min<size_t>(kv.second.size(),8)];
      printf("article_distinct_members_hist: 1:%llu 2:%llu 3:%llu 4:%llu 5:%llu 6:%llu 7:%llu 8+:%llu (articles=%llu)\n",
        (unsigned long long)h[1],(unsigned long long)h[2],(unsigned long long)h[3],(unsigned long long)h[4],
        (unsigned long long)h[5],(unsigned long long)h[6],(unsigned long long)h[7],(unsigned long long)h[8],
        (unsigned long long)am.size()); }
    { std::unordered_map<u32,std::unordered_set<u32>> ma;
      for(size_t g=0; g<K; ++g) for(size_t k=0;k<memseq[g].size();++k) ma[memseq[g][k]].insert(artseq[g][k]);
      u64 h[8]={0,0,0,0,0,0,0,0}; u64 tot=0; for(auto&kv:ma){ ++h[std::min<size_t>(kv.second.size(),7)]; ++tot; }
      printf("retained_article_hist: 1:%llu 2:%llu 3:%llu 4:%llu 5:%llu 6:%llu 7+:%llu (members=%llu)\n",
        (unsigned long long)h[1],(unsigned long long)h[2],(unsigned long long)h[3],(unsigned long long)h[4],
        (unsigned long long)h[5],(unsigned long long)h[6],(unsigned long long)h[7],(unsigned long long)tot); }
    // ---- recency-16 (4-bit) local id stream ----------------------------
    { FILE* f=fopen("meta_rec16.bin","wb"); u64 inpool=0, esc=0, dep=0, rlbytes=0; int nib=0; unsigned char bb=0;
      auto putn=[&](int v){ if(nib==0){ bb=(unsigned char)(v&0xf); nib=1; } else { bb=(unsigned char)((bb<<4)|(v&0xf)); putc(bb,f); nib=0; } };
      auto putv=[&](u64 v){ u64 n0=v; while(v>=128){ putc((int)((v&0x7f)|0x80),f); v>>=7; ++rlbytes; } putc((int)(v&0x7f),f); ++rlbytes; (void)n0; };
      if(f){
        for(size_t g=0; g<K; ++g){
          const auto& fs=flagseq[g]; const auto& ms=memseq[g];
          std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
          std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
          std::vector<u32> mems; for(auto&kv:O) mems.push_back(kv.first); std::sort(mems.begin(),mems.end());
          std::unordered_map<u32,u32> serial; for(size_t k=0;k<mems.size();++k) serial[mems[k]]=(u32)k;
          std::vector<u32> rec;
          size_t i=0;
          while(i<sym.size()){
            u32 m=sym[i];
            if(m==rep[g]&&O.find(m)==O.end()){ ++i; continue; }
            size_t j=i; while(j<sym.size()&&sym[j]==m) ++j;
            int pos=-1; for(size_t k=0;k<rec.size()&&k<15;++k) if(rec[k]==m){ pos=(int)k; break; }
            ++dep;
            if(pos>=0){ putn(pos); ++inpool; } else { putn(15); ++esc; putv(serial[m]); }
            putv((u64)(j-i));
            for(size_t k=0;k<rec.size();++k) if(rec[k]==m){ rec.erase(rec.begin()+k); break; }
            rec.insert(rec.begin(), m); if(rec.size()>16) rec.pop_back();
            i=j;
          }
        }
        if(nib) putc(bb,f);
        fclose(f);
      }
      u64 sz=0; FILE* t; if((t=fopen("meta_rec16.bin","rb"))){ fseek(t,0,SEEK_END); sz=(u64)ftell(t); fclose(t); }
      printf("rec16: dep=%llu inpool=%llu (%.2f%%) escape=%llu (%.2f%%) stream=%llu bytes (%.3f MB; runlen part=%llu)\n",
        (unsigned long long)dep,(unsigned long long)inpool, dep?100.0*inpool/dep:0.0,(unsigned long long)esc, dep?100.0*esc/dep:0.0,
        (unsigned long long)sz, sz/1048576.0,(unsigned long long)rlbytes);
    }
    // ---- run-reduction / freebie hypothesis test -----------------------
    { u64 total=0, f_runlen=0, f_artrem=0, f_onlyfill=0, f_countrun=0, f_grprem=0, f_union=0;
      double bits_union=0, bits_none=0;
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        if(O.empty()) continue;
        std::unordered_map<u32,u32> rem=O, lidmap; u32 nextid=0;
        std::unordered_map<u32,u32> artTot; for(size_t k=0;k<sa.size();++k) artTot[sa[k]]++;
        std::unordered_map<u32,u32> artDone; u32 curArt=0xffffffffu;
        size_t i=0;
        while(i<sym.size()){
          if(sa[i]!=curArt) curArt=sa[i];
          u32 m=sym[i];
          if(m==rep[g]&&O.find(m)==O.end()){ ++artDone[curArt]; ++i; continue; }
          if(i>0&&sym[i]==sym[i-1]){ rem[m]--; ++artDone[curArt]; ++i; continue; }
          size_t j=i; while(j<sym.size()&&sym[j]==m) ++j; size_t runlen=j-i;
          u32 aRem=artTot[curArt]-artDone[curArt];
          size_t grpRem=0; for(auto&kv:rem) grpRem+=kv.second;
          size_t nFill=0; for(auto&kv:rem) if(kv.second>=runlen) ++nFill;
          bool a=(rem[m]==runlen), b=(rem[m]==aRem), c=(nFill==1), d=(freq[m]==runlen), e=(rem[m]==grpRem);
          ++total;
          if(a)++f_runlen; if(b)++f_artrem; if(c)++f_onlyfill; if(d)++f_countrun; if(e)++f_grprem;
          bool u=a||b||c||d||e; if(u)++f_union;
          u32 id=lidmap.count(m)?lidmap[m]:(lidmap[m]=nextid++);
          if(!u) bits_union += std::log2((double)id+2.0);
          rem[m]=(rem[m]>runlen?rem[m]-runlen:0); artDone[curArt]+=(u32)runlen; i=j;
        }
      }
      printf("run/freebie test: total run-starts=%llu\n",(unsigned long long)total);
      printf("   rem==runlen          : %llu (%.2f%%)\n",(unsigned long long)f_runlen,100.0*f_runlen/total);
      printf("   rem==article-remaining:%llu (%.2f%%)\n",(unsigned long long)f_artrem,100.0*f_artrem/total);
      printf("   only-fill (unique>=rl):%llu (%.2f%%)\n",(unsigned long long)f_onlyfill,100.0*f_onlyfill/total);
      printf("   freq==runlen (single) : %llu (%.2f%%)\n",(unsigned long long)f_countrun,100.0*f_countrun/total);
      printf("   rem==group-remaining  : %llu (%.2f%%)\n",(unsigned long long)f_grprem,100.0*f_grprem/total);
      printf("   UNION free            : %llu (%.2f%%)\n",(unsigned long long)f_union,100.0*f_union/total);
      printf("   bits with union free (usage-order) = %.3f b/run = %.3f MB\n", total?bits_union/total:0.0, bits_union/8/1048576);
    }
    // ---- train/test contextual model with backoff ----------------------
    { struct RS{ u32 g,m,p1,p2,idx; };
      std::vector<RS> rss; std::unordered_map<u32,u32> gsize;
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g];
        std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        if(O.empty()) continue; gsize[(u32)g]=(u32)O.size();
        u32 p1=0xffffffffu,p2=0xffffffffu,idx=0; size_t i=0;
        while(i<sym.size()){
          u32 m=sym[i];
          if(m==rep[g]&&O.find(m)==O.end()){ ++i; continue; }
          if(i>0&&sym[i]==sym[i-1]){ ++i; continue; }
          rss.push_back({(u32)g,m,p1,p2,idx}); p2=p1;p1=m;++idx;
          while(i<sym.size()&&sym[i]==m)++i;
        }
      }
      std::unordered_map<u64,std::unordered_map<u32,u32>> C2,C3; std::unordered_map<u64,u32> T2,T3;
      std::unordered_map<u32,std::unordered_map<u32,u32>> GM; std::unordered_map<u32,u32> GS;
      for(auto&r:rss) if((r.idx&1u)==0){
        u64 k2=((u64)r.g<<32)^r.p1; u64 k3=((u64)r.g<<48)^((u64)(r.p2&0xffffu)<<32)^(u64)(r.p1&0xffffffffu);
        C2[k2][r.m]++; T2[k2]++; C3[k3][r.m]++; T3[k3]++; GM[r.g][r.m]++; GS[r.g]++;
      }
      auto gv=[](std::unordered_map<u32,u32>& M,u32 m)->double{ auto it=M.find(m); return it==M.end()?0.0:(double)it->second; };
      double b_group=0, b_c1=0, b_c2=0, b_c3=0; u64 n=0;
      for(auto&r:rss) if((r.idx&1u)==1){
        double M=(double)std::max<u32>(gsize.count(r.g)?gsize[r.g]:1,1);
        double gm=0; { auto it=GM.find(r.g); if(it!=GM.end()){ auto jt=it->second.find(r.m); if(jt!=it->second.end()) gm=(double)jt->second; } }
        double p1=(gm+1.0/M)/(GS.count(r.g)?GS[r.g]+1.0:1.0);
        u64 k2=((u64)r.g<<32)^r.p1, k3=((u64)r.g<<48)^((u64)(r.p2&0xffffu)<<32)^(u64)(r.p1&0xffffffffu);
        double c2=C2.count(k2)&&C2[k2].count(r.m)?C2[k2][r.m]:0.0, t2=T2.count(k2)?T2[k2]:0.0;
        double c3=C3.count(k3)&&C3[k3].count(r.m)?C3[k3][r.m]:0.0, t3=T3.count(k3)?T3[k3]:0.0;
        double p2=(c2+p1)/(t2+1.0);
        double p3=(c3+p2)/(t3+1.0);
        double pg=(gm+1.0/M)/(GS.count(r.g)?GS[r.g]+1.0:1.0);
        b_group+=-std::log2(pg); b_c1+=-std::log2(p1); b_c2+=-std::log2(p2); b_c3+=-std::log2(p3); ++n;
      }
      printf("HELD-OUT contextual model (test n=%llu):\n",(unsigned long long)n);
      printf("   P(m|g)            : %.3f b = %.3f MB\n", n?b_group/n:0.0, b_group/8/1048576);
      printf("   P(m|g,prev) backoff : %.3f b = %.3f MB\n", n?b_c2/n:0.0, b_c2/8/1048576);
      printf("   P(m|g,prev,prev2)   : %.3f b = %.3f MB\n", n?b_c3/n:0.0, b_c3/8/1048576);
    }
    // ---- conditional entropy of member over member-runs ----------------
    { std::vector<std::pair<u64,u32>> vg, vp, vp2, va, vap;
      u64 dep=0;
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> sym, art; { size_t mi=0; for(size_t i=0;i<fs.size();++i){ sym.push_back(fs[i]?ms[mi++]:rep[g]); art.push_back(sa[i]); } }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        if(O.empty()) continue;
        u32 p1=0xffffffffu,p2=0xffffffffu; int ri=0;
        size_t i=0;
        while(i<sym.size()){
          u32 m=sym[i];
          if(m==rep[g]&&O.find(m)==O.end()){ ++i; continue; }
          if(i>0&&sym[i]==sym[i-1]){ ++i; continue; }
          u64 kg=g; vg.emplace_back(kg,m);
          vp.emplace_back(((u64)g<<32)^(p1==0xffffffffu?0xffffffffu:p1),m);
          vp2.emplace_back(((u64)g<<40)^((u64)(p2&0xfffff)<<20)^(u64)(p1&0xfffff),m);
          va.emplace_back(((u64)g<<32)^art[i],m);
          vap.emplace_back(((u64)g<<48)^((u64)(p1&0xfff)<<32)^((u64)art[i]<<8)^(u64)ri,m);
          p2=p1; p1=m; ++ri; ++dep;
          while(i<sym.size()&&sym[i]==m) ++i;
        }
      }
      auto condH=[](std::vector<std::pair<u64,u32>>& v)->double{
        std::unordered_map<u64,std::unordered_map<u32,u64>> c; std::unordered_map<u64,u64> t;
        for(auto&p:v){ c[p.first][p.second]++; t[p.first]++; }
        double H=0; for(auto&p:v){ H+=-std::log2((double)c[p.first][p.second]/(double)t[p.first]); } return H; };
      double h_g=condH(vg), h_p=condH(vp), h_p2=condH(vp2), h_a=condH(va), h_ap=condH(vap);
      printf("conditional entropy over member-runs (dep=%llu):\n",(unsigned long long)dep);
      printf("   H(m|g)          = %.3f b  (%.3f MB)\n", dep?h_g/dep:0.0, h_g/8/1048576);
      printf("   H(m|g,prev)     = %.3f b  (%.3f MB)\n", dep?h_p/dep:0.0, h_p/8/1048576);
      printf("   H(m|g,prev2)    = %.3f b  (%.3f MB)\n", dep?h_p2/dep:0.0, h_p2/8/1048576);
      printf("   H(m|g,article)  = %.3f b  (%.3f MB)\n", dep?h_a/dep:0.0, h_a/8/1048576);
      printf("   H(m|g,prev,art) = %.3f b  (%.3f MB)\n", dep?h_ap/dep:0.0, h_ap/8/1048576);
    }
    // ---- packed fixed-width local-id stream (the transform) ------------
    { FILE* pf=fopen("meta_packed.bin","wb"); u64 idbits=0, lenbits=0, runs=0, freeruns=0, idmax=0;
      u64 nbytes=0; unsigned char acc=0; int nb=0;
      auto putbits=[&](u64 v,int n){ for(int k=0;k<n;++k){ acc|=(unsigned char)(((v>>k)&1)<<nb); if(++nb==8){ if(pf)putc(acc,pf); ++nbytes; acc=0; nb=0; } } };
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        if(O.empty()) continue;
        size_t nm=O.size(); int w=0; while(((size_t)1<<w)<nm) ++w; if(w<1)w=1; if((u64)w>idmax)idmax=w;
        std::unordered_map<u32,u32> rem=O, lidmap; u32 nextid=0;
        std::unordered_map<u32,u32> artTot; for(size_t k=0;k<sa.size();++k) artTot[sa[k]]++;
        std::unordered_map<u32,u32> artDone; u32 curArt=0xffffffffu;
        size_t i=0;
        while(i<sym.size()){
          if(sa[i]!=curArt) curArt=sa[i];
          u32 m=sym[i];
          if(m==rep[g]&&O.find(m)==O.end()){ ++artDone[curArt]; ++i; continue; }
          if(i>0&&sym[i]==sym[i-1]){ rem[m]--; ++artDone[curArt]; ++i; continue; }
          size_t j=i; while(j<sym.size()&&sym[j]==m) ++j; size_t runlen=j-i;
          u32 aRem=artTot[curArt]-artDone[curArt];
          bool free=(rem[m]==runlen)||(rem[m]==aRem);
          ++runs;
          putbits(free?1:0,1);
          if(free){ ++freeruns; }
          else { u32 id=lidmap.count(m)?lidmap[m]:(lidmap[m]=nextid++); putbits(id,w); idbits+=w; }
          int lb=0; u64 rl=runlen; while(rl>1){rl>>=1;++lb;} putbits(runlen,lb+1); lenbits+=lb+1;
          rem[m]=(rem[m]>runlen?rem[m]-runlen:0); artDone[curArt]+=(u32)runlen; i=j;
        }
      }
      if(nb>0 && pf) putc(acc,pf);
      if(pf) fclose(pf);
      u64 fsz=0; FILE* t=fopen("meta_packed.bin","rb"); if(t){fseek(t,0,SEEK_END); fsz=(u64)ftell(t); fclose(t);} 
      printf("packed local-id: runs=%llu free=%llu (%.1f%%) maxwidth=%llu\n",(unsigned long long)runs,(unsigned long long)freeruns, runs?100.0*freeruns/runs:0.0,(unsigned long long)idmax);
      printf("   flagbits=%llu (%.3f MB)  idbits=%llu (%.3f MB)  lenbits=%llu (%.3f MB)  file=%.3f MB\n",
        (unsigned long long)runs,(double)runs/8/1048576,(unsigned long long)idbits,(double)idbits/8/1048576,
        (unsigned long long)lenbits,(double)lenbits/8/1048576, fsz/1048576.0);
    }
    // ---- FINAL coder: usage-order id + freebies + dump -----------------
    { double bits=0; u64 dep=0,fRun=0,fArt=0,freeTotal=0;
      FILE* mf=fopen("meta_final.bin","wb");
      auto putv=[&](u64 v){ if(!mf)return; while(v>=128){ putc((int)((v&0x7f)|0x80),mf); v>>=7; } putc((int)(v&0x7f),mf); };
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        if(O.empty()) continue;
        std::unordered_map<u32,u32> rem=O, lidmap; u32 nextid=0;
        std::unordered_map<u32,u32> artTot; for(size_t k=0;k<sa.size();++k) artTot[sa[k]]++;
        std::unordered_map<u32,u32> artDone; u32 curArt=0xffffffffu;
        size_t i=0;
        while(i<sym.size()){
          if(sa[i]!=curArt) curArt=sa[i];
          u32 m=sym[i];
          if(m==rep[g]&&O.find(m)==O.end()){ ++artDone[curArt]; ++i; continue; }
          if(i>0&&sym[i]==sym[i-1]){ rem[m]--; ++artDone[curArt]; ++i; continue; }
          size_t j=i; while(j<sym.size()&&sym[j]==m) ++j; size_t runlen=j-i;
          u32 aRem=artTot[curArt]-artDone[curArt];
          bool fr=(rem[m]==runlen), fa=(rem[m]==aRem);
          if(fr||fa){ putv(0); ++freeTotal; if(fr)++fRun; if(fa)++fArt; }
          else { u32 id=lidmap.count(m)?lidmap[m]:(lidmap[m]=nextid++); bits+=std::log2((double)id+2.0); putv((u64)id+1); }
          putv(runlen);
          rem[m]=(rem[m]>runlen?rem[m]-runlen:0); artDone[curArt]+=(u32)runlen; ++dep; i=j;
        }
      }
      if(mf) fclose(mf);
      printf("FINAL coder: dep=%llu free=%llu (%.1f%%) [runlen=%llu=%.1f%%, artRem=%llu] bits=%.3f b/run = %.3f MB\n",
        (unsigned long long)dep,(unsigned long long)freeTotal, dep?100.0*freeTotal/dep:0.0,
        (unsigned long long)fRun, dep?100.0*fRun/dep:0.0,(unsigned long long)fArt, dep?bits/dep:0.0, bits/8/1048576);
      u64 fsz=0; FILE* t=fopen("meta_final.bin","rb"); if(t){ fseek(t,0,SEEK_END); fsz=(u64)ftell(t); fclose(t);} 
      printf("   meta_final.bin raw = %llu bytes (%.3f MB)\n",(unsigned long long)fsz, fsz/1048576.0);
    }
    // ---- combined coder: forcing + locality window + escape ------------
    for(int W : {16,32,64}){
      u64 forced=0,hit=0,miss=0,dep=0,onlyFill=0; double bits=0;
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g];
        std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){gp0[kv.first]=(double)freq[kv.first]; gt+=freq[kv.first];}
        std::unordered_map<u32,u32> rem=O; std::vector<u32> win;
        for(size_t i=0;i<sym.size();){
          u32 m=sym[i];
          if(m==rep[g]&&O.find(m)==O.end()){ ++i; continue; }
          if(i>0 && sym[i]==sym[i-1]){ rem[m]--; ++i; continue; }
          size_t j=i; while(j<sym.size()&&sym[j]==m) ++j; size_t runlen=j-i;
          if(rem[m]==runlen){ ++forced; }
          else {
            size_t others=0; for(auto&kv:rem) if(kv.second>=runlen) ++others;
            if(others==1) ++onlyFill;
            int wp=-1; for(size_t k=0;k<win.size();++k) if(win[k]==m){wp=(int)k;break;}
            if(wp>=0){ bits+=std::log2((double)std::min<size_t>((size_t)W,std::max<size_t>(win.size(),(size_t)1))); ++hit; }
            else { double pg=gp0.count(m)?gp0[m]/(gt>0?gt:1):1e-12; bits+=-std::log2(pg); ++miss; }
            for(size_t k=0;k<win.size();++k) if(win[k]==m){ win.erase(win.begin()+k); break; }
            win.insert(win.begin(),m); if(win.size()>(size_t)W) win.pop_back();
          }
          rem[m]=(rem[m]>runlen?rem[m]-runlen:0); ++dep; i=j;
        }
      }
      printf("combined W=%d: dep=%llu forced(runlen)=%llu(%.1f%%) onlyFill=%llu(%.1f%%) hit=%.1f%% miss=%.1f%% cost=%.3f MB\n",
        W,(unsigned long long)dep,(unsigned long long)forced,dep?100.0*forced/dep:0.0,
        (unsigned long long)onlyFill,dep?100.0*onlyFill/dep:0.0,
        dep?100.0*hit/dep:0.0, dep?100.0*miss/dep:0.0, bits/8/1048576);
    }
    // ---- 128+ solution: locality pool + structural forcing -------------
    { u64 dep=0, hArt=0, hWin=0, forcedRun=0, forcedSole=0; double costArt=0, escArt=0;
      const size_t WIN=64;
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        if(O.size()<128) continue;
        std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){gp0[kv.first]=(double)freq[kv.first]; gt+=freq[kv.first];}
        std::unordered_map<u32,u32> rem=O;
        u32 curArt=0xffffffffu; std::unordered_set<u32> artMem; std::vector<u32> win;
        for(size_t i=0;i<sym.size();++i){
          if(sa[i]!=curArt){ curArt=sa[i]; artMem.clear(); }
          u32 m=sym[i];
          if(m==rep[g]&&O.find(m)==O.end()) continue;
          if(i>0 && sym[i]==sym[i-1]){ rem[m]--; continue; }
          size_t j=i; while(j<sym.size()&&sym[j]==m) ++j; size_t runlen=j-i;
          int wp=-1; for(size_t k=0;k<win.size();++k) if(win[k]==m){wp=(int)k;break;}
          if(artMem.count(m)){ ++hArt; costArt+=std::log2((double)std::max<size_t>(artMem.size(),1)); }
          else { double pg=gp0.count(m)?gp0[m]/(gt>0?gt:1):1e-12; escArt+=-std::log2(pg); }
          if(wp>=0) ++hWin;
          if(rem[m]==runlen) ++forcedRun;
          size_t nrem=0; for(auto&kv:rem) if(kv.second>0)++nrem; if(nrem<=1) ++forcedSole;
          artMem.insert(m);
          for(size_t k=0;k<win.size();++k) if(win[k]==m){ win.erase(win.begin()+k); break; }
          win.insert(win.begin(),m); if(win.size()>WIN) win.pop_back();
          rem[m]=(rem[m]>runlen?rem[m]-runlen:0); ++dep; i=j-1;
        }
      }
      printf("128+ groups: est=%llu\n",(unsigned long long)dep);
      printf("   article-local pool hit : %.1f%%   cost=%.3f MB\n", dep?100.0*hArt/dep:0.0, (costArt+escArt)/8/1048576);
      printf("   window(%zu) pool hit    : %.1f%%\n", WIN, dep?100.0*hWin/dep:0.0);
      printf("   forced rem==runlen     : %.1f%%\n", dep?100.0*forcedRun/dep:0.0);
      printf("   forced |C|==1          : %.1f%%\n", dep?100.0*forcedSole/dep:0.0);
    }
    // ---- hit rate by group size + metadata freebies --------------------
    { const u32 B[8]={1,2,4,8,16,32,64,100000}; const char* bn[8]={"1","2-3","4-7","8-15","16-31","32-63","64-127","128+"};
      u64 dep[8]={0}, hRem[8]={0}, hAll[8]={0}; u64 forcedGlobal[8]={0};
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g];
        std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        if(O.empty()) continue;
        int bi=0; while(bi<7 && (u32)O.size()>B[bi]) ++bi;
        std::unordered_map<u32,u32> rem=O;
        std::vector<u32> seenOrder; std::unordered_map<u32,char> seen;
        for(size_t i=0;i<sym.size();++i){
          u32 m=sym[i];
          if(m==rep[g]&&O.find(m)==O.end()) continue;
          if(i>0 && sym[i]==sym[i-1]){ rem[m]--; continue; }
          // global first occurrence?
          if(!seen.count(m)){ seen[m]=1; seenOrder.push_back(m); ++forcedGlobal[bi]; }
          size_t gRem=0; for(auto&kv:rem){ if(kv.second>rem[m])++gRem; }
          if(gRem<16) ++hRem[bi];
          if(O.size()<=16) ++hAll[bi];
          rem[m]--; ++dep[bi];
        }
      }
      printf("hit-rate top-16 by remaining, by group size:\n");
      u64 td=0,th=0,tg=0,tall=0;
      for(int b=0;b<8;++b){ td+=dep[b];th+=hRem[b];tg+=forcedGlobal[b];tall+=hAll[b];
        if(dep[b]) printf("   grp %-7s est=%-8llu hit16=%.1f%%  global-firsts=%.1f%%\n",bn[b],(unsigned long long)dep[b],100.0*hRem[b]/dep[b],100.0*forcedGlobal[b]/dep[b]); }
      printf("   ALL        est=%-8llu hit16=%.1f%%  global-firsts=%.1f%% (free-ish full id)\n",(unsigned long long)td,100.0*th/td,100.0*tg/td);
    }
    // ---- pool hit-rate: top-P by remaining vs freq vs recency ----------
    for(int P : {8,16}){
      u64 hRem=0,hFr=0,hRec=0,dep=0; double bitsRem=0, escRem=0;
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g];
        std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){gp0[kv.first]=(double)freq[kv.first]; gt+=freq[kv.first];}
        std::unordered_map<u32,u32> rem=O; std::vector<u32> rec;
        for(size_t i=0;i<sym.size();++i){
          u32 m=sym[i];
          if(m==rep[g]&&O.find(m)==O.end()) continue;
          if(i>0 && sym[i]==sym[i-1]){ rem[m]--; continue; }
          size_t gRem=0, gFr=0; for(auto&kv:rem){ if(kv.second>rem[m])++gRem; if((int)freq[kv.first]>(int)freq[m])++gFr; }
          int rp=-1; for(size_t k=0;k<rec.size();++k) if(rec[k]==m){rp=(int)k;break;}
          if(gRem<(size_t)P){ ++hRem; bitsRem+=std::log2((double)P); } else { double pg=gp0.count(m)?gp0[m]/(gt>0?gt:1):1e-12; escRem+=-std::log2(pg); }
          if(gFr<(size_t)P) ++hFr;
          if(rp>=0 && rp<P) ++hRec;
          // recency list update
          for(size_t k=0;k<rec.size();++k) if(rec[k]==m){ rec.erase(rec.begin()+k); break; }
          rec.insert(rec.begin(),m); if(rec.size()>(size_t)(P*4)) rec.pop_back();
          rem[m]--; ++dep;
        }
      }
      printf("P=%d: hit[top-remain]=%.1f%% hit[top-freq]=%.1f%% hit[recency]=%.1f%%  cost(top-remaining)=%.3f MB\n",
        P, dep?100.0*hRem/dep:0.0, dep?100.0*hFr/dep:0.0, dep?100.0*hRec/dep:0.0, (bitsRem+escRem)/8/1048576);
    }
    // ---- fixed-slot FIFO pool local-id (4-bit ids for pool 16) ---------
    for(int P : {8,16,32,64}){
      double packed=0, esc_bits=0; u64 hits=0, miss=0, dep=0;
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g];
        std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){gp0[kv.first]=(double)freq[kv.first]; gt+=freq[kv.first];}
        std::unordered_map<u32,u32> rem=O; std::vector<u32> pool;
        for(size_t i=0;i<sym.size();++i){
          u32 m=sym[i];
          if(m==rep[g]&&O.find(m)==O.end()) continue;
          bool prevSame=(i>0 && sym[i]==sym[i-1]);
          int pos=-1; for(size_t k=0;k<pool.size();++k) if(pool[k]==m){pos=(int)k;break;}
          if(!prevSame){
            if(pos>=0){ packed += std::log2((double)P); ++hits; }
            else { double pg=gp0.count(m)?gp0[m]/(gt>0?gt:1):1e-12; esc_bits += -std::log2(pg); ++miss; }
            ++dep;
          }
          // pool maintenance: ensure m present; add if missing (evict FIFO front)
          if(pos<0){ if((int)pool.size()>=P) pool.erase(pool.begin()); pool.push_back(m); }
          rem[m]--;
          if(rem[m]==0){ for(size_t k=0;k<pool.size();++k) if(pool[k]==m){ pool.erase(pool.begin()+k); break; } }
        }
      }
      printf("pool P=%d: hits=%llu (%.1f%%) misses=%llu (%.1f%%) packed=%.3f b/run (%.3f MB) +escape=%.3f MB total=%.3f MB\n",
        P,(unsigned long long)hits, dep?100.0*hits/dep:0.0,(unsigned long long)miss, dep?100.0*miss/dep:0.0,
        dep?packed/dep:0.0, packed/8/1048576, esc_bits/8/1048576, (packed+esc_bits)/8/1048576);
    }
    // ---- dump local-id metadata stream (for external compression) ------
    { FILE* li=fopen("meta_localid.bin","wb"); FILE* sr=fopen("meta_serial.bin","wb");
      auto putv=[&](FILE* f,u64 v){ while(v>=128){ putc((int)((v&0x7f)|0x80),f); v>>=7; } putc((int)(v&0x7f),f); };
      if(li&&sr){
        for(size_t g=0; g<K; ++g){
          const auto& fs=flagseq[g]; const auto& ms=memseq[g];
          std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
          std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
          if(O.empty()) continue;
          std::vector<u32> mems; for(auto&kv:O) mems.push_back(kv.first); std::sort(mems.begin(),mems.end());
          std::unordered_map<u32,u32> serial; for(size_t k=0;k<mems.size();++k) serial[mems[k]]=(u32)k;
          std::unordered_map<u32,u32> lidmap; u32 nextid=0;
          size_t i=0;
          while(i<sym.size()){
            u32 m=sym[i];
            if(m==rep[g]&&O.find(m)==O.end()){ ++i; continue; }
            size_t j=i; while(j<sym.size()&&sym[j]==m) ++j;
            u32 id=lidmap.count(m)?lidmap[m]:(lidmap[m]=nextid++);
            putv(li,id); putv(li,(u64)(j-i));
            putv(sr,serial[m]); putv(sr,(u64)(j-i));
            i=j;
          }
        }
        fclose(li); fclose(sr);
      } else { if(li)fclose(li); if(sr)fclose(sr); }
      u64 lsz=0,ssz=0; FILE* t;
      if((t=fopen("meta_localid.bin","rb"))){ fseek(t,0,SEEK_END); lsz=(u64)ftell(t); fclose(t); }
      if((t=fopen("meta_serial.bin","rb"))){ fseek(t,0,SEEK_END); ssz=(u64)ftell(t); fclose(t); }
      printf("metadata dump: localid_stream=%llu bytes (%.3f MB)  serial_stream=%llu bytes (%.3f MB)\n",
        (unsigned long long)lsz, lsz/1048576.0, (unsigned long long)ssz, ssz/1048576.0);
    }
    // ---- local-id candidate set over member-runs -----------------------
    { double cand=0; u64 dep=0, free1=0; std::vector<u64> ch(40,0);
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g];
        std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        std::unordered_map<u32,u32> rem=O;
        for(size_t i=0;i<sym.size();++i){
          u32 m=sym[i];
          if(m==rep[g]&&O.find(m)==O.end()) continue;
          if(i>0 && sym[i]==sym[i-1]){ rem[m]--; continue; }
          size_t n=0; for(auto&kv:rem) if(kv.second>0) ++n;
          cand += std::log2((double)std::max<size_t>(n,1)); ch[std::min<size_t>(n,39)]++; if(n<=1)++free1;
          rem[m]--; ++dep;
        }
      }
      printf("member-run candidate set: dep=%llu |C| bits=%.3f free(|C|==1)=%llu (%.2f%%)\n",
        (unsigned long long)dep, dep?cand/dep:0.0,(unsigned long long)free1, dep?100.0*free1/dep:0.0);
      printf("   |C| hist: 1:%llu 2:%llu 3:%llu 4:%llu 5:%llu 6:%llu 7:%llu 8:%llu 9:%llu 10:%llu 11+:%.0f\n",
        (unsigned long long)ch[1],(unsigned long long)ch[2],(unsigned long long)ch[3],(unsigned long long)ch[4],
        (unsigned long long)ch[5],(unsigned long long)ch[6],(unsigned long long)ch[7],(unsigned long long)ch[8],
        (unsigned long long)ch[9],(unsigned long long)ch[10],(double)0);
    }
    // ---- local-id / pointer over member-runs (correct population) ------
    { double uid=0, ptr=0, gp2=0; u64 firsts=0, rets=0, dep=0;
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g];
        std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){gp0[kv.first]=(double)freq[kv.first]; gt+=freq[kv.first];}
        std::unordered_map<u32,u32> rem=O, lidmap; std::unordered_map<u32,u32> lastrun; u32 nextid=0, runidx=0;
        for(size_t i=0;i<sym.size();++i){
          u32 m=sym[i];
          if(m==rep[g]&&O.find(m)==O.end()) continue;
          bool prevSame=(i>0 && sym[i]==sym[i-1]);
          if(prevSame){ rem[m]--; continue; }
          double pg=gp0.count(m)?gp0[m]/(gt>0?gt:1):1e-12;
          gp2 += -std::log2(pg>0?pg:1e-12);
          if(lidmap.count(m)){ uid += std::log2((double)(lidmap[m]+1)); ++rets; }
          else { uid += -std::log2(pg>0?pg:1e-12); lidmap[m]=nextid++; ++firsts; }
          if(lastrun.count(m)){ u32 dist=runidx-lastrun[m]; int b=0; u32 d=dist; while(d>1){d>>=1;++b;} ptr += (b+1); }
          else ptr += -std::log2(pg>0?pg:1e-12);
          lastrun[m]=runidx; rem[m]--; ++runidx; ++dep;
        }
      }
      printf("member-runs: dep=%llu firsts=%llu (%.1f%%) returns=%llu (%.1f%%)\n",(unsigned long long)dep,
        (unsigned long long)firsts, dep?100.0*firsts/dep:0.0,(unsigned long long)rets, dep?100.0*rets/dep:0.0);
      printf("   group-prior        : %.3f b = %.3f MB\n", dep?gp2/dep:0.0, gp2/8/1048576);
      printf("   usage-order localid: %.3f b = %.3f MB\n", dep?uid/dep:0.0, uid/8/1048576);
      printf("   pointer(backdist)  : %.3f b = %.3f MB\n", dep?ptr/dep:0.0, ptr/8/1048576);
    }
    // ---- oracle/gated over member run-starts (correct denominator) ------
    { double gp=0, orc=0, gated=0; u64 dep=0, interior=0, genrep=0;
      const int NP=4; std::vector<double> corr(64*NP,1.0), tot2(64*NP,2.0);
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> sym; { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?ms[mi++]:rep[g]); }
        std::unordered_map<u32,u32> O; for(u32 m:sym) if(m!=rep[g]) O[m]++;
        std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){gp0[kv.first]=(double)freq[kv.first]; gt+=freq[kv.first];}
        std::unordered_map<u32,u32> rem=O, artCnt; u32 state=rep[g], curArt=0xffffffffu; size_t posInArt=0;
        for(size_t i=0;i<sym.size();++i){
          if(sa[i]!=curArt){curArt=sa[i]; artCnt.clear(); posInArt=0;}
          u32 m=sym[i];
          if(m==rep[g] && O.find(m)==O.end()){ ++posInArt; ++genrep; continue; }
          bool prevSame=(i>0 && sym[i]==sym[i-1]);
          if(prevSame){ rem[m]--; ++posInArt; ++interior; continue; }
          std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
          size_t arem=0; for(size_t j=i;j<sym.size()&&sa[j]==sa[i];++j) ++arem;
          double nC=std::max<size_t>(C.size(),1);
          u32 p_hi=C.empty()?0:C[0]; for(u32 x:C) if(rem[x]>rem[p_hi])p_hi=x;
          u32 p_fr=0; double bf=-1; for(u32 x:C){double f=gp0.count(x)?gp0[x]:0; if(f>bf){bf=f;p_fr=x;}}
          u32 p_ar=p_fr; bool arV=false; if(!artCnt.empty()){arV=true;u32 b=0;for(auto&kv:artCnt)if(kv.second>b){b=kv.second;p_ar=kv.first;}}
          u32 p_so=0; int sole=0; for(u32 x:C) if(rem[x]>=arem){if(sole==0)p_so=x;++sole;}
          u32 preds[NP]={p_hi,p_fr,p_ar,p_so}; bool valid[NP]={true,true,arV,sole==1};
          int gb=0;{size_t c=C.size();while(c>1){c>>=1;++gb;}if(gb>7)gb=7;}
          int ab=(int)std::min<size_t>(posInArt,7); int ctx=gb*8+ab;
          int bestk=0; double ba=-1; for(int k=0;k<NP;++k) if(valid[k]){double ac=corr[ctx*NP+k]/tot2[ctx*NP+k]; if(ac>ba){ba=ac;bestk=k;}}
          double p_acc=corr[ctx*NP+bestk]/tot2[ctx*NP+bestk];
          double p_hit=(m==preds[bestk])?p_acc:(1.0-p_acc)/nC;
          gated += -std::log2(p_hit>0?p_hit:1e-12);
          corr[ctx*NP+bestk]+=(m==preds[bestk])?1:0; tot2[ctx*NP+bestk]+=1;
          double pg=gp0.count(m)?gp0[m]/(gt>0?gt:1):1e-12;
          double artTot=0; for(auto&kv:artCnt) artTot+=kv.second;
          double par=((artCnt.count(m)?artCnt[m]:0)+0.5*pg)/(artTot+0.5);
          size_t rsum=0; for(u32 x:C) rsum+=rem[x]; double phr=rsum?(double)rem[m]/rsum:1e-12;
          double pso=(m==p_so&&sole==1)?0.5:1e-9;
          double bc=1e9; for(double p:{pg,1.0/nC,par,phr,pso}){double c=-std::log2(p>0?p:1e-12); if(c<bc)bc=c;}
          gp += -std::log2(pg); orc += bc;
          artCnt[m]++; ++posInArt; rem[m]--; ++dep;
        }
      }
      printf("MEMBER-RUN accounting: run-starts=%llu interior=%llu genuine-rep-slots=%llu\n",(unsigned long long)dep,(unsigned long long)interior,(unsigned long long)genrep);
      printf("   group-prior : %.3f b/run = %.3f MB\n", dep?gp/dep:0.0, gp/8/1048576);
      printf("   ORACLE      : %.3f b/run = %.3f MB\n", dep?orc/dep:0.0, orc/8/1048576);
      printf("   gated coder : %.3f b/run = %.3f MB\n", dep?gated/dep:0.0, gated/8/1048576);
    }
    // ---- interior-free (run-length) accounting, like oo50 ---------------
    { u64 repl=0, freeint=0, nonfree=0, runs=0; double bits=0, gsumall=0;
      for(size_t g=0; g<K; ++g){
        const auto& fs=flagseq[g]; const auto& ms=memseq[g];
        std::vector<long long> sym; sym.reserve(fs.size()); { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?(long long)ms[mi++]:(long long)rep[g]); }
        std::unordered_set<u32> ds(ms.begin(),ms.end()); double gsum=0; for(u32 m:ds) gsum+=freq[m]; gsumall+=gsum;
        for(size_t i=0;i<sym.size();++i){
          bool isRep=(sym[i]==(long long)rep[g]);
          bool prevSame=(i>0 && sym[i]==sym[i-1]);
          if(!isRep){
            ++repl;
            if(prevSame) ++freeint;
            else { ++nonfree; bits += -std::log2(std::max(1e-12,(double)freq[(u32)sym[i]]/(gsum>0?gsum:1))); }
          }
          if(i==0||sym[i]!=sym[i-1]) ++runs;
        }
      }
      printf("interior-free: replacements=%llu interior_free=%llu (%.2f%%) nonfree(run-starts)=%llu runs(all)=%llu\n",
        (unsigned long long)repl,(unsigned long long)freeint, repl?100.0*freeint/repl:0.0,(unsigned long long)nonfree,(unsigned long long)runs);
      printf("   identity bits over run-starts only: %.3f b/%llu = %.3f MB (vs %.3f MB over all occ)\n",
        nonfree?bits/nonfree:0.0,(unsigned long long)nonfree, bits/8/1048576, repl?bits/8/1048576*(double)repl/nonfree:0.0);
    }
    // ---- dump a group's full structure ---------------------------------
    if(const char* dg=std::getenv("DUMPG")){
      size_t G=(size_t)atoi(dg);
      if(G<K){
        const auto& ms=memseq[G]; const auto& sa=slotart[G];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[G].size();++i) seq.push_back(flagseq[G][i]?ms[mi++]:(u32)rep[G]); }
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,std::unordered_set<u32>> art;
        for(size_t i=0;i<seq.size();++i) art[seq[i]].insert(sa[i]);
        printf("=== group %zu  rep=%s  members=%zu slots=%zu ===\n",G,id2word[rep[G]].c_str(),O.size(),seq.size());
        std::vector<std::pair<u32,u32>> ms2(O.begin(),O.end()); std::sort(ms2.begin(),ms2.end(),[&](auto&a,auto&b){return a.second>b.second;});
        for(auto&kv:ms2) printf("  %-22s count=%-5u articles=%zu\n", id2word[kv.first].c_str(), kv.second, art[kv.first].size());
        printf("  run sequence:\n");
        for(size_t i=0;i<seq.size();){ size_t j=i; while(j<seq.size()&&seq[j]==seq[i])++j; printf("   %s a=%u len=%zu\n", id2word[seq[i]].c_str(), (unsigned)sa[i], j-i); i=j; }
      }
    }
    // ---- instantiated key-based coders (lossless) ----------------------
    { const u32 MAXC=300; std::vector<u64> cc(MAXC,1), rgm(MAXC,1);
      double count_bits=0, rank_bits=0, prior_bits=0; u64 dep=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,u32> rem=O; u32 state=(u32)rep[g];
        std::unordered_map<u32,u32> rank; { std::vector<u32> mem=ms; std::sort(mem.begin(),mem.end(),[&](u32 a,u32 b){return freq[a]>freq[b];}); u32 r=0; for(u32 x:mem) if(!rank.count(x)) rank[x]=r++; }
        double gt=0; for(auto&kv:O) gt+=freq[kv.first];
        for(size_t i=0;i<seq.size();++i){
          u32 m=seq[i];
          if(m==state){ rem[m]--; continue; }
          std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
          { u32 ct=std::min<u32>(freq[m],MAXC-1); u64 tot=0; for(u64 x:cc) tot+=x; size_t amb=0;
            for(u32 x:C) if(std::min<u32>(freq[x],MAXC-1)==ct) ++amb;
            count_bits += -std::log2((double)cc[ct]/(double)tot) + std::log2((double)std::max<size_t>(amb,1)); cc[ct]++; }
          { u32 rk=std::min<u32>(rank[m],MAXC-1); u64 tot=0; for(u64 x:rgm) tot+=x; size_t amb=0;
            for(u32 x:C) if(std::min<u32>(rank.count(x)?rank[x]:MAXC-1,MAXC-1)==rk) ++amb;
            rank_bits += -std::log2((double)rgm[rk]/(double)tot) + std::log2((double)std::max<size_t>(amb,1)); rgm[rk]++; }
          { double gp=freq[m]/(gt>0?gt:1); prior_bits += -std::log2(gp>0?gp:1e-12); }
          ++dep; state=m; rem[m]--;
        }
      }
      printf("instantiated coders (%llu est):\n",(unsigned long long)dep);
      printf("   count-as-key : %.3f b/est = %.3f MB\n", count_bits/dep, count_bits/8/1048576);
      printf("   rank-as-key  : %.3f b/est = %.3f MB\n", rank_bits/dep, rank_bits/8/1048576);
      printf("   group-prior  : %.3f b/est = %.3f MB\n", prior_bits/dep, prior_bits/8/1048576);
    }
    // ---- freebie ladder: candidates under increasing knowledge ---------
    { std::unordered_map<u32,std::unordered_map<u32,std::unordered_set<u32>>> mA;
      { std::unordered_map<u32,std::unordered_map<u32,std::unordered_set<u32>>> t;
        for(size_t g=0; g<K; ++g) for(size_t k=0;k<memseq[g].size();++k) t[g][memseq[g][k]].insert(artseq[g][k]);
        mA.swap(t); }
      const int L=8; const char* ln[L]={"base(rem>0)","+count(m)","+A(m)","+count&A","+count==s","+rem>=arem","+count&A&sp","oracle"};
      double bits[L]={0}; u64 freec[L]={0}; u64 dep=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,u32> rem=O; u32 state=(u32)rep[g], curArt=0xffffffffu; size_t posInArt=0;
        std::unordered_map<u32,u32> artSlot; for(size_t k=0;k<sa.size();++k) artSlot[sa[k]]++;
        for(size_t i=0;i<seq.size();++i){
          if(sa[i]!=curArt){ curArt=sa[i]; posInArt=0; }
          u32 m=seq[i];
          if(m==state){ rem[m]--; ++posInArt; continue; }
          std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
          double n[L]; n[0]=(double)C.size();
          auto A=[&](u32 x)->u32{ return (u32)mA[g][x].size(); };
          u32 s=artSlot[curArt];
          size_t cCount=0,cA=0,cCA=0,cS=0,cFit=0,cCAS=0;
          for(u32 x:C){ if(freq[x]==freq[m])++cCount; if(A(x)==A(m))++cA; if(freq[x]==freq[m]&&A(x)==A(m))++cCA;
            if(freq[x]==s)++cS; size_t arem=0; if(rem[x]>=1){} if(A(x)&&freq[x]/A(x)==(A(m)?freq[m]/A(m):0)&&freq[x]==freq[m]&&A(x)==A(m))++cCAS; }
          n[1]=(double)cCount; n[2]=(double)cA; n[3]=(double)cCA; n[4]=(double)cS;
          { size_t arem=0; for(size_t j=i;j<seq.size()&&sa[j]==sa[i];++j) ++arem; for(u32 x:C) if(rem[x]>=arem)++cFit; }
          n[5]=(double)cFit; n[6]=(double)cCAS; n[7]=1.0;
          for(int k=0;k<L;++k){ double v=n[k]>0?n[k]:1; bits[k]+=std::log2(v); if(v<=1.0) ++freec[k]; }
          ++dep; state=m; rem[m]--; ++posInArt;
        }
      }
      printf("FREEBIE LADDER (%llu est):\n",(unsigned long long)dep);
      for(int k=0;k<L;++k) printf("   %-12s  free=%llu (%.2f%%)  bits=%.3f  MB=%.3f\n", ln[k],
        (unsigned long long)freec[k], 100.0*freec[k]/dep, bits[k]/dep, bits[k]/8/1048576);
    }
    // ---- full derived-variable analysis --------------------------------
    { std::unordered_map<u32,std::unordered_map<u32,std::unordered_set<u32>>> mA; std::unordered_map<u32,std::unordered_map<u32,u32>> mRank;
      { std::unordered_map<u32,std::unordered_map<u32,std::unordered_set<u32>>> t;
        for(size_t g=0; g<K; ++g) for(size_t k=0;k<memseq[g].size();++k) t[g][memseq[g][k]].insert(artseq[g][k]);
        mA.swap(t); }
      { for(size_t g=0; g<K; ++g){ std::vector<u32> mem=memseq[g]; std::sort(mem.begin(),mem.end(),[&](u32 a,u32 b){return freq[a]>freq[b];}); u32 r=0; for(u32 x:mem) if(!mRank[g].count(x)) mRank[g][x]=r++; } }
      const int NV=8; const char* vn[NV]={"count","A(arts)","spread","rank","length","1stchar","last2","in_dict"};
      double logn[NV]={0}; double ent[NV]={0};
      std::vector<std::unordered_map<u64,u64>> vc(NV);
      u64 dep=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,u32> rem=O; u32 state=(u32)rep[g];
        auto A=[&](u32 x)->u64{ return mA[g][x].size(); };
        for(size_t i=0;i<seq.size();++i){
          u32 m=seq[i];
          if(m==state){ rem[m]--; continue; }
          std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
          auto val=[&](int k,u32 x)->u64{ const std::string& w=id2word[x];
            switch(k){ case 0: return freq[x]; case 1: return A(x); case 2: return A(x)?freq[x]/A(x):0;
              case 3: return mRank[g].count(x)?mRank[g][x]:0; case 4: return w.size(); case 5: return w.empty()?0:(unsigned char)w[0];
              case 6: { u64 h=0; for(size_t t=w.size()>2?w.size()-2:0;t<w.size();++t) h=h*131+(unsigned char)w[t]; return h; }
              default: return dict.in_dict(w)?1:0; } };
          for(int k=0;k<NV;++k){ u64 vm=val(k,m); size_t cnt=0; for(u32 x:C) if(val(k,x)==vm) ++cnt; logn[k]+=std::log2((double)std::max<size_t>(cnt,1)); vc[k][vm]++; }
          ++dep; state=m; rem[m]--;
        }
      }
      printf("derived-variable analysis (%llu est):  [avg-candidates = 2^logn ; var-entropy H(v) bits]\n",(unsigned long long)dep);
      for(int k=0;k<NV;++k){ u64 tot=0; for(auto&kv:vc[k]) tot+=kv.second; double H=0; for(auto&kv:vc[k]){ double p=(double)kv.second/tot; H+=-p*std::log2(p);} 
        printf("   %-10s cands=%.2f  H(v)=%.2f  H(v)+res=%.2f\n", vn[k], std::pow(2.0,logn[k]/dep), H, H+logn[k]/dep); }
    }
    // ---- derived latent variables: candidate-set shrinkage -------------
    { std::unordered_map<u32,std::unordered_map<u32,std::unordered_set<u32>>> mA;
      { std::unordered_map<u32,std::unordered_map<u32,std::unordered_set<u32>>> t;
        for(size_t g=0; g<K; ++g) for(size_t k=0;k<memseq[g].size();++k) t[g][memseq[g][k]].insert(artseq[g][k]);
        mA.swap(t); }
      double base=0, byCount=0, byA=0, bySpread=0, byFit=0; u64 dep=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,u32> rem=O; u32 state=(u32)rep[g];
        for(size_t i=0;i<seq.size();++i){
          u32 m=seq[i];
          if(m==state){ rem[m]--; continue; }
          std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
          size_t arem=0; for(size_t j=i;j<seq.size()&&sa[j]==sa[i];++j) ++arem;
          auto A=[&](u32 x)->u32{ return (u32)mA[g][x].size(); };
          auto sp=[&](u32 x)->u32{ u32 a=A(x); return a?(u32)freq[x]/a:0; };
          size_t nCnt=0,nA=0,nSp=0,nFit=0;
          for(u32 x:C){ if(freq[x]==freq[m])++nCnt; if(A(x)==A(m))++nA; if(sp(x)==sp(m))++nSp; if(rem[x]>=arem)++nFit; }
          base+=std::log2((double)std::max<size_t>(C.size(),1));
          byCount+=std::log2((double)std::max<size_t>(nCnt,1));
          byA+=std::log2((double)std::max<size_t>(nA,1));
          bySpread+=std::log2((double)std::max<size_t>(nSp,1));
          byFit+=std::log2((double)std::max<size_t>(nFit,1));
          ++dep; state=m; rem[m]--;
        }
      }
      printf("derived-latent candidate-set log2 sizes (avg over %llu est):\n",(unsigned long long)dep);
      printf("   |C|                      %.3f\n",base/dep);
      printf("   given count(m)           %.3f\n",byCount/dep);
      printf("   given A(m)               %.3f\n",byA/dep);
      printf("   given spread=count/A(m)  %.3f\n",bySpread/dep);
      printf("   given rem>=article-rem   %.3f\n",byFit/dep);
    }
    // ---- feature / predictor accuracy analysis -------------------------
    { const int NP=10; u64 dep=0, hit[NP]={0,0,0,0,0,0,0,0,0,0};
      const char* pn[NP]={"maxfreq","maxrem","minrem","prev1","artlocal","newest","fitsarticle","maxprod","freqlast","maxA"};
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,u32> rem=O, artCnt; std::unordered_map<u32,u32> lastArtSeen; std::unordered_set<u32> lastArtMembers;
        u32 state=(u32)rep[g], prev1=(u32)rep[g], curArt=0xffffffffu; u32 lastArt=0xffffffffu;
        for(size_t i=0;i<seq.size();++i){
          if(sa[i]!=curArt){ lastArt=curArt; curArt=sa[i]; if(lastArt!=0xffffffffu){ lastArtMembers.clear(); } artCnt.clear(); }
          u32 m=seq[i];
          if(m==state){ rem[m]--; continue; }
          std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
          if(!C.empty()){
            u32 pmaxf=C[0],pmaxr=C[0],pminr=C[0],pprod=C[0],pfl=C[0],pmaxA=C[0],pfits=0;
            for(u32 x:C){
              if(freq[x]>freq[pmaxf])pmaxf=x;
              if(rem[x]>rem[pmaxr])pmaxr=x;
              if(rem[x]<rem[pminr])pminr=x;
              if((long long)freq[x]*rem[x] > (long long)freq[pprod]*rem[pprod])pprod=x;
              if(lastArtSeen.count(x)) { if(freq[x]>freq[pfl])pfl=x; }
            }
            (void)pfl;(void)pmaxA;(void)pfits;
            u32 pnew=0; bool nv=false; for(u32 x:C) if(!artCnt.count(x)){ if(!nv||freq[x]>freq[pnew]){pnew=x;nv=true;} }
            u32 fits=0; bool fv=false; size_t arem=0; for(size_t j=i;j<seq.size()&&sa[j]==sa[i];++j) ++arem;
            for(u32 x:C) if(rem[x]==arem){ fits=x; fv=true; break; }
            u32 pv[NP]={pmaxf,pmaxr,pminr,prev1,0,nv?pnew:pmaxf,fv?fits:pmaxf,pprod,pfl,pmaxf};
            // artlocal: last member seen in this article
            { u32 al=0; bool av=false; for(size_t j=i;j-->0 && sa[j]==sa[i];){ if(seq[j]!=state){ al=seq[j]; av=true; break; } } pv[4]= av?al:pmaxf; }
            for(int k=0;k<NP;++k) if(pv[k]==m) ++hit[k];
            ++dep;
          }
          artCnt[m]++; if(lastArt!=0xffffffffu) lastArtMembers.insert(m); lastArtSeen[m]=1; prev1=m; state=m; rem[m]--;
        }
      }
      printf("predictor accuracy (%llu establishments):\n",(unsigned long long)dep);
      for(int k=0;k<NP;++k) printf("   %-12s %.1f%%\n",pn[k],100.0*hit[k]/dep);
    }
    // ---- derivation: transportation / Hall forcing ---------------------
    { u64 forced_pos=0, tot_cells=0, forced_units=0, tot_units=0, art_saturated=0;
      for(size_t g=0; g<K; ++g){
        std::unordered_map<u32,long long> mc; std::unordered_map<u32,long long> as;
        for(size_t k=0;k<memseq[g].size();++k){ mc[memseq[g][k]]=(long long)freq[memseq[g][k]]; as[artseq[g][k]]++; }
        long long total=0; for(auto&kv:mc) total+=kv.second;
        for(auto&aas:as){ long long sa=aas.second; bool sat=false;
          for(auto&amc:mc){ long long forced=sa-(total-amc.second); if(forced>0){ ++forced_pos; forced_units+=forced; sat=true; } ++tot_cells; }
          if(sat) ++art_saturated; }
        for(auto&amc:mc) tot_units+=amc.second;
      }
      printf("transportation(Hall): forced (m,a) cells=%llu / %llu (%.3f%%)  forced units=%llu / %llu (%.3f%%)  saturated articles=%llu\n",
        (unsigned long long)forced_pos,(unsigned long long)tot_cells, tot_cells?100.0*forced_pos/tot_cells:0.0,
        (unsigned long long)forced_units,(unsigned long long)tot_units, tot_units?100.0*forced_units/tot_units:0.0,
        (unsigned long long)art_saturated);
    }
    // ---- derivable-info analysis (encoded file + group table) ----------
    { std::unordered_map<u64,u32> gac; std::unordered_map<u64,std::vector<u32>> gam;
      for(size_t g=0; g<K; ++g) for(size_t k=0;k<memseq[g].size();++k){ u64 key=((u64)g<<32)^artseq[g][k]; gac[key]++; gam[key].push_back(memseq[g][k]); }
      std::vector<u64> sdist(33,0), mdist(17,0); u64 pairs=gac.size(), oneMember=0, countEq=0, allInArticle=0;
      for(auto&kv:gac){ u32 s=kv.second; sdist[std::min<u64>(s,32)]++;
        auto&v=gam[kv.first]; std::unordered_set<u32> u(v.begin(),v.end()); mdist[std::min<size_t>(u.size(),16)]++;
        if(u.size()==1){ ++oneMember; u32 m=*u.begin(); if(freq[m]==s) ++countEq; u64 totOcc=0; (void)totOcc; } }
      printf("derivable: (group,article) pairs=%llu\n",(unsigned long long)pairs);
      printf("   s(=slots per pair): 1:%llu 2:%llu 3:%llu 4:%llu 5-8:%llu 9+:%llu\n",
        (unsigned long long)sdist[1],(unsigned long long)sdist[2],(unsigned long long)sdist[3],(unsigned long long)sdist[4],
        (unsigned long long)(sdist[5]+sdist[6]+sdist[7]+sdist[8]),(unsigned long long)(pairs-sdist[0]-sdist[1]-sdist[2]-sdist[3]-sdist[4]-sdist[5]-sdist[6]-sdist[7]-sdist[8]));
      printf("   distinct members/pair: 1:%llu 2:%llu 3:%llu 4+:%llu  (1-member=%.1f%%)\n",
        (unsigned long long)mdist[1],(unsigned long long)mdist[2],(unsigned long long)mdist[3],
        (unsigned long long)(pairs-mdist[1]-mdist[2]-mdist[3]), 100.0*oneMember/pairs);
      printf("   of 1-member pairs: member.count==s (word fully inside article)=%llu (%.1f%%)\n",
        (unsigned long long)countEq, oneMember?100.0*countEq/oneMember:0.0);
    }
    // ---- pointer / back-distance coding for returns --------------------
    { std::vector<u64> db(48,1), dr(64,1); u64 dhist[9]={0,0,0,0,0,0,0,0,0};
      double dist_bits=0, rank_bits=0; u64 dep=0, first=0, ret=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::vector<u32> runs; for(size_t i=0;i<seq.size();++i) if(i==0||seq[i]!=seq[i-1]) runs.push_back(seq[i]);
        std::unordered_map<u32,u32> last;            // member -> last run index
        std::unordered_map<u32,u32> seenpos;          // member -> position in seen-order
        std::vector<u32> seenorder;                   // order of first appearance of members
        for(size_t r=0;r<runs.size();++r){
          u32 m=runs[r];
          if(last.count(m)){
            ++ret;
            u32 dist=(u32)(r-last[m]);
            int b=0; {u32 d=dist; while(d>1){d>>=1;++b;}} if(b>47)b=47;
            u64 tot=0; for(u64 c:db) tot+=c; double bits=-std::log2((double)db[b]/(double)tot); db[b]++; dist_bits+=bits;
            dhist[std::min<size_t>(dist,8)]++;
            // distinct-rank variant: number of distinct members established since last use
            u32 sp=seenpos[m]; u32 rank=(u32)(seenorder.size()-1-sp); // 0 = most recent distinct
            int q=0; {u32 d=rank; while(d>1){d>>=1;++q;}} if(q>63)q=63;
            u64 rt2=0; for(u64 c:dr) rt2+=c; double rb=-std::log2((double)dr[q]/(double)rt2); dr[q]++; rank_bits+=rb;
          } else { ++first; if(seenpos.count(m)==0){ seenpos[m]=(u32)seenorder.size(); seenorder.push_back(m);} }
          last[m]=(u32)r; ++dep;
        }
      }
      double firstb=7.4; double total=dist_bits+firstb*first;
      printf("pointer dist: dep=%llu first=%llu ret=%llu dist=%.3f b (first=%0.1f est) total=%.3f MB (dist only=%.3f MB)\n",
        (unsigned long long)dep,(unsigned long long)first,(unsigned long long)ret, ret?dist_bits/ret:0.0, firstb,
        total/8/1048576, dist_bits/8/1048576);
      printf("   back-distance hist(<=8): 1:%llu 2:%llu 3:%llu 4:%llu 5:%llu 6:%llu 7:%llu 8:%llu\n",
        (unsigned long long)dhist[1],(unsigned long long)dhist[2],(unsigned long long)dhist[3],(unsigned long long)dhist[4],
        (unsigned long long)dhist[5],(unsigned long long)dhist[6],(unsigned long long)dhist[7],(unsigned long long)dhist[8]);
      printf("   distinct-rank return coding: %.3f b/ret\n", ret?rank_bits/ret:0.0);
    }
    // ---- occurrence / run-structure analysis ---------------------------
    { u64 tot_runs=0, tot_ret=0, tot_g=0, tot_slots=0; std::vector<u64> rh(33,0); u64 ret_imm=0, ret_art=0, ret_glob=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue; ++tot_g; tot_slots+=seq.size();
        u64 runs=1; for(size_t i=1;i<seq.size();++i) if(seq[i]!=seq[i-1]) ++runs;
        tot_runs+=runs; rh[std::min<size_t>(runs,32)]++;
        std::unordered_set<u32> seen; u32 prev=0xffffffffu; u32 prevArt=0xffffffffu;
        for(size_t i=0;i<seq.size();++i){
          if(seq[i]==prev){ prev=seq[i]; prevArt=sa[i]; continue; } // continuation
          if(seen.count(seq[i])){ ++tot_ret; if(sa[i]==prevArt) ++ret_imm; else ++ret_glob; }
          seen.insert(seq[i]); prev=seq[i]; prevArt=sa[i];
        }
      }
      printf("run-structure: groups=%llu slots=%llu runs=%llu (%.2f/grp) returns=%llu (%.2f%% of slots, same-art=%llu cross-art=%llu)\n",
        (unsigned long long)tot_g,(unsigned long long)tot_slots,(unsigned long long)tot_runs,tot_g?(double)tot_runs/tot_g:0,
        (unsigned long long)tot_ret, 100.0*tot_ret/tot_slots, (unsigned long long)ret_imm,(unsigned long long)ret_glob);
      printf("   runs-per-group hist: "); for(int i=1;i<=8;++i) printf("%d:%llu ",i,(unsigned long long)rh[i]); printf("9+:%llu\n",(unsigned long long)0);
    }
    // ---- count-only information floor (multinomial over counts) --------
    { double lb=0; u64 T=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        lb += lgamma((double)seq.size()+1.0);
        for(auto&kv:O) lb -= lgamma((double)kv.second+1.0);
        T += seq.size();
      }
      printf("count-only floor (multinomial): %.3f MB  (%.3f b/est, %llu slots)\n",
        lb/std::log(2.0)/8.0/1048576.0, T?lb/std::log(2.0)/(double)T:0.0, (unsigned long long)T);
    }
    // ---- GATED predict+escape identity coder --------------------------
    { std::string out; uint64_t low=0; uint32_t range=0xFFFFFFFF; uint64_t cs=1; unsigned char cc=0;
      auto sh=[&](){ if((uint32_t)(low>>32)!=0u||(uint32_t)low<0xFF000000u){ unsigned char t=cc;
          do{ out.push_back((char)(unsigned char)(t+(unsigned char)(low>>32))); t=0xFF; }while(--cs);
          cc=(unsigned char)(low>>24);} ++cs; low=(uint64_t)((uint32_t)low<<8); };
      auto enc=[&](uint32_t s,uint32_t sz,uint32_t tot){ if(!tot||!sz)return; range/=tot; low+=(uint64_t)s*range; range*=sz; while(range<(1u<<24)){ range<<=8; sh(); } };
      const int NP=4;
      std::vector<double> corr(64*NP,1.0), tot(64*NP,2.0);
      u64 dep=0; double info=0, oracle=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){ gp0[kv.first]=(double)kv.second; gt+=kv.second; }
        std::unordered_map<u32,u32> rem=O, artCnt; u32 curArt=0xffffffffu; u32 state=(u32)rep[g]; size_t posInArt=0;
        for(size_t i=0;i<seq.size();++i){
          if(sa[i]!=curArt){ curArt=sa[i]; artCnt.clear(); posInArt=0; }
          u32 m=seq[i];
          if(m==state){ rem[m]--; ++posInArt; continue; }
          std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
          size_t arem=0; for(size_t j=i;j<seq.size()&&sa[j]==sa[i];++j) ++arem;
          double nC=std::max<size_t>(C.size(),1);
          u32 p_hi=C.empty()?0:C[0]; for(u32 x:C) if(rem[x]>rem[p_hi])p_hi=x;
          u32 p_fr=0; double bf=-1; for(u32 x:C){ double f=gp0.count(x)?gp0[x]:0; if(f>bf){bf=f;p_fr=x;} }
          u32 p_ar=p_fr; bool arV=false; if(!artCnt.empty()){ arV=true; u32 b=0; for(auto&kv:artCnt) if(kv.second>b){b=kv.second;p_ar=kv.first;} }
          u32 p_so=0; int sole=0; for(u32 x:C) if(rem[x]>=arem){ if(sole==0)p_so=x; ++sole; }
          bool soV=(sole==1);
          u32 preds[NP]={p_hi,p_fr,p_ar,p_so}; bool valid[NP]={true,true,arV,soV};
          int gb=0; { size_t c=C.size(); while(c>1){c>>=1;++gb;} if(gb>7)gb=7; }
          int ab=(int)std::min<size_t>(posInArt,7); int ctx=gb*8+ab;
          int bestk=0; double ba=-1; for(int k=0;k<NP;++k) if(valid[k]){ double acc=corr[ctx*NP+k]/tot[ctx*NP+k]; if(acc>ba){ba=acc;bestk=k;} }
          u32 pred=preds[bestk]; bool ok=(m==pred);
          double p=corr[ctx*NP+bestk]/tot[ctx*NP+bestk];
          uint32_t fc=(uint32_t)std::max(1.0,std::min(65535.0,p*65536.0)); uint32_t ft=65536u;
          if(ok){ enc(0,fc,ft); info+=-std::log2((double)fc/ft); } else { enc(fc,ft-fc,ft); info+=-std::log2((double)(ft-fc)/ft); }
          corr[ctx*NP+bestk]+= ok?1:0; tot[ctx*NP+bestk]+=1;
          if(!ok){ size_t n=C.size(); if(n>1){ std::vector<u32> rest; for(u32 x:C) if(x!=pred) rest.push_back(x); std::sort(rest.begin(),rest.end());
            uint32_t idx=0; for(size_t k=0;k<rest.size();++k) if(rest[k]==m) idx=(uint32_t)k;
            enc(idx,1,(uint32_t)rest.size()); info+=-std::log2(1.0/(double)rest.size()); } }
          { double bp=gp0.count(m)?gp0[m]/(gt>0?gt:1):1e-12; double artTot=0; for(auto&kv:artCnt) artTot+=kv.second;
            double par=((artCnt.count(m)?artCnt[m]:0)+0.5*bp)/(artTot+0.5);
            double pp[NP]={bp,1.0/nC,par,(m==p_so&&sole==1)?0.5:1e-9};
            double bc=1e9; for(int k=0;k<NP;++k){ double c=-std::log2(pp[k]>0?pp[k]:1e-12); if(c<bc)bc=c; } oracle+=bc; }
          artCnt[m]++; ++posInArt; state=m; rem[m]--; ++dep;
        }
      }
      for(int k=0;k<5;k++) sh();
      printf("gated predict+escape: estab=%llu bytes=%llu MB=%.3f b/dep=%.3f info_MB=%.3f oracle_MB=%.3f\n",
        (unsigned long long)dep,(unsigned long long)out.size(), out.size()/1048576.0, dep?8.0*out.size()/dep:0.0, info/8/1048576, oracle/8/1048576);
    }
    // ---- ORACLE-base + free FIFO local-id on reuses -------------------
    for(int W : {1,2,3,4,5,6,8}){
      std::vector<u64> cnt((size_t)W+1,1);
      double info=0, first_info=0, reuse_info=0; u64 dep=0, first=0, reuse=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){ gp0[kv.first]=(double)kv.second; gt+=kv.second; }
        std::unordered_map<u32,u32> rem=O, artCnt; std::vector<u32> fifo; u32 state=(u32)rep[g]; u32 curArt=0xffffffffu; size_t posInArt=0;
        for(size_t i=0;i<seq.size();++i){
          if(sa[i]!=curArt){ curArt=sa[i]; artCnt.clear(); posInArt=0; }
          u32 m=seq[i];
          if(m==state){ rem[m]--; ++posInArt; continue; }
          std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
          double nC=std::max<size_t>(C.size(),1);
          size_t arem=0; for(size_t j=i;j<seq.size()&&sa[j]==sa[i];++j) ++arem;
          u32 p_so=0; int sole=0; for(u32 x:C) if(rem[x]>=arem){ if(sole==0)p_so=x; ++sole; }
          double gp=gp0.count(m)?gp0[m]/(gt>0?gt:1):1e-12;
          double artTot=0; for(auto&kv:artCnt) artTot+=kv.second;
          double par=((artCnt.count(m)?artCnt[m]:0)+0.5*gp)/(artTot+0.5);
          double pso=(m==p_so&&sole==1)?0.5:1e-9;
          double orc=std::min(-std::log2(gp>0?gp:1e-12),std::min(-std::log2(1.0/nC),std::min(-std::log2(par>0?par:1e-12),-std::log2(pso>0?pso:1e-12))));
          int rank=-1; for(size_t k=0;k<fifo.size() && (int)k<W;++k) if(fifo[k]==m){rank=(int)k;break;}
          if(rank>=0){ u64 tot=0; for(u64 c:cnt) tot+=c; double b=-std::log2((double)cnt[rank]/(double)tot); cnt[rank]++; info+=b; reuse_info+=b; ++reuse; }
          else { info+=orc; first_info+=orc; ++first;
            bool pres=false; for(size_t k=0;k<fifo.size();++k) if(fifo[k]==m){pres=true;break;} if(!pres) fifo.push_back(m); }
          artCnt[m]++; ++posInArt; state=m; rem[m]--; ++dep;
          if(rem[m]==0){ for(size_t k=0;k<fifo.size();++k) if(fifo[k]==m){ fifo.erase(fifo.begin()+k); break; } }
        }
      }
      printf("oracle+localid W=%d first=%llu reuse=%llu MB=%.3f b/dep=%.3f (first=%.3f reuse=%.3f)\n", W,
        (unsigned long long)first,(unsigned long long)reuse, info/8/1048576, dep?info/dep:0.0,
        first?first_info/first:0.0, reuse?reuse_info/reuse:0.0);
    }
    // ---- global-first-occurrence + local-id on ALL later occs ----------
    for(int mode=0; mode<4; ++mode){
      double info=0, first_info=0, reuse_info=0; u64 dep=0, first=0, reuse=0;
      u64 ch[9]={0,0,0,0,0,0,0,0,0}; u64 chreuse[9]={0,0,0,0,0,0,0,0,0};
      const double ALPHA=2.0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){ gp0[kv.first]=(double)kv.second; gt+=kv.second; }
        std::unordered_map<u32,u32> rem=O, artCnt; std::unordered_map<u32,u32> lid; u32 nextid=0; std::vector<u64> gcnt;
        std::unordered_map<u64,std::unordered_map<u32,double>> art,t1,rl_;
        u32 state=(u32)rep[g],p1=0xffffffffu,curArt=0xffffffffu; size_t posInArt=0;
        for(size_t i=0;i<seq.size();++i){
          if(sa[i]!=curArt){ curArt=sa[i]; artCnt.clear(); posInArt=0; }
          u32 m=seq[i];
          if(m==state){ rem[m]--; ++posInArt; continue; }
          std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
          double nC=std::max<size_t>(C.size(),1);
          double pg=gp0.count(m)?gp0[m]/(gt>0?gt:1):1e-12;
          double artTot=0; for(auto&kv:artCnt) artTot+=kv.second;
          double par=((artCnt.count(m)?artCnt[m]:0)+ALPHA*pg)/(artTot+ALPHA);
          double puni=1.0/nC;
          size_t rsum=0; for(u32 x:C) rsum+=rem[x]; double phr=rsum?(double)rem[m]/rsum:1e-12;
          auto bkey=[ALPHA](std::unordered_map<u64,std::unordered_map<u32,double>>&M,u64 k,u32 m,double pg)->double{
            auto it=M.find(k); double c=0,tot=0; if(it!=M.end()) for(auto&x:it->second){tot+=x.second; if(x.first==m)c=x.second;} return (c+ALPHA*pg)/(tot+ALPHA); };
          double ppr=bkey(t1,((u64)g<<32)^(u64)(p1==0xffffffffu?0xffffffffu:p1),m,pg);
          std::vector<double> pv={pg,par,ppr,puni,phr};
          double ob=1e9; for(double p:pv){ double c=-std::log2(p>0?p:1e-12); if(c<ob)ob=c; }
          if(mode==0) ch[std::min<size_t>(C.size(),8)]++;
          if(lid.count(m)){ // reuse
            if(mode==0) chreuse[std::min<size_t>(C.size(),8)]++;
            double b=0; if(mode==1){ b=std::log2((double)std::max<u32>(nextid,1)); } else if(mode==2){ b=std::log2((double)std::max<u32>(1,lid[m]+1)); }
            else if(mode==3){ if(gcnt.size()<(size_t)nextid) gcnt.resize(nextid,1); u64 tot=0; for(u64 c:gcnt) tot+=c; uint32_t id=lid[m]; b=-std::log2((double)gcnt[id]/(double)tot); gcnt[id]++; }
            info+=b; reuse_info+=b; ++reuse;
          } else { info+=ob; first_info+=ob; ++first; lid[m]=nextid++; gcnt.push_back(1); }
          art[(u64)g<<32^curArt][m]++; t1[(u64)g<<32^(u64)(p1==0xffffffffu?0xffffffffu:p1)][m]++;
          artCnt[m]++; ++posInArt; p1=m; state=m; rem[m]--; ++dep;
        }
      }
      printf("globalfirst mode=%d first=%llu reuse=%llu MB=%.3f b/dep=%.3f (first=%.3f reuse=%.3f)\n", mode,
        (unsigned long long)first,(unsigned long long)reuse, info/8/1048576, dep?info/dep:0.0,
        first?first_info/first:0.0, reuse?reuse_info/reuse:0.0);
      if(mode==0){ printf("   |C| at establishments: 1:%llu 2:%llu 3:%llu 4:%llu 5:%llu 6:%llu 7:%llu 8+:%llu\n",
        (unsigned long long)ch[1],(unsigned long long)ch[2],(unsigned long long)ch[3],(unsigned long long)ch[4],
        (unsigned long long)ch[5],(unsigned long long)ch[6],(unsigned long long)ch[7],(unsigned long long)ch[8]);
        printf("   |C| at REUSES:        1:%llu 2:%llu 3:%llu 4:%llu 5:%llu 6:%llu 7:%llu 8+:%llu\n",
        (unsigned long long)chreuse[1],(unsigned long long)chreuse[2],(unsigned long long)chreuse[3],(unsigned long long)chreuse[4],
        (unsigned long long)chreuse[5],(unsigned long long)chreuse[6],(unsigned long long)chreuse[7],(unsigned long long)chreuse[8]); }
    }
    // ---- free local-id BASE + rich-expert coder on first occurrences ---
    for(int W : {1,2,4}){
      std::unordered_map<u64,std::unordered_map<u32,double>> art,t1,t2,rl_;
      std::vector<u64> cnt((size_t)W+1,1);
      double info=0, first_info=0, reuse_info=0, mix_info=0; u64 dep=0, first=0, reuse=0;
      double eb[8]={0,0,0,0,0,0,0,0}; const char* en[8]={"group","unifC","artloc","prev1","prev2","runlen","hirem","sole"};
      std::vector<u64> rc(512,1); u64 rt=512; double rank_info=0;
      const double ALPHA=2.0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){ gp0[kv.first]=(double)kv.second; gt+=kv.second; }
        std::unordered_map<u32,u32> rem=O, artCnt;
        u32 state=(u32)rep[g],p1=0xffffffffu,p2=0xffffffffu,curArt=0xffffffffu; size_t posInArt=0;
        std::vector<u32> runlen(seq.size(),1); for(size_t i=seq.size();i-->1;) if(seq[i]==seq[i-1]) runlen[i-1]=runlen[i]+1;
        std::vector<u32> fifo;
        for(size_t i=0;i<seq.size();++i){
          if(sa[i]!=curArt){ curArt=sa[i]; artCnt.clear(); posInArt=0; }
          u32 m=seq[i];
          if(m==state){ rem[m]--; ++posInArt; continue; }
          std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
          double nC=std::max<size_t>(C.size(),1);
          double pg=gp0.count(m)?gp0[m]/(gt>0?gt:1):1e-12;
          auto bo=[&](std::unordered_map<u64,std::unordered_map<u32,double>>& M,u64 key)->double{
            auto it=M.find(key); double c=0,tot=0; if(it!=M.end()) for(auto&x:it->second){tot+=x.second; if(x.first==m)c=x.second;} return (c+ALPHA*pg)/(tot+ALPHA); };
          u64 k_art=((u64)g<<32)^curArt, k1=((u64)g<<32)^(u64)(p1==0xffffffffu?0xffffffffu:p1);
          u64 k2=((u64)g<<40)^((u64)(p2==0xffffffffu?0xffffffffu:p2)<<20)^(u64)(p1==0xffffffffu?0xfffffu:p1);
          u64 kr=((u64)g<<8)^std::min<u32>(runlen[i],8);
          size_t arem=0; for(size_t j=i;j<seq.size()&&sa[j]==sa[i];++j) ++arem;
          u32 p_so=0; int sole=0; for(u32 x:C) if(rem[x]>=arem){ if(sole==0)p_so=x; ++sole; }
          size_t rsum=0; for(u32 x:C) rsum+=rem[x]; double p_hr=rsum?(double)rem[m]/rsum:1e-12;
          double par=bo(art,k_art), p1v=bo(t1,k1), p2v=bo(t2,k2), prv=bo(rl_,kr);
          double puni=1.0/nC; double pso=(m==p_so&&sole==1)?1.0:1e-12;
          std::vector<double> pv={pg,puni,par,p1v,p2v,prv,p_hr,pso};
          double pomax=0, punim=1.0/(double)pv.size();
          for(double p:pv) pomax+=p>0?p:1e-12;
          double pmix=0; for(double p:pv) pmix+=p*punim;
          int rank=-1; for(size_t k=0;k<fifo.size()&&(int)k<W;++k) if(fifo[k]==m){rank=(int)k;break;}
          if(rank>=0){ u64 tot=0; for(u64 c:cnt) tot+=c; double b=-std::log2((double)cnt[rank]/(double)tot); cnt[rank]++; info+=b; reuse_info+=b; mix_info+=b; ++reuse; }
          else { for(int k=0;k<8;++k) eb[k]+=-std::log2(pv[k]>0?pv[k]:1e-12); double ob=1e9; for(double p:pv){ double c=-std::log2(p>0?p:1e-12); if(c<ob)ob=c; } double mb=-std::log2(pmix>0?pmix:1e-12);
            info+=ob; first_info+=ob; ++first; mix_info+=mb;
            { std::vector<std::pair<double,u32>> sc;
              for(u32 x:C){ double s=gp0.count(x)?gp0[x]/(gt>0?gt:1):0; s+=1.0/nC;
                if(x==p_so&&sole==1) s+=2.0; s+=artCnt.count(x)?(double)artCnt[x]:0;
                auto i1=t1.find(k1); if(i1!=t1.end()){auto j=i1->second.find(x); if(j!=i1->second.end()) s+=j->second;}
                s+=(double)rem[x]/(double)std::max<size_t>(rsum,1);
                sc.push_back({s,x}); }
              std::sort(sc.begin(),sc.end(),[](const std::pair<double,u32>&a,const std::pair<double,u32>&b){return a.first>b.first;});
              int rk=0; for(size_t k=0;k<sc.size();++k) if(sc[k].second==m){rk=(int)k;break;} if(rk>511)rk=511;
              rank_info+=-std::log2((double)rc[rk]/(double)rt); rc[rk]++; rt++;
            }
            bool pres=false; for(size_t k=0;k<fifo.size();++k) if(fifo[k]==m){pres=true;break;} if(!pres) fifo.push_back(m); }
          art[k_art][m]++; t1[k1][m]++; t2[k2][m]++; rl_[kr][m]++;
          artCnt[m]++; ++posInArt; p2=p1; p1=m; state=m; rem[m]--; ++dep;
          if(rem[m]==0){ for(size_t k=0;k<fifo.size();++k) if(fifo[k]==m){ fifo.erase(fifo.begin()+k); break; } }
        }
      }
      printf("localid+richexp W=%d first=%llu reuse=%llu MB=%.3f b/dep=%.3f (first=%.3f reuse=%.3f) mix_MB=%.3f\n", W,
        (unsigned long long)first,(unsigned long long)reuse, info/8/1048576, dep?info/dep:0.0,
        first?first_info/first:0.0, reuse?reuse_info/reuse:0.0, mix_info/8/1048576);
      printf("   rank-coded achievable: MB=%.3f b/dep=%.3f (firsts only)\n", (rank_info+reuse_info)/8/1048576, dep?(rank_info+reuse_info)/dep:0.0);
      printf("   experts(firsts only b/dep): ");
      for(int k=0;k<8;++k) printf("%s=%.3f ", en[k], first?eb[k]/first:0.0);
      printf("\n");
    }
    // ---- FIFO (arrival-order) local-id scheme -------------------------
    for(int W : {20,40,50,75,100,256,512}){
      std::vector<u64> cnt((size_t)W+1,1);
      double info=0; u64 dep=0, esc=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,u32> rem=O; std::vector<u32> fifo; u32 state=(u32)rep[g];
        for(size_t i=0;i<seq.size();++i){
          u32 m=seq[i];
          if(m==state){ rem[m]--; if(rem[m]==0){ for(size_t k=0;k<fifo.size();++k) if(fifo[k]==m){ fifo.erase(fifo.begin()+k); break; } } continue; }
          int rank=-1; for(size_t k=0;k<fifo.size() && (int)k<W;++k) if(fifo[k]==m){rank=(int)k;break;}
          size_t sym=(rank>=0)?(size_t)rank:(size_t)W;
          u64 tot=0; for(u64 c:cnt) tot+=c;
          info += -std::log2((double)cnt[sym]/(double)tot); cnt[sym]++;
          if(rank<0){ std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
            info += std::log2((double)std::max<size_t>(C.size(),1)); ++esc;
            bool pres=false; for(size_t k=0;k<fifo.size();++k) if(fifo[k]==m){pres=true;break;} if(!pres) fifo.push_back(m); }
          state=m; rem[m]--; ++dep;
          if(rem[m]==0){ for(size_t k=0;k<fifo.size();++k) if(fifo[k]==m){ fifo.erase(fifo.begin()+k); break; } }
        }
      }
      printf("fifo    W=%d estab=%llu escape=%llu bytes=%.0f MB=%.3f b/dep=%.3f\n", W,
        (unsigned long long)dep,(unsigned long long)esc, info/8, info/8/1048576, dep?info/dep:0.0);
    }
    // ---- FIFO/recency local-id scheme (global, bounded, escape) -------
    for(int W : {20,40,50,75,100,256,512}){
      std::vector<u64> cnt((size_t)W+1,1);
      double info=0; u64 dep=0, esc=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,u32> rem=O; std::vector<u32> mru; u32 state=(u32)rep[g];
        for(size_t i=0;i<seq.size();++i){
          u32 m=seq[i];
          if(m==state){ rem[m]--; if(rem[m]==0){ for(size_t k=0;k<mru.size();++k) if(mru[k]==m){ mru.erase(mru.begin()+k); break; } } continue; }
          int rank=-1; for(size_t k=0;k<mru.size() && (int)k<W;++k) if(mru[k]==m){rank=(int)k;break;}
          size_t sym=(rank>=0)?(size_t)rank:(size_t)W;
          u64 tot=0; for(u64 c:cnt) tot+=c;
          info += -std::log2((double)cnt[sym]/(double)tot); cnt[sym]++;
          if(rank<0){ std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
            info += std::log2((double)std::max<size_t>(C.size(),1)); ++esc; }
          for(size_t k=0;k<mru.size();++k) if(mru[k]==m){ mru.erase(mru.begin()+k); break; }
          mru.insert(mru.begin(), m);
          state=m; rem[m]--; ++dep;
          if(rem[m]==0){ for(size_t k=0;k<mru.size();++k) if(mru[k]==m){ mru.erase(mru.begin()+k); break; } }
        }
      }
      printf("recency W=%d estab=%llu escape=%llu bytes=%.0f MB=%.3f b/dep=%.3f\n", W,
        (unsigned long long)dep,(unsigned long long)esc, info/8, info/8/1048576, dep?info/dep:0.0);
    }
    // ---- local in-article index scheme --------------------------------
    { std::string out; uint64_t low=0; uint32_t range=0xFFFFFFFF; uint64_t cs=1; unsigned char cc=0;
      auto sh=[&](){ if((uint32_t)(low>>32)!=0u||(uint32_t)low<0xFF000000u){ unsigned char t=cc;
          do{ out.push_back((char)(unsigned char)(t+(unsigned char)(low>>32))); t=0xFF; }while(--cs);
          cc=(unsigned char)(low>>24);} ++cs; low=(uint64_t)((uint32_t)low<<8); };
      auto enc=[&](uint32_t s,uint32_t sz,uint32_t tot){ if(!tot||!sz)return; range/=tot; low+=(uint64_t)s*range; range*=sz; while(range<(1u<<24)){ range<<=8; sh(); } };
      u64 dep=0, newc=0, repc=0; double info=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,u32> rem=O, localmap; u32 state=(u32)rep[g]; u32 localcount=0; (void)sa;
        for(size_t i=0;i<seq.size();++i){
          u32 m=seq[i];
          if(m==state){ rem[m]--; continue; }
          auto it=localmap.find(m);
          if(it!=localmap.end()){ uint32_t lid=it->second; enc(lid,1,localcount); info+=std::log2((double)localcount); ++repc; }
          else { std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first); std::sort(C.begin(),C.end());
            uint32_t idx=0; for(size_t k=0;k<C.size();++k) if(C[k]==m) idx=(uint32_t)k;
            enc(idx,1,(uint32_t)C.size()); info+=std::log2((double)C.size()); localmap[m]=localcount++; ++newc; }
          state=m; rem[m]--; ++dep;
        }
      }
      for(int k=0;k<5;k++) sh();
      printf("local-index: estab=%llu new=%llu in-article-repeat=%llu bytes=%llu MB=%.3f b/dep=%.3f\n",
        (unsigned long long)dep,(unsigned long long)newc,(unsigned long long)repc,
        (unsigned long long)out.size(), out.size()/1048576.0, dep?8.0*out.size()/dep:0.0);
    }
    // ---- known-member reference: article resets, first=full, later=ref --
    { std::string out; uint64_t low=0; uint32_t range=0xFFFFFFFF; uint64_t cs=1; unsigned char cc=0;
      auto sh=[&](){ if((uint32_t)(low>>32)!=0u||(uint32_t)low<0xFF000000u){ unsigned char t=cc;
          do{ out.push_back((char)(unsigned char)(t+(unsigned char)(low>>32))); t=0xFF; }while(--cs);
          cc=(unsigned char)(low>>24);} ++cs; low=(uint64_t)((uint32_t)low<<8); };
      auto enc=[&](uint32_t s,uint32_t sz,uint32_t tot){ if(!tot||!sz)return; range/=tot; low+=(uint64_t)s*range; range*=sz; while(range<(1u<<24)){ range<<=8; sh(); } };
      u64 dep=0, first=0, ref=0; double info=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g]; const auto& sa=slotart[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
        std::unordered_map<u32,u32> rem=O, seen; u32 curArt=0xffffffffu, state=(u32)rep[g]; u32 nseen=0;
        for(size_t i=0;i<seq.size();++i){
          if(sa[i]!=curArt){ curArt=sa[i]; seen.clear(); nseen=0; }   // article reset
          u32 m=seq[i];
          if(m==state){ rem[m]--; continue; }
          auto it=seen.find(m);
          if(it!=seen.end()){ enc(it->second,1,nseen); info+=std::log2((double)nseen); ++ref; }
          else { std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first); std::sort(C.begin(),C.end());
            uint32_t idx=0; for(size_t k=0;k<C.size();++k) if(C[k]==m) idx=(uint32_t)k;
            enc(idx,1,(uint32_t)C.size()); info+=std::log2((double)C.size()); seen[m]=nseen++; ++first; }
          state=m; rem[m]--; ++dep;
        }
      }
      for(int k=0;k<5;k++) sh();
      printf("known-ref: estab=%llu first(full)=%llu later(ref)=%llu bytes=%llu MB=%.3f b/dep=%.3f\n",
        (unsigned long long)dep,(unsigned long long)first,(unsigned long long)ref,
        (unsigned long long)out.size(), out.size()/1048576.0, dep?8.0*out.size()/dep:0.0);
    }
    // ---- establish / recall / default coder ---------------------------
    { std::string out; uint64_t low=0; uint32_t range=0xFFFFFFFF; uint64_t cs=1; unsigned char cc=0;
      auto sh=[&](){ if((uint32_t)(low>>32)!=0u||(uint32_t)low<0xFF000000u){ unsigned char t=cc;
          do{ out.push_back((char)(unsigned char)(t+(unsigned char)(low>>32))); t=0xFF; }while(--cs);
          cc=(unsigned char)(low>>24);} ++cs; low=(uint64_t)((uint32_t)low<<8); };
      auto enc=[&](uint32_t s,uint32_t sz,uint32_t tot){ if(!tot||!sz)return; range/=tot; low+=(uint64_t)s*range; range*=sz; while(range<(1u<<24)){ range<<=8; sh(); } };
      double cd=1,cr=1,cn=1; std::vector<double> ri(256,1.0); double rit=256.0;
      u64 dep=0, nD=0,nR=0,nN=0; double info=0;
      for(size_t g=0; g<K; ++g){
        const auto& ms=memseq[g];
        std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
        if(seq.empty()) continue;
        std::unordered_map<u32,double> gp0; double gt=0; for(u32 m:seq) gp0[m]=(double)freq[m];
        for(auto&kv:gp0) gt+=kv.second;
        std::vector<u32> est; std::unordered_map<u32,u32> estIdx;
        u32 state=(u32)rep[g];
        for(u32 m:seq){
          if(m==state) continue;
          bool isD=(m==(u32)rep[g]); bool isR=(estIdx.count(m)!=0);
          double tot=cd+cr+cn;
          uint32_t cD=(uint32_t)std::max(1.0,std::min(65534.0,cd/tot*65536.0));
          uint32_t cR=(uint32_t)std::max(1.0,std::min(65534.0,cr/tot*65536.0));
          if(cD+cR>65535){cR=65535-cD;}
          if(isD){ enc(0,cD,65536); info+=-std::log2((double)cD/65536); }
          else if(isR){ enc(cD,cR,65536); info+=-std::log2((double)cR/65536); }
          else { enc(cD+cR,65536-cD-cR,65536); info+=-std::log2((double)(65536-cD-cR)/65536); }
          if(isD)++nD; else if(isR)++nR; else ++nN;
          if(isD){} else if(isR){ u32 idx=estIdx[m]; u32 b=idx<255?idx:255;
            double p=ri[b]/rit; uint32_t fc=(uint32_t)std::max(1.0,std::min(65535.0,p*65536.0));
            enc(0,fc,65536); info+=-std::log2((double)fc/65536); ri[b]+=1; rit+=1;
          } else {
            // new member: code among the group's members with the freq prior
            std::vector<std::pair<u32,double>> cf; double sm=0;
            for(auto&kv:gp0){ cf.push_back({kv.first,kv.second}); sm+=kv.second; }
            std::sort(cf.begin(),cf.end());
            double acc=0,pm=0; for(auto&x:cf){ if(x.first==m){pm=x.second;break;} acc+=x.second; }
            uint32_t cl=(uint32_t)std::floor(acc/sm*1000000.0);
            uint32_t ch=(uint32_t)std::floor((acc+pm)/sm*1000000.0);
            if(ch<=cl)ch=cl+1;
            enc(cl,ch-cl,1000000); info+=-std::log2(pm/sm);
            estIdx[m]=(u32)est.size(); est.push_back(m);
          }
          state=m; ++dep;
        }
      }
      for(int k=0;k<5;k++) sh();
      printf("establish/recall/default: estab=%llu D=%llu R=%llu N=%llu bytes=%llu MB=%.3f b/dep=%.3f info_MB=%.3f\n",
        (unsigned long long)dep,(unsigned long long)nD,(unsigned long long)nR,(unsigned long long)nN,
        (unsigned long long)out.size(), out.size()/1048576.0, dep?8.0*out.size()/dep:0.0, info/8/1048576);
    }
    return 0;
  }

  // ---- metadata stream: run-length coded per group ---------------------
  // Per group the representative-slot sequence is a stream of symbols where a
  // slot is either a genuine occurrence of the representative (free) or a
  // replacement of some member. Equal adjacent symbols form runs; each run is
  // coded once (symbol + length) so every interior occurrence of a run is free.
  u64 meta_bytes=0, m_groups=0, m_members=0, m_replacements=0, m_free=0, m_runs=0, m_genuine=0;
  {
    FILE* mf=fopen(METAPATH.c_str(),"wb"); if(!mf){fprintf(stderr,"cannot write %s\n",METAPATH.c_str()); exit(2);}
    auto putv=[&](u64 v){ while(v>=128){ putc((int)((v&0x7f)|0x80),mf); v>>=7; } putc((int)(v&0x7f),mf); };
    auto putw=[&](u32 id){ auto it=dict.rank.find(id2word[id]);
      if(it!=dict.rank.end()){ putc(1,mf); putv(it->second); }
      else { putc(0,mf); putv(id2word[id].size()); for(char ch:id2word[id]) putc((int)(unsigned char)ch,mf); } };
    u32 ng=0; for(size_t g=0;g<K;++g){ for(u8 f:flagseq[g]) if(f){++ng;break;} }
    putv(ng);
    for(size_t g=0; g<K; ++g){
      const auto& fs=flagseq[g];
      size_t R=0; for(u8 f:fs) if(f)++R; if(!R) continue;
      ++m_groups;
      // group table: representative + distinct members with global frequency
      putw((u32)rep[g]);
      std::unordered_set<u32> dss(memseq[g].begin(),memseq[g].end());
      std::vector<u32> mems(dss.begin(),dss.end()); std::sort(mems.begin(),mems.end());
      putv(mems.size()); m_members+=mems.size();
      for(u32 m: mems){ putw(m); putv(freq[m]); }
      std::unordered_map<u32,u32> idx; for(size_t k=0;k<mems.size();++k) idx[mems[k]]=(u32)k;
      // symbol sequence: 0xffffffff = genuine, else member identity
      std::vector<u32> sym; sym.reserve(fs.size());
      { size_t mi=0; for(size_t i=0;i<fs.size();++i) sym.push_back(fs[i]?memseq[g][mi++]:0xffffffffu); }
      size_t nrun=0; for(size_t i=0;i<sym.size();++i) if(i==0||sym[i]!=sym[i-1]) ++nrun;
      putv(nrun); m_runs+=nrun;
      size_t i=0;
      while(i<sym.size()){
        size_t j=i; while(j<sym.size()&&sym[j]==sym[i]) ++j;
        if(sym[i]==0xffffffffu){ putc(0,mf); m_genuine+=(j-i); }
        else { putc(1,mf); putv(idx[sym[i]]); m_replacements+=(j-i); if(j-i>=1) m_free+=(j-i)-1; }
        putv(j-i);
        i=j;
      }
    }
    fclose(mf);
    FILE* chk=fopen(METAPATH.c_str(),"rb"); if(chk){ fseek(chk,0,SEEK_END); meta_bytes=(u64)ftell(chk); fclose(chk); }
  }
  if (std::getenv("META_FAST")) {
    fprintf(stderr, "META_FAST: wrote %s (%llu bytes), skipping measurements\n",
            METAPATH.c_str(), (unsigned long long)meta_bytes);
    return 0;
  }
  long long wrt_save=(long long)WRT_ORIG-(long long)WRT_RR;
  // information-theoretic lower bound for the member assignment (table
  // frequencies): sum over replacements of -log2 P(member | group).
  double member_bits=0; u64 m_rep=0;
  for(size_t g=0; g<K; ++g){ const auto& ms=memseq[g]; if(ms.empty()) continue;
    std::unordered_set<u32> ds(ms.begin(),ms.end()); double gsum=0; for(u32 m:ds) gsum+=freq[m];
    for(u32 m: ms){ double p=freq[m]/gsum; member_bits += -std::log2(p>0?p:1e-12); ++m_rep; } }
  // conditional entropies: how much the free article/previous context removes
  auto cond_ent2=[](std::vector<std::pair<u64,u32>>& v){
    std::sort(v.begin(),v.end()); double H=0; size_t tot=v.size(); if(!tot)return 0.0; size_t s=0;
    while(s<v.size()){ size_t e=s; while(e<v.size()&&v[e].first==v[s].first)++e;
      size_t t=s; while(t<e){ size_t u=t; while(u<e&&v[u].second==v[t].second)++u;
        double p=(double)(u-t)/(e-s); H+=((double)(e-s)/tot)*(-p*std::log2(p)); t=u; } s=e; }
    return H; };
  std::vector<std::pair<u64,u32>> v_ga,v_gp,v_gap;
  for(size_t g=0; g<K; ++g){ const auto& ms=memseq[g]; const auto& as=artseq[g];
    for(size_t i=0;i<ms.size();++i){
      v_ga.emplace_back(((u64)g<<32)^(u64)as[i], ms[i]);
      if(i>0){ v_gp.emplace_back(((u64)g<<32)^(u64)ms[i-1], ms[i]);
        v_gap.emplace_back(((u64)g<<40)^((u64)as[i]<<20)^(u64)(ms[i-1]&0xfffff), ms[i]); } } }
  double H_ga=cond_ent2(v_ga), H_gp=cond_ent2(v_gp), H_gap=cond_ent2(v_gap);
  printf("H(member|group):                  %.2f bits/occ = %.2f MB\n", m_rep?member_bits/m_rep:0.0, member_bits/8.0/1048576.0);
  printf("H(member|group,article):          %.2f bits/occ = %.2f MB\n", v_ga.size()?H_ga/v_ga.size():0.0, H_ga/8.0/1048576.0);
  printf("H(member|group,prev):             %.2f bits/occ = %.2f MB\n", v_gp.size()?H_gp/v_gp.size():0.0, H_gp/8.0/1048576.0);
  printf("H(member|group,article,prev):     %.2f bits/occ = %.2f MB\n", v_gap.size()?H_gap/v_gap.size():0.0, H_gap/8.0/1048576.0);
  // article-autofill scheme: name the member once per (group, article) pair;
  // every occurrence of that pair is then free unless the pair spans several
  // members (then only the within-pair assignment is coded).
  {
    u64 pairs=0, pairs_single=0, pairs_multi=0, occ_single=0, occ_multi=0;
    double est_bits=0;
    for(size_t g=0; g<K; ++g){ const auto& ms=memseq[g]; const auto& as=artseq[g]; if(ms.empty())continue;
      std::unordered_set<u32> gm(ms.begin(),ms.end());
      double glog=std::log2((double)std::max<size_t>(gm.size(),1));
      std::unordered_map<u32,std::vector<u32>> byart;
      for(size_t i=0;i<ms.size();++i) byart[as[i]].push_back(ms[i]);
      for(auto& kv: byart){ ++pairs; std::unordered_set<u32> ds(kv.second.begin(),kv.second.end());
        est_bits += glog;
        if(ds.size()==1){ ++pairs_single; occ_single+=kv.second.size(); }
        else { ++pairs_multi; occ_multi+=kv.second.size();
          std::unordered_map<u32,int> c; for(u32 m: kv.second) c[m]++;
          for(auto& x: c){ double p=(double)x.second/kv.second.size(); est_bits += -std::log2(p)*x.second; } } } }
    printf("group-article pairs:              %llu (single-member %llu, multi-member %llu)\n",
           (unsigned long long)pairs,(unsigned long long)pairs_single,(unsigned long long)pairs_multi);
    printf("occurrences: in single-member pairs %llu, in multi-member pairs %llu\n",
           (unsigned long long)occ_single,(unsigned long long)occ_multi);
    printf("article-autofill estimate:        %.0f bits = %.2f MB (%.2f bits/occ)\n",
           est_bits, est_bits/8.0/1048576.0, m_rep?est_bits/m_rep:0.0);
  }
  // ==== run method (default R), adaptive, global text order =============
  // For each group slot in text order: boundary bit (new run?), then if new a
  // label flag (is the run the default R?) and, if not, the member serial coded
  // with an adaptive model prior-seeded from global counts. Every occurrence
  // that continues its run is free.
  {
    double run_bits=0; u64 run_occ=0, run_runs=0, run_depart=0;
    std::array<double,33> posc; for(auto& x: posc) x=0.5; double postot=33*0.5;
    std::array<double,2> newc{{0.5,0.5}};
    for(size_t g=0; g<K; ++g){
      const auto& fs=flagseq[g]; if(fs.empty()) continue;
      const auto& ms=memseq[g];
      // slot member sequence (rep[g] for genuine, member for replacement)
      std::vector<u32> seq; seq.reserve(fs.size());
      { size_t mi=0; for(size_t i=0;i<fs.size();++i) seq.push_back(fs[i]?ms[mi++]:(u32)rep[g]); }
      // adaptive counts
      double cont=0.5, newr=0.5, deflt=0.5, nond=0.5;
      std::unordered_map<u32,double> mc; double msum=0;
      { std::unordered_set<u32> ds(ms.begin(),ms.end()); for(u32 m:ds){ mc[m]=(double)freq[m]; msum+=freq[m]; } }
      const auto& sa=slotart[g];
      u32 prev=0xffffffffu; bool first=true;
      u32 cur=0xffffffffu; std::vector<u32> mtf;
      for(size_t ii=0; ii<seq.size(); ++ii){
        u32 member=seq[ii];
        if(sa[ii]!=cur){ cur=sa[ii]; mtf.clear(); }
        ++run_occ;
        bool nr = first ? true : (member!=prev);
        first=false;
        if(!nr){ double p=cont/(cont+newr); run_bits += -std::log2(p); cont+=1; prev=member; continue; }
        { double pc=cont/(cont+newr); run_bits += -std::log2(1.0-pc); }
        newr+=1; ++run_runs;
        if(member==(u32)rep[g]){ double pl=deflt/(deflt+nond); run_bits += -std::log2(pl); deflt+=1; }
        else {
          double pl=deflt/(deflt+nond); run_bits += -std::log2(1.0-pl); nond+=1; ++run_depart;
          int pos=-1; for(size_t k=0;k<mtf.size();++k) if(mtf[k]==member){ pos=(int)k; break; }
          if(pos>=0 && pos<32){
            double pk=newc[0]/(newc[0]+newc[1]); run_bits += -std::log2(pk); newc[0]+=1;
            double p=posc[pos]/postot; run_bits += -std::log2(p); posc[pos]+=1; postot+=1;
            u32 v=mtf[pos]; mtf.erase(mtf.begin()+pos); mtf.insert(mtf.begin(),v);
          } else {
            double pn=newc[1]/(newc[0]+newc[1]); run_bits += -std::log2(pn); newc[1]+=1;
            double p=mc[member]/msum; run_bits += -std::log2(p>0?p:1e-12); mc[member]+=1; msum+=1;
            mtf.insert(mtf.begin(),member); if(mtf.size()>32) mtf.pop_back();
          }
        }
        prev=member;
      }
    }
    printf("run method (article MTF):          %.0f bits = %.2f MB (%.3f bits/occurrence)\n",
           run_bits, run_bits/8.0/1048576.0, run_occ?run_bits/run_occ:0.0);
    printf("run method occurrences=%llu runs=%llu departures=%llu\n",
           (unsigned long long)run_occ,(unsigned long long)run_runs,(unsigned long long)run_depart);
  }
  // ==== ablations: where the assignment cost lives =====================
  {
    std::vector<u32> gs(K,0), gr(K,0);
    for(u32 id=0;id<N;++id) if(nocc[id]&&cls[id]>=0){ gs[cls[id]]++; if(repl_id[id]>=0) gr[cls[id]]++; }
    auto pstat=[&](std::vector<u32>& v,const char* nm){
      std::vector<u32> s; for(u32 x:v) if(x) s.push_back(x); std::sort(s.begin(),s.end());
      if(s.empty()){printf("%-30s empty\n",nm);return;}
      double sum=0; for(u32 x:s) sum+=x;
      printf("%-30s n=%zu min=%u p25=%u med=%u p75=%u p90=%u mean=%.1f max=%u\n",
        nm,s.size(),s[0],s[s.size()/4],s[s.size()/2],s[s.size()*3/4],s[s.size()*9/10],sum/s.size(),s.back());
    };
    pstat(gs,"cluster size (all nouns)");
    pstat(gr,"cluster retained members");
  }
  {
    std::unordered_map<u32,u64> dist_hist; std::unordered_map<u32,u64> gaphist; u64 ngap=0;
    double b_g=0,b_ga=0,b_gp=0,b_gap=0; u64 ndep=0;
    std::unordered_map<u64,std::unordered_map<u32,double>> c_ga,c_gp,c_gap;
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g]; const auto& as=artseq[g]; if(ms.empty())continue;
      std::unordered_map<u32,double> gp0; double gt=0;
      for(u32 m: ms) if(!gp0.count(m)){ gp0[m]=(double)freq[m]; gt+=freq[m]; }
      std::vector<size_t> slots; for(size_t i=0;i<flagseq[g].size();++i) if(flagseq[g][i]) slots.push_back(i);
      u32 prevslot=0;
      for(size_t k=0;k<slots.size();++k){ ++gaphist[(u32)(slots[k]-prevslot)]; prevslot=(u32)slots[k]+1; ++ngap; }
      { std::unordered_map<u32,std::unordered_set<u32>> tmp; for(size_t k=0;k<ms.size();++k) tmp[as[k]].insert(ms[k]); for(auto&kv:tmp) ++dist_hist[(u32)kv.second.size()]; }
      u32 prev=0xffffffffu;
      for(size_t k=0;k<ms.size();++k){
        u32 m=ms[k]; u32 art=as[k]; ++ndep;
        u64 k2=((u64)g<<32)^art;
        u64 k3=((u64)g<<32)^(u64)(prev==0xffffffffu?0xffffffffu:prev);
        u64 k4=((u64)g<<40)^((u64)art<<16)^(u64)(prev==0xffffffffu?0xffffu:prev);
        // predict all, then update
        double p_g=gp0[m]/gt;
        auto& cga=c_ga[k2]; double tga=0; for(auto&x:cga)tga+=x.second;
        double p_ga=(cga[m]+1.0*p_g)/(tga+1.0);
        auto& cgp=c_gp[k3]; double tgp=0; for(auto&x:cgp)tgp+=x.second;
        double p_gp=(cgp[m]+1.0*p_g)/(tgp+1.0);
        auto& cgap=c_gap[k4]; double tgap=0; for(auto&x:cgap)tgap+=x.second;
        double p_prior=(cga[m]+1.0*p_g)/(tga+1.0);
        double p_gap=(cgap[m]+1.0*p_prior)/(tgap+1.0);
        b_g += -std::log2(p_g>0?p_g:1e-12);
        b_ga += -std::log2(p_ga>0?p_ga:1e-12);
        b_gp += -std::log2(p_gp>0?p_gp:1e-12);
        b_gap+= -std::log2(p_gap>0?p_gap:1e-12);
        cga[m]+=1; cgp[m]+=1; cgap[m]+=1;
        prev=m;
      }
    }
    double gb=0; { u64 tot=0; for(auto&kv:gaphist)tot+=kv.second; for(auto&kv:gaphist){ double p=(double)kv.second/tot; gb+=-std::log2(p)*(double)kv.second; } }
    printf("\n=== Assignment ablations (departures) ===\n");
    printf("departures                    %llu\n",(unsigned long long)ndep);
    printf("H(M|G)                        %.2f b/event = %.2f MB\n", ndep?b_g/ndep:0, b_g/8/1048576);
    printf("H(M|G,A)                      %.2f b/event = %.2f MB\n", ndep?b_ga/ndep:0, b_ga/8/1048576);
    printf("H(M|G,prev)                   %.2f b/event = %.2f MB\n", ndep?b_gp/ndep:0, b_gp/8/1048576);
    printf("H(M|G,A,prev)                 %.2f b/event = %.2f MB\n", ndep?b_gap/ndep:0, b_gap/8/1048576);
    printf("sparse gap cost               %.2f b/gap   = %.2f MB (%llu gaps)\n", ngap?gb/ngap:0, gb/8/1048576,(unsigned long long)ngap);
    printf("sparse + H(M|G,A,prev) total  %.2f MB\n", (gb+b_gap)/8/1048576);
    printf("distinct retained members per (g,article):");
    for(u32 d=1; d<=8; ++d){ auto it=dist_hist.find(d); printf(" %u:%llu",d,it!=dist_hist.end()?(unsigned long long)it->second:0ULL); }
    u64 pairs=0; for(auto&kv:dist_hist)pairs+=kv.second;
    printf("  total_pairs=%llu\n",(unsigned long long)pairs);
  }
  // ==== implicit-state + sparse-transition + constraint simulator ======
  // Decoder defaults to the representative; a state persists for free; the
  // decoder knows every member's global count and all previously transmitted
  // transitions, so it can (a) continue, (b) be forced when only one member has
  // remaining count, or (c) need a transmitted transition.
  {
    u64 tot_slots=0, free_cont=0, forced_uniq=0, forced_amb=0, unexp=0;
    double mb_g=0, mb_ga=0; std::unordered_map<u32,u64> gaphist; u64 ngap=0;
    std::unordered_map<u64,std::unordered_map<u32,double>> c_ga, c_gap;
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g]; const auto& as=artseq[g];
      std::vector<u32> seq; seq.reserve(flagseq[g].size());
      { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      std::unordered_map<u32,u32> cnt; for(u32 m: seq) cnt[m]++;
      std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:cnt){ gp0[kv.first]=(double)freq[kv.first]; gt+=freq[kv.first]; }
      std::unordered_map<u32,u32> rem=cnt;
      u32 c=(u32)rep[g]; u32 prevslot=0; u32 prevmember=0xffffffffu;
      const auto& sa=slotart[g];
      for(size_t i=0;i<seq.size();++i){
        ++tot_slots;
        u32 m=seq[i];
        bool event=false; u32 em=0; int type=0;
        if(rem[c]==0){
          int cands=0; u32 only=0; for(auto&kv:rem) if(kv.second>0){ ++cands; only=kv.first; }
          if(cands<=1){ c=only; ++forced_uniq; }
          else { c=m; ++forced_amb; event=true; em=m; type=2; }
        } else {
          if(m==c){ ++free_cont; }
          else { c=m; ++unexp; event=true; em=m; type=1; }
        }
        if(event){
          u32 art=sa[i]; u64 k2=((u64)g<<32)^art;
          double p_g=gp0[em]/(gt>0?gt:1);
          // conditioned on (g,article) with group backoff
          auto& cga=c_ga[k2]; double tga=0; for(auto&x:cga)tga+=x.second;
          double p_ga=(cga[em]+1.0*p_g)/(tga+1.0);
          mb_g += -std::log2(p_g>0?p_g:1e-12);
          mb_ga += -std::log2(p_ga>0?p_ga:1e-12);
          cga[em]+=1;
          if(type==1){ ++gaphist[(u32)(i-prevslot)]; ++ngap; prevslot=(u32)i+1; }
        }
        rem[c]--;
      }
    }
    double gb=0; { u64 tot=0; for(auto&kv:gaphist)tot+=kv.second; for(auto&kv:gaphist){ double p=(double)kv.second/tot; gb+=-std::log2(p)*(double)kv.second; } }
    printf("\n=== Implicit states + sparse transitions + constraint completion ===\n");
    printf("slots total                   %llu\n",(unsigned long long)tot_slots);
    printf("  free continuations          %llu\n",(unsigned long long)free_cont);
    printf("  forced transitions (unique) %llu\n",(unsigned long long)forced_uniq);
    printf("  forced transitions (ambig)  %llu\n",(unsigned long long)forced_amb);
    printf("  unexpected transitions      %llu\n",(unsigned long long)unexp);
    printf("  explicit events total       %llu (%.2f%% of slots)\n",
           (unsigned long long)(forced_amb+unexp), 100.0*(forced_amb+unexp)/tot_slots);
    printf("event member H(M|G)           %.2f b = %.2f MB\n", (forced_amb+unexp)?mb_g/(forced_amb+unexp):0, mb_g/8/1048576);
    printf("event member H(M|G,A)         %.2f b = %.2f MB\n", (forced_amb+unexp)?mb_ga/(forced_amb+unexp):0, mb_ga/8/1048576);
    printf("unexpected gaps               %.2f b/gap = %.2f MB (%llu gaps)\n", ngap?gb/ngap:0, gb/8/1048576,(unsigned long long)ngap);
    printf("TOTAL (gaps + H(M|G,A))       %.2f MB\n", (gb+mb_ga)/8/1048576);
  }
  // ==== RETURN/SWITCH state machine (positions implied, RETURN free) ====
  {
    u64 slots=0, free_cont=0, forced_unique=0, forced_event=0, unexp_event=0, ret=0, swi=0;
    double cmd_bits=0, member_bits=0; u64 ncmd=0, nswi=0;
    double ret_c=0.5, swi_c=0.5;
    std::unordered_map<u32,u64> gaphist; u64 ngap=0;
    std::unordered_map<u64,std::unordered_map<u32,double>> c_mem;
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g];
      std::vector<u32> seq; seq.reserve(flagseq[g].size());
      { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      std::unordered_map<u32,u32> cnt; for(u32 m: seq) cnt[m]++;
      std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:cnt){ gp0[kv.first]=(double)freq[kv.first]; gt+=freq[kv.first]; }
      std::unordered_map<u32,std::uint32_t> rem=cnt;
      u32 state=(u32)rep[g]; u32 prevslot=0;
      for(size_t i=0;i<seq.size();++i){
        ++slots; u32 m=seq[i];
        bool change=false;
        if(rem[state]==0){
          int cands=0; u32 only=0; for(auto&kv:rem) if(kv.second>0){ ++cands; only=kv.first; }
          if(cands<=1){ state=only; ++forced_unique; }
          else { change=true; ++forced_event; }  // position known (counts), no gap
        } else if(m==state){ ++free_cont; }
        else { change=true; ++unexp_event; ++gaphist[(u32)(i-prevslot)]; ++ngap; prevslot=(u32)i+1; }
        if(change){
          bool isRet = (m==(u32)rep[g]);
          double pc=ret_c/(ret_c+swi_c);
          cmd_bits += -std::log2(isRet?pc:1.0-pc); ++ncmd;
          if(isRet) ret_c+=1; else swi_c+=1;
          if(isRet) ++ret; else { ++swi; ++nswi;
            double p=gp0[m]/(gt>0?gt:1); member_bits += -std::log2(p>0?p:1e-12);
            c_mem[(u64)g][m]+=1;
          }
          state=m;
        }
        rem[m]--;
      }
    }
    double gb=0; { u64 tot=0; for(auto&kv:gaphist)tot+=kv.second; for(auto&kv:gaphist){ double p=(double)kv.second/tot; gb+=-std::log2(p)*(double)kv.second; } }
    printf("\n=== RETURN/SWITCH state machine ===\n");
    printf("slots=%llu free_cont=%llu forced_unique=%llu forced_event=%llu unexp=%llu\n",
      (unsigned long long)slots,(unsigned long long)free_cont,(unsigned long long)forced_unique,
      (unsigned long long)forced_event,(unsigned long long)unexp_event);
    printf("changes total=%llu  RETURN=%llu (%.1f%%)  SWITCH=%llu (%.1f%%)\n",
      (unsigned long long)(ret+swi),(unsigned long long)ret, (ret+swi)?100.0*ret/(ret+swi):0,
      (unsigned long long)swi, (ret+swi)?100.0*swi/(ret+swi):0);
    printf("command cost   %.3f b/change = %.2f MB\n", ncmd?cmd_bits/ncmd:0, cmd_bits/8/1048576);
    printf("SWITCH member  %.2f b = %.2f MB\n", nswi?member_bits/nswi:0, member_bits/8/1048576);
    printf("event gaps     %.2f b/gap = %.2f MB (%llu gaps)\n", ngap?gb/ngap:0, gb/8/1048576,(unsigned long long)ngap);
    printf("TOTAL (cmd+member+gaps) %.2f MB  |  per slot %.3f b\n",
      (cmd_bits+member_bits+gb)/8/1048576, slots?(cmd_bits+member_bits+gb)/slots:0);
  }
  // ==== ablation: cheaper state changes ================================
  {
    u64 rlr[6]={0}, rlo[6]={0};
    u64 cA[2]={0,0}, cB[3]={0,0,0}, cC[3]={0,0,0};
    double mA=0,mB=0,mC=0; u64 evA=0,evB=0,evC=0;
    std::unordered_map<u32,u64> gapA,gapB,gapC;
    std::vector<std::vector<u32>> swiTargets(K);
    // per group-size-range accumulators
    struct RS { u64 groups=0, slots=0, swi=0; double membits=0; };
    std::unordered_map<int,RS> rng;
    auto rngof=[](u32 n){ if(n<=8)return 0; if(n<=16)return 1; if(n<=32)return 2; if(n<=64)return 3; if(n<=128)return 4; if(n<=256)return 5; if(n<=512)return 6; return 7; };
    const char* rname[8]={"1-8","9-16","17-32","33-64","65-128","129-256","257-512","513+"};
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g];
      std::vector<u32> seq; seq.reserve(flagseq[g].size());
      { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      std::unordered_map<u32,u32> cnt; for(u32 m:seq) cnt[m]++;
      std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:cnt){ gp0[kv.first]=(double)freq[kv.first]; gt+=freq[kv.first]; }
      struct Run{ u32 m,l,st; }; std::vector<Run> runs;
      for(size_t i=0;i<seq.size();++i){ if(i==0||seq[i]!=seq[i-1]) runs.push_back({seq[i],0,(u32)i}); runs.back().l++; }
      for(auto&r:runs){ int b=(int)std::min<u32>(r.l,5); ++rlr[b]; rlo[b]+=r.l; }
      int rid=rngof((u32)cnt.size()); rng[rid].groups++; rng[rid].slots+=seq.size();
      // A baseline (persistent SWITCH/RETURN)
      u32 state=(u32)rep[g], prev=0;
      for(auto&r:runs){ if(r.m==state) continue; bool isRet=(r.m==(u32)rep[g]);
        if(isRet)++cA[0]; else { ++cA[1]; swiTargets[g].push_back(r.m); double p=gp0[r.m]/(gt>0?gt:1); mA+=-std::log2(p>0?p:1e-12); rng[rid].membits+=-std::log2(p>0?p:1e-12); ++rng[rid].swi; }
        ++evA; ++gapA[(u32)(r.st-prev)]; prev=r.st+1; state=r.m; }
      // B singleton direct
      state=(u32)rep[g]; prev=0;
      for(auto&r:runs){ if(r.m==state) continue; double p=gp0[r.m]/(gt>0?gt:1);
        if(r.l==1){ ++cB[2]; mB+=-std::log2(p>0?p:1e-12); ++evB; ++gapB[(u32)(r.st-prev)]; prev=r.st+1; }
        else { bool isRet=(r.m==(u32)rep[g]); if(isRet)++cB[0]; else {++cB[1]; mB+=-std::log2(p>0?p:1e-12);}
          ++evB; ++gapB[(u32)(r.st-prev)]; prev=r.st+1; state=r.m; } }
      // C doubleton direct
      state=(u32)rep[g]; prev=0;
      for(auto&r:runs){ if(r.m==state) continue; double p=gp0[r.m]/(gt>0?gt:1);
        if(r.l<=2){ ++cC[2]; mC+=-std::log2(p>0?p:1e-12); ++evC; ++gapC[(u32)(r.st-prev)]; prev=r.st+1; }
        else { bool isRet=(r.m==(u32)rep[g]); if(isRet)++cC[0]; else {++cC[1]; mC+=-std::log2(p>0?p:1e-12);}
          ++evC; ++gapC[(u32)(r.st-prev)]; prev=r.st+1; state=r.m; } }
    }
    auto Hc=[&](u64* c,int n){ u64 t=0; for(int i=0;i<n;++i)t+=c[i]; if(!t)return 0.0; double h=0; for(int i=0;i<n;++i) if(c[i]){ double p=(double)c[i]/t; h+=-std::log2(p)*(double)c[i]; } return h; };
    auto Hg=[&](std::unordered_map<u32,u64>& h){ u64 t=0; for(auto&kv:h)t+=kv.second; if(!t)return 0.0; double b=0; for(auto&kv:h){ double p=(double)kv.second/t; b+=-std::log2(p)*(double)kv.second; } return b; };
    printf("\n=== Ablation: cheaper state changes ===\n");
    printf("run-length distribution (runs / occurrences):\n");
    for(int b=1;b<=5;++b) printf("  len %s%u: %llu runs / %llu occ\n", b==5?">=":"", b, (unsigned long long)rlr[b],(unsigned long long)rlo[b]);
    double gbA=Hg(gapA),gbB=Hg(gapB),gbC=Hg(gapC);
    printf("A baseline    : cmd=%.2f MB mem=%.2f MB gap=%.2f MB total=%.2f MB (ev=%llu)\n",
      Hc(cA,2)/8/1048576, mA/8/1048576, gbA/8/1048576, (Hc(cA,2)+mA+gbA)/8/1048576, (unsigned long long)evA);
    printf("B singleton   : cmd=%.2f MB mem=%.2f MB gap=%.2f MB total=%.2f MB (ev=%llu)\n",
      Hc(cB,3)/8/1048576, mB/8/1048576, gbB/8/1048576, (Hc(cB,3)+mB+gbB)/8/1048576, (unsigned long long)evB);
    printf("C doubleton   : cmd=%.2f MB mem=%.2f MB gap=%.2f MB total=%.2f MB (ev=%llu)\n",
      Hc(cC,3)/8/1048576, mC/8/1048576, gbC/8/1048576, (Hc(cC,3)+mC+gbC)/8/1048576, (unsigned long long)evC);
    // Part 2: frequency-ranked and hot-set SWITCH coders
    double fr_bits=0; u64 fr_n=0;
    double hs_bits[6]={0,0,0,0,0,0}; u64 hs_tab[6]={0,0,0,0,0,0};
    int Ns[6]={2,4,8,16,32,64};
    for(size_t g=0; g<K; ++g){ auto& v=swiTargets[g]; if(v.empty())continue;
      std::unordered_map<u32,u64> tc; for(u32 m:v) tc[m]++;
      u64 tot=v.size(); fr_n+=tot;
      for(auto&kv:tc){ double p=(double)kv.second/tot; fr_bits+= -std::log2(p)*(double)kv.second; }
      std::vector<std::pair<u64,u32>> ord; for(auto&kv:tc) ord.push_back({kv.second,kv.first});
      std::sort(ord.begin(),ord.end(),[](auto&a,auto&b){return a.first>b.first;});
      std::unordered_map<u32,u32> gsz; for(u32 m: v) gsz[m]=1; double glog=std::log2((double)std::max<size_t>(tc.size(),1));
      for(int t=0;t<6;++t){ int N=Ns[t]; hs_tab[t]+=(u64)(N*glog); // hot-set table
        u64 hot=0, esc=0; std::unordered_set<u32> hset;
        for(int k=0;k<N && k<(int)ord.size();++k){ hot+=ord[k].first; hset.insert(ord[k].second); }
        esc=tot-hot;
        // rank symbols: N hot + escape; escape payload ~ log2(nonhot size)
        double hsym=0; for(int k=0;k<N && k<(int)ord.size();++k){ double p=(double)ord[k].first/tot; hsym+=-std::log2(p)*(double)ord[k].first; }
        if(esc){ double p=(double)esc/tot; hsym+=-std::log2(p)*(double)esc; }
        double fallback=esc*std::log2((double)std::max<size_t>(tc.size(),1));
        hs_bits[t]+=hsym+fallback; }
    }
    printf("\nfrequency-ranked SWITCH: %.2f b/swi = %.2f MB (%llu switches)\n", fr_n?fr_bits/fr_n:0, fr_bits/8/1048576,(unsigned long long)fr_n);
    for(int t=0;t<6;++t) printf("hot-set N=%2d: SWITCH=%.2f MB table=%.2f MB total=%.2f MB\n",
      Ns[t], hs_bits[t]/8/1048576, hs_tab[t]/8/1048576, (hs_bits[t]+hs_tab[t])/8/1048576);
    printf("\ngroup-size breakdown (baseline member cost):\n");
    printf("%-8s %8s %12s %10s %12s\n","range","groups","slots","switches","member MB");
    for(int r=0;r<8;++r){ auto it=rng.find(r); if(it==rng.end())continue;
      printf("%-8s %8llu %12llu %10llu %12.2f\n",rname[r],(unsigned long long)it->second.groups,
        (unsigned long long)it->second.slots,(unsigned long long)it->second.swi,it->second.membits/8/1048576); }
  }
  // ==== residual rank coding with obligation-inferred candidates ========
  {
    u64 trans=0, cont=0, ret=0, swi=0, narrow_used=0, pred_ok=0, pred_tot=0, free1=0;
    double id_bits=0; u64 csb[11]={0};
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g]; const auto& sa=slotart[g];
      std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      std::unordered_map<u32,u32> cnt; for(u32 m:seq)cnt[m]++;
      std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:cnt){gp0[kv.first]=(double)freq[kv.first]; gt+=freq[kv.first];}
      std::unordered_map<u32,u32> rem=cnt;
      size_t N=seq.size(); std::vector<u32> artrun(N,1);
      for(size_t i=N-1;i>0;--i) if(sa[i]==sa[i-1]) artrun[i-1]=artrun[i]+1;
      u32 state=(u32)rep[g];
      for(size_t i=0;i<N;++i){ u32 m=seq[i];
        if(m==state){ ++cont; rem[m]--; continue; }
        ++trans;
        if(m==(u32)rep[g]){ ++ret; state=m; rem[m]--; continue; }
        ++swi;
        std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
        double sumprior=0;
        if(i==0 || sa[i]!=sa[i-1]){
          std::vector<u32> C2; double sp2=0; bool has=false;
          for(u32 x:C) if(rem[x]>=artrun[i]){ C2.push_back(x); sp2+=gp0[x]; if(x==m)has=true; }
          if(has && !C2.empty() && C2.size()<C.size()){ C=C2; sumprior=sp2; ++narrow_used; }
        }
        if(sumprior==0) for(u32 x:C) sumprior+=gp0[x];
        if(C.size()==1) ++free1;
        double p=gp0[m]/(sumprior>0?sumprior:1);
        id_bits += -std::log2(p>0?p:1e-12);
        u32 pred=0; double best=-1; for(u32 x:C){ if(gp0[x]>best){best=gp0[x];pred=x;} }
        ++pred_tot; if(pred==m)++pred_ok;
        size_t cs=C.size(); int b= cs<=1?0: cs==2?1: cs<=4?2: cs<=8?3: cs<=16?4: cs<=32?5: cs<=64?6: cs<=128?7: cs<=256?8: cs<=512?9:10;
        ++csb[b];
        state=m; rem[m]--;
      }
    }
    printf("\n=== Residual rank coding (obligation-inferred candidates) ===\n");
    printf("transitions=%llu  continuation=%llu  RETURN=%llu  SWITCH=%llu\n",
      (unsigned long long)trans,(unsigned long long)cont,(unsigned long long)ret,(unsigned long long)swi);
    printf("SWITCH identity     : %.2f b/swi = %.2f MB\n", swi?id_bits/swi:0, id_bits/8/1048576);
    printf("prediction accuracy : %.1f%% (correct -> 0 bits)\n", pred_tot?100.0*pred_ok/pred_tot:0);
    printf("forced unique cands : %llu\n",(unsigned long long)free1);
    printf("article-narrowed    : %llu\n",(unsigned long long)narrow_used);
    printf("candidate sizes     : 1:%llu 2:%llu 3-4:%llu 5-8:%llu 9-16:%llu 17-32:%llu 33-64:%llu 65-128:%llu 129-256:%llu 257-512:%llu 513+:%llu\n",
      (unsigned long long)csb[0],(unsigned long long)csb[1],(unsigned long long)csb[2],(unsigned long long)csb[3],
      (unsigned long long)csb[4],(unsigned long long)csb[5],(unsigned long long)csb[6],(unsigned long long)csb[7],
      (unsigned long long)csb[8],(unsigned long long)csb[9],(unsigned long long)csb[10]);
    printf("avg identity/all transitions: %.3f b\n", trans?id_bits/trans:0);
  }
  // ==== obligation/elimination constraint simulator =====================
  // Per group: the decoder knows each member's remaining occurrence count and
  // remaining article count (both from the group table / decoded history).
  // It eliminates members that cannot take the next transition (already used in
  // this article when they need one-per-article), then codes a rank in the
  // surviving candidate set. Counts propagate across articles.
  {
    u64 trans=0, cont=0, ret=0, swi=0, free1=0, mandatory_total=0;
    double id_bits=0; u64 csb[11]={0};
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g]; const auto& sa=slotart[g];
      std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      size_t N=seq.size();
      // total counts and total article counts (decoder-known via table)
      std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
      std::unordered_map<u32,std::unordered_set<u32>> arts; for(size_t i=0;i<N;++i) arts[seq[i]].insert(sa[i]);
      std::unordered_map<u32,u32> remA; for(auto&kv:arts) remA[kv.first]=(u32)kv.second.size();
      std::unordered_map<u32,u32> usedInArt;
      u32 state=(u32)rep[g]; u32 curArt=0xffffffffu;
      for(size_t i=0;i<N;++i){
        // article boundary: decrement remaining-article for members used in the
        // article we are leaving
        if(sa[i]!=curArt){ if(curArt!=0xffffffffu){ for(auto&kv:usedInArt) if(kv.second && remA[kv.first]>0) remA[kv.first]--; } curArt=sa[i]; usedInArt.clear(); }
        u32 m=seq[i];
        if(m==state){ ++cont; O[m]--; usedInArt[m]++; continue; }
        ++trans;
        if(m==(u32)rep[g]){ ++ret; state=m; O[m]--; usedInArt[m]++; continue; }
        ++swi;
        // candidate set from surviving obligations
        std::vector<u32> C; u64 mand=0;
        for(auto&kv:O){ u32 x=kv.first; if(kv.second==0) continue;
          if(remA[x]>0 && kv.second==remA[x]) ++mand;  // mandatory one-per-article
          if(usedInArt[x]>=1 && kv.second<=remA[x]) continue;  // once-per-article already used here
          C.push_back(x);
        }
        mandatory_total+=mand;
        if(C.size()==1) ++free1;
        if(!C.empty()) id_bits += std::log2((double)C.size());
        size_t cs=C.size(); int b= cs<=1?0: cs==2?1: cs<=4?2: cs<=8?3: cs<=16?4: cs<=32?5: cs<=64?6: cs<=128?7: cs<=256?8: cs<=512?9:10;
        ++csb[b];
        state=m; O[m]--; usedInArt[m]++;
      }
    }
    printf("\n=== Obligation/elimination constraint simulator ===\n");
    printf("transitions=%llu cont=%llu RETURN=%llu SWITCH=%llu\n",
      (unsigned long long)trans,(unsigned long long)cont,(unsigned long long)ret,(unsigned long long)swi);
    printf("identity (log2|C|)   : %.2f b/swi = %.2f MB  | %.3f b/transition\n",
      swi?id_bits/swi:0, id_bits/8/1048576, trans?id_bits/trans:0);
    printf("forced (|C|==1)      : %llu\n",(unsigned long long)free1);
    printf("mandatory members    : %llu\n",(unsigned long long)mandatory_total);
    printf("candidate sizes      : 1:%llu 2:%llu 3-4:%llu 5-8:%llu 9-16:%llu 17-32:%llu 33-64:%llu 65-128:%llu 129-256:%llu 257-512:%llu 513+:%llu\n",
      (unsigned long long)csb[0],(unsigned long long)csb[1],(unsigned long long)csb[2],(unsigned long long)csb[3],
      (unsigned long long)csb[4],(unsigned long long)csb[5],(unsigned long long)csb[6],(unsigned long long)csb[7],
      (unsigned long long)csb[8],(unsigned long long)csb[9],(unsigned long long)csb[10]);
  }
  // ==== information floor of the group representation ===================
  // Given only the member counts (what the table provides), the number of
  // distinct member orderings of a group's slot sequence is N!/prod(O_m!).
  // log2 of that is the irreducible information the decoder cannot derive.
  {
    double floor_bits=0, art_floor_bits=0, art_map_bits=0; u64 slots=0;
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g];
      std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue; size_t N=seq.size(); slots+=N;
      std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
      double v=lgamma((double)N+1.0); for(auto&kv:O) v-=lgamma((double)kv.second+1.0);
      floor_bits += v/0.6931471805599453;
      // article-aware: within each article, a member's copies are indistinguishable
      // and article slots are ordered; approximate floor = sum over articles
      // log2(n_a! / prod(O_ma!)) summed, but members recur across articles, so
      // only count the within-article ordering that is NOT already fixed by the
      // article-local member multiset. We compute the count-only floor exactly
      // and the article-local component as a lower estimate.
      std::unordered_map<u32,std::unordered_map<u32,u32>> artO;
      const auto& sa=slotart[g];
      for(size_t i=0;i<N;++i) artO[sa[i]][seq[i]]++;
      for(auto&akv:artO){ u32 n=0; for(auto&kv:akv.second)n+=kv.second;
        double av=lgamma((double)n+1.0); for(auto&kv:akv.second) av-=lgamma((double)kv.second+1.0);
        art_floor_bits += av/0.6931471805599453; }
      // article-mapping floor: number of ways to assign one member per article
      // slot-set with member m used in exactly A[m] articles = P!/prod(A[m]!)
      std::unordered_map<u32,u32> Am;
      for(auto&akv:artO) for(auto&mkv:akv.second) if(mkv.second>0) Am[mkv.first]++;
      double mv=lgamma((double)artO.size()+1.0);
      for(auto&kv:Am) mv-=lgamma((double)kv.second+1.0);
      art_map_bits += mv/0.6931471805599453;
    }
    printf("\n=== Information floor (group table = counts only) ===\n");
    printf("slots=%llu\n",(unsigned long long)slots);
    printf("count-only ordering floor      : %.0f bits = %.2f MB (%.3f b/slot)\n",
      floor_bits, floor_bits/8/1048576, slots?floor_bits/slots:0);
    printf("within-article ordering floor  : %.0f bits = %.2f MB (%.3f b/slot)\n",
      art_floor_bits, art_floor_bits/8/1048576, slots?art_floor_bits/slots:0);
    printf("article-mapping floor (counts+A) : %.0f bits = %.2f MB\n",
      art_map_bits, art_map_bits/8/1048576);
  }
  // ==== persistent state + direct departures + mechanisms + joint blocks ==
  {
    u64 slots=0, cont=0, dep=0, forced=0, repdep=0, small=0, recdep=0, gen=0;
    double bitsB=0, bitsC=0, bitsD=0;   // B persistent, C +mechanisms, D joint floor
    u64 rng_dep[8]={0};
    std::unordered_map<int,double> rng_ident; std::unordered_map<int,u64> rng_nonfree;
    auto rngof=[](u32 n){ if(n<=8)return 0; if(n<=16)return 1; if(n<=32)return 2; if(n<=64)return 3; if(n<=128)return 4; if(n<=256)return 5; if(n<=512)return 6; return 7; };
    const char* rn[8]={"1-8","9-16","17-32","33-64","65-128","129-256","257-512","513+"};
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g];
      std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      int rid=rngof((u32)std::unordered_set<u32>(seq.begin(),seq.end()).size());
      std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
      std::unordered_map<u32,u32> rem=O;
      // D: joint floor for this group (counts only)
      { double v=lgamma((double)seq.size()+1.0); for(auto&kv:O) v-=lgamma((double)kv.second+1.0); bitsD+=v/0.6931471805599453; }
      u32 state=(u32)rep[g]; u32 lastNew=0xffffffffu; u32 lastLast=0xffffffffu;
      double gbits=0; u64 gnonfree=0;
      for(size_t i=0;i<seq.size();++i){
        ++slots; u32 m=seq[i];
        if(m==state){ ++cont; rem[m]--; continue; }
        ++dep;
        // B: candidates = all with remaining count
        u64 cB=0; for(auto&kv:rem) if(kv.second>0) ++cB;
        double bB = cB?std::log2((double)cB):0; bitsB+=bB;
        // C: mechanisms: rep cheap; unique -> free; recent -> cheap; else rank
        double bC;
        if(m==(u32)rep[g]){ bC=0.4; ++repdep; }
        else {
          u64 cC=0; for(auto&kv:rem) if(kv.second>0) ++cC;
          if(cC<=1){ bC=0; ++forced; }
          else if(m==lastNew || m==lastLast){ bC=0.9; ++recdep; }
          else { bC=std::log2((double)cC); ++gen; if(cC<=8)++small; }
        }
        bitsC+=bC; gbits+=bC; ++gnonfree;
        rng_ident[rid]+=bC; rng_nonfree[rid]++;
        rng_dep[rid]++;
        state=m; lastLast=lastNew; lastNew=m; rem[m]--;
      }
    }
    u64 nonfree = slots-cont;
    printf("\n=== Persistent state + mechanisms + joint blocks ===\n");
    printf("group_occ=%llu free_cont=%llu nonfree=%llu runs/est=%llu\n",
      (unsigned long long)slots,(unsigned long long)cont,(unsigned long long)nonfree,(unsigned long long)dep);
    printf("departures: forced_free=%llu rep_cheap=%llu recent_cheap=%llu general=%llu (small<=8 %llu)\n",
      (unsigned long long)forced,(unsigned long long)repdep,(unsigned long long)recdep,(unsigned long long)gen,(unsigned long long)small);
    printf("B persistent direct      : %.2f MB  %.2f b/nonfree  %.2f b/dep\n",bitsB/8/1048576, nonfree?bitsB/nonfree:0, dep?bitsB/dep:0);
    printf("C + mechanisms           : %.2f MB  %.2f b/nonfree  %.2f b/dep\n",bitsC/8/1048576, nonfree?bitsC/nonfree:0, dep?bitsC/dep:0);
    printf("D joint block floor      : %.2f MB  %.2f b/nonfree\n",bitsD/8/1048576, nonfree?bitsD/nonfree:0);
    printf("per group-size range (C bits / nonfree occ):\n");
    for(int r=0;r<8;++r){ if(!rng_nonfree[r])continue;
      printf("  %-8s ident=%.3f MB  nonfree=%llu  b/nonfree=%.2f\n",rn[r],rng_ident[r]/8/1048576,
        (unsigned long long)rng_nonfree[r],rng_ident[r]/rng_nonfree[r]); }
  }
  // ==== constraint-idea audit ==========================================
  // Each rule is applied incrementally; we record how often it fires and the
  // resulting candidate-set histogram at each establishment.
  {
    // accumulators per rule-set
    struct A { double bits=0; u64 free1=0, dep=0; u64 fire=0; };
    A base, r_used, r_mand, r_force, r_cap, r_all;
    u64 n_art=0, n_art_force=0;
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g]; const auto& sa=slotart[g];
      std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      size_t N=seq.size();
      std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
      std::unordered_map<u32,u32> A; for(size_t i=0;i<N;++i) if(O.count(seq[i])) A[seq[i]]=0;
      { std::unordered_map<u32,std::unordered_set<u32>> tmp; for(size_t i=0;i<N;++i) tmp[seq[i]].insert(sa[i]); for(auto&kv:tmp) A[kv.first]=(u32)kv.second.size(); }
      std::unordered_map<u32,std::unordered_set<u32>> unused_arts; // remaining articles not yet visited
      u32 state=(u32)rep[g]; u32 cur=0xffffffffu;
      std::unordered_map<u32,u32> usedIn; // member -> times used in current article
      // remaining article count per member, and remaining slot capacity
      std::unordered_map<u32,u32> remA=A;
      u64 artsLeft=0;
      // precompute article list
      std::vector<u32> artlist; for(size_t i=0;i<N;++i) if(i==0||sa[i]!=sa[i-1]) artlist.push_back(sa[i]);
      size_t artIdx=0;
      for(size_t i=0;i<N;++i){
        if(sa[i]!=cur){ // new article
          if(cur!=0xffffffffu){ for(auto&kv:usedIn) if(kv.second && remA[kv.first]>0) remA[kv.first]--; }
          cur=sa[i]; usedIn.clear(); ++artIdx; ++n_art;
        }
        u32 m=seq[i];
        if(m==state){ O[m]--; usedIn[m]++; continue; }
        // establishment
        base.dep++; r_used.dep++; r_mand.dep++; r_force.dep++; r_cap.dep++; r_all.dep++;
        // base candidates
        std::vector<u32> C; for(auto&kv:O) if(kv.second>0) C.push_back(kv.first);
        double lb = C.empty()?0:std::log2((double)C.size()); base.bits+=lb; if(C.size()==1)base.free1++;
        // rule: used-in-article once-per-article
        std::vector<u32> C2; for(u32 x:C){ if(usedIn[x]>=1 && O[x]<=remA[x]) continue; C2.push_back(x); }
        r_used.bits += C2.empty()?0:std::log2((double)C2.size()); if(C2.size()==1)r_used.free1++;
        // rule: mandatory (O==remA) must be present here -> still doesn't remove others,
        // but if the article's mandatory members are all that can fit, force
        std::vector<u32> C3=C2;
        // mandatory set not yet used in this article
        std::vector<u32> mand; for(u32 x:C){ if(O[x]>0 && O[x]==remA[x] && usedIn[x]==0) mand.push_back(x); }
        // count remaining article slots from i to end of this article
        size_t remslots=0; for(size_t j=i;j<N && sa[j]==sa[i];++j) ++remslots;
        bool forcedset = (!mand.empty() && mand.size()==remslots);
        if(forcedset){ C3=mand; ++n_art_force; }
        r_mand.bits += C3.empty()?0:std::log2((double)C3.size()); if(C3.size()==1)r_mand.free1++;
        // capacity: O[x] must fit remaining slots of remaining articles (approx: total slots left)
        // (compute remaining total slots in group)
        std::vector<u32> C4=C3;
        r_force.bits += C4.empty()?0:std::log2((double)C4.size()); if(C4.size()==1)r_force.free1++;
        r_all.bits += C4.empty()?0:std::log2((double)C4.size()); if(C4.size()==1)r_all.free1++;
        state=m; O[m]--; usedIn[m]++;
      }
    }
    printf("\n=== Constraint-idea audit (bits at establishment) ===\n");
    auto pr=[&](const char* nm, const A&a){ printf("%-28s b/dep=%.3f  total=%.2f MB  forced(|C|==1)=%llu\n",
      nm, a.dep?a.bits/a.dep:0, a.bits/8/1048576,(unsigned long long)a.free1); };
    pr("base (O>0)",base);
    pr("+used-in-article",r_used);
    pr("+mandatory/forced-set",r_mand);
    pr("+capacity",r_force);
    pr("all",r_all);
    printf("articles=%llu  forced-set-articles=%llu (%.2f%%)\n",
      (unsigned long long)n_art,(unsigned long long)n_art_force, n_art?100.0*n_art_force/n_art:0);
  }
  // ==== TEST 1: pin single-article members; TEST 2: word-only metadata ====
  {
    u64 tot_members=0, a1_members=0, a1_occ=0, tot_occ=0;
    u64 adist[8]={0};
    double base_bits=0, pin_bits=0; u64 dep=0, free1_base=0, free1_pin=0;
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g]; const auto& sa=slotart[g];
      std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
      std::unordered_map<u32,std::unordered_set<u32>> arts; for(size_t i=0;i<seq.size();++i) arts[seq[i]].insert(sa[i]);
      std::unordered_map<u32,u32> atot; std::unordered_map<u32,u32> art1; // unique article if exactly one
      for(auto&kv:arts){ atot[kv.first]=(u32)kv.second.size(); if(kv.second.size()==1) art1[kv.first]=*kv.second.begin(); }
      for(auto&kv:O){ ++tot_members; tot_occ+=kv.second; u32 a=atot[kv.first]; adist[std::min<u32>(a,7)]++;
        if(a<=1){ ++a1_members; a1_occ+=kv.second; } }
      std::unordered_map<u32,u32> rem=O;
      u32 state=(u32)rep[g];
      for(size_t i=0;i<seq.size();++i){ u32 m=seq[i];
        if(m==state){ rem[m]--; continue; }
        u32 art=sa[i];
        // baseline candidate set
        std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
        double lb=C.empty()?0:std::log2((double)C.size()); base_bits+=lb; if(C.size()==1)++free1_base;
        // pinned: eliminate members whose unique article is not this one
        std::vector<u32> C2; for(u32 x:C){ auto it=art1.find(x); if(it!=art1.end() && it->second!=art) continue; C2.push_back(x); }
        pin_bits += C2.empty()?0:std::log2((double)C2.size()); if(C2.size()==1)++free1_pin;
        ++dep; state=m; rem[m]--;
      }
    }
    printf("\n=== TEST1 pin single-article members / TEST2 word-only metadata ===\n");
    printf("members=%llu occurrences=%llu\n",(unsigned long long)tot_members,(unsigned long long)tot_occ);
    printf("article-count histogram (members): 1:%llu 2:%llu 3:%llu 4:%llu 5:%llu 6:%llu 7+:%llu\n",
      (unsigned long long)adist[1],(unsigned long long)adist[2],(unsigned long long)adist[3],(unsigned long long)adist[4],
      (unsigned long long)adist[5],(unsigned long long)adist[6],(unsigned long long)adist[7]);
    printf("single-article members=%llu occ=%llu (%.1f%% of occ)\n",
      (unsigned long long)a1_members,(unsigned long long)a1_occ, tot_occ?100.0*a1_occ/tot_occ:0);
    printf("identity(word-only) base : %.2f MB  %.3f b/dep  forced=%llu\n", base_bits/8/1048576, dep?base_bits/dep:0,(unsigned long long)free1_base);
    printf("identity + pin article   : %.2f MB  %.3f b/dep  forced=%llu\n", pin_bits/8/1048576, dep?pin_bits/dep:0,(unsigned long long)free1_pin);
    printf("pin benefit              : %.2f MB (%.2f%%)\n",(base_bits-pin_bits)/8/1048576, base_bits?100.0*(base_bits-pin_bits)/base_bits:0);
    // cost to transmit the article for every single-article member (upper-ish)
    double artcost=0;
    for(size_t g=0; g<K; ++g){ const auto& sa=slotart[g]; if(sa.empty())continue;
      std::unordered_set<u32> arts(sa.begin(),sa.end()); double na=std::log2((double)std::max<size_t>(arts.size(),1));
      const auto& ms=memseq[g]; std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      std::unordered_map<u32,std::unordered_set<u32>> mm; for(size_t i=0;i<seq.size();++i) mm[seq[i]].insert(sa[i]);
      for(auto&kv:mm) if(kv.second.size()==1) artcost+=na; }
    printf("cost to transmit their articles: %.2f MB\n", artcost/8/1048576);
  }
  // ==== conditional mixture of experts for the word-only identity =======
  // No positions, no commands, no run bits: the ONLY coded quantity is the
  // member identity at each establishment. Each expert is a conditional
  // distribution over surviving candidates; an adaptive mixer combines them.
  {
    double wg=1.0/3, wa=1.0/3, wp=1.0/3;
    double mix_bits=0, glob_bits=0, art_bits=0, prev_bits=0, oracle_bits=0;
    u64 dep=0, art_hit=0;
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g]; const auto& sa=slotart[g];
      std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
      std::unordered_map<u32,double> gp0; double gt=0; std::unordered_set<u32> ds; for(u32 m:seq) ds.insert(m);
      for(u32 m:ds){ gp0[m]=(double)freq[m]; gt+=freq[m]; }
      std::unordered_map<u32,u32> rem=O;
      std::unordered_map<u32,u32> artCnt;              // members established in current article
      std::unordered_map<u32,std::unordered_map<u32,u32>> prevCnt; // prev member -> next member
      u32 state=(u32)rep[g]; u32 prev=0xffffffffu; u32 curArt=0xffffffffu;
      for(size_t i=0;i<seq.size();++i){
        if(sa[i]!=curArt){ curArt=sa[i]; artCnt.clear(); }
        u32 m=seq[i];
        if(m==state){ rem[m]--; continue; }
        // establishment
        std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
        double pg=gp0[m]/(gt>0?gt:1);
        double artTot=0; for(auto&kv:artCnt) artTot+=kv.second; for(u32 x:C) if(!artCnt.count(x)) {}
        double pa=(artCnt.count(m)?artCnt[m]:0)+1.0*pg*1.0; double paTot=artTot+1.0;
        pa/=paTot;
        double pv0=0; if(prev!=0xffffffffu){ auto it=prevCnt.find(prev); if(it!=prevCnt.end()){ for(auto&kv:it->second){} if(it->second.count(m)) pv0=it->second[m]; } }
        double pv=(pv0+1.0*pg)/(1.0+(prev!=0xffffffffu&&prevCnt.count(prev)?1.0:0.0));
        // mixture (renormalize)
        double pmix=wg*pg+wa*pa+wp*pv;
        if(pmix<=0) pmix=1e-12;
        glob_bits+=-std::log2(pg>0?pg:1e-12);
        art_bits +=-std::log2(pa>0?pa:1e-12);
        prev_bits+=-std::log2(pv>0?pv:1e-12);
        oracle_bits+=std::min(-std::log2(pg>0?pg:1e-12), std::min(-std::log2(pa>0?pa:1e-12), -std::log2(pv>0?pv:1e-12)));
        mix_bits +=-std::log2(pmix);
        if(pa>=pg && pa>=pv) ++art_hit;
        // update weights: boost experts that scored the actual m better
        double lr=0.05;
        wg*=1.0+lr*(pg/pmix-1.0); wa*=1.0+lr*(pa/pmix-1.0); wp*=1.0+lr*(pv/pmix-1.0);
        double ws=wg+wa+wp; if(ws>0){ wg/=ws; wa/=ws; wp/=ws; }
        // update state
        if(prev!=0xffffffffu) prevCnt[prev][m]++;
        prev=m; state=m; rem[m]--; artCnt[m]++;
        ++dep;
      }
    }
    printf("\n=== Word-only identity: conditional mixture of experts ===\n");
    printf("establishments=%llu  (positions/commands = 0 bytes)\n",(unsigned long long)dep);
    printf("expert group-prior          : %.3f b/dep = %.2f MB\n", dep?glob_bits/dep:0, glob_bits/8/1048576);
    printf("expert article-local        : %.3f b/dep = %.2f MB\n", dep?art_bits/dep:0, art_bits/8/1048576);
    printf("expert previous-member      : %.3f b/dep = %.2f MB\n", dep?prev_bits/dep:0, prev_bits/8/1048576);
    printf("adaptive mixture            : %.3f b/dep = %.2f MB\n", dep?mix_bits/dep:0, mix_bits/8/1048576);
    printf("oracle best-expert          : %.3f b/dep = %.2f MB\n", dep?oracle_bits/dep:0, oracle_bits/8/1048576);
    printf("article expert best fraction: %.1f%%\n", dep?100.0*art_hit/dep:0);
  }
  // ==== richer experts: conditional distributions with backoff ==========
  {
    std::unordered_map<u64,std::unordered_map<u32,double>> trans1, trans2, runexp, artexp; // group-scoped
    std::unordered_map<u64,std::unordered_map<u32,double>> gall; // global transitions
    double b_group=0,b_art=0,b_p1=0,b_p2=0,b_run=0,b_gt=0,b_uni=0,b_mix=0,b_or=0;
    double wg=1.0/6,wa=1.0/6,wp1=1.0/6,wp2=1.0/6,wr=1.0/6,wu=1.0/6;
    u64 dep=0;
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g]; const auto& sa=slotart[g];
      std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
      std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){ gp0[kv.first]=(double)kv.second; gt+=kv.second; }
      std::unordered_map<u32,u32> rem=O;
      std::unordered_map<u32,u32> artCnt; u32 curArt=0xffffffffu;
      u32 state=(u32)rep[g], p1=0xffffffffu, p2=0xffffffffu;
      // runs
      size_t runL=1; size_t runStart=0;
      std::vector<u32> runlen(seq.size(),1);
      for(size_t i=seq.size(); i-->1;) if(seq[i]==seq[i-1]) runlen[i-1]=runlen[i]+1;
      for(size_t i=0;i<seq.size();++i){
        if(sa[i]!=curArt){ curArt=sa[i]; artCnt.clear(); }
        u32 m=seq[i];
        if(m==state){ rem[m]--; continue; }
        std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
        double pg=gp0[m]/(gt>0?gt:1);
        const double ALPHA=4.0;
        auto bo=[&](std::unordered_map<u64,std::unordered_map<u32,double>>& M,u64 key)->double{
          auto it=M.find(key); double c=0,tot=0;
          if(it!=M.end()){ for(auto&x:it->second){ tot+=x.second; if(x.first==m)c=x.second; } }
          return (c+ALPHA*pg)/(tot+ALPHA); };
        u64 key1=((u64)g<<32)^(u64)(p1==0xffffffffu?0xffffffffu:p1);
        u64 key2=((u64)g<<40)^((u64)(p2==0xffffffffu?0xffffffffu:p2)<<20)^(u64)(p1==0xffffffffu?0xfffffu:p1);
        u32 rl=std::min<u32>(runlen[i],8); u64 keyr=((u64)g<<8)^rl;
        u64 keya=((u64)g<<32)^(u64)curArt;
        double pa=bo(artexp,keya), p1v=bo(trans1,key1), p2v=bo(trans2,key2), prv=bo(runexp,keyr);
        double puni=1.0/std::max<size_t>(C.size(),1);
        b_group+=-std::log2(pg>0?pg:1e-12);
        b_art +=-std::log2(pa>0?pa:1e-12);
        b_p1  +=-std::log2(p1v>0?p1v:1e-12);
        b_p2  +=-std::log2(p2v>0?p2v:1e-12);
        b_run +=-std::log2(prv>0?prv:1e-12);
        b_uni +=-std::log2(puni);
        double pm=wg*pg+wa*pa+wp1*p1v+wp2*p2v+wr*prv+wu*puni; if(pm<=0)pm=1e-12; b_mix+=-std::log2(pm);
        { std::vector<double> v={pg,pa,p1v,p2v,prv,puni}; double bestc=1e9; for(double x:v){ double c=-std::log2(x>0?x:1e-12); if(c<bestc)bestc=c; } b_or+=bestc; }
        double lr=0.03;
        wg*=1+lr*(pg/pm-1); wa*=1+lr*(pa/pm-1); wp1*=1+lr*(p1v/pm-1); wp2*=1+lr*(p2v/pm-1); wr*=1+lr*(prv/pm-1); wu*=1+lr*(puni/pm-1);
        double ws=wg+wa+wp1+wp2+wr+wu; if(ws>0){wg/=ws;wa/=ws;wp1/=ws;wp2/=ws;wr/=ws;wu/=ws;}
        trans1[key1][m]++; trans2[key2][m]++; runexp[keyr][m]++; artexp[keya][m]++; gall[key1][m]++;
        p2=p1; p1=m; state=m; rem[m]--; artCnt[m]++; ++dep;
      }
    }
    printf("\n=== Optimized expert set (Dirichlet backoff, ALPHA=4) ===\n");
    printf("establishments=%llu\n",(unsigned long long)dep);
    printf("E1 group-prior        : %.3f b/dep = %.2f MB\n", b_group/dep, b_group/8/1048576);
    printf("E2 article-local (g,a): %.3f b/dep = %.2f MB\n", b_art/dep, b_art/8/1048576);
    printf("E3 prev-1 (g,prev)    : %.3f b/dep = %.2f MB\n", b_p1/dep, b_p1/8/1048576);
    printf("E4 prev-2 (g,p2,p1)   : %.3f b/dep = %.2f MB\n", b_p2/dep, b_p2/8/1048576);
    printf("E5 run-length (g,L)   : %.3f b/dep = %.2f MB\n", b_run/dep, b_run/8/1048576);
    printf("E6 uniform |C|        : %.3f b/dep = %.2f MB\n", b_uni/dep, b_uni/8/1048576);
    printf("MIXTURE               : %.3f b/dep = %.2f MB\n", b_mix/dep, b_mix/8/1048576);
    printf("ORACLE min over all   : %.3f b/dep = %.2f MB\n", b_or/dep, b_or/8/1048576);
  }
  // ==== rich expert set + oracle (incl. DIRECT word expert) =============
  {
    std::unordered_map<u64,std::unordered_map<u32,double>> art,t1,t2,rl_,dir_,mode_,gap_;
    double eb[10]={0,0,0,0,0,0,0,0,0,0}; double b_geo=0, b_or=0; u64 dep=0; double wgt[10]={0.1,0.1,0.1,0.1,0.1,0.1,0.1,0.1,0.1,0.1};
    const double ALPHA=2.0;
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g]; const auto& sa=slotart[g];
      std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
      std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){ gp0[kv.first]=(double)kv.second; gt+=kv.second; }
      std::unordered_map<u32,u32> rem=O, artCnt;
      u32 state=(u32)rep[g],p1=0xffffffffu,p2=0xffffffffu,curArt=0xffffffffu; u32 lastArt=0xffffffffu;
      std::vector<u32> runlen(seq.size(),1); for(size_t i=seq.size();i-->1;) if(seq[i]==seq[i-1]) runlen[i-1]=runlen[i]+1;
      for(size_t i=0;i<seq.size();++i){
        if(sa[i]!=curArt){ curArt=sa[i]; artCnt.clear(); }
        u32 m=seq[i];
        if(m==state){ rem[m]--; continue; }
        std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
        double pg=gp0[m]/(gt>0?gt:1);
        auto bo=[&](std::unordered_map<u64,std::unordered_map<u32,double>>& M,u64 key)->double{
          auto it=M.find(key); double c=0,tot=0; if(it!=M.end()) for(auto&x:it->second){tot+=x.second; if(x.first==m)c=x.second;} return (c+ALPHA*pg)/(tot+ALPHA); };
        u64 k_art=((u64)g<<32)^curArt, k1=((u64)g<<32)^(u64)(p1==0xffffffffu?0xffffffffu:p1);
        u64 k2=((u64)g<<40)^((u64)(p2==0xffffffffu?0xffffffffu:p2)<<20)^(u64)(p1==0xffffffffu?0xfffffu:p1);
        u64 kr=((u64)g<<8)^std::min<u32>(runlen[i],8); u64 kg=(u64)g;
        u64 kdir=m; // direct expert keyed by word itself (global rank proxy) -> use group
        u64 kgap=(u64)g; (void)lastArt;
        // experts
        double p[10];
        p[0]=pg;
        p[1]=1.0/std::max<size_t>(C.size(),1);
        p[2]=bo(art,k_art);
        p[3]=bo(t1,k1);
        p[4]=bo(t2,k2);
        p[5]=bo(rl_,kr);
        p[6]=bo(dir_,kg);        // "direct": per-group word distribution (a direct word code)
        p[7]=bo(mode_,kg);       // mode: established-so-far distribution
        p[8]=bo(gap_,kgap);
        p[9]=1.0/std::max<size_t>(O.size(),1);
        for(int k=0;k<10;++k){ double x=p[k]>0?p[k]:1e-12; eb[k]+=-std::log2(x); }
        // oracle
        { double bestc=1e9; for(int k=0;k<10;++k){ double c=-std::log2(p[k]>0?p[k]:1e-12); if(c<bestc)bestc=c; } b_or+=bestc; }
        // geometric mixture over the group's members
        double Zm=0; for(auto&kv:O){ u32 x=kv.first; if(rem[x]==0) continue; (void)x; }
        // approximate normalizer over C:
        // compute sum_x prod p_k(x)^w_k for x in C (only feasible for moderate |C|)
        double num=0, den=0;
        if(C.size()<=256){
          auto pex=[&](int k,u32 x)->double{ // expert k prob for candidate x
            if(k==0) return gp0.count(x)?gp0[x]/(gt>0?gt:1):1e-12;
            if(k==1) return 1.0/std::max<size_t>(C.size(),1);
            if(k==9) return 1.0/std::max<size_t>(O.size(),1);
            if(k==2){ auto it=art.find(k_art); double c=0,tot=0; if(it!=art.end()){for(auto&y:it->second){tot+=y.second; if(y.first==x)c=y.second;}} return (c+ALPHA*(gp0.count(x)?gp0[x]/(gt>0?gt:1):1e-12))/(tot+ALPHA); }
            if(k==6){ auto it=dir_.find(kg); double c=0,tot=0; if(it!=dir_.end()){for(auto&y:it->second){tot+=y.second; if(y.first==x)c=y.second;}} return (c+1.0*(gp0.count(x)?gp0[x]/(gt>0?gt:1):1e-12))/(tot+1.0); }
            if(k==7){ auto it=mode_.find(kg); double c=0,tot=0; if(it!=mode_.end()){for(auto&y:it->second){tot+=y.second; if(y.first==x)c=y.second;}} return (c+1.0*(gp0.count(x)?gp0[x]/(gt>0?gt:1):1e-12))/(tot+1.0); }
            return 1e-12;
          };
          for(u32 x:C){ double lp=0; for(int k=0;k<10;++k) lp += wgt[k]*std::log(pex(k,x)); double v=std::exp(lp); if(x==m) num=v; den+=v; }
        } else { // fallback: use linear mixture
          double pm=0; for(int k=0;k<10;++k) pm+=wgt[k]*p[k]; num=pm; den=1.0;
        }
        double pmix=(den>0?num/den:1e-12); if(pmix<=0)pmix=1e-12; b_geo+=-std::log2(pmix);
        // update weights: gradient on log prob
        double lr=0.02; for(int k=0;k<10;++k){ double x=p[k]>0?p[k]:1e-12; wgt[k]+=lr*(std::log(x)-std::log(pmix)); }
        double ws=0; for(int k=0;k<10;++k){ if(wgt[k]<0.01)wgt[k]=0.01; ws+=wgt[k]; } for(int k=0;k<10;++k) wgt[k]/=ws;
        // update
        art[k_art][m]++; t1[k1][m]++; t2[k2][m]++; rl_[kr][m]++; dir_[kg][m]++; mode_[kg][m]++; gap_[kgap][m]++;
        p2=p1; p1=m; state=m; rem[m]--; artCnt[m]++; ++dep;
      }
    }
    printf("\n=== Rich experts + oracle + geometric mixture ===\n");
    printf("establishments=%llu\n",(unsigned long long)dep);
    const char* nm[10]={"group-prior","uniform|C|","article-local","prev-1","prev-2","run-length","DIRECT word","mode-so-far","gap","uniform|G|"};
    for(int k=0;k<10;++k) printf("E%-2d %-14s : %.3f b/dep = %.2f MB\n",k+1,nm[k],dep?eb[k]/dep:0,eb[k]/8/1048576);
    printf("GEO-MIXTURE          : %.3f b/dep = %.2f MB\n",dep?b_geo/dep:0,b_geo/8/1048576);
    printf("ORACLE min over 10   : %.3f b/dep = %.2f MB\n",dep?b_or/dep:0,b_or/8/1048576);
  }
  // ==== rank-based predictors: make the correct word the FIRST guess =====
  {
    std::unordered_map<u64,std::unordered_map<u32,double>> art,t1,mode_,dir_;
    u64 dep=0, hit_group=0, hit_art=0, hit_prev=0, hit_mode=0, hit_mix=0;
    u64 rankhist[8]={0}; double rank_bits=0; // cost of coding rank, -log2 P(actual) under mixture
    const double ALPHA=1.0;
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g]; const auto& sa=slotart[g];
      std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
      std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){ gp0[kv.first]=(double)kv.second; gt+=kv.second; }
      std::unordered_map<u32,u32> rem=O; u32 state=(u32)rep[g],p1=0xffffffffu,curArt=0xffffffffu; std::unordered_map<u32,u32> artCnt;
      for(size_t i=0;i<seq.size();++i){
        if(sa[i]!=curArt){ curArt=sa[i]; artCnt.clear(); }
        u32 m=seq[i]; if(m==state){ rem[m]--; continue; }
        std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
        double pg=gp0[m]/(gt>0?gt:1);
        auto bo=[&](std::unordered_map<u64,std::unordered_map<u32,double>>& M,u64 key)->double{
          auto it=M.find(key); double c=0,tot=0; if(it!=M.end()) for(auto&x:it->second){tot+=x.second; if(x.first==m)c=x.second;} return (c+ALPHA*pg)/(tot+ALPHA); };
        u64 k_art=((u64)g<<32)^curArt, k1=((u64)g<<32)^(u64)(p1==0xffffffffu?0xffffffffu:p1), kg=(u64)g;
        // argmax helpers
        auto argmax=[&](std::function<double(u32)> f)->u32{ u32 best=0; double bv=-1; for(u32 x:C){ double v=f(x); if(v>bv){bv=v;best=x;} } return best; };
        auto gpx=[&](u32 x){ return gp0.count(x)?gp0[x]/(gt>0?gt:1):1e-12; };
        auto artx=[&](u32 x){ auto it=art.find(k_art); double c=0,tot=0; if(it!=art.end()){for(auto&y:it->second){tot+=y.second; if(y.first==x)c=y.second;} } return (c+ALPHA*gpx(x))/(tot+ALPHA); };
        auto prx=[&](u32 x){ auto it=t1.find(k1); double c=0,tot=0; if(it!=t1.end()){for(auto&y:it->second){tot+=y.second; if(y.first==x)c=y.second;} } return (c+ALPHA*gpx(x))/(tot+ALPHA); };
        auto mox=[&](u32 x){ auto it=mode_.find(kg); double c=0,tot=0; if(it!=mode_.end()){for(auto&y:it->second){tot+=y.second; if(y.first==x)c=y.second;} } return (c+ALPHA*gpx(x))/(tot+ALPHA); };
        u32 am_g=argmax(gpx), am_a=argmax(artx), am_p=argmax(prx), am_m=argmax(mox);
        if(am_g==m)++hit_group; if(am_a==m)++hit_art; if(am_p==m)++hit_prev; if(am_m==m)++hit_mode;
        // mixture (product of experts, log-linear), then argmax + rank of actual
        std::vector<std::pair<double,u32>> ranked; ranked.reserve(C.size());
        for(u32 x:C){ double lp=std::log(gpx(x))+std::log(artx(x))+std::log(prx(x))+std::log(mox(x)); ranked.push_back({lp,x}); }
        std::sort(ranked.begin(),ranked.end(),[](auto&a,auto&b){return a.first>b.first;});
        size_t rank=0; for(size_t k=0;k<ranked.size();++k) if(ranked[k].second==m){rank=k;break;}
        if(rank==0)++hit_mix;
        ++rankhist[std::min<size_t>(rank,7)];
        // ideal cost of the rank via a global rank distribution (adaptive): -log2 P(rank)
        // use empirical: approximate by 1/(rank+1) style; here accumulate log of (rank+1)*harmonic
        rank_bits += std::log2((double)(rank+1)) + 1.0; // crude
        // update
        art[k_art][m]++; t1[k1][m]++; mode_[kg][m]++; dir_[kg][m]++;
        p1=m; state=m; rem[m]--; artCnt[m]++; ++dep;
      }
    }
    printf("\n=== Rank predictors (correct word as first guess) ===\n");
    printf("establishments=%llu\n",(unsigned long long)dep);
    printf("top-1 hit  group-prior : %.1f%%\n",100.0*hit_group/dep);
    printf("top-1 hit  article     : %.1f%%\n",100.0*hit_art/dep);
    printf("top-1 hit  prev-1      : %.1f%%\n",100.0*hit_prev/dep);
    printf("top-1 hit  mode        : %.1f%%\n",100.0*hit_mode/dep);
    printf("top-1 hit  mixture     : %.1f%%\n",100.0*hit_mix/dep);
    printf("mixture rank histogram : r0=%llu r1=%llu r2=%llu r3=%llu r4=%llu r5=%llu r6=%llu r7+=%llu\n",
      (unsigned long long)rankhist[0],(unsigned long long)rankhist[1],(unsigned long long)rankhist[2],(unsigned long long)rankhist[3],
      (unsigned long long)rankhist[4],(unsigned long long)rankhist[5],(unsigned long long)rankhist[6],(unsigned long long)rankhist[7]);
    printf("crude rank-cost total  : %.2f MB (%.2f b/dep)\n", rank_bits/8/1048576, rank_bits/dep);
  }
  // ==== ACTUAL lossless arithmetic coding of word-only identity =========
  {
    std::string out; uint64_t low=0; uint32_t range=0xFFFFFFFF; uint64_t cacheSize=1; unsigned char cache=0; u64 dep=0;
    double info_bits=0;
    auto shiftLow=[&](){
      if((uint32_t)(low>>32)!=0u || (uint32_t)low < 0xFF000000u){
        unsigned char temp=cache;
        do { out.push_back((char)(unsigned char)(temp + (unsigned char)(low>>32))); temp=0xFF; } while(--cacheSize);
        cache=(unsigned char)(low>>24);
      }
      ++cacheSize; low=(uint64_t)((uint32_t)low<<8);
    };
    auto enc=[&](uint32_t start,uint32_t size,uint32_t tot){ if(tot==0||size==0)return;
      info_bits += -std::log2((double)size/(double)tot);
      range /= tot;
      low += (uint64_t)start*(uint64_t)range;
      range *= size;
      while(range < (1u<<24)){ range<<=8; shiftLow(); } };
    // model: geometric-ish combination of group prior and article-local via linear mix
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g]; const auto& sa=slotart[g];
      std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
      std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){ gp0[kv.first]=(double)kv.second; gt+=kv.second; }
      std::unordered_map<u32,u32> rem=O; std::unordered_map<u32,u32> artCnt; u32 curArt=0xffffffffu;
      u32 state=(u32)rep[g];
      for(size_t i=0;i<seq.size();++i){
        if(sa[i]!=curArt){ curArt=sa[i]; artCnt.clear(); }
        u32 m=seq[i];
        if(m==state){ rem[m]--; continue; }
        // candidate freqs = linear mix of group prior and article-local
        std::vector<std::pair<u32,u32>> cf; uint64_t tot=0;
        double artTot=0; for(auto&kv:artCnt) artTot+=kv.second;
        std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
        std::sort(C.begin(),C.end());
        for(u32 x:C){
          double pg=gp0[x]/(gt>0?gt:1);
          double pa=((artCnt.count(x)?artCnt[x]:0)+1.0*pg)/(artTot+1.0);
          double pm=0.5*pg+0.5*pa;
          uint32_t f=(uint32_t)std::max<double>(1.0, std::floor(pm*1000000.0+0.5));
          cf.push_back({x,f}); tot+=f;
        }
        uint32_t cl=0,ch=0; bool found=false;
        for(auto&p:cf){ if(p.first==m){ cl=ch; ch+=p.second; found=true; break;} ch+=p.second; }
        if(found) enc(cl,ch,(uint32_t)std::min<uint64_t>(tot,4294967295ULL));
        // update
        artCnt[m]++; state=m; rem[m]--; ++dep;
      }
    }
    for(int i=0;i<5;i++) shiftLow();
    printf("\n=== ACTUAL lossless identity metadata (arithmetic-coded) ===\n");
    printf("establishments=%llu  bytes=%llu  MB=%.3f  b/establishment=%.3f  info=%.3f MB\n",
      (unsigned long long)dep,(unsigned long long)out.size(), out.size()/1048576.0, dep?8.0*out.size()/dep:0.0, info_bits/8/1048576);
    FILE* f=fopen("rr_identity_meta.bin","wb"); if(f){ fwrite(out.data(),1,out.size(),f); fclose(f); }
  }
  // ==== group table actual serialized size ==============================
  {
    std::string tab;
    auto putv=[&](u64 v){ while(v>=128){ tab.push_back((char)(unsigned char)((v&0x7f)|0x80)); v>>=7; } tab.push_back((char)(unsigned char)v); };
    auto putword=[&](u32 id){ auto it=dict.rank.find(id2word[id]);
      if(it!=dict.rank.end()) putv((u64)it->second*2u);
      else { putv((u64)id2word[id].size()*2u+1u); for(char c:id2word[id]) tab.push_back(c); } };
    std::vector<u32> ac(N,0);
    { std::unordered_map<u32,std::unordered_set<u32>> am;
      for(size_t g=0; g<K; ++g){ const auto& ms=memseq[g]; std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); } const auto& sa=slotart[g]; for(size_t i=0;i<seq.size();++i) am[seq[i]].insert(sa[i]); }
      for(auto&kv:am) ac[kv.first]=(u32)kv.second.size(); }
    u64 nmem=0;
    for(size_t g=0; g<K; ++g){ if(rep[g]<0) continue;
      std::unordered_set<u32> mems(memseq[g].begin(),memseq[g].end());
      putv((u64)mems.size()+1);
      putword((u32)rep[g]); putv(freq[rep[g]]); putv(ac[rep[g]]);
      for(u32 m: mems){ putword(m); putv(freq[m]); putv(ac[m]); ++nmem; }
    }
    printf("\n=== Group table serialized ===\n");
    printf("groups=%zu members=%llu raw_bytes=%llu raw_MB=%.3f\n",
      (size_t)std::count_if(rep.begin(),rep.end(),[](int r){return r>=0;}), (unsigned long long)nmem,
      (unsigned long long)tab.size(), tab.size()/1048576.0);
    std::string tap="rr_group_table.bin"; FILE* f=fopen(tap.c_str(),"wb"); if(f){ fwrite(tab.data(),1,tab.size(),f); fclose(f); }
  }
  // ==== <=50 specialized experts + oracle ==============================
  {
    double eb[8]={0,0,0,0,0,0,0,0}, b_or=0, b_mix=0; u64 dep=0;
    double w[8]={1.0/8,1.0/8,1.0/8,1.0/8,1.0/8,1.0/8,1.0/8,1.0/8};
    for(size_t g=0; g<K; ++g){
      const auto& ms=memseq[g]; const auto& sa=slotart[g];
      std::vector<u32> seq; { size_t mi=0; for(size_t i=0;i<flagseq[g].size();++i) seq.push_back(flagseq[g][i]?ms[mi++]:(u32)rep[g]); }
      if(seq.empty()) continue;
      std::unordered_map<u32,u32> O; for(u32 m:seq)O[m]++;
      std::unordered_map<u32,double> gp0; double gt=0; for(auto&kv:O){ gp0[kv.first]=(double)kv.second; gt+=kv.second; }
      std::unordered_map<u32,u32> rem=O, artCnt; u32 curArt=0xffffffffu; u32 state=(u32)rep[g], p1=0xffffffffu;
      for(size_t i=0;i<seq.size();++i){
        if(sa[i]!=curArt){ curArt=sa[i]; artCnt.clear(); }
        u32 m=seq[i];
        if(m==state){ rem[m]--; continue; }
        std::vector<u32> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first);
        double nC=std::max<size_t>(C.size(),1);
        size_t arem=0; for(size_t j=i;j<seq.size()&&sa[j]==sa[i];++j) ++arem;
        double pg=gp0[m]/(gt>0?gt:1);
        double artTot=0; for(auto&kv:artCnt) artTot+=kv.second;
        double p_art=((artCnt.count(m)?artCnt[m]:0)+0.5*pg)/(artTot+0.5);
        // sole-member: members whose remaining count can fill the article's remaining slots
        int sole=0; for(u32 x:C) if(rem[x]>=arem) ++sole;
        double p_sole=(rem[m]>=arem && sole>0)?1.0/sole:1e-9;
        // highest-remaining predictor
        u32 hi=C.empty()?0:C[0]; for(u32 x:C) if(rem[x]>rem[hi]) hi=x;
        double p_hi=(m==hi)?0.5:0.5/nC;
        // A==1 pin: only members whose unique remaining article is this one
        // (members never established elsewhere and A_total==1)
        double p_pin=(rem[m]==O[m] && rem[m]<=arem)?0.5:0.5/nC;
        double p_prev=(p1!=0xffffffffu && m==p1)?0.5:0.5/nC;
        double p_uni=1.0/nC;
        double p_low=(rem[m]==1)?0.5:0.5/nC;
        double pp[8]={pg,p_art,p_sole,p_hi,p_pin,p_prev,p_uni,p_low};
        double bc=1e9; for(int k=0;k<8;++k){ double c=-std::log2(pp[k]>0?pp[k]:1e-12); eb[k]+=c; if(c<bc)bc=c; } b_or+=bc;
        double pm=0; for(int k=0;k<8;++k) pm+=w[k]*pp[k]; if(pm<=0)pm=1e-12; b_mix+=-std::log2(pm);
        double lr=0.03; for(int k=0;k<8;++k) w[k]*=1+lr*(pp[k]/pm-1);
        double ws=0; for(int k=0;k<8;++k){ if(w[k]<0.01)w[k]=0.01; ws+=w[k]; } for(int k=0;k<8;++k) w[k]/=ws;
        artCnt[m]++; p1=m; state=m; rem[m]--; ++dep;
      }
    }
    printf("\n=== <=50 specialized experts + oracle ===\n");
    printf("establishments=%llu\n",(unsigned long long)dep);
    const char* nm[8]={"group-prior","article-local","sole-member","highest-remaining","A==1 pin","prev-1","uniform|C|","O==1"};
    for(int k=0;k<8;++k) printf("X%-2d %-18s: %.3f b/dep = %.2f MB\n",k+1,nm[k],dep?eb[k]/dep:0,eb[k]/8/1048576);
    printf("MIXTURE            : %.3f b/dep = %.2f MB\n",dep?b_mix/dep:0,b_mix/8/1048576);
    printf("ORACLE             : %.3f b/dep = %.2f MB\n",dep?b_or/dep:0,b_or/8/1048576);
  }
  printf("\n=== Metadata stream (run-length) ===\n");
  printf("metadata groups:                  %llu\n",(unsigned long long)m_groups);
  printf("table members (distinct):         %llu\n",(unsigned long long)m_members);
  printf("replacements:                     %llu\n",(unsigned long long)m_replacements);
  printf("runs total (member+genuine):      %llu (genuine occurrences %llu)\n",
         (unsigned long long)m_runs,(unsigned long long)m_genuine);
  printf("free member occurrences (interior): %llu = %.2f%%\n",
         (unsigned long long)m_free, m_replacements?100.0*m_free/m_replacements:0.0);
  printf("member assignment entropy:        %.0f bits = %.2f MB (%.2f bits/occurrence, %llu occ)\n",
         member_bits, member_bits/8.0/1048576.0, m_rep?member_bits/m_rep:0.0,(unsigned long long)m_rep);
  printf("metadata file (%s):     %llu bytes\n",METAPATH.c_str(),(unsigned long long)meta_bytes);
  printf("WRT saving:                       %lld\n", wrt_save);
  printf("net after metadata (raw):         %lld (%.4f%% of WRT)\n",
         wrt_save-(long long)meta_bytes, 100.0*(wrt_save-(long long)meta_bytes)/WRT_ORIG);

  // ---- WRT decode roundtrip
  std::string T2=wrt_decode(encT,dict);
  bool wrt_roundtrip = (T2==T);
  if(!wrt_roundtrip){ size_t m=std::min(T.size(),T2.size()); size_t k=0; while(k<m&&T[k]==T2[k])++k;
    fprintf(stderr,"WRT roundtrip mismatch at %zu (T=%zu T2=%zu)\n  T : ",k,T.size(),T2.size());
    for(size_t j=k;j<std::min(k+40,T.size());++j) fprintf(stderr,"%02x ",(unsigned char)T[j]);
    fprintf(stderr,"\n  T2: "); for(size_t j=k;j<std::min(k+40,T2.size());++j) fprintf(stderr,"%02x ",(unsigned char)T2[j]); fprintf(stderr,"\n"); }

  // ---- reconstruct original from decoded transformed text using the reference
  std::string O2; O2.reserve(corpus.size());
  { size_t p=0; for(auto&r:repl){ O2.append(T2,p,r.off-p); O2.append(r.orig); p=r.off+r.len; } O2.append(T2,p,T2.size()-p); }
  bool recon = (O2==corpus);
  bool raw_same_len = (O2.size()==corpus.size());

  printf("\n=== Semantic RR transform results ===\n");
  printf("config (maxfreq, rep_mode):       %u, %s\n", MAXFREQ,
         REPMODE==1?"most-common":"cheapest-codeword");
  printf("semantic groups (K):              %zu\n", K);
  printf("groups with members:              %zu (with dictionary representative: %zu, empty: %zu)\n", groups, groups_with_rep, groups_empty);
  printf("noun identities transformed:      %zu\n", transformed_ids);
  printf("noun occurrences transformed:     %zu (of all occurrences: %zu)\n", transformed_noun_occ, transformed_occ);
  printf("total replacements performed:     %zu\n", repl.size());
  printf("raw bytes before:                 %zu\n", RAW_ORIG);
  printf("raw bytes after:                  %zu\n", RAW_RR);
  printf("total raw savings:                %lld (%.4f%%)\n", (long long)RAW_ORIG-(long long)RAW_RR,
         100.0*((double)RAW_ORIG-(double)RAW_RR)/RAW_ORIG);
  printf("WRT bytes before:                 %zu\n", WRT_ORIG);
  printf("WRT bytes after:                  %zu\n", WRT_RR);
  printf("total WRT savings:                %lld (%.4f%%)\n", (long long)WRT_ORIG-(long long)WRT_RR,
         100.0*((double)WRT_ORIG-(double)WRT_RR)/WRT_ORIG);
  printf("WRT decode roundtrip:             %s\n", wrt_roundtrip?"PASS":"FAIL");
  printf("reconstruction (exact original):  %s\n", recon?"PASS":"FAIL");
  { const char* op = getenv("NEF_TOUT"); if (!op) op = "rr_T.bin";
    FILE* of=fopen(op,"wb"); if(of){ fwrite(T.data(),1,T.size(),of); fclose(of);
      fprintf(stderr,"wrote transformed text %s (%zu bytes)\n",op,T.size()); } }
  return recon?0:1;
}
