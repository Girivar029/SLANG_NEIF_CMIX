#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
static std::vector<u8> rd(const char*p){FILE*f=fopen(p,"rb");if(!f){perror(p);exit(1);}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);std::vector<u8>b(n);if(n&&fread(b.data(),1,n,f)!=(size_t)n)exit(1);fclose(f);return b;}
static u64 gv(const std::vector<u8>&b,size_t&q){u64 v=0;int s=0;while(q<b.size()){u8 c=b[q++];v|=(u64)(c&127)<<s;if(!(c&128))break;s+=7;}return v;}
static int64_t unzz(u64 z){return (int64_t)(z>>1) ^ -(int64_t)(z&1);}
int main(int argc,char**argv){
 if(argc<4){fprintf(stderr,"usage: %s T ids_patch out_ids\n",argv[0]);return 2;}
 int fd=open(argv[1],O_RDONLY);if(fd<0){perror(argv[1]);return 1;}struct stat st;fstat(fd,&st);size_t tn=st.st_size;const u8*T=(const u8*)mmap(0,tn,PROT_READ,MAP_PRIVATE,fd,0);close(fd);
 auto patch=rd(argv[2]);size_t q=0;u32 exsz; memcpy(&exsz,patch.data(),4); q=4; size_t exend=q+exsz;
 std::unordered_map<std::string,bool> extra; extra.reserve(200000); { size_t ep=q; u32 ne; if(ep+4<=exend){memcpy(&ne,patch.data()+ep,4); ep+=4; for(u32 z=0;z<ne && ep+4<=exend;z++){u32 l;memcpy(&l,patch.data()+ep,4);ep+=4; if(ep+l>exend)break; extra.emplace(std::string((char*)&patch[ep],l),true); ep+=l;}} }
 q=exend; u64 NID=gv(patch,q); size_t nf=gv(patch,q);
 std::vector<u32> fids(nf);int64_t prev=-1;for(size_t k=0;k<nf;k++){int64_t d=unzz(gv(patch,q));int64_t id=prev+1+d;prev=id;fids[k]=(u32)id;}
 u64 nm=gv(patch,q);struct M{std::string w;};std::vector<std::string> missing(nm);std::vector<u32> mids(nm);u32 pp=0;for(u64 k=0;k<nm;k++){u64 v=gv(patch,q);pp=(k==0)?(u32)v:pp+(u32)v;mids[k]=pp;u64 l=gv(patch,q);missing[k].assign((char*)&patch[q],l);q+=l;}
 std::vector<std::string> ids(NID);std::vector<char> seen(NID,0);
 // scan T tokens: lowercase ascii letters; need first occurrence of each word, assign next fids entry
 std::unordered_map<std::string,bool> seenw; seenw.reserve(nf*2); size_t fi=0; std::string w;
 auto handle=[&](){ if(w.empty())return; if(!extra.count(w)&&!seenw.count(w)){ seenw.emplace(w,true); if(fi<nf){ ids[fids[fi]]=w; seen[fids[fi]]=1; ++fi; } } w.clear(); };
 for(size_t i=0;i<tn;i++){u8 c=T[i];if(c>='A'&&c<='Z')c=c+32;if(c>='a'&&c<='z')w.push_back((char)c);else handle();}
 handle();
 if(fi!=nf){fprintf(stderr,"token count mismatch fi=%zu nf=%zu\n",fi,nf);return 1;}
 for(u64 k=0;k<nm;k++){ids[mids[k]]=missing[k];seen[mids[k]]=1;}
 for(u32 i=0;i<NID;i++) if(!seen[i]){fprintf(stderr,"missing id %u\n",i);return 1;}
 FILE*fo=fopen(argv[3],"wb"); if(!fo){perror(argv[3]);return 1;} fwrite(&NID,4,1,fo); for(u32 i=0;i<NID;i++){u32 l=ids[i].size();fwrite(&l,4,1,fo);fwrite(ids[i].data(),1,l,fo);} fclose(fo);
 fprintf(stderr,"ids_rebuild: NID=%u found=%zu missing=%llu\n",(u32)NID,nf,(unsigned long long)nm);
 return 0;
}
