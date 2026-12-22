// Fast mask expansion: decode gap stream (Fenwick) + record lengths from
// group/case/patch + tiny merge stream -> full aligned_mask_runs.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <ctime>
#include "/tmp/opencode/slang_side.hpp"
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);fread(o.data(),1,n,f);fclose(f);return true;}
static void pv(std::vector<u8>&o,u64 v){while(v>=128){o.push_back((u8)((v&0x7f)|0x80));v>>=7;}o.push_back((u8)v);}static bool rv(const std::vector<u8>&b,size_t&p,u64&v){v=0;int s=0;while(p<b.size()){u8 c=b[p++];v|=(u64)(c&0x7f)<<s;if(!(c&0x80))return true;s+=7;}return false;}
namespace wrt{const u8 kCapitalized=0x40,kUppercase=0x07,kEndUpper=0x06;struct Dict{std::unordered_map<std::string,u32> bm;u32 longest=0;
 void build(const std::string&dic){int lc=0;const int B1=80,B2=B1+3840,B3=B2+40960,B4=B3+20480;std::string line;auto emit=[&](const std::string&w){if(w.size()>longest)longest=w.size();u32 b=0;if(lc<B1)b=0x80+lc;else if(lc<B2){b=0xD0+((lc-B1)/80);b+=(0x80+((lc-B1)%80))<<8;}else if(lc<B3){b=0xF0+(((lc-B2)/80)/32);b+=(0xD0+(((lc-B2)/80)%32))<<8;b+=(0x80+((lc-B2)%80))<<16;}else if(lc<B4){int j=lc-B3;b=0xF0+(j/1280);b+=(0xF0+((j/80)%16))<<8;b+=(0x80+(j%80))<<16;}bm[w]=b;++lc;};for(char c:dic){if(c>='a'&&c<='z')line+=c;else if(!line.empty()){emit(line);line.clear();}}if(!line.empty())emit(line);}
 static void eb(u32 b,std::string&o){o.push_back((char)(b&0xFF));if(b&0xFF00)o.push_back((char)((b&0xFF00)>>8));else return;if(b&0xFF0000)o.push_back((char)((b&0xFF0000)>>16));}
 bool es(const std::string&w,std::string&o)const{if(w.size()<=7)return false;u32 sz=(u32)w.size()-1;if(sz>longest)sz=longest;std::string pre=w.substr(0,sz);while(pre.size()>=7){auto it=bm.find(pre);if(it!=bm.end()){eb(it->second,o);for(size_t i=pre.size();i<w.size();++i)o.push_back(w[i]);return true;}pre.erase(pre.size()-1,1);}return false;}
 void enc(const std::string&w,int nu,bool nl,std::string&o)const{if(nu>1)o.push_back((char)kUppercase);else if(nu==1)o.push_back((char)kCapitalized);auto it=bm.find(w);if(it!=bm.end())eb(it->second,o);else if(!es(w,o))for(char c:w)o.push_back(c);if(nu>1&&nl)o.push_back((char)kEndUpper);}};}
struct Fen{static const int N=4097;std::vector<u32> f;u32 raw[N];u64 tot;void init(){f.assign(N+1,0);for(int i=0;i<N;i++)raw[i]=1;for(int i=0;i<N;i++)for(int j=i+1;j<=N;j+=j&-j)f[j]+=1;tot=N;}u64 sum(int i)const{u64 s=0;for(;i>0;i-=i&-i)s+=f[i];return s;}void add(int i,u32 v){raw[i]+=v;for(++i;i<=N;i+=i&-i)f[i]+=v;tot+=v;}int find(u64 v)const{int idx=0;for(int pw=1<<12;pw;pw>>=1){int nx=idx+pw;if(nx<=N&&f[nx]<=v){idx=nx;v-=f[nx];}}return idx<N?idx:N-1;}};
int main(){auto t0=clock();std::vector<u8> gseq,grep,idsb,dicb,cls,eu,patch,gapsrc,runs;rd("/tmp/opencode/casework/known_groupseq.bin",gseq);rd("/tmp/opencode/casework/group_rep.bin",grep);rd("/home/girivar029/slang_project/_keep/fullbody/slang_ids.bin",idsb);rd("/home/girivar029/slang_project/_keep/fullbody/english.dic",dicb);rd("/tmp/opencode/casework/case_class.bin",cls);rd("/tmp/opencode/casework/endupper.bin",eu);rd("/tmp/opencode/casework/lane_patch.bin",patch);rd("/home/girivar029/slang_project/_keep/compact/aligned_mask_gaps.rc",gapsrc);rd("/home/girivar029/slang_project/_keep/fullbody/aligned_mask_runs.bin",runs);
 u32 NID;memcpy(&NID,idsb.data(),4);std::vector<std::string> ids(NID);{size_t q=4;for(u32 i=0;i<NID;i++){u32 l;memcpy(&l,&idsb[q],4);q+=4;ids[i].assign((char*)&idsb[q],l);q+=l;}}
 wrt::Dict dict;dict.build(std::string((char*)dicb.data(),dicb.size()));u32 NG=grep.size()/4;const u32*GR=(const u32*)grep.data();std::vector<u32> B(NG,0);for(u32 g=0;g<NG;g++){if(GR[g]>=NID)continue;std::string o;dict.enc(ids[GR[g]],0,false,o);B[g]=(u32)o.size();}
 u32 NS=gseq.size()/2;const u16*GS=(const u16*)gseq.data();
 std::vector<u8> EU(NS,0);{size_t p=0;u64 cnt;rv(eu,p,cnt);u64 x=0;for(u64 j=0;j<cnt;j++){u64 d;rv(eu,p,d);x+=d;if(x<NS)EU[x]=1;}}
 // patch lengths
 std::vector<u32> PL(NS,0);{size_t p=0;u64 cnt;rv(patch,p,cnt);u32 x=0;for(u64 j=0;j<cnt;j++){u64 d,l;rv(patch,p,d);x+=d;rv(patch,p,l);PL[x]=(u32)l;p+=l;}}
 // derived L
 std::vector<u32> L(NS);for(u32 k=0;k<NS;k++){u32 g=GS[k];u32 b=B[g];int nu=cls[k]%3;u32 nl=EU[k]?1:0;L[k]=PL[k]?PL[k]:b+(nu>0?1:0)+nl;}
 // parse reference runs lazily for merge generation and compare
 size_t rp=0;u64 entries=0;std::vector<u8> merges;u64 nmerge=0;std::vector<std::pair<u32,u32>> M;
 {size_t r=0;while(rp<runs.size()){u64 gap=0,len=0;{int sh=0;while(rp<runs.size()){u8 c=runs[rp++];gap|=(u64)(c&0x7f)<<sh;if(!(c&0x80))break;sh+=7;}}{int sh=0;while(rp<runs.size()){u8 c=runs[rp++];len|=(u64)(c&0x7f)<<sh;if(!(c&0x80))break;sh+=7;}}u64 s=0;size_t k=r;while(k<NS&&s<len){s+=L[k];++k;}if(s!=len){printf("merge gen bad run %llu\n",(unsigned long long)entries);return 2;}if(k-r>1){M.push_back({(u32)entries,(u32)(k-r)});}r=k;++entries;}}
 pv(merges,M.size());u32 prev=0;for(auto&x:M){pv(merges,x.first-prev);prev=x.first;pv(merges,x.second);} 
 {FILE*f=fopen("/tmp/opencode/casework/mask_merges.bin","wb");fwrite(merges.data(),1,merges.size(),f);fclose(f);}printf("runs=%llu merges=%zu merge_stream=%zu\n",(unsigned long long)entries,M.size(),merges.size());
 // decode gaps
 std::vector<u32> gaps=slang_side::mask_decode(gapsrc.data(),gapsrc.size(),(size_t)entries,4096);
 auto t1=clock();
 // reconstruct + compare
 size_t p=0,ri=0;u64 bad=0;std::vector<u8> out;out.reserve(runs.size());size_t mi=0;u64 mrun=0,mk=1;
 for(size_t ei=0;ei<entries;ei++){if(mi<M.size()&&M[mi].first==ei){mk=M[mi].second;++mi;}else mk=1;u64 s=0;for(u64 t=0;t<mk;t++)s+=L[ri+t];ri+=mk;pv(out,gaps[ei]);pv(out,s);}
 if(ri!=NS){printf("record underrun %zu/%u\n",ri,NS);++bad;}
 size_t c=std::min(out.size(),runs.size());for(size_t i=0;i<c;i++)if((u8)out[i]!=runs[i]){++bad;}if(out.size()!=runs.size())bad+=out.size()>runs.size()?out.size()-runs.size():runs.size()-out.size();
 auto t2=clock();printf("mask=%zu oracle=%zu diffs=%llu decode=%.3fs write=%.3fs -> %s\n",out.size(),runs.size(),(unsigned long long)bad,(double)(t1-t0)/CLOCKS_PER_SEC,(double)(t2-t1)/CLOCKS_PER_SEC,bad?"FAIL":"MASK PASS");
 {FILE*f=fopen("/tmp/opencode/casework/aligned_mask_runs_fast.bin","wb");fwrite(out.data(),1,out.size(),f);fclose(f);}return bad?3:0;}
