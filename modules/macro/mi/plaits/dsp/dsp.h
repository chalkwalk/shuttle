// Copyright 2016 Emilie Gillet.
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
// Utility DSP routines.

#ifndef PLAITS_DSP_DSP_H_
#define PLAITS_DSP_DSP_H_

#include "stmlib/stmlib.h"

namespace plaits {
  
static const float kSampleRate = 48000.0f;

// There is no proper PLL for I2S, only a divider on the system clock to derive
// the bit clock.
// The division ratio is set to 47 (23 EVEN, 1 ODD) by the ST libraries.
//
// Bit clock = 72000000 / 47 = 1531.91 kHz
// Frame clock = Bit clock / 32 = 47872.34 Hz
//
// That's only 4.6 cts of error, but we care!

static const float kCorrectedSampleRate = 47872.34f;
const float a0 = (440.0f / 8.0f) / kCorrectedSampleRate;

const size_t kMaxBlockSize = 24;
const size_t kBlockSize = 12;

// (local change) A step applied once a block of kBlockSize frames, made for a block of size
// frames: a one-pole's (or a decay's) coefficient c becomes 1 - (1 - c)^k, k = size / 12, so
// any block size moves as the original's 12-frame blocks did. As -expm1(k log1p(-c)) by short
// series: exact enough where it matters (small c, the long decays), and no libm (the unit's
// modules can't link its powf).
inline float BlockCoefficient(float c, size_t size) {
  if (size == kBlockSize || c <= 0.0f) {
    return c;
  }
  if (c >= 0.999f) {
    return 1.0f;
  }
  // (local change, 2026-11-05) The cases that come each block, without the series' loops (up
  // to 200 terms, a division each: thousands of cycles a voice a block on the unit): 24
  // frames, 1 - (1 - c)^2 exactly; a small c (the decays) by fixed terms, to float's precision.
  if (size == 2 * kBlockSize) {
    return c * (2.0f - c);
  }
  const float k = float(size) / float(kBlockSize);
  if (c < 0.05f) {
    // -log1p(-c) = c + c^2/2 + ... + c^6/6 (c^7/7 < 1.2e-10), then 1 - e^-y to y^5 (y < 0.11)
    const float y = k * (c + c * c * (0.5f + c * (1.0f / 3 + c * (0.25f + c * (0.2f + c * (1.0f / 6))))));
    return y * (1.0f - y * (0.5f - y * (1.0f / 6 - y * (1.0f / 24 - y * (1.0f / 120)))));
  }
  // log1p(-c) = -2 atanh(z), z = c / (2 - c) <= 0.998
  const float z = c / (2.0f - c), z2 = z * z;
  float term = z, sum = 0.0f;
  for (int n = 1; n < 200 && term > 1e-9f * z; n += 2) {
    sum += term / float(n);
    term *= z2;
  }
  // -expm1(y), y = k log1p(-c) = -2 k sum
  const float y = -2.0f * k * sum;
  float t = y, e = 0.0f;
  for (int n = 2; n < 40 && (t > 1e-9f || t < -1e-9f); ++n) {
    e += t;
    t *= y / float(n);
  }
  return -e;
}

}  // namespace plaits

#endif  // PLAITS_DSP_DSP_H_
