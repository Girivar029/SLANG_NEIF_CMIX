// Case coder with per-group previous-case context (no L, no mask lengths).
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <array>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "/tmp/opencode/slang_side.hpp"
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);fread(o.data(),1,n,f);fclose(f);return true;}
static void* mp(const char*p,size_t&n){int fd=open(p,O_RDONLY);if(fd<0){perror(p);exit(1);}struct stat st;fstat(fd,&st);n=st.st_size;void*m=mmap(0,n,PROT_READ,MAP_PRIVATE,fd,0);if(m==MAP_FAILED){perror(p);exit(1);}close(fd);return m;}
static inline u64 mix(u64 h,u64 x){h^=x+0x9e3779b97f4a7c15ULL+(h<<6)+(h>>2);return h;}
struct M{std::unordered_map<u64,std::array<u32,3>> m;inline void add(u64 k,int x){auto it=m.find(k);if(it==m.end())it=m.emplace(k,std::array<u32,3>{0,0,0}).first;it->second[x]++;}inline void probs(u64 k,double p[3])const{auto it=m.find(k);if(it==m.end()){p[0]=p[1]=p[2]=1.0/3.0;return;}auto&c=it->second;double n=c[0]+c[1]+c[2];for(int x=0;x<3;x++)p[x]=(c[x]+0.5)/(n+1.5);} };
int main(int argc,char**argv){int mode=argc>1?atoi(argv[1]):2;std::vector<u8> ds;rd("/tmp/opencode/casework/case_ds.bin",ds);u32 ns;memcpy(&ns,ds.data(),4);const u8*p=ds.data()+4;const u32*G=(const u32*)p;p+=4*(size_t)ns;const u32*A=(const u32*)p;p+=4*(size_t)ns;const u64*P=(const u64*)p;p+=8*(size_t)ns;const u8*C=p;p+=ns;p+=2*(size_t)ns;
 size_t tn=0;const char*T=(const char*)mp("/home/girivar029/slang_project/_keep/fullbody/rr_T.bin",tn);std::vector<int> ss(ns);for(u32 k=0;k<ns;k++){u64 pos=P[k];int s=0;size_t j=pos;int g=0;while(j>0&&g<200){u8 ch=T[j-1];--j;++g;if(ch==' '||ch=='\t'||ch=='\r')continue;s=(ch=='.'||ch=='!'||ch=='?'||ch=='\n')?1:0;break;}ss[k]=s;}
 u32 NG=0;for(u32 k=0;k<ns;k++)if(G[k]+1>NG)NG=G[k]+1;std::vector<int> gp(NG,-1);std::unordered_map<u64,int> gal;int gl=0;
 M m;slang_side::Enc e;u64 tot=0;
 for(u32 k=0;k<ns;k++){u32 g=G[k];int gv=(g<NG)?gp[g]:-1;u64 gak=((u64)g<<32)|A[k];auto it=gal.find(gak);int gav=(it==gal.end()?-1:it->second);u64 key;switch(mode){case 1:key=mix(mix(1,gl),mix(g,gv));break;case 2:key=mix(mix(mix(2,gl),g),mix(gv,ss[k]));break;case 3:key=mix(mix(mix(3,gl),g),mix(mix(gv,ss[k]),(u32)(P[k]&1)));break;case 4:key=mix(mix(4,gl),mix(g,gav));break;case 5:key=mix(mix(mix(5,gl),g),mix(gv,gav));break;default:key=mix(mix(mix(6,gl),g),mix(mix(gv,gav),ss[k]));}
  double pr[3];m.probs(key,pr);int x=C[k];u32 TOT=1u<<20;u32 f[3];u64 sum=0;for(int z=0;z<3;z++){f[z]=(u32)std::max(1.0,std::floor(pr[z]*TOT+0.5));sum+=f[z];}u32 cum=0;for(int z=0;z<3;z++){if(z==x){e.encode(cum,f[z],(u32)sum);break;}cum+=f[z];}m.add(key,x);if(g<NG)gp[g]=x;gal[gak]=x;gl=x;++tot;}
 auto out=e.finish();printf("mode=%d bytes=%zu (%.1f KB) %.3f b/sym\n",mode,out.size(),out.size()/1024.0,8.0*out.size()/ns);
 {FILE*f=fopen("/tmp/opencode/casework/case_gprev.bin","wb");fwrite(out.data(),1,out.size(),f);fclose(f);}

 // decode verify
 {M d;slang_side::Dec dec(out.data(),out.size());std::vector<int> dgp(NG,-1);std::unordered_map<u64,int> dgal;int dgl=0;u64 mis=0;
  std::vector<u8> outC(ns);for(u32 k=0;k<ns;k++){u32 g=G[k];int gv=(g<NG)?dgp[g]:-1;u64 gak=((u64)g<<32)|A[k];auto it=dgal.find(gak);int gav=(it==dgal.end()?-1:it->second);u64 key;switch(mode){case 1:key=mix(mix(1,dgl),mix(g,gv));break;case 2:key=mix(mix(mix(2,dgl),g),mix(gv,ss[k]));break;case 3:key=mix(mix(mix(3,dgl),g),mix(mix(gv,ss[k]),(u32)(P[k]&1)));break;case 4:key=mix(mix(4,dgl),mix(g,gav));break;case 5:key=mix(mix(mix(5,dgl),g),mix(gv,gav));break;default:key=mix(mix(mix(6,dgl),g),mix(mix(gv,gav),ss[k]));}
   double pr[3];d.probs(key,pr);u32 TOT=1u<<20;u32 f[3];u64 sum=0;for(int z=0;z<3;z++){f[z]=(u32)std::max(1.0,std::floor(pr[z]*TOT+0.5));sum+=f[z];}u32 v=(u32)dec.get((u32)sum),cum=0,got=2;for(int z=0;z<3;z++){if(v<cum+f[z]){got=z;dec.consume(cum,f[z]);break;}cum+=f[z];}if(got!=C[k])++mis;outC[k]=(u8)got;d.add(key,got);if(g<NG)dgp[g]=got;dgal[gak]=got;dgl=got;}
  printf("decode mis=%llu %s\n",(unsigned long long)mis,mis?"FAIL":"PASS");
  {FILE*f=fopen("/tmp/opencode/casework/case_class.bin","wb");fwrite(outC.data(),1,outC.size(),f);fclose(f);}

 }
 return 0;}
