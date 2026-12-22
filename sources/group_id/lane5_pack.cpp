// Working 5-layer local-id codec: group presence/counts + L1..L4 local ids + group + runlen.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "/tmp/opencode/slang_side.hpp"
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
static void* mp(const char*p,size_t&n){int fd=open(p,O_RDONLY);if(fd<0){perror(p);exit(1);}struct stat st;fstat(fd,&st);n=st.st_size;void*m=mmap(0,n,PROT_READ,MAP_PRIVATE,fd,0);if(m==MAP_FAILED){perror(p);exit(1);}close(fd);return m;}
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f)return false;fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);size_t r=fread(o.data(),1,n,f);(void)r;fclose(f);return true;}
static int bitlen(u64 g){int b=0;while(g){++b;g>>=1;}return b;}
struct Bin{u64 f[2]={1,1},tot=2;void add(int s){f[s]+=32;tot+=32;if(tot>(1u<<16)){for(int i=0;i<2;i++){f[i]=(f[i]+1)>>1;if(!f[i])f[i]=1;}tot=f[0]+f[1];}}int dec(slang_side::Dec&d){u64 v=d.get(tot);int s=(v>=f[0]);d.consume(s?f[0]:0,f[s]);add(s);return s;}};
struct NF{std::vector<u64> f;u64 tot;explicit NF(size_t n):f(n,1),tot(n){}void add(int s){f[s]+=32;tot+=32;if(tot>(1u<<20)){tot=0;for(auto&v:f){v=(v+1)>>1;if(!v)v=1;tot+=v;}}}int dec(slang_side::Dec&d){u64 v=d.get(tot);u64 c=0;int s=0;for(;s<(int)f.size();s++){if(c+f[s]>v)break;c+=f[s];}d.consume(c,f[s]);add(s);return s;}};
int main(){
 std::vector<u8> cb;rd("hier_cl625.bin",cb);u32 NG=cb.size()/2;const u16*C=(const u16*)cb.data();
 std::vector<u32> roots(NG);for(u32 g=0;g<NG;g++)roots[g]=C[g];std::vector<u32> rs=roots;std::sort(rs.begin(),rs.end());rs.erase(std::unique(rs.begin(),rs.end()),rs.end());u32 NS=rs.size();std::vector<u32> par(NG);for(u32 g=0;g<NG;g++)par[g]=(u32)(std::lower_bound(rs.begin(),rs.end(),roots[g])-rs.begin());
 u32 W=(NS+4)/5;std::vector<u32> n1(NG);for(u32 g=0;g<NG;g++)n1[g]=par[g]/W;
 size_t an=0;const u8*B=(const u8*)mp("/tmp/opencode/analyze/aligned_occ.bin",an);size_t N=an/21;
 std::vector<u32> QG,QR;std::vector<u32> artStart;artStart.push_back(0);
 size_t i=0;while(i<N){u32 a;memcpy(&a,B+i*21+4,4);size_t j=i;while(j<N){u32 aa;memcpy(&aa,B+j*21+4,4);if(aa!=a)break;u32 g;memcpy(&g,B+j*21,4);size_t e=j+1;while(e<N){u32 g2,a2;memcpy(&g2,B+e*21,4);memcpy(&a2,B+e*21+4,4);if(a2!=a||g2!=g)break;++e;}QG.push_back(g);QR.push_back((u32)(e-j));j=e;}i=j;artStart.push_back((u32)QG.size());}
 u32 T=QG.size();std::vector<u64> freq(NG,0);for(u32 g:QG)freq[g]++;
 std::vector<u32> n2(NG),n3(NG),n4(NG);u32 c2=0,c3=0,c4=0;
 std::vector<u32> groupsOfL1[5];for(u32 g=0;g<NG;g++)groupsOfL1[n1[g]].push_back(g);
 std::vector<u32> children2[5];
 for(u32 a=0;a<5;a++){auto&v=groupsOfL1[a];std::sort(v.begin(),v.end(),[&](u32 x,u32 y){return freq[x]>freq[y]||(freq[x]==freq[y]&&x<y);});u32 k=(u32)v.size();u32 parts=std::min<u32>(5,k?k:1);for(u32 p=0;p<parts;p++){u32 s=(u32)((u64)k*p/parts),e=(u32)((u64)k*(p+1)/parts);for(u32 j=s;j<e;j++)n2[v[j]]=c2;children2[a].push_back(c2);++c2;}}
 std::vector<std::vector<u32>> groupsOfL2(c2);for(u32 g=0;g<NG;g++)groupsOfL2[n2[g]].push_back(g);
 std::vector<u32> children3[c2];
 for(u32 a=0;a<c2;a++){auto&v=groupsOfL2[a];std::sort(v.begin(),v.end(),[&](u32 x,u32 y){return freq[x]>freq[y]||(freq[x]==freq[y]&&x<y);});u32 k=(u32)v.size();u32 parts=std::min<u32>(5,k?k:1);for(u32 p=0;p<parts;p++){u32 s=(u32)((u64)k*p/parts),e=(u32)((u64)k*(p+1)/parts);for(u32 j=s;j<e;j++)n3[v[j]]=c3;children3[a].push_back(c3);++c3;}}
 std::vector<std::vector<u32>> groupsOfL3(c3);for(u32 g=0;g<NG;g++)groupsOfL3[n3[g]].push_back(g);
 std::vector<u32> children4[c3];std::vector<std::vector<u32>> groupsOfL4;
 for(u32 a=0;a<c3;a++){auto&v=groupsOfL3[a];std::sort(v.begin(),v.end(),[&](u32 x,u32 y){return freq[x]>freq[y]||(freq[x]==freq[y]&&x<y);});u32 k=(u32)v.size();u32 parts=std::min<u32>(5,k?k:1);for(u32 p=0;p<parts;p++){u32 s=(u32)((u64)k*p/parts),e=(u32)((u64)k*(p+1)/parts);std::vector<u32> grp;for(u32 j=s;j<e;j++){n4[v[j]]=c4;grp.push_back(v[j]);}children4[a].push_back(c4);groupsOfL4.push_back(grp);++c4;}}
 for(auto& v : groupsOfL4) std::sort(v.begin(), v.end());
 u32 NA=artStart.size()-1;printf("runs=%u NG=%u c2=%u c3=%u c4=%u articles=%u\n",T,NG,c2,c3,c4,NA);
 std::vector<Bin> Pg(NG);NF BL(40),RL(40);slang_side::Enc eP,eC,eO1,eO2,eO3,eO4,eOG,eR;
 std::vector<u32> cnt(NG),cnt1(5),cnt2(c2),cnt3(c3),cnt4(c4),present;
 std::vector<u32> remG(NG),rem1(5),rem2(c2),rem3(c3),rem4(c4);
 for(u32 ai=0;ai<NA;ai++){u32 st=artStart[ai],en=artStart[ai+1];present.clear();
  for(u32 t=st;t<en;t++){u32 g=QG[t];if(cnt[g]==0)present.push_back(g);cnt[g]+=QR[t];}
  std::sort(present.begin(),present.end());
  for(u32 g=0;g<NG;g++){int s=cnt[g]?1:0;u64 cum=s?Pg[g].f[0]:0;eP.encode(cum,Pg[g].f[s],Pg[g].tot);Pg[g].add(s);}
  for(u32 g:present){u64 v=cnt[g]-1;int bl=bitlen(v);u64 cum=0;for(int k=0;k<bl;k++)cum+=BL.f[k];eC.encode(cum,BL.f[bl],BL.tot);BL.add(bl);if(bl){for(int k=bl-1;k>=0;--k)eC.encode((v>>k)&1,1,2);}remG[g]=cnt[g];rem1[n1[g]]+=cnt[g];rem2[n2[g]]+=cnt[g];rem3[n3[g]]+=cnt[g];rem4[n4[g]]+=cnt[g];}
  for(u32 t=st;t<en;t++){u32 g=QG[t],rl=QR[t];
   {u64 v=rl-1;int bl=bitlen(v);u64 cum=0;for(int k=0;k<bl;k++)cum+=RL.f[k];eR.encode(cum,RL.f[bl],RL.tot);RL.add(bl);if(bl){for(int k=bl-1;k>=0;--k)eR.encode((v>>k)&1,1,2);}}
   // L1
   {u64 sum=0;for(u32 x=0;x<5;x++)if(rem1[x]>=rl)sum+=rem1[x];u64 cum=0;for(u32 x=0;x<n1[g];x++)if(rem1[x]>=rl)cum+=rem1[x];eO1.encode(cum,rem1[n1[g]],(u32)sum);rem1[n1[g]]-=rl;}
   // L2
   {u64 sum=0;for(u32 x:children2[n1[g]])if(rem2[x]>=rl)sum+=rem2[x];u64 cum=0;for(u32 x:children2[n1[g]]){if(x==n2[g])break;if(rem2[x]>=rl)cum+=rem2[x];}eO2.encode(cum,rem2[n2[g]],(u32)sum);rem2[n2[g]]-=rl;}
   // L3
   {u64 sum=0;for(u32 x:children3[n2[g]])if(rem3[x]>=rl)sum+=rem3[x];u64 cum=0;for(u32 x:children3[n2[g]]){if(x==n3[g])break;if(rem3[x]>=rl)cum+=rem3[x];}eO3.encode(cum,rem3[n3[g]],(u32)sum);rem3[n3[g]]-=rl;}
   // L4
   {u64 sum=0;for(u32 x:children4[n3[g]])if(rem4[x]>=rl)sum+=rem4[x];u64 cum=0;for(u32 x:children4[n3[g]]){if(x==n4[g])break;if(rem4[x]>=rl)cum+=rem4[x];}eO4.encode(cum,rem4[n4[g]],(u32)sum);rem4[n4[g]]-=rl;}
   // group
   {u64 sum=0;for(u32 x:groupsOfL4[n4[g]])if(remG[x]>=rl)sum+=remG[x];u64 cum=0;for(u32 x:groupsOfL4[n4[g]]){if(x==g)break;if(remG[x]>=rl)cum+=remG[x];}eOG.encode(cum,remG[g],(u32)sum);remG[g]-=rl;}
  }
  for(u32 g:present)cnt[g]=0;for(u32 x=0;x<5;x++)rem1[x]=0;for(u32 x=0;x<c2;x++)rem2[x]=0;for(u32 x=0;x<c3;x++)rem3[x]=0;for(u32 x=0;x<c4;x++)rem4[x]=0;for(u32 g:present)remG[g]=0;
 }
 auto p=eP.finish(),c=eC.finish(),o1=eO1.finish(),o2=eO2.finish(),o3=eO3.finish(),o4=eO4.finish(),og=eOG.finish(),r=eR.finish();
 size_t tb=p.size()+c.size()+o1.size()+o2.size()+o3.size()+o4.size()+og.size()+r.size();
 printf("enc presence=%zu counts=%zu L1=%zu L2=%zu L3=%zu L4=%zu G=%zu runlen=%zu TOTAL=%zu (%.3f MB)\n",p.size(),c.size(),o1.size(),o2.size(),o3.size(),o4.size(),og.size(),r.size(),tb,tb/1048576.0);
 { // self-contained lane container: header + hierarchy maps n2/n3/n4 + 8 streams
   FILE* lf=fopen("/tmp/opencode/casework/lane5_sc.bin","wb");
   if(lf){ u32 h[7]={0x4353354cu,NG,(u32)N,NA,c2,c3,c4};
     fwrite(h,4,7,lf);
     std::vector<u16> m1(NG),m2(NG),m3(NG),m4(NG); for(u32 g=0;g<NG;g++){m1[g]=(u16)n1[g];m2[g]=(u16)n2[g];m3[g]=(u16)n3[g];m4[g]=(u16)n4[g];}
     fwrite(m1.data(),2,NG,lf); fwrite(m2.data(),2,NG,lf); fwrite(m3.data(),2,NG,lf); fwrite(m4.data(),2,NG,lf);
     u64 L[8]={p.size(),c.size(),o1.size(),o2.size(),o3.size(),o4.size(),og.size(),r.size()};
     fwrite(L,8,8,lf);
     fwrite(p.data(),1,p.size(),lf);fwrite(c.data(),1,c.size(),lf);
     fwrite(o1.data(),1,o1.size(),lf);fwrite(o2.data(),1,o2.size(),lf);
     fwrite(o3.data(),1,o3.size(),lf);fwrite(o4.data(),1,o4.size(),lf);
     fwrite(og.data(),1,og.size(),lf);fwrite(r.data(),1,r.size(),lf);
     fclose(lf);
   }
 }
 // decode
 std::vector<Bin> Q(NG);NF DBL(40),DRL(40);slang_side::Dec dP(p.data(),p.size()),dC(c.data(),c.size()),dO1(o1.data(),o1.size()),dO2(o2.data(),o2.size()),dO3(o3.data(),o3.size()),dO4(o4.data(),o4.size()),dOG(og.data(),og.size()),dR(r.data(),r.size());
 std::vector<u32> pcnt(NG);std::vector<u16> out;out.reserve(N);u64 art=0;
 while(out.size()<N && art<NA){std::vector<u32> pres;
  for(u32 g=0;g<NG;g++)if(Q[g].dec(dP))pres.push_back(g);
  std::sort(pres.begin(),pres.end());
  for(u32 g:pres){int bl=DBL.dec(dC);u64 v=0;for(int k=0;k<bl;k++){u64 b=dC.get(2);dC.consume(b,1);v=(v<<1)|b;}pcnt[g]=(u32)(v+1);remG[g]=pcnt[g];rem1[n1[g]]+=pcnt[g];rem2[n2[g]]+=pcnt[g];rem3[n3[g]]+=pcnt[g];rem4[n4[g]]+=pcnt[g];}
  u64 total=0;for(u32 g:pres)total+=pcnt[g];
  while(total>0){int bl=DRL.dec(dR);u64 v=0;for(int k=0;k<bl;k++){u64 b=dR.get(2);dR.consume(b,1);v=(v<<1)|b;}u32 rl=(u32)(v+1);
   // L1
   u64 sum=0;for(u32 x=0;x<5;x++)if(rem1[x]>=rl)sum+=rem1[x];u64 val=dO1.get((u32)sum);u64 c0=0;u32 l1=0;for(u32 x=0;x<5;x++){if(rem1[x]<rl)continue;if(c0+rem1[x]>val){l1=x;dO1.consume(c0,rem1[x]);break;}c0+=rem1[x];}rem1[l1]-=rl;
   // L2
   sum=0;for(u32 x:children2[l1])if(rem2[x]>=rl)sum+=rem2[x];val=dO2.get((u32)sum);c0=0;u32 l2=0;for(u32 x:children2[l1]){if(rem2[x]<rl)continue;if(c0+rem2[x]>val){l2=x;dO2.consume(c0,rem2[x]);break;}c0+=rem2[x];}rem2[l2]-=rl;
   // L3
   sum=0;for(u32 x:children3[l2])if(rem3[x]>=rl)sum+=rem3[x];val=dO3.get((u32)sum);c0=0;u32 l3=0;for(u32 x:children3[l2]){if(rem3[x]<rl)continue;if(c0+rem3[x]>val){l3=x;dO3.consume(c0,rem3[x]);break;}c0+=rem3[x];}rem3[l3]-=rl;
   // L4
   sum=0;for(u32 x:children4[l3])if(rem4[x]>=rl)sum+=rem4[x];val=dO4.get((u32)sum);c0=0;u32 l4=0;for(u32 x:children4[l3]){if(rem4[x]<rl)continue;if(c0+rem4[x]>val){l4=x;dO4.consume(c0,rem4[x]);break;}c0+=rem4[x];}rem4[l4]-=rl;
   // group
   sum=0;for(u32 x:groupsOfL4[l4])if(remG[x]>=rl)sum+=remG[x];val=dOG.get((u32)sum);c0=0;u32 got=0xffffffffu;for(u32 x:groupsOfL4[l4]){if(remG[x]<rl)continue;if(c0+remG[x]>val){got=x;dOG.consume(c0,remG[x]);break;}c0+=remG[x];}
   if(got==0xffffffffu){printf("stuck\n");return 3;}
   for(u32 k=0;k<rl;k++)out.push_back((u16)got);remG[got]-=rl;total-=rl;
  }
  for(u32 x=0;x<5;x++)rem1[x]=0;for(u32 x=0;x<c2;x++)rem2[x]=0;for(u32 x=0;x<c3;x++)rem3[x]=0;for(u32 x=0;x<c4;x++)rem4[x]=0;for(u32 g:pres)remG[g]=0;
  ++art;
 }
 printf("decoded_occ=%zu expected=%zu\n",out.size(),N);
 u64 diff=0,first=(u64)-1;size_t cmp=std::min(out.size(),N);for(size_t k=0;k<cmp;k++){u32 g;memcpy(&g,B+k*21,4);if(out[k]!=g){if(first==(u64)-1)first=k;++diff;}}
 if(out.size()!=N)diff+=out.size()>N?out.size()-N:N-out.size();
 printf("occurrence diffs=%llu first=%lld -> %s\n",(unsigned long long)diff,first==(u64)-1?-1LL:(long long)first,diff?"FAIL":"PASS");
 return diff?4:0;}
