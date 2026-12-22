#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
static unsigned char* mapro(const char*p,size_t*n){int fd=open(p,O_RDONLY);if(fd<0){perror(p);exit(1);}struct stat s;fstat(fd,&s);*n=s.st_size;void*m=mmap(0,*n,PROT_READ,MAP_PRIVATE,fd,0);if(m==MAP_FAILED){perror("mmap");exit(1);}return (unsigned char*)m;}
static bool rv(const std::vector<unsigned char>&b,size_t&p,unsigned long long&v){v=0;int s=0;while(p<b.size()){unsigned char c=b[p++];v|=(unsigned long long)(c&0x7f)<<s;if(!(c&0x80))return true;s+=7;}return false;}
static bool rd(const char*p,std::vector<unsigned char>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);size_t g=fread(o.data(),1,o.size(),f);fclose(f);return g==o.size();}
struct Occ{size_t tp;uint32_t off,len;};
static int ctx(const unsigned char*fin,size_t F,size_t fp,const unsigned char*enc,size_t Ep,size_t tp,size_t rl){int s=0,n=0;for(size_t k=1;k<=8;++k){if(tp<k||fp<k)break;++n;if(enc[tp-k]==fin[fp-k])++s;}for(size_t k=0;k<8;++k){if(tp+rl+k>=Ep||fp+rl+k>=F)break;++n;if(enc[tp+rl+k]==fin[fp+rl+k])++s;}return n?s*16/n:16;}
int main(int argc,char**argv){
  if(argc!=7){fprintf(stderr,"usage: %s final encT runs memrep out_mask out_known\n",argv[0]);return 2;}
  size_t F,E;unsigned char*fin=mapro(argv[1],&F);unsigned char*enc=mapro(argv[2],&E);
  std::vector<unsigned char> runs,mr;if(!rd(argv[3],runs)||!rd(argv[4],mr))return 1;
  // build occurrences
  std::vector<Occ> occ; occ.reserve(mr.size()/3+1);
  size_t rp=0,q=0;unsigned long long prev=0;
  while(rp<runs.size()){unsigned long long gap,len;if(!rv(runs,rp,gap)||!rv(runs,rp,len))break;unsigned long long st=prev+gap,end=st+len;prev=end;size_t pos=st;
    while(pos<end){if(q>=mr.size())break;uint32_t l=mr[q++];if(q+l>mr.size())break;occ.push_back({pos,(uint32_t)q,l});q+=l;pos+=l;}}
  fprintf(stderr,"occ %zu\n",occ.size());
  // phase 1: offset samples every STEP tool bytes
  const size_t STEP=50000;
  std::vector<std::pair<size_t,long long>> samp;
  long long off=0; bool have=false;
  for(size_t i=0;i<occ.size();){
    size_t target=occ[i].tp;
    // advance i to first occurrence >= target handled by loop below
    size_t tp=occ[i].tp; const unsigned char* r=&mr[occ[i].off]; size_t rl=occ[i].len;
    size_t pre=std::min<size_t>(16,tp);
    size_t al=pre+rl+16; if(tp-pre+al>E)al=E-(tp-pre);
    const unsigned char* a=enc+(tp-pre);
    long long pred=have? (long long)tp+off : 0;
    bool found=false;size_t fp=0;
    for(unsigned long long W=have?262144:0; W<=(1ull<<26); W = (W?W*4:1ull<<24)){
      long long lo,hi;
      if(!have){lo=0;hi=(long long)F-(long long)al;}
      else{lo=pred-(long long)W; if(lo<0)lo=0; hi=pred+(long long)W; if(hi+(long long)al>(long long)F)hi=(long long)F-(long long)al; if(hi<lo)break;}
      if(hi>=lo){void*f=memmem(fin+lo,(size_t)(hi-lo)+al,a,al); if(f){fp=(unsigned char*)f-fin+pre;found=true;break;}}
      if(!have)break;
    }
    if(found){off=(long long)fp-(long long)tp;have=true;samp.push_back({tp,off});}
    // advance to next sample target
    size_t nxt=tp+STEP;
    while(i<occ.size()&&occ[i].tp<nxt)++i;
  }
  fprintf(stderr,"samples %zu off_first %lld off_last %lld\n",samp.size(),samp.empty()?0:samp.front().second,samp.empty()?0:samp.back().second);
  if(samp.empty()){fprintf(stderr,"no samples\n");return 1;}
  // phase 2
  FILE*om=fopen(argv[5],"wb");FILE*ok=fopen(argv[6],"wb");if(!om||!ok){perror("out");return 1;}
  std::vector<unsigned char> mask(F,0);
  size_t si=0;size_t matched=0,fail=0;size_t last_end=0;unsigned long long ones=0;int worst=16;
  for(size_t i=0;i<occ.size();++i){
    size_t tp=occ[i].tp;const unsigned char*r=&mr[occ[i].off];size_t rl=occ[i].len;
    while(si+1<samp.size()&&samp[si+1].first<=tp)++si;
    long long o;
    if(tp<samp[0].first)o=samp[0].second;
    else if(si+1>=samp.size())o=samp.back().second;
    else{double f=(double)(tp-samp[si].first)/(double)(samp[si+1].first-samp[si].first);o=(long long)(samp[si].second+(samp[si+1].second-samp[si].second)*f);}
    long long pred=(long long)tp+o;size_t bestp=SIZE_MAX;int bestsc=16;long long bestd=0;
    size_t pre=std::min<size_t>(16,tp); size_t post=16; if(tp+rl+post>E) post=E-(tp+rl);
    size_t al=pre+rl+post; const unsigned char* a=enc+(tp-pre);
    for(unsigned long long W=512;W<=262144;W*=4){
      long long lo=pred-(long long)W;if(lo<0)lo=0;long long hi=pred+(long long)W;if(hi+(long long)al>(long long)F)hi=(long long)F-(long long)al;if(hi<lo)break;
      void* f=memmem(fin+lo,(size_t)(hi-lo)+al,a,al);
      if(f){bestp=(unsigned char*)f-fin+pre;break;}
    }
    if(bestp==SIZE_MAX){
      long long lo=pred-65536;if(lo<0)lo=0;long long hi=pred+65536;if(hi+(long long)rl>(long long)F)hi=(long long)F-(long long)rl;
      int bsc=-1;
      for(long long p=lo;p<=hi;++p){if(memcmp(fin+p,r,rl))continue;int sc=ctx(fin,F,p,enc,E,tp,rl);long long d=p-pred;if(d<0)d=-d;if(sc>=12&&(bsc<0||sc>bsc||(sc==bsc&&d<bestd))){bestp=p;bestd=d;bsc=sc;}}
    }
    if(bestp==SIZE_MAX){++fail;continue;}
    if(bestp<last_end){++fail;continue;}
    if(bestsc<worst)worst=bestsc;
    memset(mask.data()+bestp,1,rl);ones+=rl;++matched;last_end=bestp+rl;
    fwrite(fin+bestp,1,rl,ok);
  }
  for(size_t p=0;p<F;){size_t c=std::min<size_t>(1<<20,F-p);fwrite(mask.data()+p,1,c,om);p+=c;}
  fclose(om);fclose(ok);
  printf("occ=%zu matched=%zu fail=%zu ones=%llu worst_ctx=%d F=%zu\n",occ.size(),matched,fail,ones,worst,F);
  return 0;
}
