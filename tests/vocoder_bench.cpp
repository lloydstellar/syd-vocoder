// CPU cost of syd::Vocoder: processes 60 s of 96 kHz noise (both inputs) and prints
// the time per second of audio. Not a ctest test; run build/syd_vocoder_bench.
#include "core/vocoder.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

int main()
{
    constexpr int rate = syd::Vocoder::audioRate;
    constexpr int seconds = 60;
    constexpr int block = 256;

    // Deterministic white noise, about 0.25 FS, from a 32-bit LCG.
    std::vector<syd::Vocoder::Word> mod (rate), car (rate), out (rate);
    uint32_t x = 12345;
    for (int i = 0; i < rate; ++i)
    {
        x = x * 1664525u + 1013904223u;
        mod[static_cast<std::size_t> (i)] = static_cast<int32_t> (x >> 8) / 4 - 0x200000;
        x = x * 1664525u + 1013904223u;
        car[static_cast<std::size_t> (i)] = static_cast<int32_t> (x >> 8) / 4 - 0x200000;
    }

    syd::Vocoder v;
    v.setEmphasis (true);
    int64_t checksum = 0;
    double best = 1e9, total = 0;
    for (int s = 0; s < seconds; ++s)
    {
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < rate; i += block)
            v.process (mod.data() + i, car.data() + i, out.data() + i, block);
        const double dt = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        total += dt;
        best = dt < best ? dt : best;
        checksum += out[static_cast<std::size_t> (s * 997)];
    }
    std::printf ("Vocoder, one instance, %d s of 96 kHz audio: mean %.3f ms, best %.3f ms per second "
                 "of audio (%.2f %% / %.2f %% of one core); checksum %lld\n",
                 seconds, 1000 * total / seconds, 1000 * best, 100 * total / seconds, 100 * best,
                 static_cast<long long> (checksum));
    return 0;
}
