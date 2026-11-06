// Small helpers shared by the test programs (no test framework).
#pragma once

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace syd::test
{
inline std::vector<unsigned char> readFile (const std::string& path)
{
    std::ifstream in (path, std::ios::binary);
    return { std::istreambuf_iterator<char> (in), std::istreambuf_iterator<char>() };
}

// Little-endian 24-bit two's complement word.
inline int32_t read24 (const unsigned char* p)
{
    const int32_t v = p[0] | (p[1] << 8) | (p[2] << 16);
    return (v & 0x800000) ? v - 0x1000000 : v;
}

// Counts failed checks and prints each one.
struct Checker
{
    int failures = 0;
    void expect (bool cond, const char* what)
    {
        if (! cond)
        {
            std::printf ("FAIL: %s\n", what);
            ++failures;
        }
    }
};
} // namespace syd::test
