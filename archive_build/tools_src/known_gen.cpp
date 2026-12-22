// Self-contained known-lane decoder: groupseq + group_rep + mask + case streams + ids + dict.
// Does NOT read slang_occ, aligned_occ, matched_idx, slang_memrep, rr_T, case_stream.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include "slang_side.hpp"
typedef uint8_t u8;typedef uint32_t u32;typedef uint16_t u16;typedef uint64_t u64;
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n>0?n:0);if(!o.empty()&&fread(o.data(),1,o.size(),f)!=o.size()){fclose(f);return false;}fclose(f);return true;}
namespace wrt{const u8 kCapitalized=0x40,kUppercase=0x07,kEndUpper=0x06;struct Dict{std::unordered_map<std::string,u32> bm;u32 longest=0;
 void build(const std::string&dic){int lc=0;const int B1=80,B2=B1+3840,B3=B2+40960,B4=B3+20480;std::string line;auto emit=[&](const std::string&w){if(w.size()>longest)longest=w.size();u32 b=0;if(lc<B1)b=0x80+lc;else if(lc<B2){b=0xD0+((lc-B1)/80);b+=(0x80+((lc-B1)%80))<<8;}else if(lc<B3){b=0xF0+(((lc-B2)/80)/32);b+=(0xD0+(((lc-B2)/80)%32))<<8;b+=(0x80+((lc-B2)%80))<<16;}else if(lc<B4){int j=lc-B3;b=0xF0+(j/1280);b+=(0xF0+((j/80)%16))<<8;b+=(0x80+(j%80))<<16;}bm[w]=b;++lc;};for(char c:dic){if(c>='a'&&c<='z')line+=c;else if(!line.empty()){emit(line);line.clear();}}if(!line.empty())emit(line);}
 static void eb(u32 b,std::string&o){o.push_back((char)(b&0xFF));if(b&0xFF00)o.push_back((char)((b&0xFF00)>>8));else return;if(b&0xFF0000)o.push_back((char)((b&0xFF0000)>>16));}
 bool es(const std::string&w,std::string&o)const{if(w.size()<=7)return false;u32 sz=(u32)w.size()-1;if(sz>longest)sz=longest;std::string pre=w.substr(0,sz);while(pre.size()>=7){auto it=bm.find(pre);if(it!=bm.end()){eb(it->second,o);for(size_t i=pre.size();i<w.size();++i)o.push_back(w[i]);return true;}pre.erase(pre.size()-1,1);}return false;}
 void enc(const std::string&w,int nu,bool nl,std::string&o)const{if(nu>1)o.push_back((char)kUppercase);else if(nu==1)o.push_back((char)kCapitalized);auto it=bm.find(w);if(it!=bm.end())eb(it->second,o);else if(!es(w,o))for(char c:w)o.push_back(c);if(nu>1&&nl)o.push_back((char)kEndUpper);}};}
static bool rv(const std::vector<u8>&b,size_t&p,u64&v){v=0;int s=0;while(p<b.size()){u8 c=b[p++];v|=(u64)(c&0x7f)<<s;if(!(c&0x80))return true;s+=7;}return false;}
static inline u64 mix(u64 h,u64 x){h^=x+0x9e3779b97f4a7c15ULL+(h<<6)+(h>>2);return h;}
struct CM{std::unordered_map<u64,u32> m;void add(u64 k,int b){auto it=m.find(k);if(it==m.end())m.emplace(k,b?0x10000u:1u);else{u32 v=it->second;u32 c0=v&0xFFFF,c1=v>>16;if(b)c1++;else c0++;if(c0>=60000||c1>=60000){c0=(c0+1)>>1;c1=(c1+1)>>1;}it->second=(c1<<16)|c0;}}double p1(u64 k)const{auto it=m.find(k);if(it==m.end())return 0.5;u32 v=it->second;u32 c0=v&0xFFFF,c1=v>>16;return (c1+0.5)/((double)c0+c1+1.0);}};
struct ResModel{static const int NC=10;CM cm[NC];double K=8;std::vector<int> glastg,glastr;int gl=0;
 ResModel(size_t ng,size_t nr):glastg(ng,-1),glastr(nr,-1){}
 inline void keys(u32 g,u32 r,int rl,int posb,u64 ks[NC],int&n)const{int i=0;ks[i++]=mix(0,1);ks[i++]=mix(1,(u64)gl);ks[i++]=mix(2,g);ks[i++]=mix(3,r);ks[i++]=mix(mix(4,g),gl);ks[i++]=mix(mix(5,r),gl);ks[i++]=mix(6,rl);ks[i++]=mix(mix(7,r),rl);ks[i++]=mix(mix(8,g),rl);ks[i++]=mix(9,posb);n=i;}
 inline double probs(u32 g,u32 r,int rl,int posb)const{u64 ks[NC];int n;keys(g,r,rl,posb,ks,n);double q=cm[0].p1(ks[0]);for(int i=1;i<n;i++){u32 c0=0,c1=0;auto it=cm[i].m.find(ks[i]);if(it!=cm[i].m.end()){c0=it->second&0xFFFF;c1=it->second>>16;}double m=c0+c1;if(m<=0)continue;double pi=(c1+0.5)/(m+1.0);q=pi*(m/(m+K))+q*(K/(m+K));}if(q<1e-6)q=1e-6;if(q>1-1e-6)q=1-1e-6;return q;}
 inline void upd(u32 g,u32 r,int rl,int posb,int b){u64 ks[NC];int n;keys(g,r,rl,posb,ks,n);for(int i=0;i<n;i++)cm[i].add(ks[i],b);gl=b;glastg[g]=b;glastr[r]=b;}
};
struct Opt{std::vector<u8> d;};
static void gen_assign(int k,int idx,int D,std::vector<u8>&cur,std::vector<Opt>&out){if((int)out.size()>200000)return;if(idx==k){if(D==0){Opt o;o.d=cur;out.push_back(o);}return;}for(int v=0;v<=2;v++){int nd=D-v;int rem=k-idx-1;if(nd<0||nd>2*rem)continue;cur.push_back((u8)v);gen_assign(k,idx+1,nd,cur,out);cur.pop_back();}}
static void enum_opts(u32 start,u64 len,const std::vector<u32>&B,u32 N,std::vector<Opt>&out){out.clear();u64 sb=0;for(u32 k=1;k<=16&&start+k<=N;k++){sb+=B[start+k-1];if(len<sb)break;u64 D=len-sb;if(D>2ULL*k)continue;std::vector<u8> cur;gen_assign(k,0,(int)D,cur,out);if(out.size()>200000)break;}}
int main(int argc,char**argv){
 if(argc<10){fprintf(stderr,"usage: %s ids dic mask gseq greps ex opt res out_known [oracle_known]\n",argv[0]);return 2;}
 std::vector<u8> idsb,dicb,mask,gseq,greps,exstream,optstream,resstream,alc;
 rd(argv[1],idsb);rd(argv[2],dicb);rd(argv[3],mask);rd(argv[4],gseq);rd(argv[5],greps);rd(argv[6],exstream);rd(argv[7],optstream);rd(argv[8],resstream);
 // idsb is compact repwords.bin: u32 ng; per group [u32 repid][u16 len][bytes]
 std::unordered_map<u32,std::string> rwmap; { size_t rp=0; if(idsb.size()>=4){ u32 ng; memcpy(&ng,idsb.data(),4); rp=4; for(u32 g=0;g<ng && rp+6<=idsb.size();g++){ u32 rid; u16 l; memcpy(&rid,idsb.data()+rp,4); memcpy(&l,idsb.data()+rp+4,2); rp+=6; if(rp+l>idsb.size()) break; rwmap[rid]=std::string((char*)idsb.data()+rp,l); rp+=l; } } }
 auto word_of=[&](u32 rid)->const std::string&{ static std::string empty; auto it=rwmap.find(rid); return it==rwmap.end()?empty:it->second; };
 if(argc>=11)rd(argv[10],alc);
 wrt::Dict dict;dict.build(std::string((char*)dicb.data(),dicb.size()));
 size_t NSel=gseq.size()/2;std::vector<u16> GS(NSel);memcpy(GS.data(),gseq.data(),gseq.size());u32 NG=greps.size()/4;std::vector<u32> GR(NG);memcpy(GR.data(),greps.data(),greps.size());
 std::vector<u32> B(NSel),REP(NSel),Grp(NSel);for(size_t k=0;k<NSel;k++){u32 g=GS[k];u32 rep=(g<NG)?GR[g]:0;if(!rwmap.count(rep)){fprintf(stderr,"bad rep\n");return 1;}Grp[k]=g;REP[k]=rep;std::string bs;dict.enc(word_of(rep),0,false,bs);B[k]=(u32)bs.size();}
 std::vector<u64> gaps,lens;{size_t p=0;auto var=[&]()->u64{u64 v=0;int sh=0;while(p<mask.size()){u8 c=mask[p++];v|=(u64)(c&0x7f)<<sh;if(!(c&0x80))break;sh+=7;}return v;};while(p<mask.size()){gaps.push_back(var());lens.push_back(var());}}
 size_t NE=lens.size();printf("decode: records=%zu mask_entries=%zu\n",NSel,NE);
 std::unordered_map<size_t,std::pair<u32,std::vector<u8>>> EX;{size_t p=0;u64 cnt;if(!rv(exstream,p,cnt)){fprintf(stderr,"bad ex\n");return 1;}u64 eidx=0;for(u64 i=0;i<cnt;i++){u64 d,kk;rv(exstream,p,d);eidx+=d;rv(exstream,p,kk);std::vector<u8> bytes;for(u64 t=0;t<kk;t++){u64 ln;rv(exstream,p,ln);size_t st=bytes.size();bytes.resize(st+ln);memcpy(&bytes[st],&exstream[p],ln);p+=ln;}EX[eidx]={(u32)kk,bytes};}}
 std::vector<u32> BK(NE,0);std::vector<std::vector<u8>> BD(NE);std::vector<u8> IEX(NSel,0);size_t r=0;slang_side::Dec od(optstream.data(),optstream.size());
 for(size_t ei=0;ei<NE;ei++){auto it=EX.find(ei);if(it!=EX.end()){u32 kk=it->second.first;BK[ei]=kk;for(u32 t=0;t<kk;t++)IEX[r+t]=1;r+=kk;continue;}std::vector<Opt> opts;enum_opts(r,lens[ei],B,NSel,opts);if(opts.empty()){fprintf(stderr,"no opts ei=%zu\n",ei);return 1;}u32 oi=0;if(opts.size()>1){u32 v=(u32)od.get((u32)opts.size());oi=v;od.consume(v,1);}BK[ei]=(u32)opts[oi].d.size();BD[ei]=opts[oi].d;r+=BK[ei];}
 printf("decode: consumed=%zu\n",r);if(r!=NSel){fprintf(stderr,"underrun\n");return 1;}
 ResModel dm(NG,2000000);slang_side::Dec rd(resstream.data(),resstream.size());std::vector<u8> RB(NSel,0);
 for(size_t k=0;k<NSel;k++){if(IEX[k]||BD[0].size()==0){}if(IEX[k])continue;/* need delta per record */ }
 // need per-record delta: rebuild from BK/BD by walking blocks
 std::vector<u8> drec(NSel,255);{size_t rr=0;for(size_t ei=0;ei<NE;ei++){if(EX.count(ei)){rr+=BK[ei];continue;}for(u32 t=0;t<BK[ei];t++)drec[rr+t]=BD[ei][t];rr+=BK[ei];}}
 for(size_t k=0;k<NSel;k++){if(IEX[k]||drec[k]!=1)continue;int rl=(int)word_of(REP[k]).size()>15?15:(int)word_of(REP[k]).size();double pr=dm.probs(Grp[k],REP[k],rl,0);u32 TOT=1u<<20;u32 f1=(u32)std::max(1.0,std::floor(pr*TOT+0.5)),f0=TOT-f1;u32 tot=f0+f1;u32 v=(u32)rd.get(tot);int b=(v>=f0);if(b)rd.consume(f0,f1);else rd.consume(0,f0);RB[k]=(u8)b;dm.upd(Grp[k],REP[k],rl,0,b);}
 std::string lane;lane.reserve(alc.size());r=0;
 for(size_t ei=0;ei<NE;ei++){auto it=EX.find(ei);if(it!=EX.end()){lane.append((const char*)it->second.second.data(),it->second.second.size());r+=it->second.first;continue;}for(u32 t=0;t<BK[ei];t++){u8 d=BD[ei][t];int nu=(d==0?0:(d==1?(RB[r+t]?2:1):2));bool nl=(d==2);std::string o;dict.enc(word_of(REP[r+t]),nu,nl,o);lane+=o;}r+=BK[ei];}
 size_t c=std::min(lane.size(),alc.size()),diff=0,first=(size_t)-1;for(size_t i=0;i<c;i++)if((u8)lane[i]!=alc[i]){if(first==(size_t)-1)first=i;++diff;}
 if(lane.size()!=alc.size())diff+=(lane.size()>alc.size()?lane.size()-alc.size():alc.size()-lane.size());
 FILE*of=fopen(argv[9],"wb");if(of){fwrite(lane.data(),1,lane.size(),of);fclose(of);}
 printf("SELFCONTAINED lane=%zu oracle=%zu diffs=%zu first=%lld -> %s\n",lane.size(),alc.size(),diff,first==(size_t)-1?-1LL:(long long)first,(lane.size()==alc.size()&&diff==0)?"LANE PASS":"LANE FAIL");
 if(argc<11){printf("wrote %s bytes=%zu\n",argv[9],lane.size());return 0;}
 return (lane.size()==alc.size()&&diff==0)?0:3;}
