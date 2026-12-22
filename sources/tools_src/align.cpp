#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>
#include <algorithm>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
static size_t fsz(const char*p){struct stat s; if(stat(p,&s)) return 0; return (size_t)s.st_size;}
static unsigned char* mapro(const char*p,size_t*n){int fd=open(p,O_RDONLY); if(fd<0){perror(p);exit(1);} struct stat s;fstat(fd,&s);*n=s.st_size;void*m=mmap(0,*n,PROT_READ,MAP_PRIVATE,fd,0);if(m==MAP_FAILED){perror("mmap");exit(1);}return (unsigned char*)m;}
static bool rv(const std::vector<unsigned char>&b,size_t&p,unsigned long long&v){v=0;int s=0;while(p<b.size()){unsigned char c=b[p++];v|=(unsigned long long)(c&0x7f)<<s;if(!(c&0x80))return true;s+=7;}return false;}
static bool rd(const char*p,std::vector<unsigned char>&o){FILE*f=fopen(p,"rb");if(!f){perror(p);return false;}fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);o.resize(n);size_t g=fread(o.data(),1,o.size(),f);fclose(f);return g==o.size();}
static int ctxscore(const unsigned char* fin,size_t F,size_t fp,const unsigned char* enc,size_t Ep,size_t tp,size_t rl){
  int s=0,n=0;
  for(size_t k=1;k<=8;++k){ if(tp<k||fp<k) break; ++n; if(enc[tp-k]==fin[fp-k]) ++s; }
  for(size_t k=0;k<8;++k){ if(tp+rl+k>=Ep||fp+rl+k>=F) break; ++n; if(enc[tp+rl+k]==fin[fp+rl+k]) ++s; }
  return n? (s*16/n) : 16;
}
int main(int argc,char**argv){
  if(argc!=7){fprintf(stderr,"usage: %s final encT runs memrep out_mask out_known\n",argv[0]);return 2;}
  size_t F,E; unsigned char* fin=mapro(argv[1],&F); unsigned char* enc=mapro(argv[2],&E);
  std::vector<unsigned char> runs,mr; if(!rd(argv[3],runs)||!rd(argv[4],mr)) return 1;
  FILE* om=fopen(argv[5],"wb"); FILE* ok=fopen(argv[6],"wb");
  if(!om||!ok){perror("out");return 1;}
  // buffered mask write: allocate full mask? use mmap anonymous 477MB
  unsigned char* mask=(unsigned char*)mmap(0,F,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
  if(mask==MAP_FAILED){perror("mask");return 1;}
  size_t rp=0,q=0; unsigned long long prev=0; long long off=0; size_t occ=0,matched=0,fail=0; unsigned long long ones=0; int worst=16;
  bool haveoff=false;
  std::vector<unsigned char> known;
  while(rp<runs.size()){
    unsigned long long gap,len; if(!rv(runs,rp,gap)||!rv(runs,rp,len)) break;
    unsigned long long st=prev+gap, end=st+len; prev=end; size_t pos=(size_t)st;
    while(pos<end){
      if(q>=mr.size()){fprintf(stderr,"memrep exhausted\n");break;}
      size_t rl=mr[q++]; const unsigned char* r=&mr[q]; q+=rl;
      if(q>mr.size()){fprintf(stderr,"memrep overshoot\n");break;}
      size_t tp=pos; pos+=rl; ++occ;
      if(!haveoff){
        // global search for a long anchor around the rep
        size_t pre=std::min<size_t>(16,tp);
        size_t al=pre+rl+16; if(tp-pre+al>E) al=E-(tp-pre);
        const unsigned char* a=enc+(tp-pre);
        void* f=memmem(fin,F,a,al);
        if(f){ size_t fp=(unsigned char*)f-fin; fp+=pre; off=(long long)fp-(long long)tp; haveoff=true; }
        else { // fall back to rep search
          void* g=memmem(fin,F,r,rl); if(g){ size_t fp=(unsigned char*)g-fin; off=(long long)fp-(long long)tp; haveoff=true; }
        }
      }
      if(!haveoff){ ++fail; continue; }
      long long pred=(long long)tp+off;
      size_t bestp=SIZE_MAX; int bestsc=-1; long long bestd=0;
      for(unsigned long long W=128; W<=(1ull<<22); W<<=2){
        long long lo=pred-(long long)W; if(lo<0)lo=0; long long hi=pred+(long long)W; if(hi+(long long)rl>(long long)F) hi=(long long)F-(long long)rl;
        if(hi<lo) break;
        for(long long p=lo;p<=hi;++p){
          if(memcmp(fin+p,r,rl)!=0) continue;
          int sc=ctxscore(fin,F,(size_t)p,enc,E,tp,rl);
          long long d=p-pred; if(d<0)d=-d;
          if(sc>=12 && (bestsc<0 || sc>bestsc || (sc==bestsc && d<bestd))){ bestsc=sc; bestp=(size_t)p; bestd=d; }
        }
        if(bestp!=SIZE_MAX) break;
      }
      if(bestp==SIZE_MAX){ ++fail; continue; }
      if(bestsc<worst) worst=bestsc;
      off=(long long)bestp-(long long)tp; ++matched;
      memset(mask+bestp,1,rl); ones+=rl;
      ok && fwrite(fin+bestp,1,rl,ok);
    }
  }
  // write mask in chunks
  for(size_t p=0;p<F;){ size_t c=std::min<size_t>(1<<20,F-p); if(fwrite(mask+p,1,c,om)!=c){perror("mask write");break;} p+=c; }
  fclose(om); fclose(ok);
  printf("occ=%zu matched=%zu fail=%zu ones=%llu worst_ctx=%d F=%zu E=%zu\n",occ,matched,fail,ones,worst,F,E);
  return 0;
}
