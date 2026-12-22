// SLANG compact side-info codecs (C++ port of slant_side_proto.py).
// Range coder is LZMA-style carry propagating; models are adaptive (inc 32).
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>
#include <string>

namespace slang_side {

class Enc {
 public:
  void encode(uint64_t cum, uint64_t freq, uint64_t tot) {
    uint64_t r = range_ / tot;
    low_ += cum * r; range_ = r * freq;
    while (range_ < (1ULL << 24)) { range_ <<= 8; shift(); }
  }
  std::vector<uint8_t> finish() {
    for (int i = 0; i < 5; ++i) shift();
    return std::vector<uint8_t>(out_.begin() + 1, out_.end());
  }
 private:
  void shift() {
    if (low_ < 0xFF000000ULL || low_ > 0xFFFFFFFFULL) {
      uint8_t carry = (uint8_t)(low_ >> 32), t = cache_;
      do { out_.push_back((uint8_t)(t + carry)); t = 0xFF; } while (--cs_ != 0);
      cache_ = (uint8_t)((low_ >> 24) & 0xFF);
    }
    ++cs_; low_ = (low_ & 0x00FFFFFFULL) << 8;
  }
  uint64_t low_ = 0, range_ = 0xFFFFFFFFULL;
  uint8_t cache_ = 0; uint64_t cs_ = 1; std::vector<uint8_t> out_;
};

class Dec {
 public:
  explicit Dec(const uint8_t* d, size_t n) : d_(d), n_(n) {
    for (int i = 0; i < 4; ++i) code_ = (code_ << 8) | byte();
  }
  uint64_t get(uint64_t tot) {
    rr_ = range_ / tot; uint64_t v = code_ / rr_;
    return v < tot ? v : tot - 1;
  }
  void consume(uint64_t cum, uint64_t freq) {
    code_ -= cum * rr_; range_ = rr_ * freq;
    while (range_ < (1ULL << 24)) { range_ <<= 8; code_ = ((code_ << 8) | byte()) & 0xFFFFFFFFULL; }
  }
 private:
  uint8_t byte() { return p_ < n_ ? d_[p_++] : 0; }
  const uint8_t* d_; size_t n_; size_t p_ = 0;
  uint64_t range_ = 0xFFFFFFFFULL, code_ = 0, rr_ = 0;
};

// Adaptive frequency model; cum() is O(n).  n is small (groups, 4097).
struct Freq {
  std::vector<uint64_t> f; uint64_t tot;
  explicit Freq(size_t n) : f(n, 1), tot(n) {}
  uint64_t cum(size_t s) const { uint64_t c = 0; for (size_t i = 0; i < s; ++i) c += f[i]; return c; }
  size_t find(uint64_t v) const {
    uint64_t c = 0;
    for (size_t i = 0; i < f.size(); ++i) { if (c + f[i] > v) return i; c += f[i]; }
    return f.size() - 1;
  }
  void add(size_t s) { f[s] += 32; tot += 32; }
};

// ---------------- membership ----------------
// member_of: sparse word id -> group (ids 0..N-1 in first-occurrence order).
inline std::vector<uint8_t> membership_encode(
    uint32_t N, uint32_t NG, const std::vector<int32_t>& group_of) {
  Enc enc; uint64_t c0[2] = {1, 1}, t0 = 2; Freq lab(NG);
  for (uint32_t i = 0; i < N; ++i) {
    int b = group_of[i] >= 0 ? 1 : 0;
    enc.encode(b == 1 ? c0[0] : 0, c0[b], t0); c0[b] += 1; t0 += 1;
    if (b) { size_t g = (size_t)group_of[i]; enc.encode(lab.cum(g), lab.f[g], lab.tot); lab.add(g); }
  }
  return enc.finish();
}
inline std::vector<int32_t> membership_decode(
    const uint8_t* d, size_t n, uint32_t N, uint32_t NG) {
  Dec dec(d, n); uint64_t c0[2] = {1, 1}, t0 = 2; Freq lab(NG);
  std::vector<int32_t> out(N, -1);
  for (uint32_t i = 0; i < N; ++i) {
    uint64_t v = dec.get(t0); int b = (v >= c0[0]) ? 1 : 0;
    dec.consume(b == 1 ? c0[0] : 0, c0[b]); c0[b] += 1; t0 += 1;
    if (b) {
      uint64_t x = dec.get(lab.tot); size_t g = lab.find(x);
      dec.consume(lab.cum(g), lab.f[g]); lab.add(g); out[i] = (int32_t)g;
    }
  }
  return out;
}

// ---------------- mask gaps ----------------
inline std::vector<uint8_t> mask_encode(const std::vector<uint32_t>& gaps, uint32_t cap = 4096) {
  Enc enc; Freq m((size_t)cap + 1);
  for (uint32_t x : gaps) {
    size_t s = x < cap ? x : cap;
    enc.encode(m.cum(s), m.f[s], m.tot); m.add(s);
    if (s == cap) for (int sh = 24; sh >= 0; sh -= 8) enc.encode((x >> sh) & 0xFF, 1, 256);
  }
  return enc.finish();
}
inline std::vector<uint32_t> mask_decode(const uint8_t* d, size_t n, size_t count, uint32_t cap = 4096) {
  Dec dec(d, n); Freq m((size_t)cap + 1); std::vector<uint32_t> out; out.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    uint64_t v = dec.get(m.tot); size_t s = m.find(v);
    dec.consume(m.cum(s), m.f[s]); m.add(s);
    if (s == cap) {
      uint32_t x = 0;
      for (int k = 0; k < 4; ++k) { uint64_t b = dec.get(256); dec.consume(b, 1); x = (x << 8) | (uint32_t)b; }
      out.push_back(x);
    } else out.push_back((uint32_t)s);
  }
  return out;
}

}  // namespace slang_side
