#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include <algorithm>
#include <unordered_map>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
struct Dec{const u8*d;size_t n,p=0;u64 range=0xFFFFFFFFULL,code=0,rr=0;
 Dec(const u8*b,size_t z):d(b),n(z){for(int i=0;i<4;i++)code=(code<<8)|byte();}
 u8 byte(){return p<n?d[p++]:0;}u64 get(u64 tot){rr=range/tot;u64 v=code/rr;return v<tot?v:tot-1;}
 void consume(u64 cum,u64 freq){code-=cum*rr;range=rr*freq;while(range<(1ULL<<24)){range<<=8;code=((code<<8)|byte())&0xFFFFFFFFULL;}}};
struct Bin{u64 c[2]={1,1};void norm(){if(c[0]+c[1]>(1u<<20)){c[0]=(c[0]+1)>>1;c[1]=(c[1]+1)>>1;}}
 int dec(Dec&d){norm();u64 t=c[0]+c[1];u64 v=d.get(t);int b=(v>=c[0]);d.consume(b?c[0]:0,c[b]);c[b]+=16;return b;}};
static std::vector<u8> rd(const char*p){FILE*f=fopen(p,"rb");if(!f){perror(p);exit(1);}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);std::vector<u8>b(n);if(n&&fread(b.data(),1,n,f)!=(size_t)n)exit(1);fclose(f);return b;}
int main(int argc,char**argv){
 if(argc<9){fprintf(stderr,"usage: %s presence_offsets presence_groups counts_fixed run_lengths.u16 map_k18 map_625 map_l2 out_groupseq\n",argv[0]);return 2;}
 auto pob=rd(argv[1]), pgb=rd(argv[2]), cb=rd(argv[3]), rlb=rd(argv[4]), m18b=rd(argv[5]), m625b=rd(argv[6]), ml2b=rd(argv[7]);
 const u32*PO=(const u32*)pob.data(); const u16*PG=(const u16*)pgb.data(); size_t NA=pob.size()/4-1;
 if(pob.size()!=4*(NA+1)) return 1;
 if(m18b.size()<40000||m625b.size()<40000||ml2b.size()<40000){fprintf(stderr,"maps short\n");return 1;}
 const int64_t*M18=(const int64_t*)m18b.data(), *M625=(const int64_t*)m625b.data(), *ML2=(const int64_t*)ml2b.data();
 const u16*RL=(const u16*)rlb.data(); size_t NR=rlb.size()/2;
 // decode counts
 if(cb.size()<8)return 1; u64 nc; memcpy(&nc,cb.data(),8); if(nc!=NA){fprintf(stderr,"NA mismatch %llu %zu\n",(unsigned long long)nc,NA);return 1;}
 Dec dc(cb.data()+8,cb.size()-8); static u32 cf[601]; static u32 ctot; for(int i=0;i<601;i++)cf[i]=1; ctot=601;
 auto decCount=[&]()->u32{ u64 v=dc.get(ctot),cum=0; u32 s=0; for(;s<601;s++){ if(cum+cf[s]>v){ dc.consume(cum,cf[s]); break;} cum+=cf[s]; } cf[s]++;ctot++; if(ctot>(1u<<20)){ctot=0;for(int i=0;i<601;i++){cf[i]=cf[i]/2+1;ctot+=cf[i];}} if(s<600)return s; u32 val=0; for(int b=0;b<32;b++){u64 bit=dc.get(2);dc.consume(bit,1);val=(val<<1)|(u32)bit;} return 600+val; };
 size_t cells=pgb.size()/2; std::vector<u32> counts(cells); for(size_t i=0;i<cells;i++) counts[i]=decCount();
 // order decode
 auto ob=rd("/home/girivar029/Downloads/SLANG_ISOLATED_2026-11-24/side_bundle_final/group/order.bin");
 Dec d(ob.data(),ob.size()); Bin bd,gd;
 u32 NG=5000; std::vector<u32> rem(NG); std::vector<u16> out; out.reserve(7835000);
 size_t runk=0; u64 diff=0; bool dbg=false;
 for(size_t ai=0;ai<NA;ai++){
   u32 lo=PO[ai], hi=PO[ai+1]; std::vector<u16> present; std::vector<u32> pcount;
   std::fill(rem.begin(),rem.end(),0);
   u64 sum=0;
   for(u32 i=lo;i<hi;i++){u16 g=PG[i]; present.push_back(g); pcount.push_back(counts[i]); rem[g]=counts[i]; sum+=counts[i];}
   auto key=[&](u32 g)->u64{ return (u64)M18[g]*((u64)625*4594ULL) + (u64)M625[g]*4594ULL + (u64)ML2[g]; };
   while(sum>0){
     if(runk>=NR){fprintf(stderr,"run overrun ai=%zu\n",ai);return 1;}
     u32 rl=RL[runk++];
     std::vector<u32> feas; feas.reserve(NG);
     for(u32 x=0;x<NG;x++) if(rem[x]>=rl) feas.push_back(x);
     if(feas.empty()){fprintf(stderr,"infeasible ai=%zu rl=%u\n",ai,rl);return 1;}
     u32 g=0;
     if(feas.size()==1) g=feas[0];
     else {
       std::unordered_map<u64,u64> bw; bw.reserve(feas.size()*2);
       for(u32 x:feas) bw[key(x)]+=rem[x];
       u64 db=0,dw=0; bool fs=true;
       for(auto&kv:bw) if(fs||kv.second>dw||(kv.second==dw&&kv.first<db)){dw=kv.second;db=kv.first;fs=false;}
       int hit=bd.dec(d); u64 b;
       if(hit) b=db;
       else { std::vector<std::pair<u64,u64>> alt; alt.reserve(bw.size()); for(auto&kv:bw) if(kv.first!=db) alt.push_back({kv.first,kv.second}); std::sort(alt.begin(),alt.end());
         u64 tot=0; for(auto&kv:alt) tot+=kv.second; u64 v=d.get(tot),cum=0; b=alt[0].first;
         for(auto&kv:alt){ if(cum+kv.second>v){ b=kv.first; d.consume(cum,kv.second); break;} cum+=kv.second; }
       }
       std::vector<u32> cand; cand.reserve(feas.size());
       for(u32 x:feas) if(key(x)==b) cand.push_back(x);
       if(cand.size()==1) g=cand[0];
       else {
         u32 dg=cand[0]; for(u32 x:cand) if(rem[x]>rem[dg]||(rem[x]==rem[dg]&&x<dg)) dg=x;
         int h2=gd.dec(d);
         if(h2) g=dg;
         else { u64 tot=0; for(u32 x:cand) if(x!=dg) tot+=rem[x]; u64 v=d.get(tot),cum=0; g=cand[0];
           for(u32 x:cand) if(x!=dg){ if(cum+rem[x]>v){ g=x; d.consume(cum,rem[x]); break;} cum+=rem[x]; }
         }
       }
     }
     if(rem[g]<rl){fprintf(stderr,"bad g rem ai=%zu\n",ai);return 1;}
     rem[g]-=rl; sum-=rl;
     for(u32 j=0;j<rl;j++) out.push_back((u16)g);
   }
 }
 if(runk!=NR) fprintf(stderr,"warn unused runs %zu/%zu\n",runk,NR);
 auto kb=rd("/home/girivar029/Downloads/SLANG_ISOLATED_2026-11-24/_reset_archive_2026-12-06/side_groupid/known_groupseq.bin");
 size_t KN=kb.size()/2; const u16*KG=(const u16*)kb.data();
 size_t c=std::min(out.size(),KN); for(size_t i=0;i<c;i++) if(out[i]!=KG[i]) { if(diff<5)fprintf(stderr,"diff %zu got %u want %u\n",i,out[i],KG[i]); ++diff; }
 if(out.size()!=KN) diff+=1;
 printf("order_decode: occ=%zu runs=%zu diffs=%llu -> %s\n",out.size(),runk,(unsigned long long)diff,diff?"FAIL":"PASS");
 FILE*f=fopen(argv[8],"wb"); fwrite(out.data(),2,out.size(),f); fclose(f);
 return diff?3:0;
}
