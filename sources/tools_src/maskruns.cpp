#include <cstdio>
#include <cstdint>
#include <vector>
#include <string>
int main(int argc,char**argv){
  if(argc!=3){fprintf(stderr,"usage: %s mask runs\n",argv[0]);return 2;}
  FILE* f=fopen(argv[1],"rb"); if(!f){perror("mask");return 1;}
  fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET);
  std::vector<unsigned char> b((size_t)n); if(fread(b.data(),1,b.size(),f)!=b.size())return 1; fclose(f);
  FILE* o=fopen(argv[2],"wb"); if(!o){perror("runs");return 1;}
  auto putv=[&](uint64_t v){ while(v>=128){ unsigned char c=(unsigned char)((v&0x7f)|0x80); fwrite(&c,1,1,o); v>>=7;} unsigned char c=(unsigned char)v; fwrite(&c,1,1,o); };
  size_t i=0, runs=0; uint64_t ones=0, prev_end=0;
  while(i<b.size()){
    while(i<b.size() && !b[i]) ++i;
    if(i>=b.size()) break;
    size_t s=i; while(i<b.size() && b[i]) ++i;
    size_t len=i-s; uint64_t gap=s-prev_end;
    putv(gap); putv(len); prev_end=s+len; ++runs; ones+=len;
  }
  fclose(o);
  fprintf(stderr,"maskruns: bytes=%zu runs=%zu ones=%llu\n",b.size(),runs,(unsigned long long)ones);
  return 0;
}
