#pragma once

#include <filesystem>
#include <string>
#include <system_error>

namespace OnlineUpdate
{
// Keep logical paths unchanged; use extended Windows paths only at I/O calls.
inline std::filesystem::path fileSystemPathForIo(
	const std::filesystem::path& path)
{
#if defined(_WIN32)
	const std::wstring& requested = path.native();
	if (requested.empty() || requested.rfind(L"\\\\?\\", 0) == 0 ||
		requested.rfind(L"\\\\.\\", 0) == 0)
	{
		return path;
	}
	std::error_code error;
	std::filesystem::path absolute = std::filesystem::absolute(path, error);
	if (error)
	{
		return path;
	}
	const std::wstring native = absolute.make_preferred().native();
	if (native.rfind(L"\\\\", 0) == 0)
	{
		return std::filesystem::path(L"\\\\?\\UNC\\" + native.substr(2));
	}
	return std::filesystem::path(L"\\\\?\\" + native);
#else
	return path;
#endif
}
}
