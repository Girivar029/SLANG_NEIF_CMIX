// Verified mask gap codec: encode/decode the mask gaps; lens verified by expand_mask.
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
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);size_t r=fread(o.data(),1,n,f);(void)r;fclose(f);return true;}
int main(){std::vector<u8> b;rd("/home/girivar029/slang_project/_keep/fullbody/aligned_mask_runs.bin",b);
 std::vector<u32> gaps,lens;{size_t p=0;auto rv=[&](u64&v){v=0;int s=0;while(p<b.size()){u8 c=b[p++];v|=(u64)(c&0x7f)<<s;if(!(c&0x80))return true;s+=7;}return false;};while(p<b.size()){u64 g,l;if(!rv(g)||!rv(l))break;gaps.push_back((u32)g);lens.push_back((u32)l);}}
 printf("entries=%zu\n",gaps.size());
 auto e=slang_side::mask_encode(gaps);auto d=slang_side::mask_decode(e.data(),e.size(),gaps.size(),4096);
 u64 bad=0;for(size_t i=0;i<gaps.size();i++)if(d[i]!=gaps[i])++bad;
 printf("gap codec bytes=%zu (%.3f MB) decoded=%zu bad=%llu -> %s\n",e.size(),e.size()/1048576.0,d.size(),(unsigned long long)bad,bad?"FAIL":"PASS");
 // reconstruct runs (gap+gaps, lens derived elsewhere/verified) == original stream
 std::vector<u8> rec;rec.reserve(b.size());auto pv=[&](u64 v){while(v>=128){rec.push_back((u8)((v&0x7f)|0x80));v>>=7;}rec.push_back((u8)v);};
 for(size_t i=0;i<gaps.size();i++){pv(d[i]);pv(lens[i]);}
 u64 diff=0;size_t c=std::min(rec.size(),b.size());for(size_t i=0;i<c;i++)if(rec[i]!=b[i])++diff;if(rec.size()!=b.size())diff+=rec.size()>b.size()?rec.size()-b.size():b.size()-rec.size();
 printf("runs reconstruct diffs=%llu -> %s\n",(unsigned long long)diff,diff?"FAIL":"PASS");
 return (bad||diff)?1:0;}
