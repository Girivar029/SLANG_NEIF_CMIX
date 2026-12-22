#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
struct Dec{const u8*d;size_t n,p=0;u64 range=0xFFFFFFFFULL,code=0,rr=0;
 Dec(const u8*b,size_t z):d(b),n(z){for(int i=0;i<4;i++)code=(code<<8)|byte();}
 u8 byte(){return p<n?d[p++]:0;}u64 get(u64 tot){rr=range/tot;u64 v=code/rr;return v<tot?v:tot-1;}
 void consume(u64 cum,u64 freq){code-=cum*rr;range=rr*freq;while(range<(1ULL<<24)){range<<=8;code=((code<<8)|byte())&0xFFFFFFFFULL;}}};
struct RLMod{std::vector<u32> f;u64 tot;RLMod():f(66,1),tot(66){} void norm(){if(tot>(1u<<18)){tot=0;for(auto&x:f){x=(x+1)>>1;if(!x)x=1;tot+=x;}}}
 u32 dec(Dec&d){u64 v=d.get(tot),cum=0;u32 s=0;for(;s<66;s++){if(cum+f[s]>v){d.consume(cum,f[s]);break;}cum+=f[s];}f[s]+=24;tot+=24;norm();if(s<65)return s+1;u32 bl=0;for(int i=0;i<5;i++){u64 b=d.get(2);d.consume(b,1);bl=(bl<<1)|(u32)b;}u32 vv=0;for(int i=0;i<(int)bl;i++){u64 b=d.get(2);d.consume(b,1);vv=(vv<<1)|(u32)b;}return 65+vv;}};
static std::vector<u8> rd(const char*p){FILE*f=fopen(p,"rb");if(!f){perror(p);exit(1);}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);std::vector<u8>b(n);if(n&&fread(b.data(),1,n,f)!=(size_t)n)exit(1);fclose(f);return b;}
static bool gv(const std::vector<u8>&b,size_t&p,u64&v){v=0;int s=0;while(p<b.size()){u8 c=b[p++];v|=(u64)(c&127)<<s;if(!(c&128))return true;s+=7;}return false;}
static std::string ApplyCase(const std::string& mw,const char*seg,size_t n){bool any=false,allup=true,firstup=(n>0),upper_after_first=false;for(size_t i=0;i<n;i++){unsigned char c=seg[i];if(c>='A'&&c<='Z'){any=true;if(i>0)upper_after_first=true;}else if(c>='a'&&c<='z'){any=true;allup=false;}}for(size_t i=0;i<n;i++){unsigned char c=seg[i];if(c>='a'&&c<='z'){firstup=false;break;}if(c>='A'&&c<='Z')break;}std::string o=mw;if(any&&allup){for(char&c:o)if(c>='a'&&c<='z')c=(char)(c-'a'+'A');}else if(firstup&&!upper_after_first){if(!o.empty()&&o[0]>='a'&&o[0]<='z')o[0]=(char)(o[0]-'a'+'A');}return o;}
int main(int argc,char**argv){
 if(argc<9){fprintf(stderr,"usage: %s T out ids corrections flag_stream id_stream group_rep groups [body]\n",argv[0]);return 2;}
 int fd=open(argv[1],O_RDONLY);if(fd<0){perror("T");return 1;}struct stat st;fstat(fd,&st);size_t tn=st.st_size;const u8*T=(const u8*)mmap(0,tn,PROT_READ,MAP_PRIVATE,fd,0);close(fd);
 auto idsb=rd(argv[3]);u32 NID;memcpy(&NID,idsb.data(),4);std::vector<std::string> ids;ids.reserve(NID);{size_t q=4;for(u32 i=0;i<NID;i++){u32 l;memcpy(&l,&idsb[q],4);q+=4;ids.emplace_back((char*)&idsb[q],l);q+=l;}}
 auto cor=rd(argv[4]);auto flags=rd(argv[5]);auto is=rd(argv[6]);auto grb=rd(argv[7]);auto gb=rd(argv[8]);const u32*GR=(const u32*)grb.data();u32 NG=grb.size()/4;
 size_t cp=0; u64 start=0; gv(cor,cp,start); u64 nextra; gv(cor,cp,nextra); std::vector<u64> extra(nextra); u64 prev=0; for(u64 i=0;i<nextra;i++){u64 d;gv(cor,cp,d);prev+=d;extra[i]=prev;}
 u64 nmiss; gv(cor,cp,nmiss); std::vector<std::pair<u64,u32>> miss(nmiss); prev=0; for(u64 i=0;i<nmiss;i++){u64 d,g;gv(cor,cp,d);gv(cor,cp,g);prev+=d;miss[i]={prev,(u32)g};}
 std::vector<std::vector<u32>> gmembers; { size_t q=4; while(q+8<=gb.size()){u32 rep,nm;memcpy(&rep,&gb[q],4);memcpy(&nm,&gb[q+4],4);q+=8;std::vector<u32> mems;mems.reserve(nm);for(u32 j=0;j<nm;j++){u32 m,c;memcpy(&m,&gb[q],4);memcpy(&c,&gb[q+4],4);q+=8;mems.push_back(m);}gmembers.push_back(std::move(mems));} }
 std::vector<u32> rawg; for(u32 g=0;g<NG;g++) if(GR[g]!=0xffffffffu) rawg.push_back(g);
 if(rawg.size()!=gmembers.size()){fprintf(stderr,"group mismatch\n");return 1;}
 std::vector<int> raw2entry(NG,-1); for(size_t i=0;i<rawg.size();i++) raw2entry[rawg[i]]=i;
 std::unordered_map<std::string,u32> rep2g;rep2g.reserve(rawg.size()*2);for(u32 g:rawg){u32 rid=GR[g];if(rid<NID)rep2g.emplace(ids[rid],g);}
 std::vector<std::pair<u64,u32>> scan; scan.reserve(27766000);
 size_t i=0,n=tn,s=(size_t)-1; int nu=0,nl=0; std::string low; low.reserve(128); size_t exi=0;
 auto flush=[&](){ if(s!=(size_t)-1 && s>=start){ auto it=rep2g.find(low); if(it!=rep2g.end()){ while(exi<extra.size()&&extra[exi]<s)++exi; if(!(exi<extra.size()&&extra[exi]==s)) scan.push_back({(u64)s,it->second}); } } s=(size_t)-1;nu=0;nl=0;low.clear(); };
 while(i<n){ unsigned char c=T[i];
   if(low.size()>64){ flush(); s=i; if(c>='a'&&c<='z'){low.push_back((char)c);nl=1;} else if(c>='A'&&c<='Z'){low.push_back((char)(c+32));nu=1;} ++i; continue; }
   if(c>='a'&&c<='z'){ if(nu>1){flush();s=i;low.push_back((char)c);nl=1;} else {if(s==(size_t)-1)s=i;low.push_back((char)c);++nl;} }
   else if(c>='A'&&c<='Z'){ if(nl>0){flush();s=i;low.push_back((char)(c+32));nu=1;} else {if(s==(size_t)-1)s=i;low.push_back((char)(c+32));++nu;} }
   else flush();
   ++i;
 }
 flush();
 std::vector<std::pair<u64,u32>> occ; occ.reserve(scan.size()+miss.size()); size_t a=0,b=0;
 while(a<scan.size()||b<miss.size()){ if(b>=miss.size()||(a<scan.size()&&scan[a].first<miss[b].first)) occ.push_back(scan[a++]); else if(a>=scan.size()||miss[b].first<scan[a].first) occ.push_back(miss[b++]); else { occ.push_back(scan[a]); ++a; ++b; } }
 u64 N=occ.size(); if(flags.size()!=N){fprintf(stderr,"flag stream size %zu != occ %llu\n",flags.size(),(unsigned long long)N);return 1;}
 // bucket occ indices by raw group in pos order
 std::vector<std::vector<u32>> bygroup(NG); for(u64 k=0;k<N;k++) bygroup[occ[k].second].push_back((u32)k);
 // read flags in occ file order (group-major, pos within group) and build group replacement occ-index lists
 size_t fi=0; std::vector<std::vector<u32>> group_repls(rawg.size()); std::vector<u8> isrep(N,0);
 for(u32 g=0;g<NG;g++){ if(bygroup[g].empty())continue; int ei=raw2entry[g]; auto&v=(ei>=0?group_repls[ei]:*(new std::vector<u32>())); for(u32 k:bygroup[g]){ if(fi>=flags.size()){fprintf(stderr,"flags short\n");return 1;} u8 fl=flags[fi++]; if(fl){ isrep[k]=1; if(ei>=0)v.push_back(k); } } }
 if(fi!=flags.size()){fprintf(stderr,"flags extra %zu/%zu\n",fi,flags.size());return 1;}
 // decode identity per group
 std::vector<u64> offs(gmembers.size()+1,0); for(size_t e=0;e<gmembers.size();e++) offs[e+1]=offs[e]+gmembers[e].size();
 std::vector<u32> freq(offs.back(),1); std::vector<u64> tot(gmembers.size()); for(size_t e=0;e<gmembers.size();e++) tot[e]=gmembers[e].size();
 Dec dd(is.data(),is.size()); RLMod rld; std::vector<u32> member_at(N,0);
 for(size_t ei=0;ei<gmembers.size();ei++){u32 nn=gmembers[ei].size(),base=(u32)offs[ei]; auto&oc=group_repls[ei]; size_t k=0;
   while(k<oc.size()){u64 tm=tot[ei],v=dd.get(tm),cum=0;u32 ix=0;for(;ix<nn;ix++){if(cum+freq[base+ix]>v){dd.consume(cum,freq[base+ix]);break;}cum+=freq[base+ix];}
     freq[base+ix]+=32;tot[ei]+=32;if(tot[ei]>(1u<<20)){u64 nt=0;for(u32 j=0;j<nn;j++){u32&f=freq[base+j];f=(f+1)>>1;if(!f)f=1;nt+=f;}tot[ei]=nt;}
     u32 rl=rld.dec(dd); u32 sym=gmembers[ei][ix]; for(u32 z=0;z<rl && k<oc.size();z++) member_at[oc[k++]]=sym;
   }
 }
 std::string out; out.reserve(tn+10000000); size_t prevp=0, applied=0;
 for(u64 k=0;k<N;k++){ if(!isrep[k])continue; u64 p=occ[k].first; u32 g=occ[k].second; u32 rid=GR[g]; u32 rw=rid<NID?(u32)ids[rid].size():0; if(p<prevp||p+rw>tn){fprintf(stderr,"bad span at %llu\n",(unsigned long long)p);return 1;} out.append((const char*)T+prevp,p-prevp); u32 sym=member_at[k]; if(sym>=NID){fprintf(stderr,"bad sym\n");return 1;} out+=ApplyCase(ids[sym],(const char*)T+p,rw); prevp=p+rw; ++applied; }
 out.append((const char*)T+prevp,tn-prevp);
 FILE*fo=fopen(argv[2],"wb");if(!fo){perror(argv[2]);return 1;}if(!out.empty()&&fwrite(out.data(),1,out.size(),fo)!=out.size()){fclose(fo);return 1;}fclose(fo);
 fprintf(stderr,"restore_onfly4: T=%zu out=%zu occ=%llu repl=%zu\n",tn,out.size(),(unsigned long long)N,applied);
 if(argc>=10){auto body=rd(argv[9]); int ok=(out.size()==body.size()&&memcmp(out.data(),body.data(),out.size())==0); printf("body %zu %s\n",body.size(),ok?"PASS":"FAIL"); return ok?0:3;}
 return 0;
}
