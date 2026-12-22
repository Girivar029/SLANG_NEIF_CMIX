#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "/tmp/opencode/slang_side.hpp"
typedef uint8_t u8;typedef uint32_t u32;typedef uint64_t u64;
int main(){size_t n=0;int fd=open("/home/girivar029/slang_project/_keep/fullbody/aligned_mask_runs.bin",O_RDONLY);struct stat st;fstat(fd,&st);n=st.st_size;const u8*b=(const u8*)mmap(0,n,PROT_READ,MAP_PRIVATE,fd,0);close(fd);
 std::vector<u32> gaps;gaps.reserve(8000000);size_t p=0;auto rv=[&](u64&v){v=0;int s=0;while(p<n){u8 c=b[p++];v|=(u64)(c&0x7f)<<s;if(!(c&0x80))return true;s+=7;}return false;};
 while(p<n){u64 g,l;if(!rv(g)||!rv(l))break;gaps.push_back((u32)g);}
 printf("entries=%zu\n",gaps.size());
 auto e=slang_side::mask_encode(gaps);printf("encoded=%zu (%.3f MB)\n",e.size(),e.size()/1048576.0);
 auto d=slang_side::mask_decode(e.data(),e.size(),gaps.size(),4096);u64 bad=0;for(size_t i=0;i<gaps.size();i++)if(d[i]!=gaps[i])++bad;
 printf("decoded=%zu bad=%llu -> %s\n",d.size(),(unsigned long long)bad,bad?"FAIL":"PASS");return bad?1:0;}
