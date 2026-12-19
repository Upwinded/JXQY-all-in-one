#pragma once

#include <cstddef>
#include <cstdint>

namespace MapTranslucency
{
// MAP V3 flag for an optional bitset after the 10-byte tiles. Bits are
// row-major (x + y * width), least significant bit first in each byte.
inline constexpr int Flag = 0x02;
inline constexpr std::uint8_t ActorOpacity = 102;
inline constexpr std::uint8_t EffectOpacity = 128;

constexpr std::size_t byteCount(std::size_t tileCount)
{
    return (tileCount + 7) / 8;
}

inline bool isMarked(const std::uint8_t* bits, std::size_t tileIndex)
{
    return (bits[tileIndex / 8] & (1u << (tileIndex % 8))) != 0;
}

inline void mark(std::uint8_t* bits, std::size_t tileIndex)
{
    bits[tileIndex / 8] |= static_cast<std::uint8_t>(1u << (tileIndex % 8));
}
}
