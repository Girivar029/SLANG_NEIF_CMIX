#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <cstdlib>
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
struct Dec{const u8*d;size_t n,p=0;u64 range=0xFFFFFFFFULL,code=0,rr=0;
 Dec(const u8*b,size_t z):d(b),n(z){for(int i=0;i<4;i++)code=(code<<8)|byte();}
 u8 byte(){return p<n?d[p++]:0;}u64 get(u64 tot){rr=range/tot;u64 v=code/rr;return v<tot?v:tot-1;}
 void consume(u64 cum,u64 freq){code-=cum*rr;range=rr*freq;while(range<(1ULL<<24)){range<<=8;code=((code<<8)|byte())&0xFFFFFFFFULL;}}};
struct M{int n,A;std::vector<u32> c,tot;M(int n_,int a):n(n_),A(a),c((size_t)n_*a,1),tot(n_,a){}u32*row(int x){return &c[(size_t)x*A];}void add(int x,int s){u32*r=row(x);r[s]+=16;tot[x]+=16;if(tot[x]>(1u<<20)){u32 t=0;for(int i=0;i<A;i++){r[i]=(r[i]+1)>>1;if(!r[i])r[i]=1;t+=r[i];}tot[x]=t;}}};
static void pv(std::vector<u8>&o,u64 v){while(v>=128){o.push_back((u8)((v&0x7f)|0x80));v>>=7;}o.push_back((u8)v);}
int main(int argc,char**argv){
 if(argc<4){fprintf(stderr,"usage: %s rc2_stream nentries out_runs\n",argv[0]);return 2;}
 FILE*f=fopen(argv[1],"rb");if(!f){perror(argv[1]);return 1;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);std::vector<u8> st(n);if(n&&fread(st.data(),1,n,f)!=(size_t)n)return 1;fclose(f);
 size_t N=strtoull(argv[2],nullptr,10);
 Dec d(st.data(),st.size()); int GC=9*32,LC=16,LS=33; M gd(GC,32),ld(LC,LS); int prevbl=0,prevLen=0;
 std::vector<u8> out; out.reserve(16411522);
 for(size_t i=0;i<N;i++){
   // gap model doesn't need len context actually context uses len bucket known from input? In encoder ctx=prevbl|(lb<<5) where lb = len bucket of current len! Decoder does not know len before gap. But mask_rc2 decoder loop uses lb=lens[i] from oracle? Let's check source: source encoder uses lb from current lens; decoder too uses lens[i] (oracle) -> not standalone! 
   // placeholder
   (void)lb_undefined;
 }
 return 0;
}
