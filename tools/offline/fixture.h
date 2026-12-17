#pragma once
#include <cstdint>
#include <vector>
namespace ac3dtsbridge::offline {
inline constexpr int burstBytes=6144;
std::vector<uint8_t> generate(bool silence=false);
void verify(const std::vector<uint8_t>& bytes);
std::vector<uint8_t> readFixture(const char* path);
}
