// Copyright 2015 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// 
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// 
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
// 
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// -----------------------------------------------------------------------------
//
// Limiter.

#ifndef STMLIB_DSP_LIMITER_H_
#define STMLIB_DSP_LIMITER_H_

#include "stmlib/stmlib.h"

#include <algorithm>

#include "stmlib/dsp/dsp.h"
#include "stmlib/dsp/filter.h"

namespace stmlib {

class Limiter {
 public:
  Limiter() { }
  ~Limiter() { }

  void Init() {
    peak_ = 0.5f;
  }

  // ELZ_1 port: the same sums in three loops. On the computer without -ffast-math the output
  // is the same to the bit; with it (as the modules are built) within 3e-7, two roundings
  // (work/tmp/limcmp, 5 M samples). The original's one loop kept peak_ in memory (in_out might
  // have been it) and ran a division in each sample's chain: 60 cycles a sample. Now the peak's
  // follower, the only part that waits on the sample before, runs alone with the peak in a
  // register; the samples' sums before and after it overlap, and a block whose peak stays
  // at 1 or under (the usual case: gain 1) needs no division at all.
#ifdef STMLIB_LIMITER_ORIG                  // (measuring: the original loop)
  void Process(float pre_gain, float* in_out, size_t size) {
    while (size--) {
      float s = *in_out * pre_gain;
      SLOPE(peak_, fabsf(s), 0.05f, 0.00002f);
      float gain = (peak_ <= 1.0f ? 1.0f : 1.0f / peak_);
      *in_out++ = s * gain * 0.8f;
    }
  }
#else
  void Process(float pre_gain, float* in_out, size_t size) {
    float peak = peak_;
    while (size) {
      const size_t n = size < 32 ? size : 32;
      float* __restrict x = in_out;
      float a[32], pk[32];
      for (size_t i = 0; i < n; ++i) {
        float s = x[i] * pre_gain;
        x[i] = s, a[i] = fabsf(s);
      }
      bool over = false;
      for (size_t i = 0; i < n; ++i) {
        SLOPE(peak, a[i], 0.05f, 0.00002f);
        pk[i] = peak, over |= peak > 1.0f;
      }
      if (!over) {
        for (size_t i = 0; i < n; ++i)
          x[i] = x[i] * 0.8f;               // (the gain 1)
      } else {
        for (size_t i = 0; i < n; ++i) {
          float gain = (pk[i] <= 1.0f ? 1.0f : 1.0f / pk[i]);
          x[i] = x[i] * gain * 0.8f;
        }
      }
      in_out += n, size -= n;
    }
    peak_ = peak;
  }
#endif

 // (ours: the peak, so poly.h can run two voices' limiters in one loop, the same sums)
  float &peak_state() { return peak_; }

 private:
  float peak_;

  DISALLOW_COPY_AND_ASSIGN(Limiter);
};

}  // namespace stmlib

#endif  // STMLIB_DSP_LIMITER_H_
