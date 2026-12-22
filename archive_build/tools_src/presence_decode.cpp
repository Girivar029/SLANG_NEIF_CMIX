#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include <algorithm>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
static std::vector<u8> rd(const char*p){FILE*f=fopen(p,"rb");if(!f){perror(p);exit(1);}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);std::vector<u8>b(n);if(n&&fread(b.data(),1,n,f)!=(size_t)n)exit(1);fclose(f);return b;}
static bool rv(const std::vector<u8>&b,size_t&p,u64&v){v=0;int s=0;while(p<b.size()){u8 c=b[p++];v|=(u64)(c&127)<<s;if(!(c&128))return true;s+=7;}return false;}
int main(int argc,char**argv){
 if(argc<10){fprintf(stderr,"usage: %s seeds sgcm3 candmap topg xorres outside out_offsets out_groups NA\n",argv[0]);return 2;}
 auto seeds=rd(argv[1]), model=rd(argv[2]), cand=rd(argv[3]), topg=rd(argv[4]), xorres=rd(argv[5]), outside=rd(argv[6]);
 u64 NA=strtoull(argv[9],nullptr,10);
 u32 NG=5000,NSG=70;
 if(model.size()<(size_t)NSG*NSG || cand.size()<2*NG) {fprintf(stderr,"bad model/cand\n");return 1;}
 std::vector<u64> rm_lo(NSG,0),rm_hi(NSG,0);
 const int8_t*M=(const int8_t*)model.data();
 for(u32 s=0;s<NSG;s++) for(u32 g=0;g<NSG;g++) if(M[(size_t)s*NSG+g]>0){ if(g<64) rm_lo[s]|=1ULL<<g; else rm_hi[s]|=1ULL<<(g-64); }
 std::vector<u16> sgof(NG); memcpy(sgof.data(),cand.data(),2*NG);
 const u8* bits=cand.data()+2*NG;
 auto inlocal=[&](u32 g)->bool{return (bits[g>>3]>>(g&7))&1;};
 std::vector<u16> top; for(size_t i=0;i+1<topg.size();i+=2){u16 g;memcpy(&g,topg.data()+i,2);top.push_back(g);}
 std::vector<u8> topflag(NG,0); for(u16 g:top) if(g<NG) topflag[g]=1;
 // parse seeds per article into empty? process sequential with outside simultaneously
 size_t sp=0, op=0;
 std::vector<u32> offs; offs.reserve(NA+1); offs.push_back(0);
 std::vector<u16> groups; groups.reserve(3800000);
 std::vector<u16> glist; glist.reserve(6000);
 for(u64 a=0;a<NA;a++){
   u64 k; if(!rv(seeds,sp,k)){fprintf(stderr,"seeds trunc a=%llu\n",(unsigned long long)a);return 1;}
   u64 plo=0,phi=0;
   for(u64 i=0;i<k;i++){u64 s;rv(seeds,sp,s); if(s<NSG){plo|=rm_lo[s];phi|=rm_hi[s]; if(s<64)plo|=1ULL<<s; else phi|=1ULL<<(s-64);}}
   if((a+1)*9>xorres.size()){fprintf(stderr,"xor trunc\n");return 1;}
   u64 rlo; memcpy(&rlo,xorres.data()+a*9,8); u64 rhi=xorres.data()[a*9+8];
   u64 A_lo=plo^rlo, A_hi=phi^rhi;
   glist.clear();
   for(u16 g:top) glist.push_back(g);
   for(u32 g=0;g<NG;g++) if(inlocal(g)){u32 s=sgof[g]; bool ok=(s<64)?((A_lo>>s)&1):((A_hi>>(s-64))&1); if(ok) glist.push_back((u16)g);}
   u64 ok; if(!rv(outside,op,ok)){fprintf(stderr,"outside trunc a=%llu\n",(unsigned long long)a);return 1;}
   for(u64 i=0;i<ok;i++){u64 g;rv(outside,op,g); glist.push_back((u16)g);}
   std::sort(glist.begin(),glist.end()); glist.erase(std::unique(glist.begin(),glist.end()),glist.end());
   groups.insert(groups.end(),glist.begin(),glist.end()); offs.push_back((u32)groups.size());
 }
 FILE*fo=fopen(argv[7],"wb"); fwrite(offs.data(),4,offs.size(),fo); fclose(fo);
 FILE*fg=fopen(argv[8],"wb"); fwrite(groups.data(),2,groups.size(),fg); fclose(fg);
 fprintf(stderr,"presence: articles=%llu cells=%zu\n",(unsigned long long)NA,groups.size());
 return 0;
}
