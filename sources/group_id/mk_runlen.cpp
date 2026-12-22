#include <cstdio>
#include <cstdint>
#include <vector>
#include <algorithm>
typedef uint8_t u8;typedef uint32_t u32;typedef uint64_t u64;
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);size_t r=fread(o.data(),1,n,f);fclose(f);return r==(size_t)n;}
int main(){std::vector<u8> mg,mi;rd("/home/girivar029/slang_project/_keep/fullbody/slang_memgrp.bin",mg);rd("/home/girivar029/slang_project/_keep/compact/matched_idx.bin",mi);
 u32 NS=mi.size()/4;const u32*idx=(const u32*)mi.data();u64 sum=0,gt1=0,maxr=0;std::vector<u8> rl;rl.reserve(NS*2);
 for(u32 k=0;k<NS;k++){u32 i=idx[k];unsigned r=(i<mg.size())?mg[i]:1;if(!r)r=1;sum+=r;if(r>1)++gt1;if(r>maxr)maxr=r;while(r>=128){rl.push_back((u8)((r&0x7f)|0x80));r>>=7;}rl.push_back((u8)r);}
 FILE*f=fopen("/tmp/opencode/casework/known_runlen.bin","wb");fwrite(rl.data(),1,rl.size(),f);fclose(f);
 printf("records=%u occurrences=%llu records_rl_gt1=%llu maxrl=%llu runlen_stream=%zu B\n",NS,(unsigned long long)sum,(unsigned long long)gt1,(unsigned long long)maxr,rl.size());
 return 0;}
