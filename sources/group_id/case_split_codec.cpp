// Split-case decoder: A=marked binary with per-cell forcing, B=cap/upper binary,
// C=end-upper binary. Rebuilds the known lane. No identity, no L.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <array>
#include <cmath>
#include "/tmp/opencode/slang_side.hpp"
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);fread(o.data(),1,n,f);fclose(f);return true;}
static inline u64 mix(u64 h,u64 x){h^=x+0x9e3779b97f4a7c15ULL+(h<<6)+(h>>2);return h;}
struct BM{std::unordered_map<u64,std::array<u32,2>> m;inline void add(u64 k,int b){auto it=m.find(k);if(it==m.end())it=m.emplace(k,std::array<u32,2>{0,0}).first;it->second[b]++;}inline void p(u64 k,double&p1)const{auto it=m.find(k);if(it==m.end()){p1=0.5;return;}double c0=it->second[0],c1=it->second[1];p1=(c1+0.5)/(c0+c1+1.0);} };
static void eb(slang_side::Enc&e,BM&m,u64 k,int b){double p1;m.p(k,p1);u32 TOT=1u<<20;u32 f1=(u32)std::max(1.0,std::floor(p1*TOT+0.5)),f0=TOT-f1;if(b)e.encode(f0,f1,TOT);else e.encode(0,f0,TOT);m.add(k,b);} 
static int db(slang_side::Dec&d,BM&m,u64 k){double p1;m.p(k,p1);u32 TOT=1u<<20;u32 f1=(u32)std::max(1.0,std::floor(p1*TOT+0.5)),f0=TOT-f1;u32 v=(u32)d.get(TOT);int b=(v>=f0);if(b)d.consume(f0,f1);else d.consume(0,f0);m.add(k,b);return b;}
namespace wrt{const u8 kCapitalized=0x40,kUppercase=0x07,kEndUpper=0x06;struct Dict{std::unordered_map<std::string,u32> bm;u32 longest=0;
 void build(const std::string&dic){int lc=0;const int B1=80,B2=B1+3840,B3=B2+40960,B4=B3+20480;std::string line;auto emit=[&](const std::string&w){if(w.size()>longest)longest=w.size();u32 b=0;if(lc<B1)b=0x80+lc;else if(lc<B2){b=0xD0+((lc-B1)/80);b+=(0x80+((lc-B1)%80))<<8;}else if(lc<B3){b=0xF0+(((lc-B2)/80)/32);b+=(0xD0+(((lc-B2)/80)%32))<<8;b+=(0x80+((lc-B2)%80))<<16;}else if(lc<B4){int j=lc-B3;b=0xF0+(j/1280);b+=(0xF0+((j/80)%16))<<8;b+=(0x80+(j%80))<<16;}bm[w]=b;++lc;};for(char c:dic){if(c>='a'&&c<='z')line+=c;else if(!line.empty()){emit(line);line.clear();}}if(!line.empty())emit(line);}
 static void eb(u32 b,std::string&o){o.push_back((char)(b&0xFF));if(b&0xFF00)o.push_back((char)((b&0xFF00)>>8));else return;if(b&0xFF0000)o.push_back((char)((b&0xFF0000)>>16));}
 bool es(const std::string&w,std::string&o)const{if(w.size()<=7)return false;u32 sz=(u32)w.size()-1;if(sz>longest)sz=longest;std::string pre=w.substr(0,sz);while(pre.size()>=7){auto it=bm.find(pre);if(it!=bm.end()){eb(it->second,o);for(size_t i=pre.size();i<w.size();++i)o.push_back(w[i]);return true;}pre.erase(pre.size()-1,1);}return false;}
 void enc(const std::string&w,int nu,bool nl,std::string&o)const{if(nu>1)o.push_back((char)kUppercase);else if(nu==1)o.push_back((char)kCapitalized);auto it=bm.find(w);if(it!=bm.end())eb(it->second,o);else if(!es(w,o))for(char c:w)o.push_back(c);if(nu>1&&nl)o.push_back((char)kEndUpper);}};}
struct Cell{u32 g,a,T,m1;u32 id;};
int main(){
 std::vector<u8> ds,gseq,grep,idsb,dicb,mr,mib,alc;rd("/tmp/opencode/casework/case_ds.bin",ds);rd("/tmp/opencode/casework/known_groupseq.bin",gseq);rd("/tmp/opencode/casework/group_rep.bin",grep);rd("/home/girivar029/slang_project/_keep/fullbody/slang_ids.bin",idsb);rd("/home/girivar029/slang_project/_keep/fullbody/english.dic",dicb);rd("/home/girivar029/slang_project/_keep/fullbody/slang_memrep.bin",mr);rd("/home/girivar029/slang_project/_keep/compact/matched_idx.bin",mib);rd("/home/girivar029/slang_project/_keep/fullbody/aligned_known_clean.bin",alc);
 u32 ns;memcpy(&ns,ds.data(),4);const u8*p=ds.data()+4;const u32*Gd=(const u32*)p;p+=4*(size_t)ns;const u32*Ad=(const u32*)p;p+=4*(size_t)ns;p+=8*(size_t)ns;const u8*Cd=p;p+=ns;const u8*RLd=p;p+=ns;const u32*MEMd=(const u32*)p;p+=4*(size_t)ns;const u8*EOd=p;
 // cells from G/A (available from group stream)
 std::vector<Cell> cells;cells.reserve(3900000);std::unordered_map<u64,u32> idx;idx.reserve(5000000);std::vector<u32> cellOf(ns);
 for(u32 k=0;k<ns;k++){u64 key=((u64)Gd[k]<<32)|Ad[k];auto it=idx.find(key);if(it==idx.end()){u32 id=(u32)cells.size();idx[key]=id;cells.push_back({Gd[k],Ad[k],1,0,id});cellOf[k]=id;}else{cellOf[k]=it->second;cells[it->second].T++;}}
 for(auto&z:cells)z.m1=0;for(u32 k=0;k<ns;k++)if(Cd[k]!=0)cells[cellOf[k]].m1++;
 printf("cells=%zu records=%u\n",cells.size(),ns);
 // encoder
 BM mmix,msingle,mB,mC;slang_side::Enc eAc,eAo,eB,eC;std::vector<int> gprevA(5000,-1),gprevB(5000,-1);int prevB=0,prevC=0;
 {u32 lastT=0;for(auto&z:cells){int mixed=(z.m1>0&&z.m1<z.T);int tb=(z.T==1?0:(z.T<4?1:(z.T<16?2:3)));eb(eAc,mmix,mix(1,tb),mixed);if(!mixed){int x=(z.m1==z.T);eb(eAc,msingle,mix(mix(2,z.g),(u64)(gprevA[z.g]<0?2:gprevA[z.g])),x);gprevA[z.g]=x;}else{u32 t=z.T-1;eAc.encode(z.m1-1,1,t);}lastT++;}}
 // A order
 {std::vector<u32> rem0(cells.size()),rem1(cells.size());for(auto&z:cells){rem0[z.id]=z.T-z.m1;rem1[z.id]=z.m1;}
  for(u32 k=0;k<ns;k++){u32 id=cellOf[k];u32 m0=rem0[id],m1=rem1[id];int x=Cd[k]!=0;u32 tot=m0+m1;if(m0&&m1){if(x)eAo.encode(m0,m1,tot);else eAo.encode(0,m0,tot);}if(x)--rem1[id];else--rem0[id];}}
 // B
 for(u32 k=0;k<ns;k++){if(Cd[k]==0)continue;int y=Cd[k]==2;u32 g=Gd[k];eb(eB,mB,mix(mix(3,prevB),mix(g,(u64)(gprevB[g]<0?2:gprevB[g]))),y);prevB=y;gprevB[g]=y;}
 // C
 for(u32 k=0;k<ns;k++){if(Cd[k]!=2)continue;int y=(EOd[k]==0x06)?1:0;eb(eC,mC,mix(mix(4,prevC),Gd[k]),y);prevC=y;}
 auto sAc=eAc.finish(),sAo=eAo.finish(),sB=eB.finish(),sC=eC.finish();
 size_t totb=sAc.size()+sAo.size()+sB.size()+sC.size();printf("enc: Acounts=%zu Aorder=%zu B=%zu C=%zu TOTAL=%zu (%.1f KB)\n",sAc.size(),sAo.size(),sB.size(),sC.size(),totb,totb/1024.0);
 {FILE*f=fopen("/tmp/opencode/casework/case_split.bin","wb");u64 L[4]={sAc.size(),sAo.size(),sB.size(),sC.size()};fwrite(L,8,4,f);fwrite(sAc.data(),1,sAc.size(),f);fwrite(sAo.data(),1,sAo.size(),f);fwrite(sB.data(),1,sB.size(),f);fwrite(sC.data(),1,sC.size(),f);fclose(f);}
 // decoder
 BM dmix,dsingle,dB,dC;slang_side::Dec dAc(sAc.data(),sAc.size()),dAo(sAo.data(),sAo.size()),dBd(sB.data(),sB.size()),dCd(sC.data(),sC.size());
 std::vector<u32> dm1(cells.size());std::vector<int> dgpA(5000,-1),dgpB(5000,-1);int dprevB=0,dprevC=0;
 for(auto&z:cells){int tb=(z.T==1?0:(z.T<4?1:(z.T<16?2:3)));int mixed=db(dAc,dmix,mix(1,tb));if(!mixed){int x=db(dAc,dsingle,mix(mix(2,z.g),(u64)(dgpA[z.g]<0?2:dgpA[z.g])));dm1[z.id]=x?z.T:0;dgpA[z.g]=x;}else{u32 t=z.T-1;u32 v=(u32)dAc.get(t);dAc.consume(v,1);dm1[z.id]=v+1;}}
 std::vector<u32> r0(cells.size()),r1(cells.size());for(auto&z:cells){r0[z.id]=z.T-dm1[z.id];r1[z.id]=dm1[z.id];}std::vector<u8> Adec(ns,0);
 for(u32 k=0;k<ns;k++){u32 id=cellOf[k];u32 m0=r0[id],m1=r1[id];u32 tot=m0+m1;int x=0;if(m0&&m1){u32 v=(u32)dAo.get(tot);if(v>=m0){x=1;dAo.consume(m0,m1);}else dAo.consume(0,m0);}else x=(m1>0);Adec[k]=x;if(x)--r1[id];else--r0[id];}
 std::vector<u8> Bdec(ns,0),Cdec(ns,0);
 for(u32 k=0;k<ns;k++){if(!Adec[k])continue;int y=db(dBd,dB,mix(mix(3,dprevB),mix(Gd[k],(u64)(dgpB[Gd[k]]<0?2:dgpB[Gd[k]]))));Bdec[k]=y;dprevB=y;dgpB[Gd[k]]=y;}
 for(u32 k=0;k<ns;k++){if(!Adec[k]||!Bdec[k])continue;int y=db(dCd,dC,mix(mix(4,dprevC),Gd[k]));Cdec[k]=y;dprevC=y;}
 u64 mis=0;for(u32 k=0;k<ns;k++){int x=Adec[k]?(Bdec[k]?2:1):0;if(x!=Cd[k])++mis;int e=(Cd[k]==2)?((EOd[k]==0x06)?1:0):0;if(Cdec[k]!=e)++mis;}
 printf("decode mismatches=%llu %s\n",(unsigned long long)mis,mis?"FAIL":"PASS");
 // build lane
 u32 NID;memcpy(&NID,idsb.data(),4);std::vector<std::string> ids(NID);{size_t q=4;for(u32 i=0;i<NID;i++){u32 l;memcpy(&l,&idsb[q],4);q+=4;ids[i].assign((char*)&idsb[q],l);q+=l;}}
 wrt::Dict dict;dict.build(std::string((char*)dicb.data(),dicb.size()));u32 NG=grep.size()/4;const u32*GR=(const u32*)grep.data();
 std::vector<u32> rlen,roff;{size_t pp=0;while(pp<mr.size()){unsigned l=mr[pp];roff.push_back(pp+1);rlen.push_back(l);pp+=1+l;}}
 u32 NS=gseq.size()/2;const u16*GS=(const u16*)gseq.data();const u32*MI=(const u32*)mib.data();
 std::string lane;lane.reserve(alc.size());u64 exc=0;for(u32 k=0;k<NS;k++){u32 rep=GR[GS[k]];u32 i=MI[k];const u8*rec=&mr[roff[i]];unsigned l=rlen[i];int nu=Adec[k]?(Bdec[k]?2:1):0;bool nl=Cdec[k]?true:false;std::string o;dict.enc(ids[rep],nu,nl,o);if(o.size()!=l||memcmp(o.data(),rec,l)!=0){o.assign((const char*)rec,l);++exc;}lane+=o;}
 size_t diffs=0,first=(size_t)-1;size_t c=std::min(lane.size(),alc.size());for(size_t i=0;i<c;i++)if((u8)lane[i]!=alc[i]){if(first==(size_t)-1)first=i;++diffs;}if(lane.size()!=alc.size())diffs+=(lane.size()>alc.size()?lane.size()-alc.size():alc.size()-lane.size());
 printf("lane=%zu oracle=%zu diffs=%zu first=%lld exceptions=%llu -> %s\n",lane.size(),alc.size(),diffs,first==(size_t)-1?-1LL:(long long)first,(unsigned long long)exc,(lane.size()==alc.size()&&diffs==0)?"LANE PASS":"LANE FAIL");
 return (mis==0&&lane.size()==alc.size()&&diffs==0)?0:3;}
