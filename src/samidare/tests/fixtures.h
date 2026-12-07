#ifndef SAMIDARE_TEST_FIXTURES_H
#define SAMIDARE_TEST_FIXTURES_H
#include <array>
#include <cstdint>
#include <fstream>
#include <string>
#include <unistd.h>

inline unsigned TestADC(unsigned chip, unsigned sample, unsigned channel)
{ return (chip * 137 + sample * 41 + channel * 31) % 1024; }

inline std::array<std::uint8_t, 60> Frame(unsigned chip, unsigned sample, std::uint64_t time)
{
   std::array<std::uint8_t, 60> frame{};
   frame[0] = frame[1] = frame[4] = frame[9] = 0xaf;
   frame[5] = frame[8] = frame[13] = frame[56] = frame[57] = 0xfa;
   frame[12] = 0xff;
   frame[2] = frame[58] = chip;
   frame[3] = frame[59] = sample;
   for (unsigned word = 0; word < 3; ++word) {
      frame[6 + 4 * word] = time >> (40 - 16 * word);
      frame[7 + 4 * word] = time >> (32 - 16 * word);
   }
   for (unsigned ch = 0; ch < 32; ++ch)
      for (unsigned bit = 0; bit < 10; ++bit)
         frame[16 + (ch * 10 + bit) / 8] |=
            ((TestADC(chip, sample, ch) >> (9 - bit)) & 1) << (7 - (ch * 10 + bit) % 8);
   return frame;
}

struct Capture {
   std::string path;
   std::ofstream output;
   explicit Capture(const std::string &name)
      : path("/tmp/samidare-" + std::to_string(getpid()) + "-" + name + ".bin"),
        output(path, std::ios::binary) {}
   void Add(unsigned chip, unsigned sample, std::uint64_t time) {
      const auto bytes = Frame(chip, sample, time);
      output.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
   }
   void Wave(unsigned chip, unsigned length, std::uint64_t start) {
      for (unsigned i = 0; i < length; ++i) Add(chip, i, start + i * 32);
   }
   void Close() { output.close(); }
   ~Capture() { output.close(); std::remove(path.c_str()); }
};
#endif
