// EQ Suite — offline render tool
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   eq_offline_render <model 0..7> <freq Hz> <amp dBFS> <seconds> <out.wav>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "dsp/engine.hpp"
#include "params.hpp"

using namespace eqs;

static void writeWav(const char* path, const std::vector<float>& l,
                     const std::vector<float>& r, uint32_t sr) {
  FILE* f = std::fopen(path, "wb");
  if (!f) return;
  const uint32_t frames = static_cast<uint32_t>(l.size());
  const uint32_t dataBytes = frames * 2 * 2;
  const uint32_t riffSize = 36 + dataBytes;
  const uint16_t fmt = 1, ch = 2, bits = 16;
  const uint32_t byteRate = sr * ch * bits / 8;
  const uint16_t blockAlign = ch * bits / 8;
  std::fwrite("RIFF", 1, 4, f);
  std::fwrite(&riffSize, 4, 1, f);
  std::fwrite("WAVEfmt ", 1, 8, f);
  const uint32_t fmtSize = 16;
  std::fwrite(&fmtSize, 4, 1, f);
  std::fwrite(&fmt, 2, 1, f);
  std::fwrite(&ch, 2, 1, f);
  std::fwrite(&sr, 4, 1, f);
  std::fwrite(&byteRate, 4, 1, f);
  std::fwrite(&blockAlign, 2, 1, f);
  std::fwrite(&bits, 2, 1, f);
  std::fwrite("data", 1, 4, f);
  std::fwrite(&dataBytes, 4, 1, f);
  for (uint32_t i = 0; i < frames; ++i) {
    const int16_t a = static_cast<int16_t>(
        std::min(std::max(l[i], -1.0f), 1.0f) * 32767.0f);
    const int16_t b = static_cast<int16_t>(
        std::min(std::max(r[i], -1.0f), 1.0f) * 32767.0f);
    std::fwrite(&a, 2, 1, f);
    std::fwrite(&b, 2, 1, f);
  }
  std::fclose(f);
}

int main(int argc, char** argv) {
  if (argc < 6) {
    std::fprintf(stderr,
                 "usage: %s <model 0..7> <freq Hz> <amp dBFS> <seconds> <out.wav>\n",
                 argv[0]);
    return 2;
  }
  Shared s;
  s.set(P_MODEL, std::atoi(argv[1]));
  const float freq = static_cast<float>(std::atof(argv[2]));
  const float amp = dbToGain(static_cast<float>(std::atof(argv[3])));
  const float seconds = static_cast<float>(std::atof(argv[4]));
  const uint32_t sr = 48000;
  const int n = static_cast<int>(seconds * sr);
  std::vector<float> l(static_cast<size_t>(n)), r(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    l[static_cast<size_t>(i)] = r[static_cast<size_t>(i)] =
        amp * std::sin(2.0f * 3.14159265358979f * freq * i / sr);
  }
  Engine engine;
  engine.prepare(static_cast<float>(sr),
                 static_cast<float>(s.get(P_OVERSAMPLE)));
  engine.setControls(controlsFrom(s));
  Meters meters;
  for (int start = 0; start < n; start += 256) {
    const int block = std::min(256, n - start);
    engine.process(l.data() + start, r.data() + start, block, meters);
  }
  writeWav(argv[5], l, r, sr);
  std::printf("wrote %s (%d frames)\n", argv[5], n);
  return 0;
}
