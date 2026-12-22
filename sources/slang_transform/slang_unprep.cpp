// SLANG inverse of the beehive prep after the SLANG body restore.
// Input files in cwd: .main_phda9prepr, .intro, .coda
// Output: enwik9
#include <cstdio>
#include <cstdlib>
#include "misc.h"
#include "article_reorder.h"
#include "phda9_preprocess.h"

int main() {
  if (std::rename(".main_phda9prepr", ".main_decomp") != 0) {
    std::perror("slang_unprep: .main_phda9prepr");
    return 1;
  }
  if (std::rename(".intro", ".intro_decomp") != 0) {
    std::perror("slang_unprep: .intro");
    return 1;
  }
  if (std::rename(".coda", ".coda_decomp") != 0) {
    std::perror("slang_unprep: .coda");
    return 1;
  }
  phda9_resto();
  ::sort();
  if (!cmtidx_inplace(".main_decomp_restored_sorted", ".cmtidx_resto", 0)) {
    std::fprintf(stderr, "slang_unprep: cmtidx inverse failed\n");
    return 1;
  }
  if (!cat(".intro_decomp", ".main_decomp_restored_sorted", "un1_d") ||
      !cat("un1_d", ".coda_decomp", ".census_resto")) {
    std::fprintf(stderr, "slang_unprep: intro/coda merge failed\n");
    return 1;
  }
  if (!census_file(".census_resto", "enwik9", 0)) {
    std::fprintf(stderr, "slang_unprep: census inverse failed\n");
    return 1;
  }
  std::remove(".census_resto");
  return 0;
}
