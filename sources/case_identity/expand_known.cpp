#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
static bool rd(const char*p,std::string&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n>0?n:0);if(!o.empty()&&fread(&o[0],1,o.size(),f)!=o.size()){fclose(f);return false;}fclose(f);return true;}
static bool rdv(const char*p,std::vector<unsigned char>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n>0?n:0);if(!o.empty()&&fread(o.data(),1,o.size(),f)!=o.size()){fclose(f);return false;}fclose(f);return true;}
namespace wrt{const u8 kCapitalized=0x40,kUppercase=0x07,kEndUpper=0x06,kEscape=0x0C;
struct Dict{std::unordered_map<std::string,u32> byte_map;u32 longest_word=0;
 void build(const std::string&dic){int lc=0;const int B1=80,B2=B1+3840,B3=B2+40960,B4=B3+20480;std::string line;
  auto emit=[&](const std::string&w){if(w.size()>longest_word)longest_word=(u32)w.size();u32 b=0;if(lc<B1)b=0x80+lc;else if(lc<B2){b=0xD0+((lc-B1)/80);b+=(0x80+((lc-B1)%80))<<8;}else if(lc<B3){b=0xF0+(((lc-B2)/80)/32);b+=(0xD0+(((lc-B2)/80)%32))<<8;b+=(0x80+((lc-B2)%80))<<16;}else if(lc<B4){int j=lc-B3;b=0xF0+(j/1280);b+=(0xF0+((j/80)%16))<<8;b+=(0x80+(j%80))<<16;}byte_map[w]=b;++lc;};
  for(size_t i=0;i<dic.size();++i){unsigned char c=(unsigned char)dic[i];if(c>='a'&&c<='z')line+=(char)c;else if(!line.empty()){emit(line);line.clear();}}if(!line.empty())emit(line);}
 static void enc_bytes(u32 b,std::string&o){o.push_back((char)(b&0xFF));if(b&0xFF00)o.push_back((char)((b&0xFF00)>>8));else return;if(b&0xFF0000)o.push_back((char)((b&0xFF0000)>>16));}
 bool enc_sub(const std::string&w,std::string&o)const{ if(w.size()<=7)return false; u32 size=(u32)w.size()-1; if(size>longest_word)size=longest_word; std::string pre=w.substr(0,size); while(pre.size()>=7){ auto it=byte_map.find(pre); if(it!=byte_map.end()){ enc_bytes(it->second,o); for(size_t i=pre.size();i<w.size();++i)o.push_back(w[i]); return true;} pre.erase(pre.size()-1,1);} return false; }
 void enc_word(const std::string&w,int nu,bool nl,std::string&o)const{if(nu>1)o.push_back((char)kUppercase);else if(nu==1)o.push_back((char)kCapitalized);auto it=byte_map.find(w);if(it!=byte_map.end())enc_bytes(it->second,o);else if(!enc_sub(w,o))for(size_t i=0;i<w.size();++i)o.push_back(w[i]);if(nu>1&&nl)o.push_back((char)kEndUpper);}
};}
struct Occ{u32 g;u64 pos;u32 s;u8 f;};
struct G{u32 rep;};
int main(){
 std::string ib,gb,ob,T,db; if(!rd("slang_ids.bin",ib)||!rd("slang_groups.bin",gb)||!rd("slang_occ.bin",ob)||!rd("rr_T.bin",T)||!rd("english.dic",db))return 1;
 u32 N;memcpy(&N,&ib[0],4);std::vector<std::string> ids;ids.reserve(N);size_t p=4;for(u32 i=0;i<N;i++){u32 l;memcpy(&l,&ib[p],4);p+=4;ids.emplace_back(ib.data()+p,l);p+=l;}
 std::vector<G> F;{size_t q=4;while(q+8<=gb.size()){G g;u32 nm;memcpy(&g.rep,&gb[q],4);memcpy(&nm,&gb[q+4],4);q+=8+8*nm;F.push_back(g);}}
 size_t rec=21,nrec=ob.size()/rec;std::vector<std::vector<Occ>> gocc;u32 maxg=0;std::vector<char> has1;
 for(size_t k=0;k<nrec;k++){const unsigned char*q=(const unsigned char*)ob.data()+k*rec;u32 g;memcpy(&g,q,4);if(g>maxg)maxg=g;}
 gocc.resize((size_t)maxg+1);has1.assign((size_t)maxg+1,0);
 for(size_t k=0;k<nrec;k++){const unsigned char*q=(const unsigned char*)ob.data()+k*rec;u32 g,a,s;memcpy(&g,q,4);memcpy(&a,q+4,4);memcpy(&s,q+8,4);u8 f=q[12];u64 pos;memcpy(&pos,q+13,8);gocc[g].push_back({g,pos,s,f});if(f)has1[g]=1;}
 std::vector<u32> glist;for(u32 g=0;g<=maxg;++g)if(has1[g])glist.push_back(g);
 std::vector<G> groups((size_t)maxg+1);for(size_t i=0;i<F.size()&&i<glist.size();++i)groups[glist[i]]=F[i];
 std::vector<u32> memid;{std::string mb;if(!rd("identity_members.bin",mb))return 1;size_t n=mb.size()/4;memid.resize(n);memcpy(memid.data(),mb.data(),mb.size());}
 size_t mi=0;std::vector<Occ> reps;std::vector<u32> rid;
 for(u32 g=0;g<=maxg;++g){auto&seq=gocc[g];if(seq.empty())continue;for(size_t j=0;j<seq.size();){auto&o=seq[j];if(!o.f){++j;continue;}u32 m=o.s;size_t k=j+1;while(k<seq.size()&&seq[k].f&&seq[k].s==m)++k;u32 id=mi<memid.size()?memid[mi++]:0;for(size_t t=j;t<k;++t){reps.push_back(seq[t]);rid.push_back(g);}j=k;}}
 std::sort(reps.begin(),reps.end(),[](const Occ&x,const Occ&y){return x.pos<y.pos;});
 // NOTE: rid is not sorted with reps; rebuild mapping by sorting tuples
 struct RR{u64 pos;u32 g,s;};std::vector<RR> rr;mi=0;
 // redo to keep g
 rr.clear();
 std::vector<std::pair<u64,u32>> v;
 // easier: recreate per-occurrence list with member id
 struct O2{u64 pos;u32 g,s,m;};std::vector<O2> oo;mi=0;
 for(u32 g=0;g<=maxg;++g){auto&seq=gocc[g];if(seq.empty())continue;for(size_t j=0;j<seq.size();){auto&o=seq[j];if(!o.f){++j;continue;}u32 mm=o.s;size_t k=j+1;while(k<seq.size()&&seq[k].f&&seq[k].s==mm)++k;u32 id=mi<memid.size()?memid[mi++]:0;for(size_t t=j;t<k;++t)oo.push_back({seq[t].pos,g,seq[t].s,id});j=k;}}
 std::sort(oo.begin(),oo.end(),[](const O2&x,const O2&y){return x.pos<y.pos;});
 // cases from memwrt (text order)
 std::vector<unsigned char> wf;rdv("slang_memwrt.bin",wf);size_t wi=0;std::vector<unsigned char> cases;std::vector<std::string> refmw;
 while(wi<wf.size()){size_t l=wf[wi++];if(!l)break;unsigned char b=wf[wi];cases.push_back(b==0x40?1:(b==0x07?2:0));refmw.emplace_back((char*)&wf[wi],l);wi+=l;}
 dad:;
 wrt::Dict dict;dict.build(db);
 std::string known,mw,mr;
 size_t m=std::min(oo.size(),cases.size());size_t mism=0;
 for(size_t k=0;k<m;k++){u32 g=oo[k].g,mem=oo[k].m,rep=groups[g].rep;int nu=cases[k];
   std::string mword=ids[mem],rword=ids[rep];
   std::string mc,rc;
   dict.enc_word(mword,nu,false,mc);
   bool nl=false;size_t rl=rword.size();u64 pos=oo[k].pos; if(pos+rl<T.size()){unsigned char c=(unsigned char)T[pos+rl]; nl=(c>='a'&&c<='z');}
   dict.enc_word(rword,nu,nl,rc);
   mw.push_back((char)(unsigned char)mc.size());mw+=mc;
   mr.push_back((char)(unsigned char)rc.size());mr+=rc;
   known+=rc;
   if(k<refmw.size() && refmw[k]!=mc)++mism;
 }
 FILE*of=fopen("known_expanded.bin","wb");if(of){fwrite(known.data(),1,known.size(),of);fclose(of);} 
 FILE*om=fopen("memwrt_expanded.bin","wb");if(om){fwrite(mw.data(),1,mw.size(),om);fclose(om);} 
 FILE*or_=fopen("memrep_expanded.bin","wb");if(or_){fwrite(mr.data(),1,mr.size(),or_);fclose(or_);} 
 printf("occ %zu known %zu mw %zu mr %zu memwrt_mismatch %zu\n",m,known.size(),mw.size(),mr.size(),mism);
 return 0;
}
