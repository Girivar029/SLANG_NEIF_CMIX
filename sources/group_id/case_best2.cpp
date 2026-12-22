#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <array>
#include <cmath>
#include "slang_side.hpp"
typedef uint32_t u32; typedef uint64_t u64;
static bool rd(const char*p,std::string&o){FILE*f=fopen(p,"rb");if(!f)return false;fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n>0?n:0);fread(&o[0],1,o.size(),f);fclose(f);return true;}
static bool rdv(const char*p,std::vector<unsigned char>&o){FILE*f=fopen(p,"rb");if(!f)return false;fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n>0?n:0);fread(o.data(),1,o.size(),f);fclose(f);return true;}
struct R{u64 pos;u32 g,s,a;};
typedef std::array<u32,3> C3;
struct M{ std::unordered_map<u64,C3> m; C3 get(u64 k){auto it=m.find(k); if(it==m.end())return {0,0,0}; return it->second;} void inc(u64 k,int x){m[k][x]++;} };
static inline u64 K(int t,u64 a,u64 b=0){return (u64)t*0x9E3779B97F4A7C15ULL + a*1000003ULL + b*0x2545F4914F6CDD1DULL;}
struct Coder{ M Mg,Mss,Mgr,Mgl,Mmem,Mml,Mmlss,Mam,Maml,Mglast; std::vector<u32> lc,lg; unsigned glast=0; double alpha=8.0;
  void init(size_t m){lc.assign(m,0);lg.assign(100000,0);}
  void probs(u32 g,u32 s,u32 sf,u32 a,unsigned glast,double p[3]){
    C3 c0=Mg.get(0); double t0=c0[0]+c0[1]+c0[2]; for(int x=0;x<3;x++)p[x]=(c0[x]+0.5)/(t0+1.5);
    auto A=[&](C3 c){double t=c[0]+c[1]+c[2];if(t<=0)return;for(int x=0;x<3;x++)p[x]=(c[x]+alpha*p[x])/(t+alpha);};
    A(Mss.get(K(6,sf))); A(Mglast.get(K(9,glast))); A(Mgr.get(K(1,g))); A(Mgl.get(K(2,g,lg[g]))); A(Mmem.get(K(3,s))); A(Mml.get(K(4,s,lc[s]))); A(Mmlss.get(K(5,K(5,s,lc[s]),sf))); A(Mam.get(K(7,K(7,a,s)))); A(Maml.get(K(8,K(8,a,s),lc[s])));
  }
  void upd(u32 g,u32 s,u32 sf,u32 a,int x){ Mg.inc(0,x);Mss.inc(K(6,sf),x);Mglast.inc(K(9,glast),x);Mgr.inc(K(1,g),x);Mgl.inc(K(2,g,lg[g]),x);Mmem.inc(K(3,s),x);Mml.inc(K(4,s,lc[s]),x);Mmlss.inc(K(5,K(5,s,lc[s]),sf),x);Mam.inc(K(7,K(7,a,s)),x);Maml.inc(K(8,K(8,a,s),lc[s]),x); lc[s]=x; if(g<lg.size())lg[g]=x; glast=x; }
};
int main(){
 std::string T,ob; if(!rd("rr_T.bin",T)||!rd("slang_occ.bin",ob))return 1;
 std::vector<R> reps; size_t rec=21,nrec=ob.size()/rec;
 for(size_t k=0;k<nrec;k++){const unsigned char*p=(const unsigned char*)ob.data()+k*rec;u32 g,a,s;memcpy(&g,p,4);memcpy(&a,p+4,4);memcpy(&s,p+8,4);if(p[12]){u64 pos;memcpy(&pos,p+13,8);reps.push_back({pos,g,s,a});} }
 std::sort(reps.begin(),reps.end(),[](const R&x,const R&y){return x.pos<y.pos;});
 std::vector<unsigned char> wf; rdv("slang_memwrt.bin",wf); size_t i=0; std::vector<unsigned char> act;
 while(i<wf.size()){size_t l=wf[i++];if(!l)break;unsigned char b=wf[i];act.push_back(b==0x40?1:(b==0x07?2:0));i+=l;}
 size_t m=std::min(act.size(),reps.size());
 auto ss=[&](u64 pos){size_t j=(size_t)pos;int g=0;while(j>0&&g<120){unsigned char c=(unsigned char)T[j-1];--j;++g;if(c==' '||c=='\t'||c=='\r')continue;return (c=='.'||c=='!'||c=='?'||c=='\n')?1:0;}return 1;};
 std::vector<unsigned char> ssf(m);for(size_t k=0;k<m;k++)ssf[k]=ss(reps[k].pos);
 Coder enc; enc.init(m); slang_side::Enc e;
 for(size_t k=0;k<m;k++){u32 g=reps[k].g,s=reps[k].s,sf=ssf[k]; double p[3];enc.probs(g,s,sf,reps[k].a,enc.glast,p); double tot=p[0]+p[1]+p[2];if(tot<=0){p[0]=p[1]=p[2]=1;tot=3;}
   uint32_t TOT=1u<<20,f[3];uint64_t sum=0;for(int x=0;x<3;x++){f[x]=(uint32_t)std::max(1.0,std::floor(p[x]/tot*TOT+0.5));sum+=f[x];}
   uint32_t cum=0;for(int x=0;x<3;x++){if(x==(int)act[k]){e.encode(cum,f[x],(u32)sum);break;}cum+=f[x];}
   enc.upd(g,s,sf,reps[k].a,act[k]); }
 auto out=e.finish(); FILE*of=fopen("case_stream_best.bin","wb"); if(of){fwrite(out.data(),1,out.size(),of);fclose(of);} 
 printf("encoded %zu -> %zu bytes (%.3f b/sym)\n",m,out.size(),8.0*out.size()/m);
 // decode verify
 Coder dec; dec.init(m); slang_side::Dec d(out.data(),out.size()); size_t mism=0;
 for(size_t k=0;k<m;k++){u32 g=reps[k].g,s=reps[k].s,sf=ssf[k]; double p[3];dec.probs(g,s,sf,reps[k].a,dec.glast,p); double tot=p[0]+p[1]+p[2];if(tot<=0){p[0]=p[1]=p[2]=1;tot=3;}
   uint32_t TOT=1u<<20,f[3];uint64_t sum=0;for(int x=0;x<3;x++){f[x]=(uint32_t)std::max(1.0,std::floor(p[x]/tot*TOT+0.5));sum+=f[x];}
   uint32_t v=(uint32_t)d.get((u32)sum),cum=0,got=2;for(int x=0;x<3;x++){if(v<cum+f[x]){got=x;d.consume(cum,f[x]);break;}cum+=f[x];}
   if(got!=act[k])++mism; dec.upd(g,s,sf,reps[k].a,got); }
 printf("decoded mismatch %zu -> %s\n",mism,mism?"FAIL":"PASS");
 return mism?1:0;
}
