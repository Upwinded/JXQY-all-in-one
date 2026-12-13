#pragma once

#include <cstddef>
#include <string_view>

namespace Utf8
{
inline bool isValid(std::string_view value)
{
	std::size_t index = 0;
	while (index < value.size())
	{
		unsigned char lead = static_cast<unsigned char>(value[index]);
		if (lead <= 0x7F)
		{
			index++;
			continue;
		}
		auto isContinuation = [&value](std::size_t position)
		{
			return position < value.size() &&
				(static_cast<unsigned char>(value[position]) & 0xC0) == 0x80;
		};
		if (lead >= 0xC2 && lead <= 0xDF)
		{
			if (!isContinuation(index + 1))
			{
				return false;
			}
			index += 2;
			continue;
		}
		if (lead >= 0xE0 && lead <= 0xEF)
		{
			if (index + 2 >= value.size() || !isContinuation(index + 2))
			{
				return false;
			}
			unsigned char second = static_cast<unsigned char>(value[index + 1]);
			if ((lead == 0xE0 && (second < 0xA0 || second > 0xBF)) ||
				(lead == 0xED && (second < 0x80 || second > 0x9F)) ||
				(lead != 0xE0 && lead != 0xED && (second < 0x80 || second > 0xBF)))
			{
				return false;
			}
			index += 3;
			continue;
		}
		if (lead >= 0xF0 && lead <= 0xF4)
		{
			if (index + 3 >= value.size() || !isContinuation(index + 2) ||
				!isContinuation(index + 3))
			{
				return false;
			}
			unsigned char second = static_cast<unsigned char>(value[index + 1]);
			if ((lead == 0xF0 && (second < 0x90 || second > 0xBF)) ||
				(lead == 0xF4 && (second < 0x80 || second > 0x8F)) ||
				(lead != 0xF0 && lead != 0xF4 && (second < 0x80 || second > 0xBF)))
			{
				return false;
			}
			index += 4;
			continue;
		}
		return false;
	}
	return true;
}
}
