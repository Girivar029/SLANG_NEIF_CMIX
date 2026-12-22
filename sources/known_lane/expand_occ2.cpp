#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <cstdlib>
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);size_t r=fread(o.data(),1,n,f);fclose(f);return r==(size_t)n;}
static void* mp(const char*p,size_t&n){int fd=open(p,O_RDONLY);if(fd<0){perror(p);exit(1);}struct stat st;fstat(fd,&st);n=st.st_size;void*m=mmap(0,n,PROT_READ,MAP_PRIVATE,fd,0);if(m==MAP_FAILED){perror(p);exit(1);}close(fd);return m;}
static bool rv(const std::vector<u8>&b,size_t&p,u64&v){v=0;int s=0;while(p<b.size()){u8 c=b[p++];v|=(u64)(c&0x7f)<<s;if(!(c&0x80))return true;s+=7;}return false;}
static void pv(std::vector<u8>&o,u64 v){while(v>=128){o.push_back((u8)((v&0x7f)|0x80));v>>=7;}o.push_back((u8)v);}
int main(){
 std::vector<u8> gs,gr,rl;rd("/tmp/opencode/casework/known_groupseq.bin",gs);rd("/tmp/opencode/casework/group_rep.bin",gr);rd("/tmp/opencode/casework/known_runlen.bin",rl);
 size_t an=0;const u8*AL=(const u8*)mp("/tmp/opencode/analyze/aligned_occ.bin",an);size_t NA=an/21;
 u32 NG=gr.size()/4;const u32*GR=(const u32*)gr.data();u32 NS=gs.size()/2;const u16*GS=(const u16*)gs.data();
 std::vector<u32> eg;eg.reserve(NA);size_t p=0;for(u32 k=0;k<NS;k++){u64 r;rv(rl,p,r);if(!r)r=1;for(u64 t=0;t<r;t++)eg.push_back(GS[k]);}
 if(eg.size()!=NA){printf("size mismatch %zu %zu\n",eg.size(),NA);return 1;}
 // build exceptions
 std::vector<u8> exc;std::vector<std::pair<u32,u32>> ex;for(size_t i=0;i<NA;i++){u32 g;memcpy(&g,AL+i*21,4);if(eg[i]!=g)ex.push_back({(u32)i,g});}
 pv(exc,ex.size());u32 prev=0;for(auto&e:ex){pv(exc,e.first-prev);prev=e.first;pv(exc,e.second);}	
 FILE*f=fopen("/tmp/opencode/casework/occ_exc.bin","wb");fwrite(exc.data(),1,exc.size(),f);fclose(f);
 // apply and verify
 size_t ep=0;u64 cnt;rv(exc,ep,cnt);u64 idx=0;for(u64 j=0;j<cnt;j++){u64 d,g;rv(exc,ep,d);idx+=d;rv(exc,ep,g);eg[idx]=(u32)g;}
 u64 diffg=0,diffr=0;u64 firstg=(u64)-1,firstr=(u64)-1;for(size_t i=0;i<NA;i++){const u8*q=AL+i*21;u32 g;memcpy(&g,q,4);if(eg[i]!=g){if(firstg==(u64)-1)firstg=i;++diffg;}u32 rep=(g<NG)?GR[g]:0xffffffffu;u32 erep=(eg[i]<NG)?GR[eg[i]]:0xffffffffu;if(erep!=rep){if(firstr==(u64)-1)firstr=i;++diffr;}}
 printf("occ_exceptions=%zu bytes=%zu ; group diffs=%llu first=%lld ; rep diffs=%llu first=%lld -> %s\n",ex.size(),exc.size(),(unsigned long long)diffg,firstg==(u64)-1?-1LL:(long long)firstg,(unsigned long long)diffr,firstr==(u64)-1?-1LL:(long long)firstr,(diffg==0&&diffr==0)?"OCC EXPAND PASS":"OCC EXPAND FAIL");
 return (diffg==0&&diffr==0)?0:2;}
