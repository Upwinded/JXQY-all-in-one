#pragma once

#include <array>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>

namespace ResourceDisplay
{
inline std::string valueOrUndeclared(const std::string& value)
{
	return value.empty() ? u8"未声明" : value;
}

inline std::string formatByteCount(std::uint64_t bytes)
{
	static constexpr std::array<const char*, 4> Units =
		{ "B", "KiB", "MiB", "GiB" };
	double value = static_cast<double>(bytes);
	std::size_t unitIndex = 0;
	while (value >= 1024.0 && unitIndex + 1 < Units.size())
	{
		value /= 1024.0;
		unitIndex++;
	}
	std::ostringstream text;
	if (unitIndex == 0)
	{
		text << bytes;
	}
	else
	{
		text << std::fixed << std::setprecision(value >= 100.0 ? 0 : 1)
			<< value;
	}
	text << ' ' << Units[unitIndex];
	return text.str();
}
}
