// Serialize the verified 5-layer lane: counts + per-layer forced/ordered ids + group runlen.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cmath>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "/tmp/opencode/slang_side.hpp"
typedef uint8_t u8;typedef uint16_t u16;typedef uint32_t u32;typedef uint64_t u64;
static void* mp(const char*p,size_t&n){int fd=open(p,O_RDONLY);if(fd<0){perror(p);exit(1);}struct stat st;fstat(fd,&st);n=st.st_size;void*m=mmap(0,n,PROT_READ,MAP_PRIVATE,fd,0);if(m==MAP_FAILED){perror(p);exit(1);}close(fd);return m;}
static bool rd(const char*p,std::vector<u8>&o){FILE*f=fopen(p,"rb");if(!f)return false;fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);size_t r=fread(o.data(),1,n,f);(void)r;fclose(f);return true;}
static int bitlen(u64 g){int b=0;while(g){++b;g>>=1;}return b;}
struct NF{std::vector<u64> f;u64 tot;explicit NF(size_t n):f(n,1),tot(n){}void add(int s){f[s]+=16;tot+=16;if(tot>(1u<<20)){tot=0;for(auto&v:f){v=(v+1)>>1;if(!v)v=1;tot+=v;}}}int dec(slang_side::Dec&d){u64 v=d.get(tot);u64 c=0;int s=0;for(;s<(int)f.size();s++){if(c+f[s]>v)break;c+=f[s];}d.consume(c,f[s]);add(s);return s;}};
struct R{u32 id,len,scope;};
int main(int argc,char**argv){
 std::vector<u8> cb;rd("hier_cl625.bin",cb);u32 NG=cb.size()/2;const u16*C=(const u16*)cb.data();
 std::vector<u32> roots(NG);for(u32 g=0;g<NG;g++)roots[g]=C[g];std::vector<u32> rs=roots;std::sort(rs.begin(),rs.end());rs.erase(std::unique(rs.begin(),rs.end()),rs.end());u32 NS=rs.size();std::vector<u32> par(NG);for(u32 g=0;g<NG;g++)par[g]=(u32)(std::lower_bound(rs.begin(),rs.end(),roots[g])-rs.begin());
 u32 W=(NS+4)/5;std::vector<u32> n1(NG);for(u32 g=0;g<NG;g++)n1[g]=par[g]/W;
 size_t an=0;const u8*B=(const u8*)mp("/tmp/opencode/analyze/aligned_occ.bin",an);size_t N=an/21;
 std::vector<u32> G,Rl;std::vector<u32> artStart;artStart.push_back(0);
 size_t i=0;while(i<N){u32 a;memcpy(&a,B+i*21+4,4);size_t j=i;while(j<N){u32 aa;memcpy(&aa,B+j*21+4,4);if(aa!=a)break;u32 g;memcpy(&g,B+j*21,4);size_t e=j+1;while(e<N){u32 g2,a2;memcpy(&g2,B+e*21,4);memcpy(&a2,B+e*21+4,4);if(a2!=a||g2!=g)break;++e;}G.push_back(g);Rl.push_back((u32)(e-j));j=e;}i=j;artStart.push_back((u32)G.size());}
 u32 T=G.size(),NA=artStart.size()-1;std::vector<u64> freq(NG,0);for(u32 g:G)freq[g]++;
 std::vector<u32> n2(NG),n3(NG),n4(NG);u32 c2=0,c3=0,c4=0;
 std::vector<u32> groupsOfL1[5];for(u32 g=0;g<NG;g++)groupsOfL1[n1[g]].push_back(g);
 std::vector<u32> children2[5];for(u32 a=0;a<5;a++){auto&v=groupsOfL1[a];std::sort(v.begin(),v.end(),[&](u32 x,u32 y){return freq[x]>freq[y]||(freq[x]==freq[y]&&x<y);});u32 k=(u32)v.size();u32 parts=std::min<u32>(5,k?k:1);for(u32 p=0;p<parts;p++){u32 s=(u32)((u64)k*p/parts),e=(u32)((u64)k*(p+1)/parts);for(u32 j=s;j<e;j++)n2[v[j]]=c2;children2[a].push_back(c2);++c2;}}
 std::vector<std::vector<u32>> groupsOfL2(c2);for(u32 g=0;g<NG;g++)groupsOfL2[n2[g]].push_back(g);
 std::vector<u32> children3[c2];for(u32 a=0;a<c2;a++){auto&v=groupsOfL2[a];std::sort(v.begin(),v.end(),[&](u32 x,u32 y){return freq[x]>freq[y]||(freq[x]==freq[y]&&x<y);});u32 k=(u32)v.size();u32 parts=std::min<u32>(5,k?k:1);for(u32 p=0;p<parts;p++){u32 s=(u32)((u64)k*p/parts),e=(u32)((u64)k*(p+1)/parts);for(u32 j=s;j<e;j++)n3[v[j]]=c3;children3[a].push_back(c3);++c3;}}
 std::vector<std::vector<u32>> groupsOfL3(c3);for(u32 g=0;g<NG;g++)groupsOfL3[n3[g]].push_back(g);
 std::vector<u32> children4[c3];std::vector<std::vector<u32>> groupsOfL4;
 for(u32 a=0;a<c3;a++){auto&v=groupsOfL3[a];std::sort(v.begin(),v.end(),[&](u32 x,u32 y){return freq[x]>freq[y]||(freq[x]==freq[y]&&x<y);});u32 k=(u32)v.size();u32 parts=std::min<u32>(5,k?k:1);for(u32 p=0;p<parts;p++){u32 s=(u32)((u64)k*p/parts),e=(u32)((u64)k*(p+1)/parts);std::vector<u32> grp;for(u32 j=s;j<e;j++){n4[v[j]]=c4;grp.push_back(v[j]);}children4[a].push_back(c4);groupsOfL4.push_back(grp);++c4;}}
 u32 maxid[6]={0,5,c2,c3,c4,NG};
 // encode
 slang_side::Enc eC,eO,eR;NF BLC(40),RL(40);
 u64 orderRuns=0;
 for(u32 ai=0;ai<NA;ai++){u32 st=artStart[ai],en=artStart[ai+1];
  std::vector<u32> cnt(NG,0),present;for(u32 t=st;t<en;t++){u32 g=G[t];if(cnt[g]==0)present.push_back(g);cnt[g]+=Rl[t];}
  std::sort(present.begin(),present.end());
  // counts c>1 (presence free)
  for(u32 g:present){u64 v=cnt[g]-1;int bl=bitlen(v);u64 cum=0;for(int k=0;k<bl;k++)cum+=BLC.f[k];eC.encode(cum,BLC.f[bl],BLC.tot);BLC.add(bl);if(bl)for(int k=bl-1;k>=0;--k)eC.encode((v>>k)&1,1,2);}
  // runlen per group run
  for(u32 t=st;t<en;t++){u64 v=Rl[t]-1;int bl=bitlen(v);u64 cum=0;for(int k=0;k<bl;k++)cum+=RL.f[k];eR.encode(cum,RL.f[bl],RL.tot);RL.add(bl);if(bl)for(int k=bl-1;k>=0;--k)eR.encode((v>>k)&1,1,2);}
  // layer order
  for(int L=1;L<=5;L++){std::vector<R> rr;u32 scope=0;int prevParent=-1,prevId=-1;
   for(u32 t=st;t<en;t++){u32 g=G[t];int parent,id;
    if(L==1){parent=0;id=n1[g];}else if(L==2){parent=n1[g];id=n2[g];}else if(L==3){parent=n2[g];id=n3[g];}else if(L==4){parent=n3[g];id=n4[g];}else{parent=n4[g];id=(int)g;}
    if((int)parent!=prevParent){++scope;prevParent=parent;prevId=-1;}
    if(id!=prevId){rr.push_back({(u32)id,Rl[t],scope});prevId=id;}else rr.back().len+=Rl[t];}
   std::vector<u32> remL(maxid[L],0);for(auto&r:rr)remL[r.id]+=r.len;
   size_t k=0;while(k<rr.size()){u32 sc=rr[k].scope;size_t e=k+1;while(e<rr.size()&&rr[e].scope==sc)++e;
    std::vector<u32> ids;for(size_t x=k;x<e;x++)if(std::find(ids.begin(),ids.end(),rr[x].id)==ids.end())ids.push_back(rr[x].id);
    std::vector<u8> seen(ids.size(),0);u32 seenCount=0,sdist=(u32)ids.size();
    size_t modeIx=0;for(size_t y=1;y<ids.size();y++)if(remL[ids[y]]>remL[ids[modeIx]])modeIx=y;
    bool defUniq=true;for(size_t y=0;y<ids.size();y++)if(y!=modeIx&&remL[ids[y]]==remL[ids[modeIx]])defUniq=false;
    for(size_t x=k;x<e;x++){u32 id=rr[x].id,len=rr[x].len;auto it=std::find(ids.begin(),ids.end(),id);size_t ix=it-ids.begin();
     u64 sum=0;u32 c=0;for(u32 pid:ids)if(remL[pid]>=len&&(!defUniq||pid!=ids[modeIx])){sum+=remL[pid];++c;}
     bool lastUnseen=(!seen[ix]&&seenCount+1==sdist);bool def=(defUniq&&ix==modeIx);
     if(!(def||sdist==1||lastUnseen||c==0||c==1)){u64 cum=0;for(u32 pid:ids){if(pid==id)break;if(remL[pid]>=len&&(!defUniq||pid!=ids[modeIx]))cum+=remL[pid];}eO.encode(cum,remL[id],(u32)sum);++orderRuns;}
     if(!seen[ix]){seen[ix]=1;++seenCount;}remL[id]-=len;}
    k=e;}
  }
 }
 auto sC=eC.finish(),sO=eO.finish(),sR=eR.finish();size_t tot=sC.size()+sO.size()+sR.size();
 printf("counts=%zu order=%zu runlen=%zu TOTAL=%zu (%.3f MB) orderRuns=%llu\n",sC.size(),sO.size(),sR.size(),tot,tot/1048576.0,(unsigned long long)orderRuns);
 // verify decode
 slang_side::Dec dC(sC.data(),sC.size()),dO(sO.data(),sO.size()),dR(sR.data(),sR.size());NF DBLC(40),DRL(40);
 u64 bad=0;
 for(u32 ai=0;ai<NA;ai++){u32 st=artStart[ai],en=artStart[ai+1];
  std::vector<u32> cnt0(NG,0),present;for(u32 t=st;t<en;t++){u32 g=G[t];if(cnt0[g]==0)present.push_back(g);cnt0[g]+=Rl[t];}
  std::sort(present.begin(),present.end());std::vector<u32> cnt(NG,0);
  for(u32 g:present){int bl=DBLC.dec(dC);u64 v=0;for(int k=0;k<bl;k++){u64 b=dC.get(2);dC.consume(b,1);v=(v<<1)|b;}cnt[g]=(u32)(v+1);}
  std::vector<u32> drl;for(u32 t=st;t<en;t++){int bl=DRL.dec(dR);u64 v=0;for(int k=0;k<bl;k++){u64 b=dR.get(2);dR.consume(b,1);v=(v<<1)|b;}drl.push_back((u32)(v+1));}
  for(int L=1;L<=5;L++){std::vector<R> rr;u32 scope=0;int prevParent=-1,prevId=-1;u32 t=st;
   for(u32 ti=st;ti<en;ti++){u32 g=G[ti];int parent,id;
    if(L==1){parent=0;id=n1[g];}else if(L==2){parent=n1[g];id=n2[g];}else if(L==3){parent=n2[g];id=n3[g];}else if(L==4){parent=n3[g];id=n4[g];}else{parent=n4[g];id=(int)g;}
    if((int)parent!=prevParent){++scope;prevParent=parent;prevId=-1;}
    if(id!=prevId){rr.push_back({(u32)id,drl[ti-st],scope});prevId=id;}else rr.back().len+=drl[ti-st];}
   (void)t;
   std::vector<u32> remL(maxid[L],0);for(auto&r:rr)remL[r.id]+=r.len;
   size_t k=0;while(k<rr.size()){u32 sc=rr[k].scope;size_t e=k+1;while(e<rr.size()&&rr[e].scope==sc)++e;
    std::vector<u32> ids;for(size_t x=k;x<e;x++)if(std::find(ids.begin(),ids.end(),rr[x].id)==ids.end())ids.push_back(rr[x].id);
    std::vector<u8> seen(ids.size(),0);u32 seenCount=0,sdist=(u32)ids.size();
    size_t modeIx=0;for(size_t y=1;y<ids.size();y++)if(remL[ids[y]]>remL[ids[modeIx]])modeIx=y;
    bool defUniq=true;for(size_t y=0;y<ids.size();y++)if(y!=modeIx&&remL[ids[y]]==remL[ids[modeIx]])defUniq=false;
    for(size_t x=k;x<e;x++){u32 id=rr[x].id,len=rr[x].len;auto it=std::find(ids.begin(),ids.end(),id);size_t ix=it-ids.begin();
     u64 sum=0;u32 c=0;for(u32 pid:ids)if(remL[pid]>=len&&(!defUniq||pid!=ids[modeIx])){sum+=remL[pid];++c;}
     bool lastUnseen=(!seen[ix]&&seenCount+1==sdist);bool def=(defUniq&&ix==modeIx);
     u32 got=id;
     if(!(def||sdist==1||lastUnseen||c==0||c==1)){u64 v=dO.get((u32)sum);u64 cum=0;got=0xffffffffu;for(u32 pid:ids){if(remL[pid]>=len&&(!defUniq||pid!=ids[modeIx])){if(cum+remL[pid]>v){got=pid;dO.consume(cum,remL[pid]);break;}cum+=remL[pid];}}}
     else { if(def)got=ids[modeIx]; else if(sdist==1)got=ids[0]; else if(lastUnseen){for(size_t y=0;y<ids.size();y++)if(!seen[y]){got=ids[y];break;}} else if(c==1){for(u32 pid:ids)if(remL[pid]>=len&&(!defUniq||pid!=ids[modeIx])){got=pid;break;}} }
     if(got!=id)++bad;
     if(!seen[ix]){seen[ix]=1;++seenCount;}remL[id]-=len;}
    k=e;}
  }
 }
 printf("decode bad=%llu -> %s\n",(unsigned long long)bad,bad?"FAIL":"PASS");
 {FILE*f=fopen(argv[1],"wb");u64 L[3]={sC.size(),sO.size(),sR.size()};fwrite(L,8,3,f);fwrite(sC.data(),1,sC.size(),f);fwrite(sO.data(),1,sO.size(),f);fwrite(sR.data(),1,sR.size(),f);fclose(f);}
 return bad?3:0;}
