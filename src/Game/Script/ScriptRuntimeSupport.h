#pragma once

#include <functional>
#include <string>
#include <utility>

namespace ScriptRuntime
{
std::string resolveLegacyMapFolderName(const std::string& fileName);
bool ownerCheckpointCanContinue(const std::function<bool()>& ownerCheckpoint) noexcept;

class FunctionScopeExit final
{
public:
	explicit FunctionScopeExit(std::function<void()> cleanup) :
		cleanup(std::move(cleanup))
	{
	}

	~FunctionScopeExit()
	{
		run();
	}

	void run() noexcept
	{
		if (!cleanup)
		{
			return;
		}
		try
		{
			cleanup();
		}
		catch (...)
		{
		}
		cleanup = {};
	}

private:
	std::function<void()> cleanup;
};
}
