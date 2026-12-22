#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include "slang_side.hpp"
struct Occ { uint32_t g,a,s; unsigned char f; };
static bool ReadFile(const char* p,std::string* o){FILE*f=fopen(p,"rb");if(!f)return false;fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o->resize(n>0?n:0);if(!o->empty()&&fread(&(*o)[0],1,o->size(),f)!=o->size()){fclose(f);return false;}fclose(f);return true;}
static bool ReadOcc(const std::string& b,std::vector<Occ>* v){size_t rec=(b.size()%21==0)?21:13;if(b.size()%rec)return false;size_t n=b.size()/rec;v->reserve(n);const unsigned char* p=(const unsigned char*)b.data();for(size_t k=0;k<n;k++){Occ o;memcpy(&o.g,p,4);memcpy(&o.a,p+4,4);memcpy(&o.s,p+8,4);o.f=p[12];v->push_back(o);p+=rec;}return true;}
struct G{uint32_t rep;std::unordered_map<uint32_t,uint32_t> cnt;};
struct RngEnc { uint64_t low=0, range=0xFFFFFFFFu, cache=0, cache_size=1; std::string out;
  void shift_low(){ if((uint32_t)low < 0xFF000000u || (uint32_t)(low>>32)!=0){ unsigned char temp=(unsigned char)cache; do { out.push_back(temp); temp=0xFF; } while(--cache_size!=0); cache=(unsigned char)((uint32_t)low>>24); } ++cache_size; low=(uint32_t)low<<8; }
  void enc(uint32_t cum,uint32_t freq,uint32_t tot){ uint64_t r=range/tot; low+=r*cum; range=r*freq; while(range<(1u<<24)){ range<<=8; shift_low(); } }
  void flush(){ for(int i=0;i<5;i++) shift_low(); } };
struct RngDec { const unsigned char* p; size_t n,pos; uint32_t range=0xFFFFFFFFu,code=0;
  void init(const unsigned char*s,size_t len){p=s;n=len;pos=0;code=0;for(int i=0;i<5;i++)code=(code<<8)|nb();}
  uint8_t nb(){return pos<n?p[pos++]:0;}
  uint32_t getf(uint32_t tot){return code/(range/=tot);}
  void dec(uint32_t cum,uint32_t freq,uint32_t tot){code-=cum*range;range*=freq;while(range<(1u<<24)){code=(code<<8)|nb();range<<=8;}} };
int main(int argc,char**argv){
  if(argc<3){fprintf(stderr,"usage: %s occ groups\n",argv[0]);return 2;}
  std::string ob,gb; if(!ReadFile(argv[1],&ob)||!ReadFile(argv[2],&gb))return 1;
  std::vector<Occ> occ; if(!ReadOcc(ob,&occ))return 1;
  std::vector<G> gs; size_t p=4;
  while(p+8<=gb.size()){uint32_t rep,nm;memcpy(&rep,gb.data()+p,4);memcpy(&nm,gb.data()+p+4,4);p+=8;G g;g.rep=rep;for(uint32_t k=0;k<nm;k++){uint32_t m,c;memcpy(&m,gb.data()+p,4);memcpy(&c,gb.data()+p+4,4);p+=8;g.cnt[m]=c;}gs.push_back(std::move(g));}
  std::unordered_map<uint64_t,std::unordered_map<uint32_t,uint32_t>> artO; artO.reserve(5000000);
  for(auto&o:occ) if(o.f) artO[((uint64_t)o.g<<32)|o.a][o.s]++;
  uint32_t maxg=0; for(auto&o:occ) if(o.g>maxg)maxg=o.g;
  std::vector<std::vector<uint32_t>> grp(maxg+1);
  for(size_t i=0;i<occ.size();i++) grp[occ[i].g].push_back((uint32_t)i);
  slang_side::Enc enc; uint64_t free_n=0,enc_n=0; std::vector<uint32_t> coded; // coded member per run start (UINT32_MAX = free)
  for(uint32_t g=0; g<=maxg; ++g){
    auto& idx=grp[g]; if(idx.empty())continue;
    uint32_t curArt=0xffffffffu; std::unordered_map<uint32_t,uint32_t> rem; uint64_t ar=0;
    for(size_t j=0;j<idx.size();){
      auto&o=occ[idx[j]];
      if(o.a!=curArt){ curArt=o.a; rem.clear(); ar=0; auto it=artO.find(((uint64_t)g<<32)|curArt); if(it!=artO.end()){ for(auto&kv:it->second){ rem[kv.first]=kv.second; ar+=kv.second; } } }
      if(o.f==0){ ++j; continue; }
      uint32_t m=o.s; size_t k=j+1; while(k<idx.size()&&occ[idx[k]].f==1&&occ[idx[k]].s==m)++k; uint64_t rl=k-j;
      size_t nC=0; uint32_t only=0xffffffffu; size_t rl_only=0, ar_only=0;
      for(auto&kv:rem) if(kv.second>0){ ++nC; only=kv.first; if(kv.second==rl)++rl_only; if(kv.second==ar)++ar_only; }
      bool free=false;
      if(nC==1){ free=true; ++free_n; coded.push_back(0xffffffffu); }
      else {
        std::vector<uint32_t> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first); std::sort(C.begin(),C.end());
        size_t ki=0; while(ki<C.size()&&C[ki]!=m)++ki; if(ki>=C.size()){fprintf(stderr,"notC g=%u art=%u m=%u\n",g,curArt,m);return 3;}
        enc.encode((uint32_t)ki,1,(uint32_t)C.size()); ++enc_n; coded.push_back((uint32_t)ki);
      }
      auto rit=rem.find(m); if(rit!=rem.end()){ if(rit->second>=rl)rit->second-=rl; else rit->second=0; }
      if(ar>=rl)ar-=rl; else ar=0;
      j=k;
    }
  }
  auto out=enc.finish();
  // decode
  slang_side::Dec dec(out.data(),out.size());
  uint64_t ci=0,mism=0; uint32_t maxg2=maxg;
  for(uint32_t g=0; g<=maxg2; ++g){
    auto& idx=grp[g]; if(idx.empty())continue;
    uint32_t curArt=0xffffffffu; std::unordered_map<uint32_t,uint32_t> rem; uint64_t ar=0;
    for(size_t j=0;j<idx.size();){
      auto&o=occ[idx[j]];
      if(o.a!=curArt){ curArt=o.a; rem.clear(); ar=0; auto it=artO.find(((uint64_t)g<<32)|curArt); if(it!=artO.end()){ for(auto&kv:it->second){ rem[kv.first]=kv.second; ar+=kv.second; } } }
      if(o.f==0){ ++j; continue; }
      uint32_t m=o.s; size_t k=j+1; while(k<idx.size()&&occ[idx[k]].f==1&&occ[idx[k]].s==m)++k; uint64_t rl=k-j;
      size_t nC=0; uint32_t only=0xffffffffu; size_t rl_only=0, ar_only=0;
      for(auto&kv:rem) if(kv.second>0){ ++nC; only=kv.first; if(kv.second==rl)++rl_only; if(kv.second==ar)++ar_only; }
      uint32_t got;
      if(nC==1){ got=only; }
      else {
        std::vector<uint32_t> C; for(auto&kv:rem) if(kv.second>0) C.push_back(kv.first); std::sort(C.begin(),C.end());
        uint32_t idxv=(uint32_t)dec.get((uint32_t)C.size()); dec.consume(idxv,1); got=C[idxv];
      }
      if(got!=m){ ++mism; }
      auto rit=rem.find(got); if(rit!=rem.end()){ if(rit->second>=rl)rit->second-=rl; else rit->second=0; }
      if(ar>=rl)ar-=rl; else ar=0;
      ++ci; j=k;
    }
  }
  printf("runs coded=%llu free=%llu enc=%llu stream=%zu bytes (%.4f MB) mismatch=%llu\n",(unsigned long long)ci,(unsigned long long)free_n,(unsigned long long)enc_n,out.size(),out.size()/1048576.0,(unsigned long long)mism);
  if(argc>3){ FILE* sf=fopen(argv[3],"wb"); if(sf){ fwrite(out.data(),1,out.size(),sf); fclose(sf);} }
  if(argc>4){ // write decoded member id per run start (0xffffffff = free)
    FILE* mf=fopen(argv[4],"wb"); uint64_t ri=0;
    // redo decode collecting members in sequence order per group
    std::vector<uint32_t> mems_out;
    slang_side::Dec d2(out.data(),out.size());
    for(uint32_t gg=0; gg<=maxg2; ++gg){
      auto& idx=grp[gg]; if(idx.empty())continue;
      uint32_t ca=0xffffffffu; std::unordered_map<uint32_t,uint32_t> r2; uint64_t a2=0;
      for(size_t j=0;j<idx.size();){
        auto&o=occ[idx[j]];
        if(o.a!=ca){ ca=o.a; r2.clear(); a2=0; auto it=artO.find(((uint64_t)gg<<32)|ca); if(it!=artO.end()){ for(auto&kv:it->second){ r2[kv.first]=kv.second; a2+=kv.second; } } }
        if(o.f==0){ ++j; continue; }
        uint32_t m=o.s; size_t k=j+1; while(k<idx.size()&&occ[idx[k]].f==1&&occ[idx[k]].s==m)++k; uint64_t rl=k-j;
        size_t nC=0; uint32_t only=0xffffffffu; for(auto&kv:r2) if(kv.second>0){ ++nC; only=kv.first; }
        uint32_t got; if(nC==1){ got=only; } else { std::vector<uint32_t> C; for(auto&kv:r2) if(kv.second>0)C.push_back(kv.first); std::sort(C.begin(),C.end()); uint32_t iv=(uint32_t)d2.get((uint32_t)C.size()); d2.consume(iv,1); got=C[iv]; }
        mems_out.push_back(got);
        auto rit=r2.find(got); if(rit!=r2.end()){ if(rit->second>=rl)rit->second-=rl; else rit->second=0; }
        if(a2>=rl)a2-=rl; else a2=0;
        ++ri; j=k;
      }
    }
    if(mf){ fwrite(mems_out.data(),4,mems_out.size(),mf); fclose(mf);} 
  }
  return mism?1:0;
}
