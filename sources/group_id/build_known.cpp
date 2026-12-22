#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include "/tmp/opencode/slang_side.hpp"
typedef uint8_t u8;typedef uint32_t u32;typedef uint16_t u16;typedef uint64_t u64;
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n>0?n:0);if(!o.empty()&&fread(o.data(),1,o.size(),f)!=o.size()){fclose(f);return false;}fclose(f);return true;}
namespace wrt{const u8 kCapitalized=0x40,kUppercase=0x07,kEndUpper=0x06;struct Dict{std::unordered_map<std::string,u32> bm;u32 longest=0;
 void build(const std::string&dic){int lc=0;const int B1=80,B2=B1+3840,B3=B2+40960,B4=B3+20480;std::string line;auto emit=[&](const std::string&w){if(w.size()>longest)longest=w.size();u32 b=0;if(lc<B1)b=0x80+lc;else if(lc<B2){b=0xD0+((lc-B1)/80);b+=(0x80+((lc-B1)%80))<<8;}else if(lc<B3){b=0xF0+(((lc-B2)/80)/32);b+=(0xD0+(((lc-B2)/80)%32))<<8;b+=(0x80+((lc-B2)%80))<<16;}else if(lc<B4){int j=lc-B3;b=0xF0+(j/1280);b+=(0xF0+((j/80)%16))<<8;b+=(0x80+(j%80))<<16;}bm[w]=b;++lc;};for(char c:dic){if(c>='a'&&c<='z')line+=c;else if(!line.empty()){emit(line);line.clear();}}if(!line.empty())emit(line);}
 static void eb(u32 b,std::string&o){o.push_back((char)(b&0xFF));if(b&0xFF00)o.push_back((char)((b&0xFF00)>>8));else return;if(b&0xFF0000)o.push_back((char)((b&0xFF0000)>>16));}
 bool es(const std::string&w,std::string&o)const{if(w.size()<=7)return false;u32 sz=(u32)w.size()-1;if(sz>longest)sz=longest;std::string pre=w.substr(0,sz);while(pre.size()>=7){auto it=bm.find(pre);if(it!=bm.end()){eb(it->second,o);for(size_t i=pre.size();i<w.size();++i)o.push_back(w[i]);return true;}pre.erase(pre.size()-1,1);}return false;}
 void enc(const std::string&w,int nu,bool nl,std::string&o)const{if(nu>1)o.push_back((char)kUppercase);else if(nu==1)o.push_back((char)kCapitalized);auto it=bm.find(w);if(it!=bm.end())eb(it->second,o);else if(!es(w,o))for(char c:w)o.push_back(c);if(nu>1&&nl)o.push_back((char)kEndUpper);}};}
static void pv(std::vector<u8>&o,u64 v){while(v>=128){o.push_back((u8)((v&0x7f)|0x80));v>>=7;}o.push_back((u8)v);}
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
int main(){
 std::vector<u8> idsb,dicb,mr,mi,mg,mask,alc,gseq,greps;rd("/home/girivar029/slang_project/_keep/fullbody/slang_ids.bin",idsb);rd("/home/girivar029/slang_project/_keep/fullbody/english.dic",dicb);rd("/home/girivar029/slang_project/_keep/fullbody/slang_memrep.bin",mr);rd("/home/girivar029/slang_project/_keep/fullbody/aligned_mask_runs.bin",mask);rd("/home/girivar029/slang_project/_keep/fullbody/aligned_known_clean.bin",alc);rd("/tmp/opencode/casework/known_groupseq.bin",gseq);rd("/tmp/opencode/casework/group_rep.bin",greps);
 u32 NID;memcpy(&NID,idsb.data(),4);std::vector<std::string> ids(NID);{size_t q=4;for(u32 i=0;i<NID;i++){u32 l;memcpy(&l,&idsb[q],4);q+=4;ids[i].assign((char*)&idsb[q],l);q+=l;}}
 wrt::Dict dict;dict.build(std::string((char*)dicb.data(),dicb.size()));
 size_t NSel=gseq.size()/2;std::vector<u16> GS(NSel);memcpy(GS.data(),gseq.data(),gseq.size());u32 NG=greps.size()/4;std::vector<u32> GR(NG);memcpy(GR.data(),greps.data(),greps.size());
 std::vector<u32> B(NSel),L(NSel),REP(NSel),Grp(NSel);std::vector<u8> ACT(NSel),END(NSel);std::vector<const u8*> REC(NSel);
 std::vector<u32> rlen,roff;{size_t p=0;while(p<mr.size()){unsigned l=mr[p];roff.push_back(p+1);rlen.push_back(l);p+=1+l;}}
 std::vector<u32> idx(NSel); // actual record index for L/bytes comes from matched_idx; re-read
 std::vector<u8> mib;rd("/home/girivar029/slang_project/_keep/compact/matched_idx.bin",mib);const u32*MI=(const u32*)mib.data();
 for(u32 k=0;k<NSel;k++){u32 g=GS[k];u32 rep=(g<NG)?GR[g]:0;if(rep>=NID){fprintf(stderr,"bad rep k=%u g=%u\n",k,g);return 1;}Grp[k]=g;REP[k]=rep;u32 i=MI[k];if(i>=rlen.size()){fprintf(stderr,"bad idx\n");return 1;}idx[k]=i;L[k]=rlen[i];const u8*rec=&mr[roff[i]];REC[k]=rec;ACT[k]=(rec[0]==0x40)?1:((rec[0]==0x07)?2:0);END[k]=(L[k]&&rec[L[k]-1]==0x06)?1:0;std::string bs;dict.enc(ids[rep],0,false,bs);B[k]=(u32)bs.size();}
 // parse mask entries
 std::vector<u64> gaps,lens;{size_t p=0;auto var=[&]()->u64{u64 v=0;int sh=0;while(p<mask.size()){u8 c=mask[p++];v|=(u64)(c&0x7f)<<sh;if(!(c&0x80))break;sh+=7;}return v;};while(p<mask.size()){gaps.push_back(var());lens.push_back(var());}}
 size_t NE=lens.size();printf("records=%zu mask_entries=%zu NG=%u\n",NSel,NE,NG);
 // ENCODER: align blocks by actual L, classify exceptions, find true option
 std::vector<u8> isexc(NE,0);std::vector<u32> exk(NE,0);std::vector<std::vector<u8>> exbytes(NE);
 std::vector<int> trueopt(NE,-1);std::vector<u32> truek(NE,0);std::vector<std::vector<u8>> trued(NE);
 size_t r=0;u64 excblocks=0,optblocks=0;double optbits=0;
 for(size_t ei=0;ei<NE;ei++){u64 len=lens[ei];u32 kt=0;u64 s=0;while(r+kt<NSel&&s<len){s+=L[r+kt];++kt;}if(s!=len){fprintf(stderr,"block len mismatch ei=%zu r=%zu len=%llu s=%llu\n",ei,r,(unsigned long long)len,(unsigned long long)s);return 1;}
   std::vector<u8> dv(kt);bool exc=false;for(u32 t=0;t<kt;t++){int d=(int)L[r+t]-(int)B[r+t];if(d<0||d>2){exc=true;break;}dv[t]=(u8)d;int x=ACT[r+t],e=END[r+t];if(d==0&&x!=0)exc=true;if(d==1&&x==0)exc=true;if(d==2&&!(x==2&&e))exc=true;if(d==1&&x==2&&e)exc=true;}
   if(!exc){std::vector<Opt> opts;enum_opts(r,len,B,NSel,opts);int fi=-1;for(size_t oi=0;oi<opts.size();oi++)if((u32)opts[oi].d.size()==kt&&std::equal(opts[oi].d.begin(),opts[oi].d.end(),dv.begin())){fi=(int)oi;break;}if(fi<0){exc=true;}else{trueopt[ei]=fi;truek[ei]=kt;trued[ei]=dv;if(opts.size()>1){++optblocks;optbits+=log2((double)opts.size());}}}
   if(exc){isexc[ei]=1;exk[ei]=kt;for(u32 t=0;t<kt;t++)for(u32 z=0;z<L[r+t];z++)exbytes[ei].push_back(REC[r+t][z]);++excblocks;}
   r+=kt;
 }
 if(r!=NSel){fprintf(stderr,"record underrun r=%zu\n",r);return 1;}
 printf("enc: excblocks=%llu excbytes=",(unsigned long long)excblocks);u64 eb=0;for(size_t i=0;i<NE;i++)eb+=exbytes[i].size();printf("%llu optblocks=%llu optbits=%.0f (%.1fKB)\n",(unsigned long long)eb,(unsigned long long)optblocks,optbits,optbits/8/1024);
 // exception stream
 std::vector<u8> exstream;pv(exstream,excblocks);size_t prev=0;
 for(size_t ei=0;ei<NE;ei++)if(isexc[ei]){pv(exstream,ei-prev);prev=ei;pv(exstream,exk[ei]);for(u32 t=0;t<exk[ei];t++){pv(exstream,L[ei/*not used*/]);break;}}
 // redo exception stream properly: need L per record in block; store lengths
 exstream.clear();pv(exstream,excblocks);prev=0;{size_t rr=0;for(size_t ei=0;ei<NE;ei++){if(!isexc[ei]){ // advance rr by truek
       // truek known only for non-exc? truek set when !exc; for exc exk set
       rr+=truek[ei];continue;}pv(exstream,ei-prev);prev=ei;pv(exstream,exk[ei]);u32 kk=exk[ei];u64 off=0;for(u32 t=0;t<kk;t++){ // find record index rr+t; L available
         u32 lenr=L[rr+t];pv(exstream,lenr);for(u32 z=0;z<lenr;z++)exstream.push_back(REC[rr+t][z]);off+=lenr;}rr+=kk;}}
 // option stream
 slang_side::Enc oe;for(size_t ei=0;ei<NE;ei++)if(!isexc[ei]){std::vector<Opt> opts;enum_opts(0,0,B,0,opts);/*placeholder*/}
 // (rebuild option stream with correct start positions)
 std::vector<u8> optstream;{slang_side::Enc oe;size_t rr=0;for(size_t ei=0;ei<NE;ei++){if(isexc[ei]){rr+=exk[ei];continue;}std::vector<Opt> opts;enum_opts(rr,lens[ei],B,NSel,opts);if(opts.size()>1){u32 oi=(u32)trueopt[ei];oe.encode(oi,1,(u32)opts.size());}rr+=truek[ei];}optstream=oe.finish();}
 printf("exstream=%zu optstream=%zu\n",exstream.size(),optstream.size());
 {FILE*f=fopen("/tmp/opencode/casework/known_ex.bin","wb");fwrite(exstream.data(),1,exstream.size(),f);fclose(f);f=fopen("/tmp/opencode/casework/known_opt.bin","wb");fwrite(optstream.data(),1,optstream.size(),f);fclose(f);}
 // DECODER PART: parse exception list
 std::unordered_map<size_t,std::pair<u32,std::vector<u8>>> EX;{size_t p=0;u64 cnt;rv(exstream,p,cnt);u64 eidx=0;for(u64 i=0;i<cnt;i++){u64 d;rv(exstream,p,d);eidx+=d;u64 kk;rv(exstream,p,kk);std::vector<u8> bytes;for(u64 t=0;t<kk;t++){u64 ln;rv(exstream,p,ln);size_t st=bytes.size();bytes.resize(st+ln);memcpy(&bytes[st],&exstream[p],ln);p+=ln;}EX[eidx]={ (u32)kk,bytes };}}
 // parse blocks -> derived d
 std::vector<u8> DD(NSel,255);std::vector<u8> IEX(NSel,0);std::vector<u32> BK(NE,0);std::vector<std::vector<u8>> BD(NE);r=0;size_t pp=0;slang_side::Dec od(optstream.data(),optstream.size());u64 dblocks=0;
 for(size_t ei=0;ei<NE;ei++){auto it=EX.find(ei);if(it!=EX.end()){u32 kk=it->second.first;BK[ei]=kk;for(u32 t=0;t<kk;t++)IEX[r+t]=1;r+=kk;continue;}std::vector<Opt> opts;enum_opts(r,lens[ei],B,NSel,opts);if(opts.empty()){fprintf(stderr,"decode no options ei=%zu r=%zu\n",ei,r);return 1;}u32 oi=0;if(opts.size()>1){u32 v=(u32)od.get((u32)opts.size());oi=v;od.consume(v,1);}auto&d=opts[oi].d;BK[ei]=(u32)d.size();BD[ei]=d;for(size_t t=0;t<d.size();t++)DD[r+t]=d[t];r+=d.size();++dblocks;}
 printf("dec: consumed=%zu dblocks=%llu exc_recs=",r,(unsigned long long)dblocks);u64 excr=0;for(size_t i=0;i<NSel;i++)if(IEX[i])++excr;printf("%llu\n",(unsigned long long)excr);
 // residual encode/decode (side-only contexts)
 ResModel encm(NG,NID);slang_side::Enc re;u64 nres=0;
 for(size_t k=0;k<NSel;k++){if(IEX[k]||DD[k]!=1)continue;int b=(ACT[k]==2)?1:0;int rl=(int)ids[REP[k]].size()>15?15:(int)ids[REP[k]].size();int posb=0;double pr=encm.probs(Grp[k],REP[k],rl,posb);u32 TOT=1u<<20;u32 f1=(u32)std::max(1.0,std::floor(pr*TOT+0.5)),f0=TOT-f1;u32 tot=f0+f1;if(b)re.encode(f0,f1,tot);else re.encode(0,f0,tot);encm.upd(Grp[k],REP[k],rl,posb,b);++nres;}
 std::vector<u8> resstream=re.finish();{FILE*f=fopen("/tmp/opencode/casework/known_res.bin","wb");fwrite(resstream.data(),1,resstream.size(),f);fclose(f);}
 ResModel decm(NG,NID);slang_side::Dec rd(resstream.data(),resstream.size());std::vector<u8> RB(NSel,0);u64 mis=0;
 for(size_t k=0;k<NSel;k++){if(IEX[k]||DD[k]!=1)continue;int rl=(int)ids[REP[k]].size()>15?15:(int)ids[REP[k]].size();int posb=0;double pr=decm.probs(Grp[k],REP[k],rl,posb);u32 TOT=1u<<20;u32 f1=(u32)std::max(1.0,std::floor(pr*TOT+0.5)),f0=TOT-f1;u32 tot=f0+f1;u32 v=(u32)rd.get(tot);int b=(v>=f0);if(b)rd.consume(f0,f1);else rd.consume(0,f0);RB[k]=(u8)b;if(b!=(ACT[k]==2?1:0))++mis;decm.upd(Grp[k],REP[k],rl,posb,b);}
 printf("residual n=%llu bytes=%zu mis=%llu\n",(unsigned long long)nres,resstream.size(),(unsigned long long)mis);
 // reconstruct lane from decoded blocks
 std::string lane;lane.reserve(alc.size());u64 badgen=0;r=0;
 for(size_t ei=0;ei<NE;ei++){auto it=EX.find(ei);if(it!=EX.end()){lane.append((const char*)it->second.second.data(),it->second.second.size());r+=it->second.first;continue;}
   for(u32 t=0;t<BK[ei];t++){u8 d=BD[ei][t];int nu=(d==0?0:(d==1?(RB[r+t]?2:1):2));bool nl=(d==2);std::string o;dict.enc(ids[REP[r+t]],nu,nl,o);if((u32)o.size()!=B[r+t]+d){++badgen;}lane+=o;}
   r+=BK[ei];
 }
 size_t diffs=0,first=(size_t)-1;size_t c=std::min(lane.size(),alc.size());for(size_t i=0;i<c;i++)if((u8)lane[i]!=alc[i]){if(first==(size_t)-1)first=i;++diffs;}
 if(lane.size()!=alc.size()){diffs+= (lane.size()>alc.size()?lane.size()-alc.size():alc.size()-lane.size());}
 printf("lane=%zu oracle=%zu diffs=%zu first=%lld badgen=%llu -> %s\n",lane.size(),alc.size(),diffs,first==(size_t)-1?-1LL:(long long)first,(unsigned long long)badgen,(lane.size()==alc.size()&&diffs==0)?"LANE PASS":"LANE FAIL");
 printf("CASE SIDE: ex=%zu opt=%zu resid=%zu total=%zu bytes (%.3f MB)\n",exstream.size(),optstream.size(),resstream.size(),exstream.size()+optstream.size()+resstream.size(),(exstream.size()+optstream.size()+resstream.size())/1e6);
 return 0;}
