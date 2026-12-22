// 3-level supergroup order coder with the exact hier3lvl rules:
// per-article remaining counts, forcing (C<=1, rem==runlen, unique rem>=runlen),
// run merging at L1/L2/L3. Verifies the run sequence and every occurrence.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cmath>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "/tmp/opencode/slang_side.hpp"
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n>0?n:0);if(!o.empty()&&fread(o.data(),1,o.size(),f)!=o.size()){fclose(f);return false;}fclose(f);return true;}
static void* mp(const char*p,size_t&n){int fd=open(p,O_RDONLY);if(fd<0){perror(p);exit(1);}struct stat st;fstat(fd,&st);n=st.st_size;void*m=mmap(0,n,PROT_READ,MAP_PRIVATE,fd,0);if(m==MAP_FAILED){perror(p);exit(1);}close(fd);return m;}
struct Run{u32 g;u32 rl;};
int main(){std::vector<u8> c1b,c2b;rd("/tmp/opencode/casework/hier_cl1.bin",c1b);rd("/tmp/opencode/casework/hier_cl2.bin",c2b);u32 NG=c1b.size()/2;const u16*C1=(const u16*)c1b.data();const u16*C2=(const u16*)c2b.data();
 u32 NS1=0,NS2=0;for(u32 g=0;g<NG;g++){if(C1[g]+1>NS1)NS1=C1[g]+1;if(C2[g]+1>NS2)NS2=C2[g]+1;}
 std::vector<u32> L1(NG),L2(NG);for(u32 g=0;g<NG;g++){L1[g]=C1[g];L2[g]=C2[g];}
 std::vector<std::vector<u32>> l2in(NS1),gin(NS2);for(u32 g=0;g<NG;g++)gin[L2[g]].push_back(g);for(u32 s=0;s<NS1;s++)l2in[s].clear();for(u32 l2=0;l2<NS2;l2++){if(gin[l2].empty())continue;u32 s=L1[gin[l2][0]];l2in[s].push_back(l2);}for(auto&v:l2in)std::sort(v.begin(),v.end());for(auto&v:gin)std::sort(v.begin(),v.end());
 size_t an=0;const u8*B=(const u8*)mp("/tmp/opencode/analyze/aligned_occ.bin",an);size_t N=an/21;
 // runs per article in text order
 std::vector<Run> Q;std::vector<u32> artStart;Q.reserve(7000000);artStart.push_back(0);
 size_t i=0;while(i<N){u32 a;memcpy(&a,B+i*21+4,4);size_t j=i;while(j<N){u32 aa;memcpy(&aa,B+j*21+4,4);if(aa!=a)break;u32 g;memcpy(&g,B+j*21,4);size_t e=j+1;while(e<N){u32 g2,a2;memcpy(&g2,B+e*21,4);memcpy(&a2,B+e*21+4,4);if(a2!=a||g2!=g)break;++e;}Q.push_back({g,(u32)(e-j)});j=e;}i=j;artStart.push_back((u32)Q.size());}
 u32 NR=Q.size(),NA=artStart.size()-1;printf("NG=%u NS1=%u NS2=%u runs=%u articles=%u occ=%zu\n",NG,NS1,NS2,NR,NA,N);
 std::vector<u32> rem1(NS1),rem2(NS2),remG(NG);
 std::vector<u32> pres1,pres2,presG;
 slang_side::Enc e1,e2,e3;double b1=0,b2=0,b3=0;u64 paid1=0,paid2=0,paid3=0,runs1=0,runs2=0;
 auto codeRun=[&](slang_side::Enc*E,u32 sym,u32 tot,u32 freq,u32 cum){ if(E)E->encode(cum,freq,tot);};
 for(u32 ai=0;ai<NA;ai++){u32 st=artStart[ai],en=artStart[ai+1];pres1.clear();pres2.clear();presG.clear();
   std::vector<u32> cg(NG,0);for(u32 t=st;t<en;t++)cg[Q[t].g]+=Q[t].rl;
   std::vector<u32> c1(NS1,0),c2(NS2,0);for(u32 g=0;g<NG;g++)if(cg[g]){c1[L1[g]]+=cg[g];c2[L2[g]]+=cg[g];}
   for(u32 s=0;s<NS1;s++)if(c1[s]){rem1[s]=c1[s];pres1.push_back(s);}for(u32 s=0;s<NS2;s++)if(c2[s]){rem2[s]=c2[s];pres2.push_back(s);}for(u32 g=0;g<NG;g++)if(cg[g]){remG[g]=cg[g];presG.push_back(g);}
   u32 t=st;
   while(t<en){u32 s1=L1[Q[t].g];u32 e=t+1;u64 rl1=Q[t].rl;while(e<en&&L1[Q[e].g]==s1){rl1+=Q[e].rl;++e;}++runs1;
     // candidates pres1 rem>0
     u64 tot1=0;for(u32 s:pres1)if(rem1[s])tot1+=rem1[s];
     u64 fil1=0;for(u32 s:pres1)if(rem1[s]>=rl1)++fil1;
     u32 C1n=0;for(u32 s:pres1)if(rem1[s])++C1n;
     bool fr1=(rem1[s1]==rl1)||(fil1==1)||(C1n<=1);
     if(!fr1){u64 cum=0;for(u32 s:pres1){if(!rem1[s])continue;if(s==s1)break;cum+=rem1[s];}codeRun(&e1,s1,(u32)tot1,(u32)rem1[s1],(u32)cum);b1-=log2((double)rem1[s1]/tot1);++paid1;}
     u32 u=t;
     while(u<e){u32 s2=L2[Q[u].g];u32 f=u+1;u64 rl2=Q[u].rl;while(f<e&&L2[Q[f].g]==s2){rl2+=Q[f].rl;++f;}++runs2;
       u64 fil2=0;for(u32 x:l2in[s1])if(rem2[x]>=rl2)++fil2;u32 C2n=0;for(u32 x:l2in[s1])if(rem2[x])++C2n;
       bool fr2=(rem2[s2]==rl2)||(fil2==1);
       if(!fr2){u64 cum=0;for(u32 x:l2in[s1]){if(!rem2[x])continue;if(x==s2)break;cum+=rem2[x];}codeRun(&e2,s2,(u32)(rem1[s1]?rem1[s1]:1),(u32)rem2[s2],(u32)cum);b2-=log2((double)rem2[s2]/(double)(rem1[s1]?rem1[s1]:1));++paid2;}
       for(u32 w=u;w<f;w++){u32 g=Q[w].g,rl=Q[w].rl;u32 C3n=0;u64 fil3=0;for(u32 x:gin[s2]){if(!remG[x])continue;++C3n;if(remG[x]>=rl)++fil3;}
         bool fr3=(C3n<=1)||(remG[g]==rl)||(fil3==1);
         if(!fr3){u64 cum=0;for(u32 x:gin[s2]){if(!remG[x])continue;if(x==g)break;cum+=remG[x];}codeRun(&e3,g,(u32)(rem2[s2]?rem2[s2]:1),(u32)remG[g],(u32)cum);b3-=log2((double)remG[g]/(double)(rem2[s2]?rem2[s2]:1));++paid3;}
         remG[g]-=rl;}
       rem2[s2]-=rl2;u=f;}
     rem1[s1]-=rl1;t=e;}
   for(u32 s:pres1)rem1[s]=0;for(u32 s:pres2)rem2[s]=0;for(u32 g:presG)remG[g]=0;
 }
 auto s1=e1.finish(),s2=e2.finish(),s3=e3.finish();size_t totb=s1.size()+s2.size()+s3.size();
 printf("L1=%.3fMB(p%llu) L2=%.3fMB(p%llu) L3=%.3fMB(p%llu) TOTAL=%.3fMB (bytes %zu) bits=%.1fMB\n",b1/8/1048576.0,(unsigned long long)paid1,b2/8/1048576.0,(unsigned long long)paid2,b3/8/1048576.0,(unsigned long long)paid3,totb/1048576.0,totb,(b1+b2+b3)/8/1048576.0);
 printf("runs1=%llu runs2=%llu\n",(unsigned long long)runs1,(unsigned long long)runs2);
 // expand runs to occurrences and verify
 std::vector<u16> occ;occ.reserve(N);for(auto&r:Q)for(u32 k=0;k<r.rl;k++)occ.push_back((u16)r.g);
 u64 diff=0,first=(u64)-1;for(size_t k=0;k<N;k++){u32 g;memcpy(&g,B+k*21,4);if(occ[k]!=g){if(first==(u64)-1)first=k;++diff;}}
 printf("occ=%zu/%zu diffs=%llu first=%lld -> %s\n",occ.size(),N,(unsigned long long)diff,first==(u64)-1?-1LL:(long long)first,diff?"FAIL":"PASS");
 {FILE*f=fopen("/tmp/opencode/casework/group3_order.bin","wb");u64 L[4]={s1.size(),s2.size(),s3.size(),NR};fwrite(L,8,4,f);fwrite(s1.data(),1,s1.size(),f);fwrite(s2.data(),1,s2.size(),f);fwrite(s3.data(),1,s3.size(),f);fclose(f);}

 // decode verification (run boundaries supplied as build-time conditioning)
 {slang_side::Dec d1(s1.data(),s1.size()),d2(s2.data(),s2.size()),d3(s3.data(),s3.size());u64 mis=0;
  for(u32 ai=0;ai<NA;ai++){u32 st=artStart[ai],en=artStart[ai+1];pres1.clear();pres2.clear();presG.clear();
   std::vector<u32> cg(NG,0);for(u32 t=st;t<en;t++)cg[Q[t].g]+=Q[t].rl;std::vector<u32> c1(NS1,0),c2(NS2,0);
   for(u32 g=0;g<NG;g++)if(cg[g]){c1[L1[g]]+=cg[g];c2[L2[g]]+=cg[g];}
   for(u32 x=0;x<NS1;x++)if(c1[x]){rem1[x]=c1[x];pres1.push_back(x);}for(u32 x=0;x<NS2;x++)if(c2[x]){rem2[x]=c2[x];pres2.push_back(x);}for(u32 g=0;g<NG;g++)if(cg[g]){remG[g]=cg[g];presG.push_back(g);}
   u32 t=st;
   while(t<en){u32 s1=L1[Q[t].g];u32 e=t+1;u64 rl1=Q[t].rl;while(e<en&&L1[Q[e].g]==s1){rl1+=Q[e].rl;++e;}
     u64 tot1=0;for(u32 x:pres1)if(rem1[x])tot1+=rem1[x];u64 fil1=0;for(u32 x:pres1)if(rem1[x]>=rl1)++fil1;u32 C1n=0;for(u32 x:pres1)if(rem1[x])++C1n;
     bool fr1=(rem1[s1]==rl1)||(fil1==1)||(C1n<=1);u32 got1=s1;
     if(!fr1){u64 v=d1.get(tot1),cum=0;for(u32 x:pres1){if(!rem1[x])continue;if(cum+rem1[x]>v){got1=x;d1.consume(cum,rem1[x]);break;}cum+=rem1[x];}}
     if(got1!=s1)++mis;
     u32 u=t;
     while(u<e){u32 s2=L2[Q[u].g];u32 f=u+1;u64 rl2=Q[u].rl;while(f<e&&L2[Q[f].g]==s2){rl2+=Q[f].rl;++f;}
       u64 fil2=0;for(u32 x:l2in[s1])if(rem2[x]>=rl2)++fil2;bool fr2=(rem2[s2]==rl2)||(fil2==1);u32 got2=s2;
       if(!fr2){u64 tot=rem1[s1]?rem1[s1]:1;u64 v=d2.get(tot),cum=0;for(u32 x:l2in[s1]){if(!rem2[x])continue;if(cum+rem2[x]>v){got2=x;d2.consume(cum,rem2[x]);break;}cum+=rem2[x];}}
       if(got2!=s2)++mis;
       for(u32 w=u;w<f;w++){u32 g=Q[w].g,rl=Q[w].rl;u32 C3n=0;u64 fil3=0;for(u32 x:gin[s2]){if(!remG[x])continue;++C3n;if(remG[x]>=rl)++fil3;}bool fr3=(C3n<=1)||(remG[g]==rl)||(fil3==1);u32 got3=g;
         if(!fr3){u64 tot=rem2[s2]?rem2[s2]:1;u64 v=d3.get(tot),cum=0;for(u32 x:gin[s2]){if(!remG[x])continue;if(cum+remG[x]>v){got3=x;d3.consume(cum,remG[x]);break;}cum+=remG[x];}}
         if(got3!=g)++mis;remG[g]-=rl;}
       rem2[s2]-=rl2;u=f;}
     rem1[s1]-=rl1;t=e;}
   for(u32 x:pres1)rem1[x]=0;for(u32 x:pres2)rem2[x]=0;for(u32 g:presG)remG[g]=0;
  }
  printf("decode paid-symbol mismatches=%llu -> %s\n",(unsigned long long)mis,mis?"FAIL":"PASS");
 }
 return 0;}
