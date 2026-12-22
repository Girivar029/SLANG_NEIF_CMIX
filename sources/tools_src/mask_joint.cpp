#include <cmath>
// Joint mask/identity measurement: classify replacement runs with
// rem/runlen/ar free cases; code only the non-free mask gaps.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
struct Slot { uint32_t art, sym; unsigned char flag; };
struct Span { uint64_t start, len; unsigned nm; };
static bool rd(const char* p, std::string* o){ FILE* f=fopen(p,"rb"); if(!f)return false; fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET); o->resize((size_t)(n>0?n:0)); if(!o->empty()&&fread(&(*o)[0],1,o->size(),f)!=o->size()){fclose(f);return false;} fclose(f); return true; }
static void putv(FILE* f, uint64_t v){ while(v>=128){ unsigned char c=(unsigned char)((v&0x7f)|0x80); fwrite(&c,1,1,f); v>>=7;} unsigned char c=(unsigned char)v; fwrite(&c,1,1,f); }
int main(int argc,char**argv){
  if(argc!=7){fprintf(stderr,"usage: %s occ emask memrep memgrp outgaps outstats\n",argv[0]);return 2;}
  std::string ob,eb,mb,gb;
  if(!rd(argv[1],&ob)||!rd(argv[2],&eb)||!rd(argv[3],&mb)||!rd(argv[4],&gb)){fprintf(stderr,"read\n");return 1;}
  size_t rec=(ob.size()%21==0)?21:13; if(ob.size()%rec){fprintf(stderr,"occ size\n");return 1;}
  uint32_t maxg=0; std::vector<Slot> all;
  for(size_t i=0;i<ob.size()/rec;i++){
    const unsigned char* p=(const unsigned char*)ob.data()+i*rec; Slot s; memcpy(&s.art,p+4,4); memcpy(&s.sym,p+8,4); s.flag=p[12];
    uint32_t g; memcpy(&g,p,4); if(g>maxg)maxg=g; all.push_back(s);
    // group id not stored in Slot; use a parallel vector below
    (void)g;
  }
  // re-read with group ids
  std::vector<std::vector<Slot>> gs(maxg+1);
  for(size_t i=0;i<ob.size()/rec;i++){
    const unsigned char* p=(const unsigned char*)ob.data()+i*rec; uint32_t g; memcpy(&g,p,0);
    Slot s; memcpy(&s.art,p+4,4); memcpy(&s.sym,p+8,4); s.flag=p[12]; gs[g].push_back(s);
  }
  // memrep entries
  std::vector<unsigned> ml; size_t p=0;
  while(p<mb.size()){ unsigned L=(unsigned char)mb[p++]; if(p+L>mb.size()){fprintf(stderr,"memrep\n");return 1;} ml.push_back(L); p+=L; }
  // split mask runs by memrep lengths
  std::vector<Span> spans; size_t i=0, ri=0;
  while(i<eb.size()){
    while(i<eb.size()&&!eb[i])++i; if(i>=eb.size())break;
    size_t s=i; while(i<eb.size()&&eb[i])++i; size_t end=i;
    uint64_t pos=s;
    while(pos<end){
      if(ri>=ml.size()){fprintf(stderr,"memrep exhausted\n");return 1;}
      unsigned L=ml[ri++]; if(pos+L>end){fprintf(stderr,"overshoot pos=%llu L=%u end=%zu\n",(unsigned long long)pos,L,end);return 1;}
      unsigned nm = (ri-1 < gb.size()) ? (unsigned char)gb[ri-1] : 1u; if(nm==0)nm=1;
      spans.push_back({pos,L,1});
      for(unsigned k=1;k<nm;++k) spans.push_back({pos+L,0,1});
      pos+=L;
    }
  }
  fprintf(stderr,"spans=%zu memrep=%zu\n",spans.size(),ml.size());
  const bool ARTREM = getenv("ARTREM") != nullptr;
  std::unordered_map<uint64_t,std::unordered_map<uint32_t,uint32_t>> artO;
  if (ARTREM) for (uint32_t g=0; g<=maxg; ++g) for (auto& s : gs[g]) if (s.flag) artO[((uint64_t)g<<32)|s.art][s.sym]++;
  FILE* og=fopen(argv[5],"wb"); if(!og){perror("out");return 1;}
  uint64_t span_i=0, prev_end=0, free_n=0, nonfree_n=0, runs=0, gap_total=0, fr_n=0, fa_n=0;
  struct G { uint64_t gap; uint32_t rem, rl, art; uint8_t prevbl; }; std::vector<G> gcs; uint8_t prevbl=0;
  for(uint32_t g=0; g<=maxg; ++g){
    auto& S=gs[g]; if(S.empty())continue;
    std::unordered_map<uint32_t,uint32_t> O, rem, artTot, ad;
    for(auto&s:S){ artTot[s.art]++; if(s.flag) O[s.sym]++; }
    rem=O;
    std::unordered_map<uint32_t,uint32_t> artRem; uint32_t curArt=0xffffffffu;
    for(size_t i=0;i<S.size();){
      if (ARTREM && S[i].art != curArt) { curArt=S[i].art; artRem.clear(); auto it=artO.find(((uint64_t)g<<32)|curArt); if(it!=artO.end()) artRem=it->second; }
      Slot& s=S[i];
      if(s.flag==0){ ++ad[s.art]; ++i; continue; }
      uint32_t m=s.sym; size_t j=i+1; while(j<S.size()&&S[j].flag==1&&S[j].sym==m)++j;
      uint64_t rl=j-i;
      uint64_t ar=artTot[s.art]-ad[s.art];
      uint32_t& R = ARTREM ? artRem[m] : rem[m];
      bool frun=(R==rl), far=(R==ar); bool free=frun||far; if(frun)++fr_n; if(far)++fa_n;
      if(span_i+rl>spans.size()){fprintf(stderr,"span short\n");fclose(og);return 1;}
      uint64_t gap=spans[span_i].start-prev_end;
      if(free) ++free_n; else { ++nonfree_n; putv(og,gap); gap_total+=gap; gcs.push_back({gap, R, (uint32_t)rl, artTot[s.art], prevbl}); uint8_t bl=0; while(gap>>bl) ++bl; prevbl=bl; }
      prev_end=spans[span_i+rl-1].start+spans[span_i+rl-1].len;
      span_i+=rl;
      if(R>=rl)R-=rl; else R=0; if(!ARTREM){ if(rem[m]>=rl)rem[m]-=rl; else rem[m]=0; } ad[s.art]+=rl; ++runs; i=j;
    }
  }
  fclose(og);
  {
    auto Hb=[&](int artbits)->double{ std::unordered_map<uint32_t,std::unordered_map<uint64_t,uint32_t>> m; for(auto&g:gcs){ uint32_t key=((uint32_t)std::min<uint32_t>(g.rem,7))|((uint32_t)std::min<uint32_t>(g.rl,7)<<3)|((uint32_t)g.prevbl<<6); if(artbits) key|=((uint32_t)std::min<uint32_t>(g.art,31)<<11); m[key][g.gap]++; } double bits=0; for(auto&kv:m){ uint64_t n=0; for(auto&v:kv.second)n+=v.second; for(auto&v:kv.second) bits += v.second*std::log2((double)n/(double)v.second); } return bits; };
    double b1=Hb(0), b2=Hb(1);
    fprintf(stderr,"H(gap|rem,rl,prevbl)=%.3f b/run -> %llu B ; +art=%llu B\n", gcs.empty()?0:b1/gcs.size(),(unsigned long long)(b1/8),(unsigned long long)(b2/8));
  }
  if(span_i!=spans.size()){fprintf(stderr,"spans left %llu/%zu\n",(unsigned long long)(spans.size()-span_i),spans.size());}
  FILE* os=fopen(argv[6],"w");
  if(os){ fprintf(os,"runs=%llu free=%llu nonfree=%llu gap_total=%llu free_runlen=%llu free_ar=%llu\n",(unsigned long long)runs,(unsigned long long)free_n,(unsigned long long)nonfree_n,(unsigned long long)gap_total,(unsigned long long)fr_n,(unsigned long long)fa_n); fclose(os); }
  fprintf(stderr,"runs=%llu free=%llu nonfree=%llu gap_total=%llu free_runlen=%llu free_ar=%llu\n",(unsigned long long)runs,(unsigned long long)free_n,(unsigned long long)nonfree_n,(unsigned long long)gap_total,(unsigned long long)fr_n,(unsigned long long)fa_n);
  return 0;
}
