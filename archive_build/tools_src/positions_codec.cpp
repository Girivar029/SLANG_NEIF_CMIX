#include <cstdio>
#include <cstdint>
#include <cstdlib>
typedef uint32_t u32;
#include <cstring>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
typedef uint8_t u8;typedef uint64_t u64;
struct Enc{u64 low=0,range=0xFFFFFFFFULL;u8 cache=0;u64 cs=1;std::vector<u8> out;
 void shift(){if(low<0xFF000000ULL||low>0xFFFFFFFFULL){u8 carry=(u8)(low>>32),t=cache;do{out.push_back((u8)(t+carry));t=0xFF;}while(--cs!=0);cache=(u8)((low>>24)&0xFF);}++cs;low=(low&0x00FFFFFFULL)<<8;}
 void put(u64 cum,u64 freq,u64 tot){u64 r=range/tot;low+=cum*r;range=r*freq;while(range<(1ULL<<24)){range<<=8;shift();}}
 std::vector<u8> finish(){for(int i=0;i<5;i++)shift();return std::vector<u8>(out.begin()+1,out.end());}};
struct Dec{const u8*d;size_t n,p=0;u64 range=0xFFFFFFFFULL,code=0,rr=0;
 Dec(const u8*b,size_t z):d(b),n(z){for(int i=0;i<4;i++)code=(code<<8)|byte();}
 u8 byte(){return p<n?d[p++]:0;}u64 get(u64 tot){rr=range/tot;u64 v=code/rr;return v<tot?v:tot-1;}
 void consume(u64 cum,u64 freq){code-=cum*rr;range=rr*freq;while(range<(1ULL<<24)){range<<=8;code=((code<<8)|byte())&0xFFFFFFFFULL;}}};
static int bl(u64 x){int k=0;while(x){k++;x>>=1;}return k;}
static void pv(std::vector<u8>&o,u64 v){while(v>=128){o.push_back((u8)((v&0x7f)|0x80));v>>=7;}o.push_back((u8)v);}
static std::vector<u64> loadpos(const char*p){FILE*f=fopen(p,"rb");if(!f){perror(p);exit(1);}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);std::vector<u8>b(n);if(fread(b.data(),1,n,f)!=(size_t)n)exit(1);fclose(f);std::vector<u64> v;v.reserve(8900000);size_t q=0;while(q<b.size()){u64 x=0;int s=0;while(q<b.size()){u8 c=b[q++];x|=(u64)(c&127)<<s;if(!(c&128))break;s+=7;}v.push_back(x);}return v;}
static const int NCTX=16, NS=65;
struct Model{std::vector<u32> f;std::vector<u64> tot;Model():f((size_t)NCTX*NS,1),tot(NCTX,NS){}
 void add(int c,int s){f[(size_t)c*NS+s]+=32;tot[c]+=32;if(tot[c]>(1u<<20)){u32*b=&f[(size_t)c*NS];u64 t=0;for(int i=0;i<NS;i++){b[i]=(b[i]+1)>>1;if(!b[i])b[i]=1;t+=b[i];}tot[c]=t;}}};
int main(int argc,char**argv){
 if(argc<4){fprintf(stderr,"usage: %s enc rawpos out | dec in out\n",argv[0]);return 2;}
 if(argv[1][0]=='e'){
   auto pos=loadpos(argv[2]); Enc e; Model m; int prev=0;
   for(u64 delta:pos){int k=bl(delta);if(k>64)k=64;int ctx=prev<16?prev:15;u32*b=&m.f[(size_t)ctx*NS];u64 cum=0;for(int i=0;i<k;i++)cum+=b[i];e.put(cum,b[k],m.tot[ctx]);m.add(ctx,k);if(k>0){u64 v=delta;for(int sh=k-2;sh>=0;--sh)e.put((v>>sh)&1,1,2);} prev=k<16?k:15;}
   auto st=e.finish(); FILE*o=fopen(argv[3],"wb");fwrite(st.data(),1,st.size(),o);fclose(o);printf("positions enc: %zu entries -> %zu bytes\n",pos.size(),st.size());return 0;
 } else {
   FILE*f=fopen(argv[2],"rb");if(!f){perror("in");return 1;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);std::vector<u8> st(n);if(fread(st.data(),1,n,f)!=(size_t)n)return 1;fclose(f);
   u64 N=8885613; Dec d(st.data(),st.size()); Model m; int prev=0; std::vector<u8> out; out.reserve(11000000); u64 cur=0;
   for(u64 i=0;i<N;i++){int ctx=prev<16?prev:15;u32*b=&m.f[(size_t)ctx*NS];u64 tm=m.tot[ctx];u64 v=d.get(tm),cum=0;int k=0;for(;k<NS;k++){if(cum+b[k]>v){d.consume(cum,b[k]);break;}cum+=b[k];} m.add(ctx,k);u64 val=0;if(k>0){val=1ULL<<(k-1);for(int sh=k-2;sh>=0;--sh){u64 bit=d.get(2);d.consume(bit,1);val|=bit<<sh;}} pv(out,val); cur+=val; prev=k<16?k:15;}
   FILE*o=fopen(argv[3],"wb");fwrite(out.data(),1,out.size(),o);fclose(o);printf("positions dec: %llu entries -> %zu bytes\n",(unsigned long long)N,out.size());return 0;
 }
}
