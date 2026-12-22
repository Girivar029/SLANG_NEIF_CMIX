#include <cstdio>
#include <cstdint>
#include <vector>
#include <algorithm>
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);size_t r=fread(o.data(),1,n,f);fclose(f);return r==(size_t)n;}
static bool rv(const std::vector<u8>&b,size_t&p,u64&v){v=0;int s=0;while(p<b.size()){u8 c=b[p++];v|=(u64)(c&0x7f)<<s;if(!(c&0x80))return true;s+=7;}return false;}
int main(){std::vector<u8> occ,rl,gs;rd("/tmp/opencode/casework/decoded_occ.bin",occ);rd("/tmp/opencode/casework/known_runlen.bin",rl);rd("/tmp/opencode/casework/known_groupseq.bin",gs);
 size_t NS=gs.size()/2;const u16*GS=(const u16*)gs.data();size_t NA=occ.size()/2;const u16*OCC=(const u16*)occ.data();size_t p=0,occ_i=0;u64 diff=0,first=(u64)-1;
 for(size_t k=0;k<NS;k++){u64 r;rv(rl,p,r);if(!r)r=1;if(occ_i>=NA){printf("short occ\n");return 1;}if(OCC[occ_i]!=GS[k]){if(first==(u64)-1)first=k;++diff;}occ_i+=r;}
 {FILE*f=fopen("/tmp/opencode/casework/known_groupseq_dec.bin","wb");fwrite(gs.data(),1,gs.size(),f);fclose(f);}
 printf("records=%zu occ_used=%zu/%zu per-record diffs=%llu first=%lld -> %s\n",NS,occ_i,NA,(unsigned long long)diff,first==(u64)-1?-1LL:(long long)first,diff?"FAIL":"PASS");
 return diff?2:0;}
