// Standalone artO-free group-sequence codec: presence + counts + order coded from
// the sequence itself. Decodes every aligned occurrence.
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
static int bitlen(u64 g){int b=0;while(g){++b;g>>=1;}return b;}
struct Bin{uint64_t f[2]={1,1};uint64_t tot=2;inline void add(int s){f[s]+=32;tot+=32;if(tot>(1u<<16)){for(int i=0;i<2;i++){f[i]=(f[i]+1)>>1;if(!f[i])f[i]=1;}tot=f[0]+f[1];}}inline int dec(slang_side::Dec&d){u64 v=d.get(tot);int s=(v>=f[0]);d.consume(s?f[0]:0,f[s]);add(s);return s;}};
struct NF{std::vector<u64> f;u64 tot;explicit NF(size_t n):f(n,1),tot(n){}inline void add(int s){f[s]+=32;tot+=32;if(tot>(1u<<20)){tot=0;for(auto&v:f){v=(v+1)>>1;if(!v)v=1;tot+=v;}}}inline int dec(slang_side::Dec&d){u64 v=d.get(tot);u64 c=0;int s=0;for(;s<(int)f.size();s++){if(c+f[s]>v)break;c+=f[s];}d.consume(c,f[s]);add(s);return s;}};
int main(){
 size_t an=0;const u8*B=(const u8*)mp("/tmp/opencode/analyze/aligned_occ.bin",an);size_t N=an/21;
 u32 maxg=0;for(size_t i=0;i<N;i++){u32 g;memcpy(&g,B+i*21,4);if(g>maxg)maxg=g;}u32 NG=maxg+1;
 std::vector<Bin> Pg(NG);std::vector<u32> cnt(NG,0);NF BL(33);
 slang_side::Enc eP,eC,eO;size_t i=0;u64 occ=0,cells=0,nart=0;std::vector<u32> present,rem;
 while(i<N){u32 a;memcpy(&a,B+i*21+4,4);size_t j=i;present.clear();
   while(j<N){u32 aa;memcpy(&aa,B+j*21+4,4);if(aa!=a)break;u32 g;memcpy(&g,B+j*21,4);if(cnt[g]==0)present.push_back(g);cnt[g]++;++j;}
   std::sort(present.begin(),present.end());
   for(u32 g=0;g<NG;g++){int s=cnt[g]?1:0;Bin&P=Pg[g];u64 cum=s?P.f[0]:0;eP.encode(cum,P.f[s],P.tot);P.add(s);}
   for(u32 g:present){u64 v=cnt[g]-1;int bl=bitlen(v);u64 cum=0;for(int k=0;k<bl;k++)cum+=BL.f[k];eC.encode(cum,BL.f[bl],BL.tot);BL.add(bl);if(bl){for(int k=bl-1;k>=0;--k)eC.encode((v>>k)&1,1,2);}++cells;}
   rem.resize(NG);for(u32 g:present)rem[g]=cnt[g];u64 tot=j-i;
   for(size_t t=i;t<j;t++){u32 g;memcpy(&g,B+t*21,4);u64 cum=0;for(u32 gg:present){if(gg==g)break;cum+=rem[gg];}eO.encode(cum,rem[g],tot);rem[g]--;tot--;++occ;}
   for(u32 g:present)cnt[g]=0;i=j;++nart;
 }
 auto p=eP.finish(),c=eC.finish(),o=eO.finish();size_t totb=p.size()+c.size()+o.size();
 printf("enc: articles=%llu occ=%llu cells=%llu presence=%zu counts=%zu order=%zu TOTAL=%zu (%.3f MB)\n",(unsigned long long)nart,(unsigned long long)occ,(unsigned long long)cells,p.size(),c.size(),o.size(),totb,totb/1048576.0);
 {FILE*f=fopen("/tmp/opencode/casework/group_full_standalone.bin","wb");u64 L[4]={p.size(),c.size(),o.size(),nart};fwrite(L,8,4,f);fwrite(p.data(),1,p.size(),f);fwrite(c.data(),1,c.size(),f);fwrite(o.data(),1,o.size(),f);fclose(f);}
 // decode
 std::vector<Bin> Q(NG);NF DL(33);slang_side::Dec dP(p.data(),p.size()),dC(c.data(),c.size()),dO(o.data(),o.size());
 std::vector<u16> out;out.reserve(N);std::vector<u32> pcnt(NG,0),prem(NG,0);
 u64 art=0;
 while(out.size()<N && art<nart){std::vector<u32> pres;
   for(u32 g=0;g<NG;g++){if(Q[g].dec(dP))pres.push_back(g);}
   std::sort(pres.begin(),pres.end());u64 sumc=0;
   for(u32 g:pres){int bl=DL.dec(dC);u64 v=0;for(int k=0;k<bl;k++){u64 b=dC.get(2);dC.consume(b,1);v=(v<<1)|b;}u32 c0=(u32)(v+1);pcnt[g]=c0;sumc+=c0;}
   for(u32 g:pres)prem[g]=pcnt[g];u64 tot=sumc;
   for(u64 t=0;t<sumc;t++){u64 v=dO.get(tot);u64 c0=0;u32 got=0xffffffffu;for(u32 g:pres){if(!prem[g])continue;if(c0+prem[g]>v){got=g;dO.consume(c0,prem[g]);break;}c0+=prem[g];}if(got==0xffffffffu){printf("decode stuck art=%llu t=%llu\n",(unsigned long long)art,(unsigned long long)t);return 3;}out.push_back((u16)got);prem[got]--;tot--;}
   ++art;
 }
 {FILE*f=fopen("/tmp/opencode/casework/decoded_occ.bin","wb");fwrite(out.data(),2,out.size(),f);fclose(f);}
 printf("decoded_occ=%zu expected=%zu\n",out.size(),N);
 u64 diff=0,first=(u64)-1;size_t cmp=std::min(out.size(),N);for(size_t k=0;k<cmp;k++){u32 g;memcpy(&g,B+k*21,4);if(out[k]!=g){if(first==(u64)-1)first=k;++diff;}}
 if(out.size()!=N)diff+=out.size()>N?out.size()-N:N-out.size();
 printf("occurrence diffs=%llu first=%lld -> %s\n",(unsigned long long)diff,first==(u64)-1?-1LL:(long long)first,(diff==0)?"OCCURRENCE EXPAND PASS":"OCCURRENCE EXPAND FAIL");
 return diff?4:0;}
