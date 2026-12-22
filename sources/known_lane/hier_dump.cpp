// 3-level hierarchy: L1 super-supergroup -> L2 supergroup -> L3 group.
// Nested cuts of the agglomerative merge tree; weighted per-article counts + forcing.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <vector>
#include <algorithm>
#include <unordered_map>
#include <queue>
#include <numeric>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
typedef uint32_t u32; typedef uint64_t u64; typedef unsigned char u8;typedef uint16_t u16;
static void* mp(const char*p,size_t&n){int fd=open(p,O_RDONLY);if(fd<0){perror(p);exit(1);}struct stat st;fstat(fd,&st);n=st.st_size;void*m=mmap(0,n,PROT_READ,MAP_PRIVATE,fd,0);if(m==MAP_FAILED){perror(p);exit(1);}close(fd);return m;}
struct E{u64 pos;u32 g,a;}; struct Run{u32 g,a;u32 rl;};
static std::vector<int> par; static int fp(int x){while(par[x]!=x){par[x]=par[par[x]];x=par[x];}return x;}
int main(){
 size_t an=0; const u8*AL=(const u8*)mp("/tmp/opencode/analyze/aligned_occ.bin",an); size_t NA=an/21;
 u32 maxg=0; for(size_t i=0;i<NA;i++){u32 g;memcpy(&g,AL+i*21,4);if(g>maxg)maxg=g;} int NG=maxg+1;
 std::vector<E> R; R.reserve(NA);
 for(size_t i=0;i<NA;i++){const u8*q=AL+i*21;u32 g,a;u64 p;memcpy(&g,q,4);memcpy(&a,q+4,4);memcpy(&p,q+13,8);R.push_back({p,g,a});}
 std::sort(R.begin(),R.end(),[](const E&x,const E&y){return x.a!=y.a?x.a<y.a:x.pos<y.pos;});
 std::vector<Run> Q; Q.reserve(7000000); std::unordered_map<u64,u32> tr; tr.reserve(3000000);
 for(size_t i=0;i<R.size();){u32 a=R[i].a;size_t j=i;u32 pg=0xffffffffu;
   while(j<R.size()&&R[j].a==a){u32 g=R[j].g;size_t e=j+1;while(e<R.size()&&R[e].a==a&&R[e].g==g)++e;
     if(pg!=0xffffffffu&&g!=pg){u64 k=((u64)std::min(pg,g)<<32)|std::max(pg,g);++tr[k];}
     Q.push_back({g,a,(u32)(e-j)});pg=g;j=e;} i=j;}
 size_t BR=Q.size(); printf("base runs=%zu\n",BR);
 par.resize(NG); std::iota(par.begin(),par.end(),0);
 std::vector<std::unordered_map<int,u32>> adj(NG);
 for(auto&kv:tr){u32 g1=(u32)(kv.first>>32),g2=(u32)kv.first;adj[g1][g2]+=kv.second;adj[g2][g1]+=kv.second;}
 struct Node{u32 w,a,b;bool operator<(Node const&o)const{return w<o.w;}};
 std::priority_queue<Node> pq; for(auto&kv:tr){u32 g1=(u32)(kv.first>>32),g2=(u32)kv.first;pq.push({kv.second,g1,g2});}
 // snapshots at internalized targets
 std::vector<u64> tgt={5927699ULL,5427699ULL,4927699ULL,4427699ULL,3927699ULL,3427699ULL,2927699ULL,2427699ULL,1927699ULL,1427699ULL,927699ULL};
 std::vector<u64> got; std::vector<std::vector<int>> snap; 
 auto snapnow=[&](u64 sr){std::vector<int> v(NG);for(int g=0;g<NG;g++)v[g]=fp(g);snap.push_back(std::move(v));got.push_back(sr);};
 u64 internal=0; size_t ti=0;
 while(ti<tgt.size()){ if(BR-internal<=tgt[ti]){snapnow(BR-internal);++ti;continue;} if(pq.empty())break;
   Node n=pq.top();pq.pop();int a=fp(n.a),b=fp(n.b);if(a==b)continue;auto ita=adj[a].find(b);u32 w=(ita==adj[a].end())?0:ita->second;if(w==0)continue;
   if(w!=n.w){pq.push({w,(u32)a,(u32)b});continue;}
   if(adj[b].size()>adj[a].size())std::swap(a,b);internal+=w;par[b]=a;
   for(auto&kv:adj[b]){int c=kv.first;if(c==a)continue;u32 ww=kv.second;auto&x=adj[a][c];x+=ww;adj[c][a]=x;pq.push({x,(u32)a,(u32)c});}
   adj[b].clear(); }
 if(ti<tgt.size()){snapnow(BR-internal);}
 printf("snapshots=%zu\n",snap.size());
 auto eval=[&](const std::vector<int>&c1v,const std::vector<int>&c2v,u64 sr1,u64 sr2){
   auto renum=[&](const std::vector<int>&v)->std::pair<std::vector<u32>,u32>{std::unordered_map<int,u32> id;std::vector<u32> o(NG);for(int g=0;g<NG;g++){int r=v[g];auto it=id.find(r);if(it==id.end()){u32 x=(u32)id.size();id[r]=x;o[g]=x;}else o[g]=it->second;}return {o,(u32)id.size()};};
   auto p1=renum(c1v), p2=renum(c2v); auto&cl1=p1.first;auto&cl2=p2.first;
   double bits1=0,bits2=0,bits3=0; u64 paid1=0,paid2=0,paid3=0,runs1=0,runs2s=0,grs=0;
   size_t i=0;
   while(i<Q.size()){u32 a=Q[i].a;size_t j=i;while(j<Q.size()&&Q[j].a==a)++j;
     std::unordered_map<u32,u32> cG,c1,c2; for(size_t t=i;t<j;t++){cG[Q[t].g]+=Q[t].rl;c1[cl1[Q[t].g]]+=Q[t].rl;c2[cl2[Q[t].g]]+=Q[t].rl;}
     auto remG=cG,rem1=c1,rem2=c2; u64 tot1=0,tot2=0; for(auto&kv:c1)tot1+=kv.second;for(auto&kv:c2)tot2+=kv.second;
     u32 p1c=(u32)c1.size(),p2c=(u32)c2.size();
     size_t t=i;
     while(t<j){u32 s1=cl1[Q[t].g];size_t e=t+1;u64 rl1=Q[t].rl;while(e<j&&cl1[Q[e].g]==s1){rl1+=Q[e].rl;++e;}
       ++runs1; u64 fil1=0;for(auto&kv:rem1)if(kv.second>=rl1)++fil1; bool fr1=(rem1[s1]==rl1)||(fil1==1)||(p1c<=1);
       if(!fr1){double P=(double)rem1[s1]/(double)tot1;bits1+=-log2(P>0?P:1e-9);++paid1;}
       size_t u=t;
       while(u<e){u32 s2=cl2[Q[u].g];size_t f=u+1;u64 rl2=Q[u].rl;while(f<e&&cl2[Q[f].g]==s2){rl2+=Q[f].rl;++f;}
         ++runs2s; u64 fil2=0; for(auto&kv:rem2)if(kv.second>=rl2&&cl1[cl2[kv.first]]==s1)++fil2; bool fr2=(rem2[s2]==rl2)||(fil2==1);
         if(!fr2){double P=(double)rem2[s2]/(double)(rem1[s1]?rem1[s1]:1);bits2+=-log2(P>0?P:1e-9);++paid2;}
         for(size_t w=u;w<f;w++){u32 g=Q[w].g,rl=Q[w].rl;++grs; u32 C=0;u64 fil3=0;for(auto&kv:remG)if(kv.second>0&&cl2[kv.first]==s2)++C;for(auto&kv:remG)if(kv.second>=rl&&cl2[kv.first]==s2)++fil3;
           bool fr3=(C<=1)||(remG[g]==rl)||(fil3==1);
           if(!fr3){double P=(double)remG[g]/(double)(rem2[s2]?rem2[s2]:1);bits3+=-log2(P>0?P:1e-9);++paid3;}
           remG[g]-=rl; if(remG[g]==0){} }
         rem2[s2]-=rl2; if(rem2[s2]==0)--p2c;
         u=f;}
       rem1[s1]-=rl1;tot1-=rl1; if(rem1[s1]==0)--p1c;
       t=e;}
     i=j;}
   printf("L1sr=%-8llu L2sr=%-8llu NS1=%-4u NS2=%-4u | L1 %.3fMB(p%llu) L2 %.3fMB(p%llu) L3 %.3fMB(p%llu) | TOTAL %.3fMB\n",
     (unsigned long long)sr1,(unsigned long long)sr2,p1.second,p2.second,bits1/8/1048576.0,(unsigned long long)paid1,bits2/8/1048576.0,(unsigned long long)paid2,bits3/8/1048576.0,(unsigned long long)paid3,(bits1+bits2+bits3)/8/1048576.0);
 };
 // choose snapshots closest to the documented best cut and dump maps
 auto closest=[&](u64 target)->size_t{size_t bi=0;u64 bd=~0ULL;for(size_t i=0;i<got.size();i++){u64 d=got[i]>target?got[i]-target:target-got[i];if(d<bd){bd=d;bi=i;}}return bi;};
 size_t fi=closest(3922104ULL), ci=closest(2425797ULL);
 auto renum=[&](const std::vector<int>&v)->std::pair<std::vector<u32>,u32>{std::unordered_map<int,u32> id;std::vector<u32> o(NG);for(int g=0;g<NG;g++){int r=v[g];auto it=id.find(r);if(it==id.end()){u32 x=(u32)id.size();id[r]=x;o[g]=x;}else o[g]=it->second;}return {o,(u32)id.size()};};
 auto p1=renum(snap[ci]), p2=renum(snap[fi]);
 printf("dump: L1sr=%llu NS1=%u ; L2sr=%llu NS2=%u\n",(unsigned long long)got[ci],p1.second,(unsigned long long)got[fi],p2.second);
 {FILE*f=fopen("/tmp/opencode/casework/hier_cl1.bin","wb");for(int g=0;g<NG;g++){u16 v=(u16)p1.first[g];fwrite(&v,2,1,f);}fclose(f);
  f=fopen("/tmp/opencode/casework/hier_cl2.bin","wb");for(int g=0;g<NG;g++){u16 v=(u16)p2.first[g];fwrite(&v,2,1,f);}fclose(f);}
 return 0;
}
