// Bounded-memory verified mask-gap codec: adaptive Fenwick over gaps, stream encode/decode.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "/tmp/opencode/slang_side.hpp"
typedef uint8_t u8;typedef uint32_t u32;typedef uint64_t u64;
struct Fen{int n;std::vector<u64> f;std::vector<u64> c;u64 tot;void init(int N){n=N;f.assign(n+1,0);c.assign(n,1);for(int i=0;i<n;i++)for(int j=i+1;j<=n;j+=j&-j)f[j]+=1;tot=n;}u64 sum(int i)const{u64 s=0;for(;i>0;i-=i&-i)s+=f[i];return s;}u64 cum(int s)const{return sum(s);}int find(u64 v)const{int idx=0;for(int pw=1<<12;pw;pw>>=1){int nx=idx+pw;if(nx<=n&&f[nx]<=v){idx=nx;v-=f[nx];}}return idx<n?idx:n-1;}void rescale(){tot=0;f.assign(n+1,0);for(int i=0;i<n;i++){c[i]=(c[i]+1)>>1;tot+=c[i];for(int j=i+1;j<=n;j+=j&-j)f[j]+=c[i];}}
 void add(int s,u64 v){c[s]+=v;tot+=v;for(int i=s+1;i<=n;i+=i&-i)f[i]+=v;if(tot>(1u<<20))rescale();}};
int main(){size_t n=0;int fd=open("/home/girivar029/slang_project/_keep/fullbody/aligned_mask_runs.bin",O_RDONLY);struct stat st;fstat(fd,&st);n=st.st_size;const u8*b=(const u8*)mmap(0,n,PROT_READ,MAP_PRIVATE,fd,0);close(fd);
 auto parse=[&](auto f)->u64{u64 cnt=0;size_t p=0;auto rv=[&](u64&v){v=0;int s=0;while(p<n){u8 ch=b[p++];v|=(u64)(ch&0x7f)<<s;if(!(ch&0x80))return true;s+=7;}return false;};while(p<n){u64 g,l;if(!rv(g)||!rv(l))break;f(g);++cnt;}return cnt;};
 Fen fen;fen.init(4097);slang_side::Enc enc;u64 cnt=parse([&](u64 g){int s=g<4096?(int)g:4096;enc.encode(fen.cum(s),fen.c[s],fen.tot);fen.add(s,32);if(s==4096)for(int sh=24;sh>=0;sh-=8)enc.encode((g>>sh)&0xFF,1,256);});
 auto out=enc.finish();printf("entries=%llu gaps=%zu (%.3f MB)\n",(unsigned long long)cnt,out.size(),out.size()/1048576.0);
 // decode and compare streaming
 Fen df;df.init(4097);slang_side::Dec dec(out.data(),out.size());u64 bad=0,done=0;
 parse([&](u64 g){u64 v=dec.get(df.tot);int s=df.find(v);dec.consume(df.cum(s),df.c[s]);df.add(s,32);u64 got=s;if(s==4096){got=0;for(int k=0;k<4;k++){u64 bb=dec.get(256);dec.consume(bb,1);got=(got<<8)|bb;}}if(got!=g)++bad;++done;});
 printf("decoded=%llu bad=%llu -> %s\n",(unsigned long long)done,(unsigned long long)bad,(bad==0&&done==cnt)?"PASS":"FAIL");return (bad||done!=cnt)?1:0;}
