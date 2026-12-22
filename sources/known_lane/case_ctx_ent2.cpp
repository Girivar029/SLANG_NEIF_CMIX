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
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);fread(o.data(),1,n,f);fclose(f);return true;}
static void* mp(const char*p,size_t&n){int fd=open(p,O_RDONLY);if(fd<0){perror(p);exit(1);}struct stat st;fstat(fd,&st);n=st.st_size;void*m=mmap(0,n,PROT_READ,MAP_PRIVATE,fd,0);if(m==MAP_FAILED){perror(p);exit(1);}close(fd);return m;}
namespace wrt{const u8 kCapitalized=0x40,kUppercase=0x07,kEndUpper=0x06;struct Dict{std::unordered_map<std::string,u32> bm;u32 longest=0;
 void build(const std::string&dic){int lc=0;const int B1=80,B2=B1+3840,B3=B2+40960,B4=B3+20480;std::string line;auto emit=[&](const std::string&w){if(w.size()>longest)longest=w.size();u32 b=0;if(lc<B1)b=0x80+lc;else if(lc<B2){b=0xD0+((lc-B1)/80);b+=(0x80+((lc-B1)%80))<<8;}else if(lc<B3){b=0xF0+(((lc-B2)/80)/32);b+=(0xD0+(((lc-B2)/80)%32))<<8;b+=(0x80+((lc-B2)%80))<<16;}else if(lc<B4){int j=lc-B3;b=0xF0+(j/1280);b+=(0xF0+((j/80)%16))<<8;b+=(0x80+(j%80))<<16;}bm[w]=b;++lc;};for(char c:dic){if(c>='a'&&c<='z')line+=c;else if(!line.empty()){emit(line);line.clear();}}if(!line.empty())emit(line);}
 static void eb(u32 b,std::string&o){o.push_back((char)(b&0xFF));if(b&0xFF00)o.push_back((char)((b&0xFF00)>>8));else return;if(b&0xFF0000)o.push_back((char)((b&0xFF0000)>>16));}
 void enc(const std::string&w,int nu,bool nl,std::string&o)const{if(nu>1)o.push_back((char)kUppercase);else if(nu==1)o.push_back((char)kCapitalized);auto it=bm.find(w);if(it!=bm.end())eb(it->second,o);else for(char c:w)o.push_back(c);if(nu>1&&nl)o.push_back((char)kEndUpper);}};}
typedef std::array<u32,3> C3;
struct M{std::unordered_map<u64,C3> m;double cost=0;void add(u64 k,int x){auto it=m.find(k);if(it==m.end())it=m.emplace(k,C3{0,0,0}).first;C3&c=it->second;double n=c[0]+c[1]+c[2];cost-=log2((c[x]+0.5)/(n+1.5));c[x]++;}};
static inline u64 mix(u64 h,u64 x){h^=x+0x9e3779b97f4a7c15ULL+(h<<6)+(h>>2);return h;}
int main(){std::vector<u8> ds,grep,idsb,dicb;rd("/tmp/opencode/casework/case_ds.bin",ds);rd("/tmp/opencode/casework/group_rep.bin",grep);rd("/home/girivar029/slang_project/_keep/fullbody/slang_ids.bin",idsb);rd("/home/girivar029/slang_project/_keep/fullbody/english.dic",dicb);
 u32 ns;memcpy(&ns,ds.data(),4);const u8*p=ds.data()+4;const u32*G=(const u32*)p;p+=4*(size_t)ns;const u32*A=(const u32*)p;p+=4*(size_t)ns;const u64*P=(const u64*)p;p+=8*(size_t)ns;const u8*C=p;p+=ns;const u8*RL=p;p+=ns;const u32*MEM=(const u32*)p;p+=4*(size_t)ns;
 u32 NID;memcpy(&NID,idsb.data(),4);std::vector<std::string> ids(NID);{size_t q=4;for(u32 i=0;i<NID;i++){u32 l;memcpy(&l,&idsb[q],4);q+=4;ids[i].assign((char*)&idsb[q],l);q+=l;}}
 wrt::Dict dict;dict.build(std::string((char*)dicb.data(),dicb.size()));u32 NG=grep.size()/4;const u32*GR=(const u32*)grep.data();std::vector<int> B(NG,-1);for(u32 g=0;g<NG;g++){if(GR[g]>=NID)continue;std::string o;dict.enc(ids[GR[g]],0,false,o);B[g]=(int)o.size();}
 size_t tn=0;const char*T=(const char*)mp("/home/girivar029/slang_project/_keep/fullbody/rr_T.bin",tn);
 std::vector<int> ss(ns),pc(ns),pw(ns),posb(ns),runpos(ns,0);
 for(u32 k=0;k<ns;k++){u64 pos=P[k];int s=0,cc=0,wc=0;size_t j=pos;int g=0;while(j>0&&g<200){u8 ch=T[j-1];--j;++g;if(ch==' '||ch=='\t'||ch=='\r')continue;cc=ch;s=(ch=='.'||ch=='!'||ch=='?'||ch=='\n')?1:0;break;}
  size_t q=(cc&&j>0)?j:pos;int gg=0;while(q>0&&gg<200){u8 ch=T[q-1];--q;++gg;if(ch==' '||ch=='\t'||ch=='\r'||ch=='\n')continue;size_t r=q;int g2=0;while(r>0&&g2<100){u8 x=T[r-1];if(x==' '||x=='\t'||x=='\r'||x=='\n'||x=='.'||x==','||x==';'||x==':')break;--r;++g2;}if(r<q){u8 x=T[r];if(x>='a'&&x<='z')wc=0;else if(x>='A'&&x<='Z'){bool all=true;for(size_t z=r;z<q;z++){u8 y=T[z];if(!(y>='A'&&y<='Z')){all=false;break;}}wc=all?2:1;}}break;}
  ss[k]=s;pc[k]=cc;pw[k]=wc;}
 {u32 cnt=0;u32 last=0xffffffffu;for(u32 k=0;k<ns;k++){if(A[k]!=last){cnt=0;last=A[k];}u32 b=0,c=cnt++;while(c>>=1)++b;posb[k]=b>15?15:b;}}
 for(u32 k=1;k<ns;k++){if(G[k]==G[k-1]&&A[k]==A[k-1])runpos[k]=runpos[k-1]+1;}
 std::vector<int> prev(ns),galast(ns,0),gprev(ns,0);int gl=0;std::vector<int> alast(70000,-1),glastg(NG,-1);std::vector<u32> cprev(ns,0);u32 crun=0;
 for(u32 k=0;k<ns;k++){prev[k]=gl;u32 a=A[k];int al=(a<70000)?alast[a]:-1;galast[k]=al;int gp=(G[k]<NG)?glastg[G[k]]:-1;gprev[k]=gp;cprev[k]=crun;
  gl=C[k];if(a<70000)alast[a]=C[k];if(G[k]<NG)glastg[G[k]]=C[k];if(k&&C[k]==C[k-1])++crun;else crun=1;}
 auto bkt=[](int v){return v==0?0:(v==1?1:(v<4?2:3));};
 std::vector<M> v(24);
 for(u32 k=0;k<ns;k++){int x=C[k];u32 g=G[k],a=A[k];int b=B[g]<0?0:B[g];int r=bkt(runpos[k]);int sg=(k&&G[k]==G[k-1]&&A[k]==A[k-1])?1:0;int cr=bkt(cprev[k]);
   v[0].add(0,x);v[1].add(mix(1,prev[k]),x);v[2].add(mix(mix(2,prev[k]),sg),x);v[3].add(mix(mix(mix(3,prev[k]),g),gprev[k]),x);v[4].add(mix(mix(mix(4,prev[k]),g),ss[k]),x);v[5].add(mix(mix(mix(5,prev[k]),g),pw[k]),x);v[6].add(mix(mix(mix(mix(6,prev[k]),g),gprev[k]),ss[k]),x);v[7].add(mix(mix(mix(mix(7,prev[k]),g),galast[k]),gl),x);v[8].add(mix(mix(mix(mix(8,prev[k]),g),galast[k]),ss[k]),x);v[9].add(mix(mix(mix(mix(9,prev[k]),g),cr),ss[k]),x);v[10].add(mix(mix(mix(mix(10,prev[k]),g),posb[k]),ss[k]),x);v[11].add(mix(mix(mix(mix(11,a),posb[k]),prev[k]),gl),x);v[12].add(mix(mix(mix(mix(12,g),ss[k]),pw[k]),prev[k]),x);v[13].add(mix(mix(mix(mix(13,prev[k]),g),b),r),x);v[14].add(mix(mix(mix(mix(14,prev[k]),g),galast[k]),r),x);v[15].add(mix(mix(mix(mix(15,prev[k]),g),pw[k]),ss[k]),x);v[16].add(mix(mix(mix(mix(mix(16,prev[k]),g),galast[k]),ss[k]),cr),x);v[17].add(mix(mix(mix(mix(17,prev[k]),g),cprev[k]),ss[k]),x);v[18].add(mix(mix(mix(mix(18,g),a),prev[k]),ss[k]),x);v[19].add(mix(mix(mix(mix(19,prev[k]),g),gprev[k]),cr),x);v[20].add(mix(mix(mix(mix(20,prev[k]),g),gl),ss[k]),x);v[21].add(mix(mix(mix(mix(21,prev[k]),g),galast[k]),gprev[k]),x);v[22].add(mix(mix(mix(mix(22,prev[k]),g),pw[k]),cr),x);v[23].add(mix(mix(mix(mix(mix(23,prev[k]),g),ss[k]),pw[k]),cr),x);
 }
 const char*nm[24]={"global","prev","prev,sg","prev,group,gprev","prev,g,ss","prev,g,pw","prev,g,gprev,ss","prev,g,galast,gl","prev,g,galast,ss","prev,g,crun,ss","prev,g,posb,ss","a,posb,prev,gl","g,ss,pw,prev","prev,g,B,runpos","prev,g,galast,runpos","prev,g,pw,ss","prev,g,galast,ss,crun","prev,g,cprev,ss","g,a,prev,ss","prev,g,gprev,crun","prev,g,gl,ss","prev,g,galast,gprev","prev,g,pw,crun","prev,g,ss,pw,crun"};
 for(int i=0;i<24;i++)printf("%-30s %.1f KB (%.3f b/sym)\n",nm[i],v[i].cost/8/1024,v[i].cost/ns);
 return 0;}
