// Reconstruction of the lost NEF gate definitions (isolated export).
// In the shipped coder these live in a translation unit absent from this
// tree.  Enumerated member set (runner files only):
//   slang_ctx::rep, slang_ctx::active          (assigned by the runner)
//   rep_gate::masked, ::prompt_feed, ::slang_active (assigned by the runner)
//   slang_prompt::Beginn(int), slang_prompt::Ende()
// No other translation unit in this tree references them, so plain globals
// with no-op helpers are behaviorally identical for this build.
namespace slang_ctx {
bool rep = false;
bool active = false;
}
namespace rep_gate {
bool masked = false;
bool prompt_feed = false;
bool slang_active = false;
}
namespace slang_prompt {
static int depth_ = 0;
void Beginn(int total) { (void)total; ++depth_; }
void Ende() { if (depth_ > 0) --depth_; }
}
namespace rep_proj {
bool active = false;
int member_byte = -1;
int rep_byte = -1;
}

bool g_suppress_words = false;
