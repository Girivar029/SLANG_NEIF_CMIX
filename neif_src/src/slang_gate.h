#ifndef SLANG_GATE_H
#define SLANG_GATE_H
namespace slang_ctx { extern bool rep; extern bool active; }
namespace rep_gate { extern bool masked; extern bool prompt_feed; extern bool slang_active; }
namespace slang_prompt { void Beginn(int total); void Ende(); }
#endif
namespace rep_proj { extern bool active; extern int member_byte; extern int rep_byte; }
extern bool g_suppress_words;
