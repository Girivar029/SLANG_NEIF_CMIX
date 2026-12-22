// Build the byte mask from encT + memrep (u8 len + bytes per rep codeword).
// memrep is in stream order; we search forward from the previous codeword so
// repeated codewords stay distinct.  The result is exactly the rep spans the
// coder consumes.
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>
#include <cstring>
#include <algorithm>
int main(int argc, char** argv) {
  if (argc != 4) { fprintf(stderr, "usage: %s encT memrep mask\n", argv[0]); return 2; }
  auto rd=[](const char* p, std::string* o){ FILE* f=fopen(p,"rb"); if(!f)return false; fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET); o->resize((size_t)(n>0?n:0)); if(!o->empty()&&fread(&(*o)[0],1,o->size(),f)!=o->size()){fclose(f);return false;} fclose(f); return true; };
  std::string enc, mr;
  if (!rd(argv[1],&enc) || !rd(argv[2],&mr)) { fprintf(stderr,"read fail\n"); return 1; }
  std::string mask(enc.size(), (char)0);
  size_t p=0, sp=0, n=0;
  while (p < mr.size()) {
    size_t L=(unsigned char)mr[p++];
    if (p+L > mr.size()) { fprintf(stderr,"bad memrep\n"); return 1; }
    const char* pat=mr.data()+p;
    auto it=std::search(enc.begin()+(ptrdiff_t)sp, enc.end(), pat, pat+L);
    if (it==enc.end()) { fprintf(stderr,"memrep #[%zu] not found after %zu\n",n,sp); return 1; }
    size_t off=(size_t)(it-enc.begin());
    for (size_t i=0;i<L;++i) mask[off+i]=1;
    sp=off+L; p+=L; ++n;
  }
  FILE* f=fopen(argv[3],"wb"); if(!f) return 1;
  fwrite(mask.data(),1,mask.size(),f); fclose(f);
  size_t ones=0,runs=0; for(size_t i=0;i<mask.size();++i){ if(mask[i]){++ones; if(i==0||!mask[i-1])++runs;} }
  fprintf(stderr,"lanes2mask: entries=%zu bytes=%zu ones=%zu runs=%zu\n",n,mask.size(),ones,runs);
  return 0;
}
