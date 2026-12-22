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
struct R{u64 pos;u32 g,s;};
typedef std::array<u32,3> C3;
struct M{ std::unordered_map<u64,C3> m; C3 get(u64 k){auto it=m.find(k); if(it==m.end())return {0,0,0}; return it->second;} void inc(u64 k,int x){m[k][x]++;} };
static inline u64 K(int t,u64 a,u64 b=0){return (u64)t*0x9E3779B97F4A7C15ULL + a*1000003ULL + b*0x2545F4914F6CDD1DULL;}
int main(){
 std::string T,ob,ib,db; if(!rd("rr_T.bin",T)||!rd("slang_occ.bin",ob)||!rd("slang_ids.bin",ib)||!rd("english.dic",db))return 1;
 u32 N; memcpy(&N,&ib[0],4); std::vector<std::string> ids; ids.reserve(N); size_t q=4;
 for(u32 i=0;i<N;i++){u32 l;memcpy(&l,&ib[q],4);q+=4;ids.emplace_back(ib.data()+q,l);q+=l;}
 std::unordered_map<std::string,u32> w2id; w2id.reserve(N*2); for(u32 i=0;i<N;i++)w2id.emplace(ids[i],i);
 std::vector<R> reps; size_t rec=21,nrec=ob.size()/rec;
 for(size_t k=0;k<nrec;k++){const unsigned char*p=(const unsigned char*)ob.data()+k*rec;u32 g,a,s;memcpy(&g,p,4);memcpy(&a,p+4,4);memcpy(&s,p+8,4);if(p[12]){u64 pos;memcpy(&pos,p+13,8);reps.push_back({pos,g,s});} }
 std::sort(reps.begin(),reps.end(),[](const R&x,const R&y){return x.pos<y.pos;});
 std::vector<unsigned char> wf; rdv("slang_memwrt.bin",wf); size_t i=0; std::vector<unsigned char> act;
 while(i<wf.size()){size_t l=wf[i++];if(!l)break;unsigned char b=wf[i];act.push_back(b==0x40?1:(b==0x07?2:0));i+=l;}
 size_t m=std::min(act.size(),reps.size());
 // first visible case per id: scan T, skip replacement positions
 std::vector<u32> psorted; for(auto&r:reps)psorted.push_back((u32)r.pos); // N.B. pos fits u32? T size 788M yes
 auto isrep=[&](size_t pos){ return std::binary_search(psorted.begin(),psorted.end(),(u32)pos); };
 std::vector<unsigned char> first(N,255);
 size_t maxword=1; {size_t w=0; for(char c:db){if(c>='a'&&c<='z')++w; else {if(w>maxword)maxword=w;w=0;}} if(w>maxword)maxword=w;}
 { std::string w; int wu=0,wl=0; size_t n=T.size(),ws=0; auto flush=[&](size_t st){ if(!w.empty()){auto it=w2id.find(w); if(it!=w2id.end()){u32 id=it->second; if(first[id]==255 && !isrep(st)) first[id]=(unsigned char)(wu>1?2:(wu==1?1:0)); } } w.clear();wu=wl=0; };
   for(size_t p=0;p<n;++p){unsigned char c=(unsigned char)T[p];bool adv=false;if(w.empty())ws=p;
     if(w.size()>maxword)adv=true;else if(c>='a'&&c<='z'){if(wu>1)adv=true;else{++wl;w+=(char)c;}}else if(c>='A'&&c<='Z'){if(wl>0)adv=true;else{++wu;w+=(char)(c-'A'+'a');}}else adv=true;
     if(p==n-1&&!adv)flush(ws); if(adv)flush(ws); } }
 auto ss=[&](u64 pos){size_t j=(size_t)pos;int g=0;while(j>0&&g<120){unsigned char c=(unsigned char)T[j-1];--j;++g;if(c==' '||c=='\t'||c=='\r')continue;return (c=='.'||c=='!'||c=='?'||c=='\n')?1:0;}return 1;};
 std::vector<unsigned char> ssf(m); for(size_t k=0;k<m;k++)ssf[k]=ss(reps[k].pos);
 auto run=[&](const char*name,double alpha,int mode){
   M Mg,Mss,Mgr,Mgl,Mmem,Mml,Mmlss,Mfirst,Mflast,Mlast2,Mglast; std::vector<u32> lc(m,0),lg(100000,0),l2(m,0); unsigned glast=0;
   slang_side::Enc enc;
   for(size_t k=0;k<m;k++){u32 g=reps[k].g,s=reps[k].s,sf=ssf[k];
     u64 kg=K(1,g),kgl=K(2,g,lg[g]),km=K(3,s),kml=K(4,s,lc[s]),kmlss=K(5,K(5,s,lc[s]),sf),kss=K(6,sf),kfirst=K(7,s,first[s]),kflast=K(8,first[s],lc[s]),kl2=K(9,s,l2[s]),kglast=K(10,glast);
     C3 c0=Mg.get(0); double p[3]; double t0=c0[0]+c0[1]+c0[2]; for(int x=0;x<3;x++)p[x]=(c0[x]+0.5)/(t0+1.5);
     auto A=[&](C3 c){double t=c[0]+c[1]+c[2];if(t<=0)return;for(int x=0;x<3;x++)p[x]=(c[x]+alpha*p[x])/(t+alpha);};
     if(mode==0){A(Mss.get(kss));A(Mglast.get(kglast));A(Mgr.get(kg));A(Mgl.get(kgl));A(Mmem.get(km));A(Mfirst.get(kfirst));A(Mml.get(kml));A(Mlast2.get(kl2));A(Mmlss.get(kmlss));}
     else if(mode==1){A(Mmlss.get(kmlss));A(Mlast2.get(kl2));A(Mml.get(kml));A(Mfirst.get(kfirst));A(Mmem.get(km));A(Mgl.get(kgl));A(Mgr.get(kg));A(Mglast.get(kglast));A(Mss.get(kss));}
     else {A(Mss.get(kss));A(Mgr.get(kg));A(Mgl.get(kgl));A(Mmem.get(km));A(Mml.get(kml));A(Mmlss.get(kmlss));}
     double tot=p[0]+p[1]+p[2];if(tot<=0){p[0]=p[1]=p[2]=1;tot=3;}
     uint32_t TOT=1u<<20,f[3];uint64_t sum=0;for(int x=0;x<3;x++){f[x]=(uint32_t)std::max(1.0,std::floor(p[x]/tot*TOT+0.5));sum+=f[x];}
     uint32_t cum=0;for(int x=0;x<3;x++){if(x==(int)act[k]){enc.encode(cum,f[x],(u32)sum);break;}cum+=f[x];}
     Mg.inc(kg,act[k]);Mgl.inc(kgl,act[k]);Mmem.inc(km,act[k]);Mml.inc(kml,act[k]);Mmlss.inc(kmlss,act[k]);Mss.inc(kss,act[k]);Mfirst.inc(kfirst,act[k]);Mflast.inc(kflast,act[k]);Mlast2.inc(kl2,act[k]);Mglast.inc(kglast,act[k]);
     l2[s]=(u32)((l2[s]%3)*3+act[k]); lc[s]=act[k]; if(g<lg.size())lg[g]=act[k]; glast=act[k];
   }
   auto out=enc.finish();printf("%s mode%d a%.0f bytes %zu (%.3f b/sym)\n",name,mode,alpha,out.size(),8.0*out.size()/m);
 };
 for(int md=0;md<3;md++)for(double a:{1.0,2.0,4.0,8.0,16.0})run("cm",a,md);
 return 0;
}
