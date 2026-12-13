#pragma once

#include <filesystem>
#include <fstream>
#include <string>

// Seed the temporary resource tree directly. On Apple, runtime writes
// target application data, while resource reads use the active pack.
inline bool writeTestResourceFixture(
	const std::filesystem::path& root,
	const std::string& relativePath,
	const std::string& contents)
{
	const auto path = root / std::filesystem::u8path(relativePath);
	std::error_code error;
	std::filesystem::create_directories(path.parent_path(), error);
	if (error)
	{
		return false;
	}
	std::ofstream output(path, std::ios::binary);
	output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
	output.close();
	return output.good();
}
