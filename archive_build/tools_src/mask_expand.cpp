#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include "slang_side.hpp"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
static std::vector<u8> rd(const char*p){FILE*f=fopen(p,"rb");if(!f){perror(p);exit(1);}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);std::vector<u8>b(n);if(n&&fread(b.data(),1,n,f)!=(size_t)n)exit(1);fclose(f);return b;}
static void pv(std::vector<u8>&o,u64 v){while(v>=128){o.push_back((u8)((v&0x7f)|0x80));v>>=7;}o.push_back((u8)v);}
static bool rv(const std::vector<u8>&b,size_t&p,u64&v){v=0;int s=0;while(p<b.size()){u8 c=b[p++];v|=(u64)(c&0x7f)<<s;if(!(c&0x80))return true;s+=7;}return false;}
namespace wrt{const u8 kCapitalized=0x40,kUppercase=0x07,kEndUpper=0x06;struct Dict{std::unordered_map<std::string,u32> bm;u32 longest=0;
 void build(const std::string&dic){int lc=0;const int B1=80,B2=B1+3840,B3=B2+40960,B4=B3+20480;std::string line;auto emit=[&](const std::string&w){if(w.size()>longest)longest=w.size();u32 b=0;if(lc<B1)b=0x80+lc;else if(lc<B2){b=0xD0+((lc-B1)/80);b+=(0x80+((lc-B1)%80))<<8;}else if(lc<B3){b=0xF0+(((lc-B2)/80)/32);b+=(0xD0+(((lc-B2)/80)%32))<<8;b+=(0x80+((lc-B2)%80))<<16;}else if(lc<B4){int j=lc-B3;b=0xF0+(j/1280);b+=(0xF0+((j/80)%16))<<8;b+=(0x80+(j%80))<<16;}bm[w]=b;++lc;};for(char c:dic){if(c>='a'&&c<='z')line+=c;else if(!line.empty()){emit(line);line.clear();}}if(!line.empty())emit(line);}
 static void eb(u32 b,std::string&o){o.push_back((char)(b&0xFF));if(b&0xFF00)o.push_back((char)((b&0xFF00)>>8));else return;if(b&0xFF0000)o.push_back((char)((b&0xFF0000)>>16));}
 bool es(const std::string&w,std::string&o)const{if(w.size()<=7)return false;u32 sz=(u32)w.size()-1;if(sz>longest)sz=longest;std::string pre=w.substr(0,sz);while(pre.size()>=7){auto it=bm.find(pre);if(it!=bm.end()){eb(it->second,o);for(size_t i=pre.size();i<w.size();++i)o.push_back(w[i]);return true;}pre.erase(pre.size()-1,1);}return false;}
 void enc(const std::string&w,int nu,bool nl,std::string&o)const{if(nu>1)o.push_back((char)kUppercase);else if(nu==1)o.push_back((char)kCapitalized);auto it=bm.find(w);if(it!=bm.end())eb(it->second,o);else if(!es(w,o))for(char c:w)o.push_back(c);if(nu>1&&nl)o.push_back((char)kEndUpper);}};}
int main(int argc,char**argv){
 if(argc<11){fprintf(stderr,"usage: %s groupseq group_rep ids dic case_class endupper lane_patch mask_gaps mask_merges out_mask_runs\n",argv[0]);return 2;}
 auto gseq=rd(argv[1]),grep=rd(argv[2]),idsb=rd(argv[3]),dicb=rd(argv[4]),cls=rd(argv[5]),eu=rd(argv[6]),patch=rd(argv[7]),gapsrc=rd(argv[8]),mergesb=rd(argv[9]);
 u32 NID;memcpy(&NID,idsb.data(),4); std::vector<std::string> ids(NID); {size_t q=4;for(u32 i=0;i<NID;i++){u32 l;memcpy(&l,&idsb[q],4);q+=4;ids[i].assign((char*)&idsb[q],l);q+=l;}}
 wrt::Dict dict; dict.build(std::string((char*)dicb.data(),dicb.size()));
 u32 NG=grep.size()/4; const u32*GR=(const u32*)grep.data();
 std::vector<u32> B(NG,0); for(u32 g=0;g<NG;g++){ if(GR[g]>=NID) continue; std::string o; dict.enc(ids[GR[g]],0,false,o); B[g]=(u32)o.size(); }
 u32 NS=gseq.size()/2; const u16*GS=(const u16*)gseq.data();
 if(cls.size()<NS){fprintf(stderr,"case_class short %zu < %u\n",cls.size(),NS);return 1;}
 std::vector<u8> EU(NS,0); {size_t p=0;u64 cnt; if(!rv(eu,p,cnt)){fprintf(stderr,"bad endupper\n");return 1;} u64 x=0; for(u64 j=0;j<cnt;j++){u64 d; if(!rv(eu,p,d))return 1; x+=d; if(x<NS)EU[x]=1;}}
 std::vector<u32> PL(NS,0); {size_t p=0;u64 cnt; if(!rv(patch,p,cnt)){fprintf(stderr,"bad patch\n");return 1;} u32 x=0; for(u64 j=0;j<cnt;j++){u64 d,l; if(!rv(patch,p,d)||!rv(patch,p,l))return 1; x+=(u32)d; if(x<NS)PL[x]=(u32)l; p+=l;}}
 std::vector<u32> L(NS); for(u32 k=0;k<NS;k++){u32 g=GS[k];u32 b=(g<NG)?B[g]:0;int nu=cls[k]%3;u32 nl=EU[k]?1:0;L[k]=PL[k]?PL[k]:b+(nu>0?1:0)+nl;}
 // parse merges varint stream
 std::vector<std::pair<u32,u32>> M; {size_t p=0;u64 cnt; if(!rv(mergesb,p,cnt)){fprintf(stderr,"bad merges\n");return 1;} u32 prev=0; for(u64 j=0;j<cnt;j++){u64 d,k; if(!rv(mergesb,p,d)||!rv(mergesb,p,k))return 1; prev+=(u32)d; M.push_back({prev,(u32)k});}}
 const u64 entries=7827615ULL;
 std::vector<u32> gaps=slang_side::mask_decode(gapsrc.data(),gapsrc.size(),(size_t)entries,4096);
 if(gaps.size()!=entries){fprintf(stderr,"mask_decode size %zu\n",gaps.size());return 1;}
 size_t ri=0,mi=0; u64 bad=0; std::vector<u8> out; out.reserve(16411522);
 for(size_t ei=0;ei<entries;ei++){u32 mk=1; if(mi<M.size()&&M[mi].first==(u32)ei){mk=M[mi].second;++mi;} u64 s=0; if(ri+mk>NS){fprintf(stderr,"underrun at entry %zu\n",ei);return 1;} for(u32 t=0;t<mk;t++)s+=L[ri+t]; ri+=mk; pv(out,(u64)gaps[ei]); pv(out,s);}
 if(ri!=NS){fprintf(stderr,"record underrun %zu/%u\n",ri,NS);++bad;}
 FILE*fo=fopen(argv[10],"wb"); if(!fo){perror(argv[10]);return 1;} fwrite(out.data(),1,out.size(),fo); fclose(fo);
 fprintf(stderr,"mask_expand: entries=%llu occurrences=%zu bytes=%zu merges=%zu\n",(unsigned long long)entries,ri,out.size(),M.size());
 return bad?1:0;
}
