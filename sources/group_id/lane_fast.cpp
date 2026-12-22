// Fast per-record known-lane builder: cached codewords + tiny patch stream.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <ctime>
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);fread(o.data(),1,n,f);fclose(f);return true;}
static bool rv(const std::vector<u8>&b,size_t&p,u64&v){v=0;int s=0;while(p<b.size()){u8 c=b[p++];v|=(u64)(c&0x7f)<<s;if(!(c&0x80))return true;s+=7;}return false;}
namespace wrt{const u8 kCapitalized=0x40,kUppercase=0x07,kEndUpper=0x06;struct Dict{std::unordered_map<std::string,u32> bm;u32 longest=0;
 void build(const std::string&dic){int lc=0;const int B1=80,B2=B1+3840,B3=B2+40960,B4=B3+20480;std::string line;auto emit=[&](const std::string&w){if(w.size()>longest)longest=w.size();u32 b=0;if(lc<B1)b=0x80+lc;else if(lc<B2){b=0xD0+((lc-B1)/80);b+=(0x80+((lc-B1)%80))<<8;}else if(lc<B3){b=0xF0+(((lc-B2)/80)/32);b+=(0xD0+(((lc-B2)/80)%32))<<8;b+=(0x80+((lc-B2)%80))<<16;}else if(lc<B4){int j=lc-B3;b=0xF0+(j/1280);b+=(0xF0+((j/80)%16))<<8;b+=(0x80+(j%80))<<16;}bm[w]=b;++lc;};for(char c:dic){if(c>='a'&&c<='z')line+=c;else if(!line.empty()){emit(line);line.clear();}}if(!line.empty())emit(line);}
 static void eb(u32 b,std::string&o){o.push_back((char)(b&0xFF));if(b&0xFF00)o.push_back((char)((b&0xFF00)>>8));else return;if(b&0xFF0000)o.push_back((char)((b&0xFF0000)>>16));}
 bool es(const std::string&w,std::string&o)const{if(w.size()<=7)return false;u32 sz=(u32)w.size()-1;if(sz>longest)sz=longest;std::string pre=w.substr(0,sz);while(pre.size()>=7){auto it=bm.find(pre);if(it!=bm.end()){eb(it->second,o);for(size_t i=pre.size();i<w.size();++i)o.push_back(w[i]);return true;}pre.erase(pre.size()-1,1);}return false;}
 void enc(const std::string&w,int nu,bool nl,std::string&o)const{if(nu>1)o.push_back((char)kUppercase);else if(nu==1)o.push_back((char)kCapitalized);auto it=bm.find(w);if(it!=bm.end())eb(it->second,o);else if(!es(w,o))for(char c:w)o.push_back(c);if(nu>1&&nl)o.push_back((char)kEndUpper);}};}
int main(){auto t0=clock();std::vector<u8> gseq,grep,idsb,dicb,cls,eu,patch,alc;rd("/tmp/opencode/casework/known_groupseq.bin",gseq);rd("/tmp/opencode/casework/group_rep.bin",grep);rd("/home/girivar029/slang_project/_keep/fullbody/slang_ids.bin",idsb);rd("/home/girivar029/slang_project/_keep/fullbody/english.dic",dicb);rd("/tmp/opencode/casework/case_class.bin",cls);rd("/tmp/opencode/casework/endupper.bin",eu);rd("/tmp/opencode/casework/lane_patch.bin",patch);rd("/home/girivar029/slang_project/_keep/fullbody/aligned_known_clean.bin",alc);
 u32 NID;memcpy(&NID,idsb.data(),4);std::vector<std::string> ids(NID);{size_t q=4;for(u32 i=0;i<NID;i++){u32 l;memcpy(&l,&idsb[q],4);q+=4;ids[i].assign((char*)&idsb[q],l);q+=l;}}
 wrt::Dict dict;dict.build(std::string((char*)dicb.data(),dicb.size()));u32 NG=grep.size()/4;const u32*GR=(const u32*)grep.data();
 std::vector<std::string> code((size_t)NG*6);std::vector<u32> clen((size_t)NG*6);for(u32 g=0;g<NG;g++){if(GR[g]>=NID)continue;for(int nu=0;nu<3;nu++)for(int nl=0;nl<2;nl++){std::string o;dict.enc(ids[GR[g]],nu,nl!=0,o);code[(size_t)g*6+nu*2+nl]=o;clen[(size_t)g*6+nu*2+nl]=(u32)o.size();}}
 u32 NS=gseq.size()/2;const u16*GS=(const u16*)gseq.data();
 std::vector<u8> EU(NS,0);{size_t p=0;u64 cnt;rv(eu,p,cnt);u64 x=0;for(u64 j=0;j<cnt;j++){u64 d;rv(eu,p,d);x+=d;if(x<NS)EU[x]=1;}}
 struct Patch{u32 idx;std::vector<u8> b;};std::vector<Patch> P;{size_t p=0;u64 cnt;rv(patch,p,cnt);u32 x=0;for(u64 j=0;j<cnt;j++){u64 d,l;rv(patch,p,d);x+=d;rv(patch,p,l);Patch pp;pp.idx=x;pp.b.assign(patch.begin()+p,patch.begin()+p+l);p+=l;P.push_back(pp);}}
 auto t1=clock();std::string lane;lane.resize(alc.size()+64);size_t w=0,pi=0;for(u32 k=0;k<NS;k++){if(pi<P.size()&&P[pi].idx==k){memcpy(&lane[w],P[pi].b.data(),P[pi].b.size());w+=P[pi].b.size();++pi;continue;}u32 g=GS[k];int st=cls[k]%3*2+(EU[k]?1:0);const std::string&o=code[(size_t)g*6+st];memcpy(&lane[w],o.data(),o.size());w+=o.size();}lane.resize(w);auto t2=clock();
 size_t diffs=0;size_t c=std::min(lane.size(),alc.size());for(size_t i=0;i<c;i++)if((u8)lane[i]!=alc[i])++diffs;if(lane.size()!=alc.size())diffs+=(lane.size()>alc.size()?lane.size()-alc.size():alc.size()-lane.size());
 FILE*of=fopen("/tmp/opencode/casework/rebuilt_known.bin","wb");if(of){fwrite(lane.data(),1,lane.size(),of);fclose(of);}
 printf("lane=%zu oracle=%zu diffs=%zu patches=%zu build=%.3fs total=%.3fs -> %s\n",lane.size(),alc.size(),diffs,P.size(),(double)(t2-t1)/CLOCKS_PER_SEC,(double)(t2-t0)/CLOCKS_PER_SEC,(lane.size()==alc.size()&&diffs==0)?"LANE PASS":"LANE FAIL");
 return (lane.size()==alc.size()&&diffs==0)?0:2;}
