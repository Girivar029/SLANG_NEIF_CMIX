// Standalone decoder for the self-contained 5-layer lane container (L5SC).
// Input: lane5_sc.bin (header + n1..n4 maps + 8 streams).
// Output: group sequence, one u16 per selected occurrence (N records).
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>
#include <string>
#include "/tmp/opencode/slang_side.hpp"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
static bool rd(const char* p, std::vector<u8>& o){FILE* f=fopen(p,"rb"); if(!f){perror(p);return false;} fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET); o.resize(n>0?n:0); if(!o.empty()&&fread(o.data(),1,o.size(),f)!=o.size()){fclose(f);return false;} fclose(f); return true;}
struct Bin{u64 f[2]={1,1},tot=2;void add(int s){f[s]+=32;tot+=32;if(tot>(1u<<16)){for(int i=0;i<2;i++){f[i]=(f[i]+1)>>1;if(!f[i])f[i]=1;}tot=f[0]+f[1];}}int dec(slang_side::Dec&d){u64 v=d.get(tot);int s=(v>=f[0]);d.consume(s?f[0]:0,f[s]);add(s);return s;}};
struct NF{std::vector<u64> f;u64 tot;explicit NF(size_t n):f(n,1),tot(n){}void add(int s){f[s]+=32;tot+=32;if(tot>(1u<<20)){tot=0;for(auto&v:f){v=(v+1)>>1;if(!v)v=1;tot+=v;}}}int dec(slang_side::Dec&d){u64 v=d.get(tot);u64 c=0;int s=0;for(;s<(int)f.size();s++){if(c+f[s]>v)break;c+=f[s];}d.consume(c,f[s]);add(s);return s;}};
int main(int argc,char**argv){
 const char* inp = argc>1?argv[1]:"/tmp/opencode/casework/lane5_sc.bin";
 const char* outp= argc>2?argv[2]:"known_groupseq.bin";
 const char* refp= argc>3?argv[3]:"/tmp/opencode/analyze/aligned_occ.bin";
 std::vector<u8> b; if(!rd(inp,b)) return 1;
 if(b.size()<28 || memcmp(b.data(),"L5SC",4)!=0){fprintf(stderr,"bad container\n");return 1;}
 u32 h[7]; memcpy(h,b.data(),28);
 u32 NG=h[1], N=h[2], NA=h[3], c2=h[4], c3=h[5], c4=h[6];
 size_t off=28;
 auto getmap=[&](std::vector<u32>& m){m.resize(NG); for(u32 g=0;g<NG;g++){u16 v;memcpy(&v,b.data()+off,2);off+=2;m[g]=v;}};
 std::vector<u32> n1,n2,n3,n4; getmap(n1);getmap(n2);getmap(n3);getmap(n4);
 u64 L[8]; memcpy(L,b.data()+off,64); off+=64;
 const u8* P=b.data()+off; u64 q=0;
 const u8* sP=P; q+=L[0]; const u8* sC=P+q; q+=L[1];
 const u8* sO1=P+q; q+=L[2]; const u8* sO2=P+q; q+=L[3];
 const u8* sO3=P+q; q+=L[4]; const u8* sO4=P+q; q+=L[5];
 const u8* sOG=P+q; q+=L[6]; const u8* sR=P+q; q+=L[7];
 printf("header NG=%u N=%u NA=%u c2=%u c3=%u c4=%u streams=[%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu] off=%zu file=%zu\n",
   NG,N,NA,c2,c3,c4,(unsigned long long)L[0],(unsigned long long)L[1],(unsigned long long)L[2],(unsigned long long)L[3],
   (unsigned long long)L[4],(unsigned long long)L[5],(unsigned long long)L[6],(unsigned long long)L[7],off,b.size());
 if(off+q>b.size()){fprintf(stderr,"truncated container\n");return 1;}
 // rebuild children lists (sorted unique child ids = increasing id order)
 std::vector<std::vector<u32>> children2(5),children3(c2),children4(c3),groupsOfL4(c4);
 for(u32 g=0;g<NG;g++) children2[n1[g]].push_back(n2[g]);
 for(auto&v:children2){std::sort(v.begin(),v.end());v.erase(std::unique(v.begin(),v.end()),v.end());}
 for(u32 g=0;g<NG;g++) children3[n2[g]].push_back(n3[g]);
 for(auto&v:children3){std::sort(v.begin(),v.end());v.erase(std::unique(v.begin(),v.end()),v.end());}
 for(u32 g=0;g<NG;g++) children4[n3[g]].push_back(n4[g]);
 for(auto&v:children4){std::sort(v.begin(),v.end());v.erase(std::unique(v.begin(),v.end()),v.end());}
 for(u32 g=0;g<NG;g++) groupsOfL4[n4[g]].push_back(g);
 for(auto&v:groupsOfL4) std::sort(v.begin(),v.end());

 std::vector<Bin> Q(NG); NF DBL(40),DRL(40);
 slang_side::Dec dP(sP,L[0]),dC(sC,L[1]),dO1(sO1,L[2]),dO2(sO2,L[3]),dO3(sO3,L[4]),dO4(sO4,L[5]),dOG(sOG,L[6]),dR(sR,L[7]);
 std::vector<u32> pcnt(NG),remG(NG),rem1(5),rem2(c2),rem3(c3),rem4(c4);
 std::vector<u16> out; out.reserve(N);
 u64 art=0;
 while(out.size()<N){
   std::vector<u32> pres;
   for(u32 g=0;g<NG;g++) if(Q[g].dec(dP)) pres.push_back(g);
   if(pres.empty() && out.size()<N){fprintf(stderr,"empty article at %zu\n",out.size());return 1;}
   for(u32 g:pres){
     int bl=DBL.dec(dC); u64 v=0; for(int k=0;k<bl;k++){u64 bit=dC.get(2);dC.consume(bit,1);v=(v<<1)|bit;}
     pcnt[g]=(u32)(v+1); remG[g]=pcnt[g]; rem1[n1[g]]+=pcnt[g]; rem2[n2[g]]+=pcnt[g]; rem3[n3[g]]+=pcnt[g]; rem4[n4[g]]+=pcnt[g];
   }
   u64 total=0; for(u32 g:pres) total+=pcnt[g];
   while(total>0){
     int bl=DRL.dec(dR); u64 v=0; for(int k=0;k<bl;k++){u64 bit=dR.get(2);dR.consume(bit,1);v=(v<<1)|bit;}
     u32 rl=(u32)(v+1);
     u64 sum=0; for(u32 x=0;x<5;x++) if(rem1[x]>=rl) sum+=rem1[x];
     u64 val=dO1.get((u32)sum); u64 cc=0; u32 l1=0;
     for(u32 x=0;x<5;x++){ if(rem1[x]<rl)continue; if(cc+rem1[x]>val){l1=x;dO1.consume(cc,rem1[x]);break;} cc+=rem1[x]; }
     rem1[l1]-=rl;
     sum=0; for(u32 x:children2[l1]) if(rem2[x]>=rl) sum+=rem2[x];
     val=dO2.get((u32)sum); cc=0; u32 l2=0;
     for(u32 x:children2[l1]){ if(rem2[x]<rl)continue; if(cc+rem2[x]>val){l2=x;dO2.consume(cc,rem2[x]);break;} cc+=rem2[x]; }
     rem2[l2]-=rl;
     sum=0; for(u32 x:children3[l2]) if(rem3[x]>=rl) sum+=rem3[x];
     val=dO3.get((u32)sum); cc=0; u32 l3=0;
     for(u32 x:children3[l2]){ if(rem3[x]<rl)continue; if(cc+rem3[x]>val){l3=x;dO3.consume(cc,rem3[x]);break;} cc+=rem3[x]; }
     rem3[l3]-=rl;
     sum=0; for(u32 x:children4[l3]) if(rem4[x]>=rl) sum+=rem4[x];
     val=dO4.get((u32)sum); cc=0; u32 l4=0;
     for(u32 x:children4[l3]){ if(rem4[x]<rl)continue; if(cc+rem4[x]>val){l4=x;dO4.consume(cc,rem4[x]);break;} cc+=rem4[x]; }
     rem4[l4]-=rl;
     sum=0; for(u32 x:groupsOfL4[l4]) if(remG[x]>=rl) sum+=remG[x];
     val=dOG.get((u32)sum); cc=0; u32 got=0xffffffffu;
     for(u32 x:groupsOfL4[l4]){ if(remG[x]<rl)continue; if(cc+remG[x]>val){got=x;dOG.consume(cc,remG[x]);break;} cc+=remG[x]; }
     if(got==0xffffffffu){fprintf(stderr,"stuck at %zu\n",out.size());return 1;}
     for(u32 k=0;k<rl;k++) out.push_back((u16)got);
     remG[got]-=rl; total-=rl;
   }
   for(u32 g:pres) pcnt[g]=0;
   for(u32 x=0;x<5;x++) rem1[x]=0;
   for(u32 x=0;x<c2;x++) rem2[x]=0;
   for(u32 x=0;x<c3;x++) rem3[x]=0;
   for(u32 x=0;x<c4;x++) rem4[x]=0;
   for(u32 g:pres) remG[g]=0;
   ++art;
 }
 printf("decoded records=%zu expected=%u articles=%llu\n",out.size(),N,(unsigned long long)art);
 if(argc>4){ std::vector<u8> db; if(rd(argv[4],db)&&db.size()>=4){ u32 nd; memcpy(&nd,db.data(),4); std::vector<u32> pos(nd); if(db.size()>=4+4ull*nd) memcpy(pos.data(),db.data()+4,4ull*nd); std::sort(pos.begin(),pos.end()); std::vector<u16> bb; bb.reserve(out.size()); size_t pi=0; for(size_t i=0;i<out.size();i++){ if(pi<pos.size()&&pos[pi]==i){++pi;continue;} bb.push_back(out[i]); } printf("dropped %u -> records=%zu\n",nd,bb.size()); out.swap(bb);} }
 FILE* of=fopen(outp,"wb"); if(of){fwrite(out.data(),2,out.size(),of);fclose(of);}
 if(refp){ std::vector<u8> rb; if(rd(refp,rb)){ size_t RN=rb.size()/21; u64 diff=0; size_t first=(size_t)-1; size_t c=std::min(RN,out.size());
     for(size_t i=0;i<c;i++){u32 g;memcpy(&g,rb.data()+i*21,4);if(out[i]!=g){if(first==(size_t)-1)first=i;++diff;}}
     if(out.size()!=RN) diff += out.size()>RN?out.size()-RN:RN-out.size();
     printf("ref records=%zu diffs=%llu first=%lld -> %s\n",RN,(unsigned long long)diff,first==(size_t)-1?-1LL:(long long)first,(diff==0)?"SEQ PASS":"SEQ FAIL");
   } }
 return 0;
}
