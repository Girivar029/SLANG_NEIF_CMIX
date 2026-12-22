#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include <algorithm>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
struct Enc{u64 low=0,range=0xFFFFFFFFULL;u8 cache=0;u64 cs=1;std::vector<u8> out;
 void shift(){if(low<0xFF000000ULL||low>0xFFFFFFFFULL){u8 carry=(u8)(low>>32),t=cache;do{out.push_back((u8)(t+carry));t=0xFF;}while(--cs!=0);cache=(u8)((low>>24)&0xFF);}++cs;low=(low&0x00FFFFFFULL)<<8;}
 void put(u64 cum,u64 freq,u64 tot){u64 r=range/tot;low+=cum*r;range=r*freq;while(range<(1ULL<<24)){range<<=8;shift();}}
 std::vector<u8> finish(){for(int i=0;i<5;i++)shift();return std::vector<u8>(out.begin()+1,out.end());}};
static std::vector<u8> rd(const char*p){FILE*f=fopen(p,"rb");if(!f){perror(p);exit(1);}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);std::vector<u8>b(n);if(n&&fread(b.data(),1,n,f)!=(size_t)n)exit(1);fclose(f);return b;}
int main(int argc,char**argv){
 if(argc<6){fprintf(stderr,"usage: %s presence_offsets presence_groups sg.i64 sa.i64 out\n",argv[0]);return 2;}
 auto pob=rd(argv[1]), pgb=rd(argv[2]), sgb=rd(argv[3]), sab=rd(argv[4]);
 const u32*PO=(const u32*)pob.data(); const u16*PG=(const u16*)pgb.data(); size_t NA=pob.size()/4-1;
 size_t N=sgb.size()/8; const int64_t*SG=(const int64_t*)sgb.data(); const int64_t*SA=(const int64_t*)sab.data();
 std::vector<u32> cnt(PO[NA],0);
 size_t ai=0; int64_t prevArt=-1; u64 bad=0;
 for(size_t i=0;i<N;i++){
   if(i==0||SA[i]!=prevArt){ if(i){ai++;} prevArt=SA[i]; if(ai>=NA){/*extra*/} }
   size_t a=ai; if(a>=NA){bad++;continue;}
   u32 lo=PO[a], hi=PO[a+1]; u16 g=(u16)SG[i];
   const u16* it=std::lower_bound(PG+lo,PG+hi,g);
   if(it==PG+hi||*it!=g){bad++;continue;}
   cnt[lo+(it-(PG+lo))]++;
 }
 if(ai+1>NA) fprintf(stderr,"warn articles %zu NA %zu\n",ai+1,NA);
 fprintf(stderr,"counts: cells=%zu bad=%llu\n",cnt.size(),(unsigned long long)bad);
 if(bad){fprintf(stderr,"bad cells\n");return 1;}
 static u32 cf[601]; static u32 ctot; for(int i=0;i<601;i++)cf[i]=1; ctot=601;
 Enc e;
 for(u32 c:cnt){ u32 s=c<600?c:600; u64 cum=0; for(u32 i=0;i<s;i++)cum+=cf[i]; e.put(cum,cf[s],ctot); cf[s]++; ctot++; if(ctot>(1u<<20)){ctot=0;for(int i=0;i<601;i++){cf[i]=cf[i]/2+1;ctot+=cf[i];}}
   if(s==600){u32 v=c-600; for(int b=31;b>=0;b--) e.put((v>>b)&1,1,2);} }
 auto st=e.finish();
 FILE*f=fopen(argv[5],"wb"); fwrite(&NA,8,1,f); fwrite(st.data(),1,st.size(),f); fclose(f);
 fprintf(stderr,"counts_fixed: payload=%zu B\n",st.size());
 return 0;
}
