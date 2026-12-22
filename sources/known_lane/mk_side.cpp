#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
typedef uint8_t u8;typedef uint32_t u32;typedef uint64_t u64;typedef uint16_t u16;
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n>0?n:0);if(!o.empty()&&fread(o.data(),1,o.size(),f)!=o.size()){fclose(f);return false;}fclose(f);return true;}
static void* mp(const char*p,size_t&n){int fd=open(p,O_RDONLY);if(fd<0){perror(p);exit(1);}struct stat st;fstat(fd,&st);n=st.st_size;void*m=mmap(0,n,PROT_READ,MAP_PRIVATE,fd,0);if(m==MAP_FAILED){perror(p);exit(1);}close(fd);return m;}
struct E{u64 pos;u32 g;};
int main(){
 std::vector<u8> gb,mg,mi;rd("/home/girivar029/slang_project/_keep/fullbody/slang_groups.bin",gb);rd("/home/girivar029/slang_project/_keep/fullbody/slang_memgrp.bin",mg);rd("/home/girivar029/slang_project/_keep/compact/matched_idx.bin",mi);
 size_t on=0;const u8*OC=(const u8*)mp("/home/girivar029/slang_project/_keep/fullbody/slang_occ.bin",on);size_t nf=on/21;
 u32 maxg=0;for(size_t i=0;i<nf;i++){u32 g;memcpy(&g,OC+i*21,4);if(g>maxg)maxg=g;}
 // F reps
 std::vector<u32> F;{size_t q=4;while(q+8<=gb.size()){u32 rep,nm;memcpy(&rep,&gb[q],4);memcpy(&nm,&gb[q+4],4);q+=8+8ull*nm;F.push_back(rep);}}
 std::vector<char> has1(maxg+1,0);for(size_t i=0;i<nf;i++){u32 g;memcpy(&g,OC+i*21,4);if(OC[i*21+12])has1[g]=1;}
 std::vector<u32> glist;for(u32 g=0;g<=maxg;g++)if(has1[g])glist.push_back(g);
 std::vector<u32> group_rep(maxg+1,0xffffffffu);size_t nmap=0;for(size_t i=0;i<glist.size()&&i<F.size();i++){group_rep[glist[i]]=F[i];++nmap;}
 // f1 occurrences sorted by pos; and cum from memgrp
 struct F1{u64 pos;u32 g;};std::vector<F1> f1;f1.reserve(nf/4);for(size_t i=0;i<nf;i++){const u8*q=OC+i*21;if(q[12]!=1)continue;u32 g;u64 p;memcpy(&g,q,4);memcpy(&p,q+13,8);f1.push_back({p,g});}
 std::sort(f1.begin(),f1.end(),[](const F1&a,const F1&b){return a.pos<b.pos;});
 size_t nrep=mg.size();std::vector<u64> cum(nrep+1);for(size_t i=0;i<nrep;i++){unsigned nm=mg[i];if(!nm)nm=1;cum[i+1]=cum[i]+nm;}
 u32 NSel=mi.size()/4;const u32*idx=(const u32*)mi.data();
 std::vector<u16> gseq(NSel);u64 bad=0;
 for(u32 k=0;k<NSel;k++){u32 i=idx[k];u64 j=(i<nrep)?cum[i]:0;u32 g=(j<f1.size())?f1[j].g:0;if(g>maxg){g=0;++bad;}gseq[k]=(u16)g;}
 FILE*f=fopen("/tmp/opencode/casework/known_groupseq.bin","wb");fwrite(gseq.data(),2,gseq.size(),f);fclose(f);
 FILE*g=fopen("/tmp/opencode/casework/group_rep.bin","wb");fwrite(group_rep.data(),4,group_rep.size(),g);fclose(g);
 printf("maxg=%u groups_with_f1=%zu nmap=%zu F=%zu NSel=%u bad=%llu\n",maxg,glist.size(),nmap,F.size(),NSel,(unsigned long long)bad);
 printf("wrote known_groupseq.bin=%zu B, group_rep.bin=%zu B\n",gseq.size()*2,group_rep.size()*4);
 return 0;}
