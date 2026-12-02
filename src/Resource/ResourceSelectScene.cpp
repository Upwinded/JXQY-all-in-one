#include "ResourceSelectScene.h"
#include "../Engine/Engine.h"
#include "../Engine/LogicalResolutionPolicy.h"
#include "ModReleaseAssets.h"
#include "../Component/TextLayout.h"
#include "../Game/Config/Config.h"
#include "../Platform/AndroidExternalStorage.h"
#include "../Platform/AndroidProgramUpdate.h"
#include "../Platform/MobileNetwork.h"
#include "../Resource/SemanticVersion.h"
#include "../File/log.h"
#include "../Game/Menu/ControllerPromptPresenter.h"
#include "../Input/PhysicalInputManager.h"
#include "../JxqyEngineVersion.h"
#include "../File/File.h"
#include "../File/ResourcePathSafety.h"
#include "../Update/ArtifactChecksum.h"
#include "../Update/HttpsDownload.h"
#include "../Update/ResourceDownloadPlanner.h"
#include "../../updater/DesktopProgramUpdater.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <new>
#include <set>
#include <sstream>
#include <system_error>
#include <utility>

#if defined(__ANDROID__)
#include <jni.h>
#include <SDL3/SDL_system.h>
#endif

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

#if defined(__linux__)
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#if defined(__APPLE__)
#include <TargetConditionals.h>
#if !TARGET_OS_IOS
#include "../Platform/MacProgramUpdate.h"
#endif
#endif

namespace
{
constexpr int HeaderTitleTopOffset = 8;
constexpr int HeaderSubtitleTopOffset = 41;
constexpr int HeaderActionTopOffset = 66;
constexpr int HeaderSeparatorOffset = 111;
constexpr int HeaderStatusTopOffset = 122;
constexpr int ProgramActionTopOffset = 115;
constexpr int ActionButtonHeight = 36;
constexpr int InlineDescriptionFontSize = 15;
constexpr int InlineDescriptionLineHeight = InlineDescriptionFontSize + 4;
constexpr int DescriptionSwipeThreshold = 24;
constexpr int DescriptionScrollbarWidth = 22;
constexpr int DescriptionScrollbarGap = 4;

class DescriptionScrollbar : public FlatScrollbar
{
	bool onHandleEvent(AEvent& event) override
	{
		// A drag over the list still belongs to the description thumb.
		return event.eventType == ET_MOUSEMOTION && ownsPointerInteraction(TOUCH_MOUSEID);
	}
};

constexpr int PanelListTopOffset = 152;
constexpr int CompactMobileHeaderActionTopOffset = 39;
constexpr int CompactMobileHeaderSeparatorOffset = 79;
constexpr int CompactMobileHeaderStatusTopOffset = 85;
constexpr int CompactMobilePanelListTopOffset = 101;
constexpr int CompactMobileExternalFooterHeight = 112;
constexpr int CompactMobileCreditsFooterHeight = 75;
constexpr int CompactMobileCreditsHeight = 30;
constexpr int CompactMobileExternalButtonBottomOffset = 76;
constexpr int CompactMobileExternalLinkBottomOffset = 39;
constexpr int CompactMobileItemGap = 6;
// 底部 footer 预留高度：桌面端包含制作组信息和一行外部链接按钮；
// 移动端在这些内容上方再增加外部资源开关及固定目录提示。
constexpr int DesktopPanelListAndFooterHeight = 298;
constexpr int MobilePanelListAndFooterHeight = 346;
constexpr int DetailGap = 12;
constexpr int MinimumListHeight = 104;
constexpr int NarrowDetailHeight = 96;
constexpr int DetailTitleRows = 2;
constexpr int DetailTitlePageDuration = 3500;
constexpr char MoonShadowRevisionId[] = "yycs_player_revision";
// Four 108 px actions, one 128 px update action, four 10 px gaps and the
// regular 32 px panel padding on each side need 664 px in total.
constexpr int HeaderActionCompactPanelWidth = 664;
constexpr int HeaderActionButtonWidth = 108;
constexpr int HeaderCheckUpdatesButtonWidth = 128;
constexpr int ProgramActionButtonWidth = 200;
constexpr int HeaderActionCompactButtonWidth = 88;
constexpr int HeaderActionFontSize = 17;
constexpr int HeaderActionCompactFontSize = 12;
constexpr int DisplaySettingsFrameWidth = 3;
constexpr int DisplaySettingsFirstRowTopOffset = 86;
constexpr int DisplaySettingsRowHeight = 52;
constexpr int DisplaySettingsArrowButtonWidth = 42;
constexpr int DisplaySettingsActionButtonHeight = 36;
constexpr int DisplaySettingsBottomPadding = 12;
#if defined(__ANDROID__)
// Leave space for the exit behavior hint above the status line.
constexpr int DisplaySettingsFooterSpacing = 52;
#else
constexpr int DisplaySettingsFooterSpacing = 28;
#endif
constexpr std::array<DesktopDisplayResolution, 7>
	WindowResolutionPresets =
{
	DesktopDisplayResolution{ 640, 480 },
	DesktopDisplayResolution{ 800, 600 },
	DesktopDisplayResolution{ 1024, 768 },
	DesktopDisplayResolution{ 1280, 720 },
	DesktopDisplayResolution{ 1280, 960 },
	DesktopDisplayResolution{ 1600, 900 },
	DesktopDisplayResolution{ 1920, 1080 }
};
constexpr std::uint64_t ResourceDownloadDiskHeadroom =
	64ULL * 1024ULL * 1024ULL;
constexpr int ResourceInstallItemsPerPage = 1;
constexpr const char* UpdateSourceCachePath = "update/source.ini";
constexpr const char* BackgroundImagePath =
	"engine/image/ui/resource_select/background.png";
constexpr const char* ItemFrameImagePath =
	"engine/image/ui/resource_select/item.png";
constexpr const char* SelectedItemFrameImagePath =
	"engine/image/ui/resource_select/item_selected.png";
constexpr const char* ResourceSelectTitle = u8"剑侠情缘 All-in-One";
constexpr const char* ResourceSelectSubtitle = u8"请选择资源包";
constexpr const char* EmptyResourceListPrimary = u8"未发现可用资源包";
constexpr const char* ExternalResourceCollectionInstruction =
	u8"可选，外部 MOD 读取：Android 11+ 需所有文件访问权限";
constexpr const char* ResourcePackageImportInstruction =
	u8"下载完整游戏包或增量补丁包后导入，会覆盖现有资源";
constexpr const char* CheatHelpText =
	u8"游戏内：系统 → 选项 → 作弊设置\n"
	u8"触屏可直接操作；键盘快捷键如下：\n"
	u8"Shift+F12：开启 / 关闭作弊\n"
	u8"Shift+T：切换无敌（免伤、内力/体力不减）\n"
	u8"Shift+Q：补满生命、内力、体力\n"
	u8"Shift+W：修炼武功升1级，最高10级\n"
	u8"Shift+E：角色升1级\n"
	u8"Shift+R：增加100000两银子";

bool isPlainDirectory(const std::filesystem::path& path);

bool loadCachedUpdateSources(OnlineUpdate::UpdateSources& sources)
{
	std::unique_ptr<char[]> bytes;
	int length = 0;
	if (!File::readSharedApplicationFile(
			UpdateSourceCachePath,
			bytes,
			length,
			static_cast<int>(OnlineUpdate::MaximumUpdateSourceBytes)) ||
		bytes == nullptr || length <= 0)
	{
		return false;
	}
	return OnlineUpdate::parseUpdateSources(
		std::string_view(bytes.get(), static_cast<std::size_t>(length)),
		sources);
}

void cacheUpdateSources(std::string_view sourceText)
{
	if (!sourceText.empty() &&
		sourceText.size() <= OnlineUpdate::MaximumUpdateSourceBytes)
	{
		(void)File::writeSharedApplicationFile(
			UpdateSourceCachePath,
			sourceText.data(),
			static_cast<int>(sourceText.size()));
	}
}

std::string parseInstalledCommonArtifactCrc32(
	const char* data,
	std::size_t length)
{
	OnlineUpdate::CommonPackageInstallation installation;
	return OnlineUpdate::parseCommonPackageInstallation(
		std::string_view(data, length), installation)
		? installation.installedArtifactCrc32 : std::string();
}

std::string installedCommonArtifactCrc32(
	const std::filesystem::path& writableCollectionRoot)
{
	const std::filesystem::path writableCommonRoot =
		writableCollectionRoot / "common";
	std::error_code commonStatusError;
	const std::filesystem::file_status commonStatus =
		std::filesystem::symlink_status(
			writableCommonRoot, commonStatusError);
	if (!commonStatusError && std::filesystem::exists(commonStatus))
	{
		const std::filesystem::path versionPath =
			writableCommonRoot / "version.ini";
		std::error_code versionStatusError;
		const std::filesystem::file_status versionStatus =
			std::filesystem::symlink_status(
				versionPath, versionStatusError);
		if (versionStatusError ||
			!std::filesystem::is_regular_file(versionStatus) ||
			std::filesystem::is_symlink(versionStatus))
		{
			return {};
		}
		std::error_code sizeError;
		const std::uintmax_t size =
			std::filesystem::file_size(versionPath, sizeError);
		if (sizeError || size == 0 ||
			size > OnlineUpdate::MaximumCommonVersionFileBytes)
		{
			return {};
		}
		std::string text(static_cast<std::size_t>(size), '\0');
		std::ifstream input(versionPath, std::ios::binary);
		if (!input.read(
				text.data(), static_cast<std::streamsize>(text.size())) ||
			input.gcount() != static_cast<std::streamsize>(text.size()))
		{
			return {};
		}
		return parseInstalledCommonArtifactCrc32(
			text.data(), text.size());
	}

	// If no writable override exists, the bundled common package is the
	// installed copy. File keeps the platform-specific bundled fallback here.
	std::unique_ptr<char[]> bytes;
	int length = 0;
	if (!File::readCommonResourceFile(
			"version.ini",
			bytes,
			length,
			static_cast<int>(
				OnlineUpdate::MaximumCommonVersionFileBytes)) ||
		bytes == nullptr || length <= 0)
	{
		return {};
	}
	return parseInstalledCommonArtifactCrc32(
		bytes.get(), static_cast<std::size_t>(length));
}

struct InstalledResourceState
{
	OnlineUpdate::InstalledResourceArtifactMap artifacts;
	OnlineUpdate::InstalledResourceRootMap roots;
};

InstalledResourceState installedResourceState()
{
	const auto& packs = ResourceManager::instance().getDiscoveredPacks();
	std::map<std::string, std::size_t> ownerCounts;
	for (const ResourceManager::ResourcePack& pack : packs)
	{
		const std::string gameId = OnlineUpdate::foldGameId(pack.manifest.id);
		if (!gameId.empty())
		{
			ownerCounts[gameId]++;
		}
	}

	InstalledResourceState state;
	for (const ResourceManager::ResourcePack& pack : packs)
	{
		const std::string gameId = OnlineUpdate::foldGameId(pack.manifest.id);
		if (!gameId.empty() && ownerCounts[gameId] == 1)
		{
			OnlineUpdate::InstalledResourceArtifacts artifacts;
			artifacts.fullArtifactCrc32 =
				pack.manifest.releaseMetadata.installedArtifactCrc32;
			artifacts.incrementalArtifactCrc32 =
				pack.manifest.releaseMetadata.
					installedIncrementalArtifactCrc32;
			OnlineUpdate::parseIncrementalChainReceipt(
				pack.manifest.releaseMetadata.
					installedIncrementalChainCrc32s,
				artifacts.incrementalChainCrc32s);
			try
			{
				std::error_code canonicalError;
				const std::filesystem::path root = std::filesystem::canonical(
					std::filesystem::u8path(pack.rootPath), canonicalError);
				if (!canonicalError && isPlainDirectory(root))
				{
					artifacts.supportsIncrementalUpdate = true;
					state.roots.emplace(gameId, root);
				}
			}
			catch (const std::exception&)
			{
			}
			state.artifacts.emplace(pack.manifest.id, std::move(artifacts));
		}
	}
	return state;
}

const std::string& resourceSelectVersionSubtitle(bool compact)
{
	static const std::string displayVersion =
		std::string(JxqyBuildVersion::EngineVersion) +
		(JxqyBuildVersion::ReleaseStage[0] == '\0'
			? std::string()
			: " " + std::string(JxqyBuildVersion::ReleaseStage));
	static const std::string fullSubtitle =
		std::string(ResourceSelectSubtitle) + u8" · 程序版本 " +
		displayVersion;
	static const std::string compactSubtitle =
		std::string("v") + JxqyBuildVersion::EngineVersion;
	return compact ? compactSubtitle : fullSubtitle;
}

struct ExternalLink
{
	const char* label;
	const char* compactLabel;
	const char* url;
};

constexpr std::array<ExternalLink, 4> ExternalLinks =
{{
	{ "访问作者主页", "作者主页", "https://www.upwinded.com" },
	{ "访问铁血丹心论坛", "铁血丹心", "https://tiexuedanxin.net/" },
	{ "访问剑侠情缘贴吧", "剑侠贴吧", "https://tieba.baidu.com/f?kw=%E5%89%91%E4%BE%A0%E6%83%85%E7%BC%98&ie=utf-8" },
	{ "访问GitHub仓库", "GitHub", "https://github.com/Upwinded/JXQY-all-in-one" }
}};

bool mobileResourceSelectUiEnabled()
{
#if defined(__MOBILE__) || defined(__ANDROID__)
	return true;
#elif defined(__APPLE__) && TARGET_OS_IOS
	return true;
#else
	return false;
#endif
}

bool externalResourceToggleAvailable()
{
#if defined(JXQY_TEST_ANDROID_EXTERNAL_RESOURCE_UI)
	return true;
#else
	return false;
#endif
}

bool resourcePackageImportAvailable()
{
#if defined(__ANDROID__) && \
	!defined(JXQY_TEST_ANDROID_EXTERNAL_RESOURCE_UI)
	return true;
#else
	return false;
#endif
}

bool mobileResourceFooterActionAvailable()
{
	return externalResourceToggleAvailable() ||
		resourcePackageImportAvailable();
}

const char* emptyResourceListHint()
{
#if defined(JXQY_TEST_ANDROID_EXTERNAL_RESOURCE_UI)
	return u8"请检查更新，或启用下方外部 MOD 目录";
#elif defined(__ANDROID__)
	return u8"请检查更新，或使用下方按钮导入资源包";
#elif defined(__MOBILE__) || \
	(defined(__APPLE__) && TARGET_OS_IOS)
	return u8"请检查更新下载资源";
#else
	return u8"请检查更新，或将已转换资源放入 assets 目录";
#endif
}

// 底部 footer 预留高度：Android 有外部资源开关和链接两行，
// 其它平台只保留一行外部链接按钮。
int footerReservedHeight()
{
	return mobileResourceFooterActionAvailable()
		? MobilePanelListAndFooterHeight
		: DesktopPanelListAndFooterHeight;
}

const char* releaseAssetStatusName(ModRelease::AssetReadStatus status)
{
	switch (status)
	{
	case ModRelease::AssetReadStatus::Ready:
		return "ready";
	case ModRelease::AssetReadStatus::NotDeclared:
		return "not-declared";
	case ModRelease::AssetReadStatus::UnsafePath:
		return "unsafe-path";
	case ModRelease::AssetReadStatus::InvalidRoot:
		return "invalid-root";
	case ModRelease::AssetReadStatus::EscapesPackRoot:
		return "escapes-pack-root";
	case ModRelease::AssetReadStatus::NotFound:
		return "not-found";
	case ModRelease::AssetReadStatus::NotRegularFile:
		return "not-regular-file";
	case ModRelease::AssetReadStatus::TooLarge:
		return "too-large";
	case ModRelease::AssetReadStatus::ReadFailed:
		return "read-failed";
	case ModRelease::AssetReadStatus::InvalidUtf8:
		return "invalid-utf8";
	case ModRelease::AssetReadStatus::InvalidText:
		return "invalid-text";
	case ModRelease::AssetReadStatus::InvalidImage:
		return "invalid-image";
	}
	return "unknown";
}

std::string valueOrUndeclared(const std::string& value)
{
	return value.empty() ? u8"未声明" : value;
}

std::string programTargetDisplayName(const std::string& target)
{
	if (target == "windows")
	{
		return "Windows";
	}
	if (target == "android")
	{
		return "Android";
	}
	if (target == "macos")
	{
		return "macOS";
	}
	if (target == "ios")
	{
		return "iOS";
	}
	if (target == "linux")
	{
		return "Linux";
	}
	return valueOrUndeclared(target);
}

std::string resourcePackTitle(
	const ResourceManager::ResourcePack& pack)
{
	return pack.manifest.name.empty()
		? std::string(u8"未命名资源") : pack.manifest.name;
}

std::string formatAuthorAndVersion(
	const std::string& author,
	const std::string& version)
{
	return (author.empty() ? std::string(u8"作者：未声明") : author)
		+ u8"    版本：" + valueOrUndeclared(version);
}

std::string formatOnlineAuthor(const std::string& author)
{
	if (author.empty())
	{
		return {};
	}
	return author == u8"原版" ? author : u8"作者：" + author;
}

int resourceSeriesDisplayPriority(const std::string& gameId)
{
	const std::string foldedGameId = OnlineUpdate::foldGameId(gameId);
	if (foldedGameId == "jxqy2")
	{
		return 0;
	}
	if (foldedGameId == "yycs")
	{
		return 1;
	}
	if (foldedGameId == "xjxqy")
	{
		return 2;
	}
	return foldedGameId == MoonShadowRevisionId ? 3 : 4;
}

const char* catalogDownloadFailureText(
	OnlineUpdate::HttpsDownloadStatus status)
{
	switch (status)
	{
	case OnlineUpdate::HttpsDownloadStatus::UnsupportedPlatform:
		return u8"当前平台尚未接入在线下载";
	case OnlineUpdate::HttpsDownloadStatus::InvalidUrl:
		return u8"在线目录地址无效";
	case OnlineUpdate::HttpsDownloadStatus::InvalidInput:
		return u8"在线检查参数无效";
	case OnlineUpdate::HttpsDownloadStatus::HttpError:
		return u8"服务器返回错误";
	case OnlineUpdate::HttpsDownloadStatus::SizeLimitExceeded:
		return u8"在线目录超过大小限制";
	case OnlineUpdate::HttpsDownloadStatus::Cancelled:
		return u8"检查已取消";
	case OnlineUpdate::HttpsDownloadStatus::NetworkError:
		return u8"网络连接中断或超时。请确认 Wi-Fi 或移动网络可上网，再重试";
	case OnlineUpdate::HttpsDownloadStatus::InsufficientDiskSpace:
		return u8"设备存储空间不足。请到系统设置清理空间，再返回游戏重试";
	case OnlineUpdate::HttpsDownloadStatus::DestinationAlreadyExists:
	case OnlineUpdate::HttpsDownloadStatus::DestinationUnavailable:
	case OnlineUpdate::HttpsDownloadStatus::SizeMismatch:
	case OnlineUpdate::HttpsDownloadStatus::WriteFailed:
	case OnlineUpdate::HttpsDownloadStatus::CleanupFailed:
		return u8"在线目录读取失败";
	case OnlineUpdate::HttpsDownloadStatus::UnexpectedError:
		return u8"下载过程发生未分类错误";
	case OnlineUpdate::HttpsDownloadStatus::Success:
		break;
	}
	return u8"在线目录读取失败";
}

// 有效且高于当前引擎的声明禁止进入；无效声明只提示未知风险。
std::string describePackRunStatus(const ModRelease::CompatibilityResult& compatibility)
{
	switch (compatibility.status)
	{
	case ModRelease::CompatibilityStatus::RequiresNewerEngine:
	{
		std::string text = u8"当前无法运行：需要更高引擎版本";
		if (compatibility.minimumVersion.has_value())
		{
			text += u8"（要求 ";
			text += formatSemanticVersion(*compatibility.minimumVersion);
			text += u8"）";
		}
		return text;
	}
	case ModRelease::CompatibilityStatus::InvalidMinimumEngineVersion:
		return u8"兼容性声明无效，运行结果未知";
	case ModRelease::CompatibilityStatus::InvalidCurrentEngineVersion:
		return u8"当前引擎版本无法校验，运行结果未知";
	case ModRelease::CompatibilityStatus::LegacyCompatible:
		return u8"未声明版本要求";
	case ModRelease::CompatibilityStatus::Compatible:
		return u8"兼容当前引擎版本";
	}
	return u8"版本声明可读取";
}

int clampInt(int value, int minimum, int maximum)
{
	return std::max(minimum, std::min(value, maximum));
}

FlatTextButtonStyle makeHeaderActionButtonStyle()
{
	FlatTextButtonStyle style;
	style.normal = { { 196, 162, 96, 150 }, { 34, 24, 18, 220 }, 0xFFFFE7B0 };
	style.hovered = { { 224, 190, 116, 190 }, { 58, 35, 26, 230 }, 0xFFFFFFFF };
	style.pressed = { { 238, 204, 130, 210 }, { 82, 46, 34, 230 }, 0xFFFFFFFF };
	style.borderThickness = 2;
	style.textPadding = 8;
	return style;
}

std::string foldAscii(std::string value)
{
	for (char& character : value)
	{
		if (character >= 'A' && character <= 'Z')
		{
			character = static_cast<char>(character + ('a' - 'A'));
		}
	}
	return value;
}

bool isPlainDirectory(const std::filesystem::path& path)
{
	std::error_code error;
	const std::filesystem::file_status status =
		std::filesystem::symlink_status(path, error);
	if (error || !std::filesystem::is_directory(status) ||
		std::filesystem::is_symlink(status))
	{
		return false;
	}
#if defined(_WIN32)
	const DWORD attributes = GetFileAttributesW(path.c_str());
	return attributes != INVALID_FILE_ATTRIBUTES &&
		(attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0;
#else
	return true;
#endif
}

bool removePlainOwnedDirectoryIfPresent(
	const std::filesystem::path& path)
{
	std::error_code error;
	const std::filesystem::file_status status =
		std::filesystem::symlink_status(path, error);
	if (error == std::errc::no_such_file_or_directory)
	{
		return true;
	}
	if (!error && !std::filesystem::exists(status))
	{
		return true;
	}
	if (error || !isPlainDirectory(path))
	{
		return false;
	}
	std::filesystem::remove_all(path, error);
	if (error)
	{
		return false;
	}
	const bool remains = std::filesystem::exists(path, error);
	return !error && !remains;
}

bool readDownloadPartialSize(const std::filesystem::path& path, std::uint64_t& bytes)
{
	bytes = 0;
	std::error_code error;
	const auto status = std::filesystem::symlink_status(path, error);
	if (error == std::errc::no_such_file_or_directory || (!error && !std::filesystem::exists(status)))
	{
		return true;
	}
	if (error || !std::filesystem::is_regular_file(status) ||
		!isPlainDirectory(path.parent_path()) || !isPlainDirectory(path.parent_path().parent_path()) ||
		std::filesystem::hard_link_count(path, error) != 1 || error)
	{
		return false;
	}
	bytes = std::filesystem::file_size(path, error);
	return !error;
}

bool isPlainRegularFile(const std::filesystem::path& path)
{
	std::error_code error;
	const std::filesystem::file_status status =
		std::filesystem::symlink_status(path, error);
	if (error || !std::filesystem::is_regular_file(status) ||
		std::filesystem::is_symlink(status))
	{
		return false;
	}
#if defined(_WIN32)
	const DWORD attributes = GetFileAttributesW(path.c_str());
	return attributes != INVALID_FILE_ATTRIBUTES &&
		(attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0;
#else
	return true;
#endif
}

bool calculatePlainDirectoryBytes(
	const std::filesystem::path& root,
	std::uint64_t& bytes)
{
	bytes = 0;
	if (!isPlainDirectory(root))
	{
		return false;
	}
	std::error_code error;
	for (std::filesystem::recursive_directory_iterator iterator(
			root,
			std::filesystem::directory_options::skip_permission_denied,
			error), end;
		!error && iterator != end;
		iterator.increment(error))
	{
		const std::filesystem::path path = iterator->path();
		if (iterator->is_directory(error))
		{
			if (error || !isPlainDirectory(path))
			{
				return false;
			}
			continue;
		}
		if (error || !isPlainRegularFile(path))
		{
			return false;
		}
		const std::uintmax_t fileBytes =
			std::filesystem::file_size(path, error);
		if (error || fileBytes > std::numeric_limits<std::uint64_t>::max() ||
			bytes > std::numeric_limits<std::uint64_t>::max() - fileBytes)
		{
			return false;
		}
		bytes += static_cast<std::uint64_t>(fileBytes);
	}
	return !error;
}

bool removePlainOwnedFileIfPresent(
	const std::filesystem::path& path)
{
	std::error_code error;
	const std::filesystem::file_status status =
		std::filesystem::symlink_status(path, error);
	if (error == std::errc::no_such_file_or_directory ||
		(!error && !std::filesystem::exists(status)))
	{
		return true;
	}
	if (error || !isPlainRegularFile(path))
	{
		return false;
	}
	const bool removed = std::filesystem::remove(path, error);
	return removed && !error;
}

const char* desktopProgramHelperTarget()
{
#if defined(_WIN32)
	return "win32";
#elif defined(__linux__)
	return "linux";
#else
	return "";
#endif
}

bool programUpdatePlatformAvailable()
{
	if (JxqyBuildVersion::ProgramUpdateTarget[0] == '\0')
	{
		return false;
	}
#if defined(__APPLE__) && !TARGET_OS_IOS
	return MacProgramUpdate::isConfigured();
#else
	return true;
#endif
}

bool androidProgramPackageInstallAvailable()
{
#if defined(__ANDROID__)
	return true;
#else
	return false;
#endif
}

bool iosProgramUpdatePageAvailable()
{
#if defined(__APPLE__) && TARGET_OS_IOS
	return true;
#else
	return false;
#endif
}

bool macProgramUpdateAvailable()
{
#if defined(__APPLE__) && !TARGET_OS_IOS
	return true;
#else
	return false;
#endif
}

bool canUseOnlineProgramPackage(
	const OnlineUpdate::ProgramUpdateCheck& update)
{
#if defined(__APPLE__) && !TARGET_OS_IOS
	// Sparkle only offers a package that its appcast considers newer.
	return update.hasUpdate();
#else
	return update.hasOnlinePackage();
#endif
}

struct DesktopProgramUpdatePaths
{
	std::filesystem::path releaseRoot;
	std::filesystem::path binRoot;
	std::filesystem::path helperPath;
	std::filesystem::path stagingHelperPath;
	std::filesystem::path workspacePath;
	std::filesystem::path stagingPath;
	std::filesystem::path stagingProgramPath;
	std::filesystem::path stagingEnginePath;
	std::filesystem::path stagingCommonPath;
	std::filesystem::path previousPath;
	std::filesystem::path executableName;
	std::string helperTarget;
};

bool resolveDesktopProgramUpdatePaths(DesktopProgramUpdatePaths& paths)
{
	paths = {};
	paths.helperTarget = desktopProgramHelperTarget();
	if (paths.helperTarget.empty() ||
		JxqyBuildVersion::ProgramUpdateTarget[0] == '\0')
	{
		return false;
	}

	const std::string writableAssetsRootText =
		ResourceManager::instance().getWritableResourceCollectionRoot();
	if (writableAssetsRootText.empty())
	{
		return false;
	}
	std::filesystem::path writableAssetsRoot;
	try
	{
		writableAssetsRoot = std::filesystem::absolute(
			std::filesystem::u8path(
				writableAssetsRootText)).lexically_normal();
	}
	catch (const std::exception&)
	{
		return false;
	}
	if (writableAssetsRoot.empty() || !writableAssetsRoot.has_parent_path())
	{
		return false;
	}
	paths.releaseRoot =
		ProgramUpdate::desktopProgramReleaseRoot(writableAssetsRoot);
	paths.binRoot = paths.releaseRoot / "bin";
	paths.workspacePath = paths.binRoot / ".jxqy-program-update";
	paths.stagingPath = paths.workspacePath / "staging";
	paths.stagingProgramPath =
		paths.stagingPath / "bin" / paths.helperTarget;
	paths.stagingEnginePath =
		paths.stagingPath / "assets" / "engine";
	paths.stagingCommonPath =
		paths.stagingPath / "assets" / "common";
	paths.previousPath = paths.workspacePath / "previous";
	paths.executableName = paths.helperTarget == "linux"
		? std::filesystem::path("jxqy-all-in-one")
		: std::filesystem::path("jxqy-all-in-one.exe");
	paths.helperPath = paths.binRoot / "updater" /
		paths.helperTarget /
		(paths.helperTarget == "linux"
			? std::filesystem::path("jxqy-program-updater")
			: std::filesystem::path("jxqy-program-updater.exe"));
	paths.stagingHelperPath = paths.stagingPath /
		paths.helperPath.lexically_relative(paths.releaseRoot);
	return true;
}

bool isPreparedDesktopProgramUpdate(
	const DesktopProgramUpdatePaths& paths)
{
	return isPlainDirectory(paths.workspacePath) &&
		isPlainDirectory(paths.stagingPath) &&
		isPlainDirectory(paths.stagingProgramPath) &&
		isPlainRegularFile(
			paths.stagingProgramPath / paths.executableName) &&
		isPlainRegularFile(paths.stagingHelperPath) &&
		isPlainDirectory(paths.stagingEnginePath) &&
		isPlainRegularFile(
			paths.stagingEnginePath / "font" / "font.ttf") &&
		isPlainDirectory(paths.stagingCommonPath) &&
		isPlainRegularFile(
			paths.stagingCommonPath / "version.ini");
}

bool ensurePlainUpdaterDirectory(
	const std::filesystem::path& parent,
	const std::filesystem::path& directory)
{
	if (!isPlainDirectory(parent))
	{
		return false;
	}
	std::error_code error;
	const std::filesystem::file_status status =
		std::filesystem::symlink_status(directory, error);
	if (!error && std::filesystem::exists(status))
	{
		return isPlainDirectory(directory);
	}
	if (error && error != std::errc::no_such_file_or_directory)
	{
		return false;
	}
	error.clear();
	return std::filesystem::create_directory(directory, error) &&
		!error && isPlainDirectory(directory);
}

bool refreshDesktopProgramUpdater(
	const DesktopProgramUpdatePaths& paths)
{
	if (!isPlainRegularFile(paths.stagingHelperPath))
	{
		return false;
	}
	const std::filesystem::path updaterRoot = paths.binRoot / "updater";
	if (!ensurePlainUpdaterDirectory(paths.binRoot, updaterRoot) ||
		!ensurePlainUpdaterDirectory(
			updaterRoot, paths.helperPath.parent_path()))
	{
		return false;
	}
	std::error_code error;
	const std::filesystem::file_status helperStatus =
		std::filesystem::symlink_status(paths.helperPath, error);
	if ((!error && std::filesystem::exists(helperStatus) &&
			!isPlainRegularFile(paths.helperPath)) ||
		(error && error != std::errc::no_such_file_or_directory))
	{
		return false;
	}

	std::filesystem::path temporaryPath = paths.helperPath;
	temporaryPath += ".next";
	error.clear();
	const std::filesystem::file_status temporaryStatus =
		std::filesystem::symlink_status(temporaryPath, error);
	if (!error && std::filesystem::exists(temporaryStatus))
	{
		if (!isPlainRegularFile(temporaryPath) ||
			!std::filesystem::remove(temporaryPath, error) || error)
		{
			return false;
		}
	}
	else if (error && error != std::errc::no_such_file_or_directory)
	{
		return false;
	}
	error.clear();
	if (!std::filesystem::copy_file(
			paths.stagingHelperPath, temporaryPath,
			std::filesystem::copy_options::none, error) || error)
	{
		return false;
	}
#if defined(__linux__)
	std::filesystem::permissions(
		temporaryPath,
		std::filesystem::perms::owner_all |
			std::filesystem::perms::group_read |
			std::filesystem::perms::group_exec |
			std::filesystem::perms::others_read |
			std::filesystem::perms::others_exec,
		std::filesystem::perm_options::replace,
		error);
	if (error)
	{
		std::error_code cleanupError;
		std::filesystem::remove(temporaryPath, cleanupError);
		return false;
	}
#endif
#if defined(_WIN32)
	if (!MoveFileExW(
			temporaryPath.c_str(),
			paths.helperPath.c_str(),
			MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
	{
		const DWORD replaceError = GetLastError();
		GameLog::write(
			"ResourceSelectScene: updater replacement failed: %lu\n",
			static_cast<unsigned long>(replaceError));
		std::error_code cleanupError;
		std::filesystem::remove(temporaryPath, cleanupError);
		return false;
	}
#else
	std::filesystem::rename(temporaryPath, paths.helperPath, error);
	if (error)
	{
		std::error_code cleanupError;
		std::filesystem::remove(temporaryPath, cleanupError);
		return false;
	}
#endif
	return isPlainRegularFile(paths.helperPath);
}

bool startDesktopProgramUpdater(
	const DesktopProgramUpdatePaths& paths)
{
	if (!refreshDesktopProgramUpdater(paths))
	{
		return false;
	}
#if defined(_WIN32)
	const std::wstring commandLine =
		L"\"" + paths.helperPath.wstring() +
		L"\" --release-root \"" + paths.releaseRoot.wstring() +
		L"\" --target " +
		std::wstring(paths.helperTarget.begin(), paths.helperTarget.end()) +
		L" --wait-pid " + std::to_wstring(GetCurrentProcessId());
	std::vector<wchar_t> mutableCommand(
		commandLine.begin(), commandLine.end());
	mutableCommand.push_back(L'\0');
	STARTUPINFOW startup{};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process{};
	const BOOL started = CreateProcessW(
		paths.helperPath.c_str(),
		mutableCommand.data(),
		nullptr,
		nullptr,
		FALSE,
		CREATE_NEW_PROCESS_GROUP | CREATE_NO_WINDOW,
		nullptr,
		paths.helperPath.parent_path().c_str(),
		&startup,
		&process);
	if (!started)
	{
		GameLog::write(
			"ResourceSelectScene: updater launch failed: %lu\n",
			static_cast<unsigned long>(GetLastError()));
		return false;
	}
	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);
	return true;
#elif defined(__linux__)
	int errorPipe[2] = { -1, -1 };
	if (pipe(errorPipe) != 0 ||
		fcntl(errorPipe[1], F_SETFD, FD_CLOEXEC) != 0)
	{
		if (errorPipe[0] >= 0)
		{
			close(errorPipe[0]);
		}
		if (errorPipe[1] >= 0)
		{
			close(errorPipe[1]);
		}
		return false;
	}
	const pid_t child = fork();
	if (child < 0)
	{
		close(errorPipe[0]);
		close(errorPipe[1]);
		return false;
	}
	if (child == 0)
	{
		close(errorPipe[0]);
		const std::string helper = paths.helperPath.native();
		const std::string releaseRoot = paths.releaseRoot.native();
		const std::string processId = std::to_string(getppid());
		char* const arguments[] =
		{
			const_cast<char*>(helper.c_str()),
			const_cast<char*>("--release-root"),
			const_cast<char*>(releaseRoot.c_str()),
			const_cast<char*>("--target"),
			const_cast<char*>(paths.helperTarget.c_str()),
			const_cast<char*>("--wait-pid"),
			const_cast<char*>(processId.c_str()),
			nullptr
		};
		execv(helper.c_str(), arguments);
		const int childError = errno;
		(void)write(errorPipe[1], &childError, sizeof(childError));
		_exit(127);
	}
	close(errorPipe[1]);
	int childError = 0;
	ssize_t bytesRead = -1;
	do
	{
		bytesRead = read(errorPipe[0], &childError, sizeof(childError));
	}
	while (bytesRead < 0 && errno == EINTR);
	close(errorPipe[0]);
	if (bytesRead != 0)
	{
		(void)waitpid(child, nullptr, 0);
		return false;
	}
	return true;
#else
	(void)paths;
	return false;
#endif
}

bool isSafeResourceDirectoryName(const std::string& name)
{
	return ResourcePathSafety::isSafeInstallDirectoryName(name);
}

std::string formatByteCount(std::uint64_t bytes)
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

std::string resourcePlanFailureText(
	OnlineUpdate::ResourcePlanStatus status,
	const std::string& blockingGameId)
{
	std::string text;
	switch (status)
	{
	case OnlineUpdate::ResourcePlanStatus::TargetNotFound:
		text = u8"线上目录中找不到所选资源";
		break;
	case OnlineUpdate::ResourcePlanStatus::ResourceOnlyTarget:
		text = u8"该资源仅供其他游戏依赖，不能直接下载启动";
		break;
	case OnlineUpdate::ResourcePlanStatus::InvalidCurrentEngineVersion:
		text = u8"当前程序版本无法用于资源兼容检查";
		break;
	case OnlineUpdate::ResourcePlanStatus::DependencyCycle:
		text = u8"线上资源依赖形成循环";
		break;
	case OnlineUpdate::ResourcePlanStatus::RequiresNewerEngine:
		text = u8"资源要求先升级主程序";
		break;
	case OnlineUpdate::ResourcePlanStatus::TotalSizeOverflow:
		text = u8"资源总下载大小无效";
		break;
	case OnlineUpdate::ResourcePlanStatus::Ready:
	default:
		text = u8"无法准备资源下载";
		break;
	}
	if (!blockingGameId.empty())
	{
		text += u8"：" + blockingGameId;
	}
	return text;
}

const char* resourceArchiveFailureText(OnlineUpdate::ResourcePackageArchiveStatus status)
{
	using Status = OnlineUpdate::ResourcePackageArchiveStatus;
	switch (status)
	{
	case Status::InvalidInput: return u8"资源包校验参数无效";
	case Status::ArchiveUnavailable: return u8"下载的 ZIP 文件不存在或不可读取";
	case Status::ArtifactMismatch: return u8"资源包大小、CRC32 或基础资源校验记录不符";
	case Status::DestinationAlreadyExists: return u8"解压目标目录已存在";
	case Status::UnsafeDestination: return u8"目标目录不可访问或包含不支持的链接";
	case Status::ArchiveOpenFailed: return u8"无法打开 ZIP 资源包";
	case Status::TooManyEntries: return u8"ZIP 文件数量超过限制";
	case Status::UncompressedSizeLimitExceeded: return u8"解压大小超过限制";
	case Status::InsufficientDiskSpace: return u8"存储空间不足";
	case Status::InvalidEntryPath: return u8"ZIP 内文件路径无效";
	case Status::DuplicateEntryPath: return u8"ZIP 内存在重复或冲突的文件路径";
	case Status::UnsupportedEntry: return u8"ZIP 内包含不支持的文件类型";
	case Status::MissingManifest: return u8"缺少 game_profile.ini";
	case Status::UnexpectedManifest: return u8"资源包包含不应出现的 game_profile.ini";
	case Status::MissingCommonBootstrap: return u8"公共资源缺少 version.ini";
	case Status::MissingEngineBootstrap: return u8"缺少引擎启动资源";
	case Status::CommonVersionMismatch: return u8"common/version.ini 无效或版本不符";
	case Status::MissingProgramExecutable: return u8"程序包缺少主程序";
	case Status::MissingProgramUpdater: return u8"程序包缺少更新器";
	case Status::DestinationCreateFailed: return u8"无法创建或检查解压目录";
	case Status::ExtractionFailed: return u8"文件解压、复制或写入失败";
	case Status::ManifestReadFailed: return u8"game_profile.ini 无法读取或超过大小限制";
	case Status::InvalidManifest: return u8"game_profile.ini 内容或增量校验记录无效";
	case Status::GameIdMismatch: return u8"资源包 Game.Id 与下载目录不一致";
	case Status::DisplayVersionMismatch: return u8"资源包 Game.Version 与下载目录不一致";
	case Status::MinimumEngineVersionMismatch: return u8"最低引擎版本声明无效或高于当前程序";
	case Status::DependencyMismatch: return u8"资源包依赖与下载目录不一致";
	case Status::ResourceOnlyMismatch: return u8"资源包类型与下载目录不一致";
	case Status::CleanupFailed: return u8"失败后的暂存目录清理未完成";
	case Status::Success: return u8"资源包处理完成";
	}
	return u8"未知资源包错误";
}

std::string resourcePreparationFailureSummary(
	const OnlineUpdate::ResourceDownloadPreparationResult& result)
{
	using Status = OnlineUpdate::ResourceDownloadPreparationStatus;
	switch (result.status)
	{
	case Status::PlanFailed:
		return resourcePlanFailureText(result.planStatus, result.failedGameId);
	case Status::InvalidArtifactUrl:
		return u8"线上资源下载地址无效";
	case Status::WorkspaceAlreadyExists:
		return u8"已有待处理资源更新，请先重启游戏";
	case Status::WorkspaceUnavailable:
		return u8"无法创建下载目录。请检查设备存储空间，重启游戏后重试";
	case Status::Cancelled:
		return u8"资源下载已取消";
	case Status::DownloadFailed:
		switch (result.downloadResult.status)
		{
		case OnlineUpdate::HttpsDownloadStatus::HttpError:
			return result.downloadResult.httpStatus == 404
				? std::string(u8"下载源找不到资源包（404）。请关闭提示，点“检查更新”后重试；仍失败请反馈游戏名称")
				: u8"下载源暂时无法提供文件（HTTP " + std::to_string(result.downloadResult.httpStatus) +
					u8"）。请稍后重试，或切换 Wi-Fi / 移动网络";
		case OnlineUpdate::HttpsDownloadStatus::WriteFailed:
		case OnlineUpdate::HttpsDownloadStatus::DestinationUnavailable:
			return u8"资源文件无法写入设备。请检查存储空间和存储卡是否可用，关闭提示后重新下载";
		case OnlineUpdate::HttpsDownloadStatus::DestinationAlreadyExists:
		case OnlineUpdate::HttpsDownloadStatus::CleanupFailed:
			return u8"下载暂存文件无法处理。请重启游戏后再次下载；仍失败请反馈此提示";
		case OnlineUpdate::HttpsDownloadStatus::UnexpectedError:
			return u8"下载意外中止。请重启游戏后再次下载；仍失败请反馈游戏名称和此提示";
		case OnlineUpdate::HttpsDownloadStatus::SizeMismatch:
		case OnlineUpdate::HttpsDownloadStatus::SizeLimitExceeded:
			return u8"资源包下载不完整，或文件大小与下载目录不一致。请点“检查更新”后重新下载";
		default:
			return catalogDownloadFailureText(result.downloadResult.status);
		}
	case Status::ProgramNotAvailable:
		return u8"当前平台没有可用的新程序版本";
	case Status::ArtifactValidationFailed:
		return u8"下载文件损坏或与线上版本不一致，未安装。请点“检查更新”后重新下载；仍失败请反馈游戏名称";
	case Status::PackageValidationFailed:
		if (result.packageResult.status == OnlineUpdate::ResourcePackageArchiveStatus::InsufficientDiskSpace)
		{
			return u8"空间不足，无法解压。解压文件需要 " + formatByteCount(result.packageResult.uncompressedBytes) +
				(result.packageResult.availableDiskBytes.has_value()
					? u8"，检查时可用 " + formatByteCount(*result.packageResult.availableDiskBytes) : std::string()) +
				u8"，另需保留 64 MiB。请清理后重试";
		}
		return resourceArchiveFailureText(result.packageResult.status);
	case Status::CleanupFailed:
		if (result.packageResult.status != OnlineUpdate::ResourcePackageArchiveStatus::InvalidInput &&
			result.packageResult.status != OnlineUpdate::ResourcePackageArchiveStatus::Success)
		{
			return resourceArchiveFailureText(result.packageResult.status);
		}
		return u8"下载失败且暂存目录清理未完成，请重启后重试";
	case Status::InvalidInput:
		return u8"资源下载参数无效";
	case Status::Success:
	default:
		return u8"资源下载失败";
	}
}

std::string resourcePreparationFailureText(
	const OnlineUpdate::ResourceDownloadPreparationResult& result)
{
	std::string text = resourcePreparationFailureSummary(result);
	if (!result.failedGameId.empty())
	{
		text += u8"\n资源：" + result.failedGameId;
	}
	if (result.status == OnlineUpdate::ResourceDownloadPreparationStatus::PackageValidationFailed ||
		(result.status == OnlineUpdate::ResourceDownloadPreparationStatus::CleanupFailed &&
			result.packageResult.status != OnlineUpdate::ResourcePackageArchiveStatus::InvalidInput &&
			result.packageResult.status != OnlineUpdate::ResourcePackageArchiveStatus::Success))
	{
		const auto& package = result.packageResult;
		using Stage = OnlineUpdate::ResourcePackageArchiveStage;
		const char* stage = u8"校验资源包";
		switch (package.stage)
		{
		case Stage::Extraction: stage = u8"解压文件"; break;
		case Stage::CopyingBase: stage = u8"复制基础资源"; break;
		case Stage::ApplyingOverlay: stage = u8"覆盖增量文件"; break;
		case Stage::ManifestValidation: stage = u8"校验资源清单"; break;
		case Stage::Validation: break;
		}
		text += u8"\n阶段：" + std::string(stage) + " [" +
			std::to_string(static_cast<int>(package.status)) + "]";
		std::string path = package.archiveEntryPath;
		if (path.empty() && !package.filesystemPath.empty())
		{
			const auto relative = package.filesystemPath.lexically_relative(result.workspacePath);
			path = !result.workspacePath.empty() && !relative.empty() && *relative.begin() != ".."
				? relative.generic_u8string() : package.filesystemPath.filename().generic_u8string();
		}
		if (!path.empty()) text += u8"\n文件：" + path;
		if (package.filesystemError)
		{
			const auto& error = package.filesystemError;
			const char* reason = error == std::errc::permission_denied ? u8"拒绝访问"
				: error == std::errc::no_space_on_device ? u8"空间不足"
				: error == std::errc::read_only_file_system ? u8"只读存储"
				: error == std::errc::no_such_file_or_directory ? u8"文件或目录不存在"
				: error == std::errc::io_error ? u8"读写错误" : u8"系统错误";
			text += "\n" + std::string(reason) + " (" + error.category().name() + ":" +
				std::to_string(error.value()) + ")";
		}
		if (package.archiveError != 0) text += u8"\nZIP 错误：" + std::to_string(package.archiveError);
		if (package.cleanupFailed || result.status == OnlineUpdate::ResourceDownloadPreparationStatus::CleanupFailed)
		{
			text += u8"\n暂存清理未完成，请重启后重试";
		}
	}
	else if (result.status == OnlineUpdate::ResourceDownloadPreparationStatus::DownloadFailed &&
		result.downloadResult.nativeErrorCode != 0)
	{
		text += u8"\n下载错误：" + std::to_string(result.downloadResult.nativeErrorCode);
	}
	return text;
}

std::string programPackageFailureText(
	OnlineUpdate::ResourcePackageArchiveStatus status)
{
	using Status = OnlineUpdate::ResourcePackageArchiveStatus;
	switch (status)
	{
	case Status::ArtifactMismatch:
		return u8"程序安装包 CRC32 校验不一致";
	case Status::MissingProgramExecutable:
		return u8"程序安装包缺少主程序文件";
	case Status::MissingProgramUpdater:
		return u8"程序安装包缺少独立更新助手";
	case Status::MissingEngineBootstrap:
		return u8"程序安装包缺少引擎启动资源";
	case Status::MissingCommonBootstrap:
		return u8"程序安装包缺少游戏公共资源";
	case Status::InsufficientDiskSpace:
		return u8"磁盘空间不足，无法解压程序安装包";
	case Status::InvalidEntryPath:
	case Status::DuplicateEntryPath:
	case Status::UnsupportedEntry:
		return u8"程序安装包包含不安全或重复的文件";
	case Status::DestinationAlreadyExists:
		return u8"已有待安装的主程序，请先完成或清理该更新";
	case Status::CleanupFailed:
		return u8"程序更新暂存目录清理失败，请重启后重试";
	case Status::Success:
	default:
		return u8"程序安装包无法安全解压";
	}
}

std::string importedResourcePackageFailureText(
	OnlineUpdate::ResourcePackageArchiveStatus status)
{
	using Status = OnlineUpdate::ResourcePackageArchiveStatus;
	switch (status)
	{
	case Status::ArchiveUnavailable:
	case Status::ArchiveOpenFailed:
		return u8"所选资源包无法读取或不是有效 ZIP";
	case Status::TooManyEntries:
	case Status::UncompressedSizeLimitExceeded:
		return u8"资源包文件数量或解压大小超过安全限制";
	case Status::InsufficientDiskSpace:
		return u8"磁盘空间不足，无法解压资源包";
	case Status::InvalidEntryPath:
	case Status::DuplicateEntryPath:
	case Status::UnsupportedEntry:
		return u8"资源包包含不安全、重复或不支持的文件";
	case Status::MissingManifest:
	case Status::ManifestReadFailed:
	case Status::InvalidManifest:
		return u8"资源包缺少有效的根目录 game_profile.ini";
	case Status::GameIdMismatch:
		return u8"资源包的 Game.Id 无效";
	case Status::DisplayVersionMismatch:
		return u8"资源包的 Game.Version 缺失或无效";
	case Status::MinimumEngineVersionMismatch:
		return u8"资源包的 MinimumEngineVersion 缺失或无效";
	case Status::DependencyMismatch:
		return u8"资源包声明了无效或自身依赖";
	case Status::ResourceOnlyMismatch:
		return u8"第一版导入只接受可直接运行的完整游戏资源包";
	case Status::DestinationAlreadyExists:
	case Status::UnsafeDestination:
	case Status::DestinationCreateFailed:
		return u8"无法创建安全的资源包导入暂存目录";
	case Status::CleanupFailed:
		return u8"资源包导入失败且暂存目录清理未完成，请重启后重试";
	case Status::Success:
	default:
		return u8"资源包校验或解压失败";
	}
}

std::string commonPreparationFailureText(
	const OnlineUpdate::CommonDownloadPreparationResult& result)
{
	OnlineUpdate::ResourceDownloadPreparationResult shared;
	shared.status = result.status;
	shared.downloadResult = result.downloadResult;
	shared.packageResult = result.packageResult;
	shared.workspacePath = result.workspacePath;
	shared.failedGameId = "common";
	return resourcePreparationFailureText(shared);
}

std::string programPreparationFailureText(
	const OnlineUpdate::ProgramDownloadPreparationResult& result)
{
	OnlineUpdate::ResourceDownloadPreparationResult shared;
	shared.status = result.status;
	shared.downloadResult = result.downloadResult;
	return resourcePreparationFailureText(shared);
}

std::string resourceTransactionFailureText(
	OnlineUpdate::ResourceInstallTransactionStatus status)
{
	using Status = OnlineUpdate::ResourceInstallTransactionStatus;
	switch (status)
	{
	case Status::WorkspaceConflict:
		return u8"资源更新暂存目录存在冲突，请重启后重试";
	case Status::TargetConflict:
		return u8"待替换资源目录在下载期间发生变化";
	case Status::RecordUnavailable:
	case Status::RecordInvalid:
		return u8"无法写入资源更新事务记录";
	case Status::CleanupFailed:
		return u8"资源准备失败且暂存目录清理未完成";
	case Status::RollbackFailed:
		return u8"资源更新回滚失败";
	case Status::InvalidInput:
		return u8"资源安装目标无效";
	case Status::NoTransaction:
	case Status::Success:
	default:
		return u8"无法准备资源安装";
	}
}

}

ResourceSelectScene::ResourceSelectScene(const std::string& preferredGameId)
	: preferredGameId(preferredGameId)
{
	name = "ResourceSelectScene";
	drawFullScreen = true;
	rectFullScreen = true;
	canCallBack = true;
}

ResourceSelectScene::~ResourceSelectScene()
{
	freeResource();
}

void ResourceSelectScene::cleanupProgramUpdateCacheAtStartup()
{
#if !defined(__ANDROID__)
	(void)cleanupProgramUpdateCache();
#endif
}

bool ResourceSelectScene::cleanupProgramUpdateCache()
{
#if defined(__ANDROID__)
	return AndroidProgramUpdate::clearDownloadCache();
#elif defined(__APPLE__) && !TARGET_OS_IOS
	return MacProgramUpdate::cleanupDownloadCache();
#elif defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
	DesktopProgramUpdatePaths paths;
	if (!resolveDesktopProgramUpdatePaths(paths))
	{
		return false;
	}
	std::error_code error;
	if (!std::filesystem::exists(paths.workspacePath, error) && !error)
	{
		return true;
	}
	if (error || !isPlainDirectory(paths.binRoot) || !isPlainDirectory(paths.workspacePath) ||
		!removePlainOwnedDirectoryIfPresent(paths.workspacePath / "download"))
	{
		GameLog::write("Program update: startup cache cleanup failed\n");
		return false;
	}
	// The helper may still need the previous version to finish or recover a switch.
	if (std::filesystem::exists(paths.previousPath, error) || error)
	{
		return !error;
	}
	if (!removePlainOwnedDirectoryIfPresent(paths.workspacePath))
	{
		GameLog::write("Program update: startup cache cleanup failed\n");
		return false;
	}
#endif
	return true;
}

void ResourceSelectScene::freeResource()
{
	controllerPromptTextureCache.itemTextTextures.clear();
	if (resourceInstallRunner != nullptr)
	{
		resourceInstallRunner->requestCancellation();
		resourceInstallRunner.reset();
	}
	if (catalogCheckRunner != nullptr)
	{
		catalogCheckRunner->requestCancellation();
		catalogCheckRunner.reset();
	}
	catalogCheckWorkerResult.reset();
	focusManager.clear();
	removeAllChild();
	resourceList = nullptr;
	exitButton = nullptr;
	cheatHelpButton = nullptr;
	checkUpdatesButton = nullptr;
	programActionButton = nullptr;
	onlineActionButton = nullptr;
	resourceRemoveButton = nullptr;
	saveManagementButton = nullptr;
	saveExportButton = nullptr;
	saveImportButton = nullptr;
	saveFileSelection.reset();
	pendingSavePackage.reset();
	displaySettingsButton = nullptr;
	for (auto& button : displaySettingsPreviousButtons)
	{
		button = nullptr;
	}
	for (auto& button : displaySettingsNextButtons)
	{
		button = nullptr;
	}
	displaySettingsApplyButton = nullptr;
	displaySettingsDefaultButton = nullptr;
	displaySettingsClearCacheButton = nullptr;
	displaySettingsBackButton = nullptr;
	cheatHelpCloseButton = nullptr;
	descriptionFocusArea = nullptr;
	descriptionScrollbar = nullptr;
	externalResourceConfirmButton = nullptr;
	externalResourceCancelButton = nullptr;
	resourceInstallPrimaryButton = nullptr;
	resourceInstallSecondaryButton = nullptr;
	resourceInstallBackButton = nullptr;
	resourceInstallPreviousPageButton = nullptr;
	resourceInstallNextPageButton = nullptr;
	enableExternalButton = nullptr;
	externalLinkButtons.clear();
	semanticFocusVisible = false;
	dispatchingKeyboardUIAction = false;
	keyboardSemanticFocus = false;
	cheatHelpVisible = false;
	externalResourceDialogVisible = false;
	displaySettingsVisible = false;
	desktopDisplays.clear();
	displayResolutionOptions.clear();
	pendingDisplaySettings = {};
	displaySettingsStatusText.clear();
	fontChoices.clear();
	pendingFontId.clear();
	resourceEntries.clear();
	onlineCatalog = {};
	onlineApplicationCatalog = {};
	onlineResourceCatalogSources = {};
	onlineApplicationCatalogSources = {};
	catalogCheckState = CatalogCheckState::NotChecked;
	catalogStatusText.clear();
	programUpdateDialogPending = false;
	resourceInstallDialogState = ResourceInstallDialogState::Hidden;
	resourceInstallOperation = ResourceInstallOperation::OnlineDownload;
	pendingResourceInstall = {};
	resourcePackageImportKind = ResourcePackageImportKind::Full;
	pendingImportedPackage = {};
	pendingResourceRemoval = {};
	pendingResourceRemovalSavePolicy =
		ResourceManager::ResourceRemovalSavePolicy::Unselected;
	saveNamespaceEntries.clear();
	selectedSaveNamespaceIndex = 0;
	pendingResourceRemoval = {};
	pendingResourceRemovalSavePolicy =
		ResourceManager::ResourceRemovalSavePolicy::Unselected;
	saveNamespaceEntries.clear();
	selectedSaveNamespaceIndex = 0;
	resourceInstallWorkerResult.reset();
	pendingProgramPackagePath.clear();
	resourceInstallDialogMessage.clear();
	resourceInstallConfirmationPage = 0;
	pendingDownloadUsesMeteredNetwork = false;
	pendingMeteredDownloadConfirmed = false;
	resourceUpdatePromptedByEntry = false;
	resourcePackageImportSelectionPending = false;
	pendingExternalRescan = false;
	externalResourcePresentationState =
		ExternalResourcePresentationState::Disabled;
	externalResourceDirectoryPath.clear();
	textCache.clear();
	backgroundImage = nullptr;
	itemFrameImage = nullptr;
	selectedItemFrameImage = nullptr;
	detailCoverImage = nullptr;
	resourceListArea = { 0, 0, 0, 0 };
	detailArea = { 0, 0, 0, 0 };
	detailTitleArea = { 0, 0, 0, 0 };
	detailBodyArea = { 0, 0, 0, 0 };
	coverArea = { 0, 0, 0, 0 };
	selectedDetails = {};
	inlineDescriptionArea = {};
	descriptionTouchId = TOUCH_UNTOUCHEDID;
}

void ResourceSelectScene::loadSceneImages()
{
	const auto loadEngineImage = [this](const char* path)
	{
		std::unique_ptr<char[]> data;
		int length = 0;
		if (!File::readBundledApplicationFile(path, data, length) ||
			data == nullptr || length <= 0)
		{
			GameLog::write(
				"ResourceSelectScene: engine image is unavailable: %s\n",
				path);
			return _shared_image();
		}
		return engine->loadImageFromMem(data, length);
	};
	backgroundImage = loadEngineImage(BackgroundImagePath);
	itemFrameImage = loadEngineImage(ItemFrameImagePath);
	selectedItemFrameImage = loadEngineImage(SelectedItemFrameImagePath);
}

void ResourceSelectScene::createControls()
{
	resourceList = std::make_shared<ResourcePackList>();
	resourceList->setFrameImages(itemFrameImage, selectedItemFrameImage);
	resourceList->setPointerTakeoverHandler([this]() { hideSemanticFocus(); });
	resourceList->setSelectionChangedHandler(
		[this](int selectedIndex)
		{
			updateSelectedResourceDetails(selectedIndex);
		});
	addChild(resourceList);

	descriptionFocusArea = std::make_shared<Element>();
	descriptionFocusArea->name = "resource-select-description-area";
	descriptionFocusArea->coverMouse = false;
	descriptionFocusArea->activated = false;
	addChild(descriptionFocusArea);

	descriptionScrollbar = std::make_shared<DescriptionScrollbar>();
	descriptionScrollbar->name = "resource-select-description-scrollbar";
	descriptionScrollbar->visible = false;
	descriptionScrollbar->activated = false;
	addChild(descriptionScrollbar);

	exitButton = std::make_shared<FlatTextButton>();
	exitButton->name = "resource-select-exit";
	exitButton->setFontSize(HeaderActionFontSize);
	exitButton->setUTF8Str("退出");
	exitButton->setStyle(makeHeaderActionButtonStyle());
	addChild(exitButton);

	cheatHelpButton = std::make_shared<FlatTextButton>();
	cheatHelpButton->name = "resource-select-cheat-help";
	cheatHelpButton->setFontSize(HeaderActionFontSize);
	cheatHelpButton->setUTF8Str("作弊说明");
	cheatHelpButton->setStyle(makeHeaderActionButtonStyle());
	addChild(cheatHelpButton);

	checkUpdatesButton = std::make_shared<FlatTextButton>();
	checkUpdatesButton->name = "resource-select-check-updates";
	checkUpdatesButton->setFontSize(HeaderActionFontSize);
	checkUpdatesButton->setStyle(makeHeaderActionButtonStyle());
	addChild(checkUpdatesButton);
	refreshCheckUpdatesButton();

	programActionButton = std::make_shared<FlatTextButton>();
	programActionButton->name = "resource-select-program-action";
	programActionButton->setFontSize(HeaderActionFontSize);
	programActionButton->setStyle(makeHeaderActionButtonStyle());
	programActionButton->visible = false;
	programActionButton->activated = false;
	addChild(programActionButton);
	refreshProgramActionButton();

	onlineActionButton = std::make_shared<FlatTextButton>();
	onlineActionButton->name = "resource-select-online-action";
	onlineActionButton->setFontSize(16);
	onlineActionButton->setStyle(makeHeaderActionButtonStyle());
	onlineActionButton->visible = false;
	onlineActionButton->activated = false;
	addChild(onlineActionButton);

	resourceRemoveButton = std::make_shared<FlatTextButton>();
	resourceRemoveButton->name = "resource-select-remove";
	resourceRemoveButton->setFontSize(16);
	resourceRemoveButton->setUTF8Str(u8"删除游戏");
	resourceRemoveButton->setStyle(makeHeaderActionButtonStyle());
	resourceRemoveButton->visible = false;
	resourceRemoveButton->activated = false;
	addChild(resourceRemoveButton);

	saveManagementButton = std::make_shared<FlatTextButton>();
	saveManagementButton->name = "resource-select-save-management";
	saveManagementButton->setFontSize(HeaderActionFontSize);
	saveManagementButton->setUTF8Str(u8"存档管理");
	saveManagementButton->setStyle(makeHeaderActionButtonStyle());
	addChild(saveManagementButton);

	displaySettingsButton = std::make_shared<FlatTextButton>();
	displaySettingsButton->name = "resource-select-display-settings";
	displaySettingsButton->setFontSize(HeaderActionFontSize);
	displaySettingsButton->setUTF8Str(u8"设置");
	displaySettingsButton->setStyle(makeHeaderActionButtonStyle());
	addChild(displaySettingsButton);

	for (int row = FirstDisplaySettingsRow; row < DisplaySettingsRowCount; row++)
	{
		displaySettingsPreviousButtons[row] =
			std::make_shared<FlatTextButton>();
		displaySettingsPreviousButtons[row]->name =
			"display-settings-previous-" + std::to_string(row);
		displaySettingsPreviousButtons[row]->setFontSize(24);
		displaySettingsPreviousButtons[row]->setUTF8Str(u8"‹");
		displaySettingsPreviousButtons[row]->setStyle(
			makeHeaderActionButtonStyle());
		displaySettingsPreviousButtons[row]->visible = false;
		displaySettingsPreviousButtons[row]->activated = false;
		addChild(displaySettingsPreviousButtons[row]);

		displaySettingsNextButtons[row] =
			std::make_shared<FlatTextButton>();
		displaySettingsNextButtons[row]->name =
			"display-settings-next-" + std::to_string(row);
		displaySettingsNextButtons[row]->setFontSize(24);
		displaySettingsNextButtons[row]->setUTF8Str(u8"›");
		displaySettingsNextButtons[row]->setStyle(
			makeHeaderActionButtonStyle());
		displaySettingsNextButtons[row]->visible = false;
		displaySettingsNextButtons[row]->activated = false;
		addChild(displaySettingsNextButtons[row]);
	}

	displaySettingsApplyButton = std::make_shared<FlatTextButton>();
	displaySettingsApplyButton->name = "display-settings-apply";
	displaySettingsApplyButton->setFontSize(18);
	displaySettingsApplyButton->setUTF8Str(u8"应用");
	displaySettingsApplyButton->setStyle(makeHeaderActionButtonStyle());
	displaySettingsApplyButton->visible = false;
	displaySettingsApplyButton->activated = false;
	addChild(displaySettingsApplyButton);

	displaySettingsDefaultButton = std::make_shared<FlatTextButton>();
	displaySettingsDefaultButton->name = "display-settings-default";
	displaySettingsDefaultButton->setFontSize(18);
	displaySettingsDefaultButton->setUTF8Str(u8"恢复默认");
	displaySettingsDefaultButton->setStyle(makeHeaderActionButtonStyle());
	displaySettingsDefaultButton->visible = false;
	displaySettingsDefaultButton->activated = false;
	addChild(displaySettingsDefaultButton);

	displaySettingsClearCacheButton = std::make_shared<FlatTextButton>();
	displaySettingsClearCacheButton->name = "display-settings-clear-cache";
	displaySettingsClearCacheButton->setFontSize(18);
	displaySettingsClearCacheButton->setUTF8Str(u8"清理缓存");
	displaySettingsClearCacheButton->setStyle(makeHeaderActionButtonStyle());
	displaySettingsClearCacheButton->visible = false;
	displaySettingsClearCacheButton->activated = false;
	addChild(displaySettingsClearCacheButton);

	displaySettingsBackButton = std::make_shared<FlatTextButton>();
	displaySettingsBackButton->name = "display-settings-back";
	displaySettingsBackButton->setFontSize(18);
	displaySettingsBackButton->setUTF8Str(u8"返回");
	displaySettingsBackButton->setStyle(makeHeaderActionButtonStyle());
	displaySettingsBackButton->visible = false;
	displaySettingsBackButton->activated = false;
	addChild(displaySettingsBackButton);

	cheatHelpCloseButton = std::make_shared<FlatTextButton>();
	cheatHelpCloseButton->name = "resource-select-cheat-help-close";
	cheatHelpCloseButton->setFontSize(20);
	cheatHelpCloseButton->setUTF8Str("知道了");
	cheatHelpCloseButton->setStyle(makeHeaderActionButtonStyle());
	cheatHelpCloseButton->visible = false;
	cheatHelpCloseButton->activated = false;
	addChild(cheatHelpCloseButton);

	externalResourceConfirmButton = std::make_shared<FlatTextButton>();
	externalResourceConfirmButton->name =
		"resource-select-external-confirm";
	externalResourceConfirmButton->setFontSize(19);
	externalResourceConfirmButton->setStyle(makeHeaderActionButtonStyle());
	externalResourceConfirmButton->visible = false;
	externalResourceConfirmButton->activated = false;
	addChild(externalResourceConfirmButton);

	externalResourceCancelButton = std::make_shared<FlatTextButton>();
	externalResourceCancelButton->name =
		"resource-select-external-cancel";
	externalResourceCancelButton->setFontSize(19);
	externalResourceCancelButton->setUTF8Str(u8"取消");
	externalResourceCancelButton->setStyle(makeHeaderActionButtonStyle());
	externalResourceCancelButton->visible = false;
	externalResourceCancelButton->activated = false;
	addChild(externalResourceCancelButton);

	resourceInstallPrimaryButton = std::make_shared<FlatTextButton>();
	resourceInstallPrimaryButton->name = "resource-select-install-primary";
	resourceInstallPrimaryButton->setFontSize(19);
	resourceInstallPrimaryButton->setStyle(makeHeaderActionButtonStyle());
	resourceInstallPrimaryButton->visible = false;
	resourceInstallPrimaryButton->activated = false;
	addChild(resourceInstallPrimaryButton);

	resourceInstallSecondaryButton = std::make_shared<FlatTextButton>();
	resourceInstallSecondaryButton->name = "resource-select-install-secondary";
	resourceInstallSecondaryButton->setFontSize(19);
	resourceInstallSecondaryButton->setStyle(makeHeaderActionButtonStyle());
	resourceInstallSecondaryButton->visible = false;
	resourceInstallSecondaryButton->activated = false;
	addChild(resourceInstallSecondaryButton);

	resourceInstallBackButton = std::make_shared<FlatTextButton>();
	resourceInstallBackButton->name = "resource-select-install-back";
	resourceInstallBackButton->setFontSize(19);
	resourceInstallBackButton->setUTF8Str(u8"返回");
	resourceInstallBackButton->setStyle(makeHeaderActionButtonStyle());
	resourceInstallBackButton->visible = false;
	resourceInstallBackButton->activated = false;
	addChild(resourceInstallBackButton);

	resourceInstallPreviousPageButton = std::make_shared<FlatTextButton>();
	resourceInstallPreviousPageButton->name = "resource-select-install-previous";
	resourceInstallPreviousPageButton->setFontSize(16);
	resourceInstallPreviousPageButton->setUTF8Str(u8"上一页");
	resourceInstallPreviousPageButton->setStyle(makeHeaderActionButtonStyle());
	resourceInstallPreviousPageButton->visible = false;
	resourceInstallPreviousPageButton->activated = false;
	addChild(resourceInstallPreviousPageButton);

	resourceInstallNextPageButton = std::make_shared<FlatTextButton>();
	resourceInstallNextPageButton->name = "resource-select-install-next";
	resourceInstallNextPageButton->setFontSize(16);
	resourceInstallNextPageButton->setUTF8Str(u8"下一页");
	resourceInstallNextPageButton->setStyle(makeHeaderActionButtonStyle());
	resourceInstallNextPageButton->visible = false;
	resourceInstallNextPageButton->activated = false;
	addChild(resourceInstallNextPageButton);

	saveExportButton = std::make_shared<FlatTextButton>();
	saveImportButton = std::make_shared<FlatTextButton>();
	saveExportButton->name = "resource-select-save-export";
	saveImportButton->name = "resource-select-save-import";
	saveExportButton->setUTF8Str(u8"导出存档");
	saveImportButton->setUTF8Str(u8"导入存档");
	for (const auto& button : { saveExportButton, saveImportButton })
	{
		button->setFontSize(18);
		button->setStyle(makeHeaderActionButtonStyle());
		button->visible = false;
		button->activated = false;
		addChild(button);
	}

	if (externalResourceToggleAvailable())
	{
		// 移动端：用开关按钮启用固定外部资源目录（需"所有文件访问权限"）。
		refreshExternalResourceDirectoryPath();
		externalResourcePresentationState =
			Config::externalResourcesEnabled &&
				AndroidExternalStorage::isAllFilesAccessGranted()
			? ExternalResourcePresentationState::Enabled
			: (Config::externalResourcesEnabled
				? ExternalResourcePresentationState::PermissionRequired
				: ExternalResourcePresentationState::Disabled);
		enableExternalButton = std::make_shared<FlatTextButton>();
		enableExternalButton->name = "resource-select-enable-external";
		enableExternalButton->setFontSize(20);
		addChild(enableExternalButton);
		refreshExternalResourcePresentation();
	}
	else if (resourcePackageImportAvailable())
	{
		enableExternalButton = std::make_shared<FlatTextButton>();
		enableExternalButton->name = "resource-select-import-package";
		enableExternalButton->setFontSize(20);
		enableExternalButton->setUTF8Str(u8"导入资源包");
		addChild(enableExternalButton);
	}

	externalLinkButtons.reserve(ExternalLinks.size());
	for (int linkIndex = 0; linkIndex < static_cast<int>(ExternalLinks.size()); linkIndex++)
	{
		auto button = std::make_shared<FlatTextButton>();
		button->name = "resource-select-external-link";
		button->index = linkIndex;
		button->setFontSize(18);
		button->setUTF8Str(ExternalLinks[linkIndex].label);
		addChild(button);
		externalLinkButtons.push_back(button);
	}
	updateControlLayout();
}

void ResourceSelectScene::buildResourceList()
{
	if (resourceList == nullptr)
	{
		return;
	}

	std::string previouslySelectedGameId;
	const int previousIndex = resourceList->getSelectedIndex();
	if (previousIndex >= 0 &&
		previousIndex < static_cast<int>(resourceEntries.size()))
	{
		previouslySelectedGameId =
			OnlineUpdate::foldGameId(resourceEntries[previousIndex].gameId);
	}
	else
	{
		previouslySelectedGameId = OnlineUpdate::foldGameId(preferredGameId);
	}
	rebuildResourceEntries();
	updateLayout(rect.w, rect.h);

	std::vector<ResourcePackCardContent> items;
	items.reserve(resourceEntries.size());
	for (const ResourceSelectionEntry& entry : resourceEntries)
	{
		ResourcePackCardContent item;
		item.title = entry.title;
		if (entry.configurationError)
		{
			item.authorAndVersion = u8"资源配置错误 · 不能进入";
		}
		else if (entry.isOnlineOnly())
		{
			item.authorAndVersion = formatAuthorAndVersion(
				entry.author, entry.onlineVersion) + u8"    未安装";
		}
		else
		{
			item.authorAndVersion = formatAuthorAndVersion(
				entry.author, entry.localVersion);
		}
		item.showDescriptionAction = mobileResourceSelectUiEnabled();
		item.wasRecentlySelected = entry.wasRecentlySelected;
		item.onlineOnly = entry.isOnlineOnly();
		items.push_back(item);
	}
	resourceList->setItems(items);
	int selectedIndex = 0;
	if (!previouslySelectedGameId.empty())
	{
		for (int entryIndex = 0;
			entryIndex < static_cast<int>(resourceEntries.size());
			entryIndex++)
		{
			if (OnlineUpdate::foldGameId(resourceEntries[entryIndex].gameId) ==
				previouslySelectedGameId)
			{
				selectedIndex = entryIndex;
				break;
			}
		}
	}
	resourceList->setSelectedIndex(selectedIndex);
	resourceList->ensureSelectedVisible();
	updateSelectedResourceDetails(resourceList->getSelectedIndex());
}

void ResourceSelectScene::rebuildResourceEntries()
{
	resourceEntries.clear();
	const ResourceManager& resourceManager = ResourceManager::instance();
	const auto& packs = resourceManager.getDiscoveredPacks();
	const auto& diagnostics =
		resourceManager.getResourceCatalogDiagnostics();
	resourceEntries.reserve(
		packs.size() + diagnostics.size() +
			onlineCatalog.resourcePackages.size());
	std::set<std::string> localGameIds;
	const InstalledResourceState installedState = installedResourceState();
	for (int packIndex = 0;
		packIndex < static_cast<int>(packs.size());
		packIndex++)
	{
		const ResourceManager::ResourcePack& pack = packs[packIndex];
		const std::string foldedGameId =
			OnlineUpdate::foldGameId(pack.manifest.id);
		if (!foldedGameId.empty())
		{
			localGameIds.insert(foldedGameId);
		}
		if (!pack.isLaunchable())
		{
			continue;
		}
		ResourceSelectionEntry entry;
		entry.localPackIndex = packIndex;
		entry.gameId = pack.manifest.id;
		entry.title = resourcePackTitle(pack);
		entry.author = pack.getDisplayAuthorText();
		entry.localVersion =
			pack.manifest.releaseMetadata.displayVersion;
		entry.wasRecentlySelected = pack.wasRecentlySelected;
		entry.requiresNewerEngine = pack.compatibility.status ==
			ModRelease::CompatibilityStatus::RequiresNewerEngine;
		std::string activationBlockReason;
		if (!resourceManager.canActivateResourcePack(
				packIndex, &activationBlockReason) &&
			!entry.requiresNewerEngine)
		{
			entry.configurationError = true;
			entry.configurationErrorText = activationBlockReason;
		}
		for (const RuntimeResource::CatalogDiagnostic& diagnostic : diagnostics)
		{
			if (diagnostic.severity !=
					RuntimeResource::CatalogDiagnosticSeverity::Error ||
				diagnostic.stableEntryKey.empty() ||
				OnlineUpdate::foldGameId(diagnostic.stableEntryKey) !=
					OnlineUpdate::foldGameId(pack.catalogEntryKey))
			{
				continue;
			}
			entry.configurationError = true;
			entry.configurationErrorText =
				diagnostic.code == "resource.catalog.duplicate_game_id"
				? std::string(u8"Game.Id 重复；请删除重复资源或修改自定义资源 ID")
				: std::string(u8"资源配置错误；请检查 game_profile.ini");
			break;
		}
		if (!foldedGameId.empty())
		{
			const auto online =
				onlineCatalog.resourcePackages.find(foldedGameId);
			if (online != onlineCatalog.resourcePackages.end())
			{
				entry.onlineAvailable = true;
				entry.onlineVersion = online->second.versionText;
				entry.releaseNotes = online->second.releaseNotes;
				const ModRelease::SemanticVersionParseResult localVersion =
					ModRelease::parseSemanticVersion(entry.localVersion);
				const ModRelease::SemanticVersionParseResult onlineVersion =
					ModRelease::parseSemanticVersion(entry.onlineVersion);
				entry.localVersionNewerThanOnline =
					localVersion.succeeded() && onlineVersion.succeeded() &&
					ModRelease::compareSemanticVersionPrecedence(
						localVersion.version, onlineVersion.version) > 0;
				const OnlineUpdate::ResourceDownloadPlan plan =
					OnlineUpdate::planResourceDownload(
						onlineCatalog,
						entry.gameId,
						JxqyBuildVersion::EngineVersion,
						installedState.artifacts,
						OnlineUpdate::RequestedResourceDownloadMode::IfNeeded);
				entry.hasPendingOnlineArtifacts = plan.succeeded() &&
					!plan.downloadOrder.empty();
				entry.onlineRequiresNewerEngine = plan.status ==
					OnlineUpdate::ResourcePlanStatus::RequiresNewerEngine;
			}
		}
		resourceEntries.push_back(std::move(entry));
	}
	sortResourceEntriesByDisplayOrder(0);

	for (const RuntimeResource::CatalogDiagnostic& diagnostic : diagnostics)
	{
		if (diagnostic.severity !=
				RuntimeResource::CatalogDiagnosticSeverity::Error ||
			(diagnostic.code !=
					"resource.catalog.discovered_manifest_invalid" &&
				diagnostic.code !=
					"resource.catalog.root_manifest_invalid" &&
				diagnostic.code !=
					"resource.catalog.supplemental_manifest_invalid"))
		{
			continue;
		}
		const bool representedByPack = std::any_of(
			packs.begin(), packs.end(),
			[&diagnostic](const ResourceManager::ResourcePack& pack)
			{
				return !diagnostic.stableEntryKey.empty() &&
					OnlineUpdate::foldGameId(diagnostic.stableEntryKey) ==
						OnlineUpdate::foldGameId(pack.catalogEntryKey);
			});
		if (representedByPack)
		{
			continue;
		}
		ResourceSelectionEntry entry;
		entry.configurationError = true;
		entry.title = u8"无效资源";
		std::filesystem::path resourceRoot =
			diagnostic.hostPath.parent_path();
		if (!resourceRoot.empty() &&
			!resourceRoot.filename().empty())
		{
			entry.title = resourceRoot.filename().generic_u8string();
		}
		entry.configurationErrorText =
			u8"无法读取有效的 game_profile.ini";
		if (!diagnostic.hostPath.empty())
		{
			entry.configurationErrorText += u8"：" +
				diagnostic.hostPath.generic_u8string();
		}
		resourceEntries.push_back(std::move(entry));
	}

	const std::size_t firstOnlineEntry = resourceEntries.size();
	for (const auto& onlineEntry : onlineCatalog.resourcePackages)
	{
		if (localGameIds.find(onlineEntry.first) != localGameIds.end())
		{
			continue;
		}
		const OnlineUpdate::ResourcePackage& package = onlineEntry.second;
		if (package.resourceOnly)
		{
			continue;
		}
		ResourceSelectionEntry entry;
		entry.gameId = package.gameId;
		entry.title = package.displayName.empty()
			? package.gameId : package.displayName;
		entry.author = formatOnlineAuthor(package.author);
		entry.onlineVersion = package.versionText;
		entry.releaseNotes = package.releaseNotes;
		entry.onlineAvailable = true;
		const OnlineUpdate::ResourceDownloadPlan plan =
			OnlineUpdate::planResourceDownload(
				onlineCatalog,
				entry.gameId,
				JxqyBuildVersion::EngineVersion,
				installedState.artifacts,
				OnlineUpdate::RequestedResourceDownloadMode::IfNeeded);
		entry.hasPendingOnlineArtifacts = plan.succeeded() &&
			!plan.downloadOrder.empty();
		entry.onlineRequiresNewerEngine = plan.status ==
			OnlineUpdate::ResourcePlanStatus::RequiresNewerEngine;
		resourceEntries.push_back(std::move(entry));
	}
	sortResourceEntriesAfterCatalogMerge(firstOnlineEntry);
}

void ResourceSelectScene::sortResourceEntriesByDisplayOrder(std::size_t firstEntry)
{
	if (firstEntry >= resourceEntries.size())
	{
		return;
	}

	std::stable_sort(
		resourceEntries.begin() + firstEntry,
		resourceEntries.end(),
		[](const ResourceSelectionEntry& left,
			const ResourceSelectionEntry& right)
		{
			if (left.wasRecentlySelected != right.wasRecentlySelected)
			{
				return left.wasRecentlySelected;
			}
			return resourceSeriesDisplayPriority(left.gameId)
				< resourceSeriesDisplayPriority(right.gameId);
		});
}

void ResourceSelectScene::sortResourceEntriesAfterCatalogMerge(
	std::size_t firstOnlineEntry)
{
	if (firstOnlineEntry >= resourceEntries.size())
	{
		return;
	}

	// A newly published revision belongs after the trilogy even on devices
	// that have already installed other MODs. Keep their relative order.
	const bool hasRevision = std::any_of(resourceEntries.begin(), resourceEntries.end(),
		[](const ResourceSelectionEntry& entry)
		{
			return OnlineUpdate::foldGameId(entry.gameId) == MoonShadowRevisionId;
		});
	sortResourceEntriesByDisplayOrder(hasRevision ? 0 : firstOnlineEntry);
}

void ResourceSelectScene::updateSelectedResourceDetails(int selectedIndex)
{
	if (focusManager.getFocusedNodeId() == "resource-description")
	{
		// Pointer selection of another resource returns the controller to the list.
		const bool hadSemanticFocus = semanticFocusVisible;
		semanticFocusVisible = focusManager.focusNode("resource-list");
		descriptionFocusArea->activated = false;
		if (!hadSemanticFocus)
		{
			hideSemanticFocus();
		}
	}
	const auto& packs = ResourceManager::instance().getDiscoveredPacks();
	selectedDetails = {};
	inlineDescriptionArea = {};
	descriptionTouchId = TOUCH_UNTOUCHEDID;
	updateDescriptionScrollbar({}, 0, 1);
	detailCoverImage = nullptr;
	if (selectedIndex < 0
		|| selectedIndex >= static_cast<int>(resourceEntries.size()))
	{
		refreshOnlineActionButton();
		return;
	}

	const ResourceSelectionEntry& entry = resourceEntries[selectedIndex];
	selectedDetails.packIndex = selectedIndex;
	selectedDetails.localPackIndex = entry.localPackIndex;
	selectedDetails.name = entry.title;
	selectedDetails.resourceId = valueOrUndeclared(entry.gameId);
	selectedDetails.author = entry.author;
	selectedDetails.onlineAvailable = entry.onlineAvailable;
	selectedDetails.onlineOnly = entry.isOnlineOnly();
	selectedDetails.onlineVersion =
		valueOrUndeclared(entry.onlineVersion);
	selectedDetails.onlineVersionMatches = !entry.isOnlineOnly() &&
		!entry.localVersion.empty() &&
		entry.localVersion == entry.onlineVersion;
	selectedDetails.localVersionNewerThanOnline =
		entry.localVersionNewerThanOnline;
	selectedDetails.hasPendingOnlineArtifacts =
		entry.hasPendingOnlineArtifacts;
	selectedDetails.onlineRequiresNewerEngine = entry.onlineRequiresNewerEngine;
	selectedDetails.wasRecentlySelected = entry.wasRecentlySelected;
	if (entry.configurationError)
	{
		selectedDetails.resourceId = entry.gameId.empty()
			? std::string(u8"不可用") : entry.gameId;
		selectedDetails.version = u8"不可用";
		selectedDetails.releaseDate = u8"不可用";
		selectedDetails.runStatus = u8"资源配置错误，不能进入";
		selectedDetails.description = entry.configurationErrorText;
		selectedDetails.onlineAvailable = false;
		selectedDetails.onlineOnly = false;
		refreshOnlineActionButton();
		return;
	}
	refreshOnlineActionButton();
	if (entry.isOnlineOnly())
	{
		selectedDetails.version = u8"未安装";
		selectedDetails.releaseDate = u8"未声明";
		selectedDetails.runStatus = entry.onlineRequiresNewerEngine
			? std::string(u8"尚未安装；需要先更新主程序")
			: u8"尚未安装；可获取线上版本 " +
				valueOrUndeclared(entry.onlineVersion);
		selectedDetails.description = entry.releaseNotes.empty()
			? std::string(u8"未提供线上说明") : entry.releaseNotes;
		return;
	}
	if (entry.localPackIndex < 0 ||
		entry.localPackIndex >= static_cast<int>(packs.size()))
	{
		selectedDetails = {};
		refreshOnlineActionButton();
		return;
	}

	const ResourceManager::ResourcePack& pack =
		packs[entry.localPackIndex];
	selectedDetails.name = resourcePackTitle(pack);
	selectedDetails.resourceId = valueOrUndeclared(pack.manifest.id);
	selectedDetails.version = valueOrUndeclared(
		pack.manifest.releaseMetadata.displayVersion);
	selectedDetails.author = pack.getDisplayAuthorText();
	selectedDetails.releaseDate = valueOrUndeclared(
		pack.manifest.releaseMetadata.releaseDate);
	selectedDetails.runStatus = describePackRunStatus(pack.compatibility);
	if (entry.onlineAvailable)
	{
		if (entry.onlineRequiresNewerEngine)
		{
			selectedDetails.runStatus += u8"；更新资源需先更新主程序";
		}
		else if (entry.localVersionNewerThanOnline)
		{
			selectedDetails.runStatus += u8"；本地版本较新";
		}
		else if (entry.hasPendingOnlineArtifacts)
		{
			selectedDetails.runStatus += u8"；资源内容仍需更新";
		}
		else
		{
			selectedDetails.runStatus +=
				selectedDetails.onlineVersionMatches
					? std::string(u8"；已与线上版本一致")
					: u8"；线上版本 " +
						valueOrUndeclared(entry.onlineVersion) + u8" 可更新";
		}
	}
	selectedDetails.wasRecentlySelected = pack.wasRecentlySelected;
	selectedDetails.description = u8"未提供简介";

	const bool hasDescription =
		!pack.manifest.releaseMetadata.descriptionFilePath.empty();
	const bool hasCover =
		!pack.manifest.releaseMetadata.coverPath.empty();
	if (!hasDescription && !hasCover)
	{
		return;
	}

	std::filesystem::path packRoot;
	try
	{
		packRoot = std::filesystem::u8path(pack.rootPath);
	}
	catch (const std::exception&)
	{
		return;
	}

	if (hasDescription)
	{
		const ModRelease::DescriptionReadResult description =
			ModRelease::readDescriptionFromPack(
				packRoot, pack.manifest.releaseMetadata);
		if (description.succeeded())
		{
			selectedDetails.description = description.utf8Text.empty()
				? std::string(u8"未提供简介")
				: description.utf8Text;
			selectedDetails.descriptionLoadedFromPack = true;
		}
		else
		{
			GameLog::write(
				"ResourceSelectScene: description load failed"
				" (pack=%s, root=%s, path=%s, status=%s)\n",
				pack.manifest.id.c_str(),
				pack.rootPath.c_str(),
				pack.manifest.releaseMetadata.
					descriptionFilePath.c_str(),
				releaseAssetStatusName(description.status));
		}
	}

	if (!hasCover)
	{
		return;
	}
	const ModRelease::CoverReadResult cover =
		ModRelease::readCoverFromPack(
			packRoot, pack.manifest.releaseMetadata);
	if (!cover.readyForDecode() || cover.encodedBytes.empty()
		|| cover.encodedBytes.size()
			> static_cast<std::size_t>(std::numeric_limits<int>::max())
		|| engine == nullptr)
	{
		GameLog::write(
			"ResourceSelectScene: cover load failed"
				" (pack=%s, root=%s, path=%s, status=%s,"
				" encoded-bytes=%zu)\n",
			pack.manifest.id.c_str(),
			pack.rootPath.c_str(),
			pack.manifest.releaseMetadata.coverPath.c_str(),
			releaseAssetStatusName(cover.status),
			cover.encodedBytes.size());
		return;
	}

	std::unique_ptr<char[]> encodedCover(
		new (std::nothrow) char[cover.encodedBytes.size()]);
	if (encodedCover == nullptr)
	{
		return;
	}
	std::memcpy(encodedCover.get(), cover.encodedBytes.data(),
		cover.encodedBytes.size());
	detailCoverImage = engine->loadImageFromMem(
		encodedCover, static_cast<int>(cover.encodedBytes.size()));
	selectedDetails.coverLoadedFromPack = detailCoverImage != nullptr;
	if (!selectedDetails.coverLoadedFromPack)
	{
		GameLog::write(
			"ResourceSelectScene: cover decode failed"
				" (pack=%s, root=%s, path=%s, dimensions=%llux%llu)\n",
			pack.manifest.id.c_str(),
			pack.rootPath.c_str(),
			pack.manifest.releaseMetadata.coverPath.c_str(),
			static_cast<unsigned long long>(
				cover.dimensions.width),
			static_cast<unsigned long long>(
				cover.dimensions.height));
	}
}

void ResourceSelectScene::beginOnlineCatalogCheck()
{
	if (catalogCheckRunner != nullptr || resourceInstallRunner != nullptr ||
		resourceInstallDialogState != ResourceInstallDialogState::Hidden)
	{
		return;
	}
	const std::string updateSourceUrl =
		ResourceManager::instance().getUpdateSourceUrl();
	const std::string resourceCatalogUrl =
		ResourceManager::instance().getResourceCatalogUrl();
	const std::string applicationCatalogUrl =
		ResourceManager::instance().getApplicationCatalogUrl();
	if (updateSourceUrl.empty() && resourceCatalogUrl.empty() &&
		applicationCatalogUrl.empty())
	{
		catalogCheckState = CatalogCheckState::Failed;
		catalogStatusText =
			u8"未配置资源和主程序在线目录，当前资源仍可直接进入";
		refreshCheckUpdatesButton();
		refreshOnlineActionButton();
		return;
	}

	catalogCheckState = CatalogCheckState::Checking;
	catalogStatusText = u8"正在检查游戏资源和主程序更新";
	onlineResourceCatalogSources = {};
	onlineApplicationCatalogSources = {};
	programUpdateDialogPending = false;
	refreshCheckUpdatesButton();
	refreshOnlineActionButton();
	catalogCheckWorkerResult =
		std::make_shared<CatalogCheckWorkerResult>();
	const std::shared_ptr<CatalogCheckWorkerResult> workerResult =
		catalogCheckWorkerResult;
	catalogCheckRunner =
		std::make_unique<GameLoading::ExclusiveLoadingRunner>(
		[updateSourceUrl,
			resourceCatalogUrl,
			applicationCatalogUrl,
			workerResult](
			const GameLoading::LoadingCancellationToken& cancellationToken)
		{
			std::vector<std::string> resourceCatalogUrls;
			std::vector<std::string> applicationCatalogUrls;
			auto appendCatalogUrl = [](std::vector<std::string>& urls,
				const std::string& url)
			{
				if (!url.empty() &&
					std::find(urls.begin(), urls.end(), url) == urls.end())
				{
					urls.push_back(url);
				}
			};
			if (!updateSourceUrl.empty())
			{
				bool onlineSourcesLoaded = false;
				const OnlineUpdate::HttpsBufferDownloadResult sourceDownload =
					OnlineUpdate::downloadHttpsToMemory(
						updateSourceUrl,
						OnlineUpdate::MaximumUpdateSourceBytes,
						[cancellationToken](std::uint64_t, std::uint64_t)
						{
							return !cancellationToken.
								isCancellationRequested();
						});
				if (cancellationToken.isCancellationRequested())
				{
					return GameLoading::LoadingTaskResult::cancellation();
				}
				OnlineUpdate::UpdateSources sources;
				const std::string sourceText(
					sourceDownload.bytes.begin(), sourceDownload.bytes.end());
				if (sourceDownload.succeeded() &&
					OnlineUpdate::parseUpdateSources(
						sourceText, sources))
				{
					cacheUpdateSources(sourceText);
					resourceCatalogUrls =
						std::move(sources.resourceCatalogUrls);
					applicationCatalogUrls =
						std::move(sources.applicationCatalogUrls);
					onlineSourcesLoaded = true;
				}
				if (!onlineSourcesLoaded && loadCachedUpdateSources(sources))
				{
					resourceCatalogUrls =
						std::move(sources.resourceCatalogUrls);
					applicationCatalogUrls =
						std::move(sources.applicationCatalogUrls);
				}
			}
			appendCatalogUrl(resourceCatalogUrls, resourceCatalogUrl);
			appendCatalogUrl(applicationCatalogUrls, applicationCatalogUrl);

			const OnlineUpdate::HttpsDownloadProgress catalogProgress =
				[cancellationToken](std::uint64_t, std::uint64_t)
				{
					return !cancellationToken.isCancellationRequested();
				};
			workerResult->resource =
				OnlineUpdate::selectCatalogMirrorSources(
					resourceCatalogUrls, catalogProgress);
			const bool resourceSucceeded = workerResult->resource.succeeded();
			if (cancellationToken.isCancellationRequested())
			{
				return GameLoading::LoadingTaskResult::cancellation();
			}
			workerResult->application =
				OnlineUpdate::selectCatalogMirrorSources(
					applicationCatalogUrls, catalogProgress);
			const bool applicationSucceeded =
				workerResult->application.succeeded();
			if (cancellationToken.isCancellationRequested())
			{
				return GameLoading::LoadingTaskResult::cancellation();
			}
			if (!resourceSucceeded && !applicationSucceeded)
			{
				return GameLoading::LoadingTaskResult::failure(
					"Online catalogs are unavailable.");
			}
			return GameLoading::LoadingTaskResult::success();
		});
}

void ResourceSelectScene::pollOnlineCatalogCheck()
{
	if (catalogCheckRunner == nullptr)
	{
		return;
	}
	const GameLoading::ExclusiveLoadingPollStatus status =
		catalogCheckRunner->poll(
			{},
			[this](const GameLoading::ExclusiveLoadingCompletion& completion)
			{
				finishOnlineCatalogCheck(completion);
			});
	if (status == GameLoading::ExclusiveLoadingPollStatus::Finalized)
	{
		catalogCheckRunner.reset();
		catalogCheckWorkerResult.reset();
		refreshCheckUpdatesButton();
	}
}

void ResourceSelectScene::finishOnlineCatalogCheck(
	const GameLoading::ExclusiveLoadingCompletion& completion)
{
	if (catalogCheckWorkerResult == nullptr)
	{
		catalogCheckState = CatalogCheckState::Failed;
		catalogStatusText = u8"检查失败，当前资源仍可直接进入";
		refreshCheckUpdatesButton();
		refreshOnlineActionButton();
		return;
	}

	const bool resourceSucceeded =
		catalogCheckWorkerResult->resource.succeeded();
	const bool applicationSucceeded =
		catalogCheckWorkerResult->application.succeeded();
	if (completion.taskResult.succeeded() &&
		(resourceSucceeded || applicationSucceeded))
	{
		onlineCatalog = resourceSucceeded
			? std::move(catalogCheckWorkerResult->resource.parse.catalog)
			: OnlineUpdate::Catalog();
		onlineApplicationCatalog = applicationSucceeded
			? std::move(catalogCheckWorkerResult->application.parse.catalog)
			: OnlineUpdate::Catalog();
		onlineResourceCatalogSources = resourceSucceeded
			? std::move(catalogCheckWorkerResult->resource.sources)
			: OnlineUpdate::CatalogMirrorSources();
		onlineApplicationCatalogSources = applicationSucceeded
			? std::move(catalogCheckWorkerResult->application.sources)
			: OnlineUpdate::CatalogMirrorSources();
		catalogCheckState = CatalogCheckState::Ready;
		buildResourceList();
		configureFocus();
		int localOnlineCount = 0;
		int onlineOnlyCount = 0;
		for (const ResourceSelectionEntry& entry : resourceEntries)
		{
			if (!entry.onlineAvailable)
			{
				continue;
			}
			if (entry.isOnlineOnly())
			{
				onlineOnlyCount++;
			}
			else
			{
				localOnlineCount++;
			}
		}
		catalogStatusText = u8"检查完成：";
		if (resourceSucceeded)
		{
			catalogStatusText += std::to_string(localOnlineCount);
			catalogStatusText += u8" 个本地资源可获取线上版本，";
			catalogStatusText += std::to_string(onlineOnlyCount);
			catalogStatusText += u8" 个线上资源尚未安装";
		}
		else if (catalogCheckWorkerResult->resource.configured)
		{
			catalogStatusText += u8"资源目录检查失败";
		}
		else
		{
			catalogStatusText += u8"未配置资源目录";
		}
		const OnlineUpdate::ProgramUpdateCheck programUpdate =
			OnlineUpdate::checkProgramUpdate(
				onlineApplicationCatalog,
				JxqyBuildVersion::ProgramUpdateTarget,
				JxqyBuildVersion::EngineVersion);
		if (programUpdatePlatformAvailable())
		{
			if (!applicationSucceeded)
			{
				catalogStatusText +=
					catalogCheckWorkerResult->application.configured
					? u8"；主程序目录检查失败"
					: u8"；未配置主程序目录";
			}
			else
			{
				switch (programUpdate.status)
				{
				case OnlineUpdate::ProgramUpdateStatus::UpdateAvailable:
					catalogStatusText += u8"；线上主程序：" +
						programUpdate.package->versionText + u8"，高于当前版本";
					break;
				case OnlineUpdate::ProgramUpdateStatus::UpToDate:
					if (programUpdate.package != nullptr &&
						programUpdate.versionComparison == 0)
					{
						catalogStatusText += u8"；线上主程序：" +
							programUpdate.package->versionText +
							u8"，与当前版本一致，无需更新；可选重装";
					}
					else if (programUpdate.package != nullptr)
					{
						catalogStatusText += u8"；线上主程序：" +
							programUpdate.package->versionText +
							u8"，低于当前版本，无需更新；可选重装";
#if defined(__ANDROID__)
						catalogStatusText +=
							u8"；Android 系统可能拒绝安装";
#endif
					}
					break;
				case OnlineUpdate::ProgramUpdateStatus::TargetNotFound:
					catalogStatusText += u8"；线上暂未提供当前平台主程序";
					break;
				case OnlineUpdate::ProgramUpdateStatus::InvalidInput:
				default:
					catalogStatusText += u8"；无法判断主程序版本";
					break;
				}
			}
		}
		programUpdateDialogPending = applicationSucceeded &&
			programUpdatePlatformAvailable() && programUpdate.hasUpdate();
		GameLog::write(
			"ResourceSelectScene: online catalogs ready"
			" (resource-ready=%d, application-ready=%d, resources=%zu,"
			" local-matches=%d, online-only=%d)\n",
			resourceSucceeded ? 1 : 0,
			applicationSucceeded ? 1 : 0,
			onlineCatalog.resourcePackages.size(),
			localOnlineCount,
			onlineOnlyCount);
	}
	else
	{
		onlineCatalog = {};
		onlineApplicationCatalog = {};
		onlineResourceCatalogSources = {};
		onlineApplicationCatalogSources = {};
		catalogCheckState = CatalogCheckState::Failed;
		programUpdateDialogPending = false;
		const CatalogCheckWorkerResult::Endpoint* failedEndpoint =
			catalogCheckWorkerResult->resource.configured
			? &catalogCheckWorkerResult->resource
			: &catalogCheckWorkerResult->application;
		if (!failedEndpoint->downloadAttempted)
		{
			catalogStatusText = u8"无法启动在线检查，当前资源仍可直接进入";
		}
		else if (!failedEndpoint->download.succeeded())
		{
			catalogStatusText = catalogDownloadFailureText(
				failedEndpoint->download.status);
			if (failedEndpoint->download.httpStatus != 0)
			{
				catalogStatusText += "（HTTP ";
				catalogStatusText += std::to_string(
					failedEndpoint->download.httpStatus);
				catalogStatusText += "）";
			}
		}
		else if (!failedEndpoint->parse.issues.empty())
		{
			const OnlineUpdate::CatalogParseIssue& issue =
				failedEndpoint->parse.issues.front();
			catalogStatusText = u8"在线目录格式错误";
			if (!issue.section.empty())
			{
				catalogStatusText += "：" + issue.section;
				if (!issue.field.empty())
				{
					catalogStatusText += "." + issue.field;
				}
			}
		}
		else
		{
			catalogStatusText = u8"检查失败，当前资源仍可直接进入";
		}
		GameLog::write(
			"ResourceSelectScene: online catalog checks failed"
			" (resource-status=%d, resource-issues=%zu,"
			" application-status=%d, application-issues=%zu)\n",
			static_cast<int>(
				catalogCheckWorkerResult->resource.download.status),
			catalogCheckWorkerResult->resource.parse.issues.size(),
			static_cast<int>(
				catalogCheckWorkerResult->application.download.status),
			catalogCheckWorkerResult->application.parse.issues.size());
	}
	refreshCheckUpdatesButton();
	refreshOnlineActionButton();
}

void ResourceSelectScene::presentPendingProgramUpdateDialog()
{
	if (!programUpdateDialogPending)
	{
		return;
	}
	if (catalogCheckState != CatalogCheckState::Ready ||
		!programUpdatePlatformAvailable())
	{
		programUpdateDialogPending = false;
		return;
	}
	if (catalogCheckRunner != nullptr || resourceInstallRunner != nullptr ||
		displaySettingsVisible || cheatHelpVisible ||
		externalResourceDialogVisible || resourceInstallDialogState !=
			ResourceInstallDialogState::Hidden)
	{
		return;
	}

	const OnlineUpdate::ProgramUpdateCheck update =
		OnlineUpdate::checkProgramUpdate(
			onlineApplicationCatalog,
			JxqyBuildVersion::ProgramUpdateTarget,
			JxqyBuildVersion::EngineVersion);
	programUpdateDialogPending = false;
	if (update.hasUpdate() && canUseOnlineProgramPackage(update))
	{
		beginProgramDownloadConfirmation();
	}
}

void ResourceSelectScene::refreshCheckUpdatesButton()
{
	if (checkUpdatesButton == nullptr)
	{
		return;
	}
	const bool compact = getExitButtonRect().w < HeaderActionButtonWidth;
	checkUpdatesButton->setFontSize(compact
		? HeaderActionCompactFontSize : HeaderActionFontSize);
	checkUpdatesButton->activated =
		!displaySettingsVisible &&
		!resourcePackageImportSelectionPending &&
		resourceInstallDialogState == ResourceInstallDialogState::Hidden &&
		resourceInstallRunner == nullptr && catalogCheckRunner == nullptr &&
		catalogCheckState != CatalogCheckState::Checking;
	switch (catalogCheckState)
	{
	case CatalogCheckState::Checking:
		checkUpdatesButton->setUTF8Str(
			compact ? u8"检查中" : u8"正在检查更新");
		break;
	case CatalogCheckState::Ready:
		checkUpdatesButton->setUTF8Str(
			compact ? u8"查更新" : u8"重新检查更新");
		break;
	case CatalogCheckState::Failed:
		checkUpdatesButton->setUTF8Str(
			compact ? u8"查更新" : u8"重新检查更新");
		break;
	case CatalogCheckState::NotChecked:
	default:
		checkUpdatesButton->setUTF8Str(
			compact ? u8"查更新" : u8"检查更新");
		break;
	}
	refreshProgramActionButton();
}

void ResourceSelectScene::refreshProgramActionButton()
{
	if (programActionButton == nullptr)
	{
		return;
	}
	bool available = false;
	if (!displaySettingsVisible && !cheatHelpVisible &&
		!resourcePackageImportSelectionPending &&
		!externalResourceDialogVisible &&
		catalogCheckState == CatalogCheckState::Ready &&
		programUpdatePlatformAvailable() && catalogCheckRunner == nullptr &&
		resourceInstallRunner == nullptr && resourceInstallDialogState ==
			ResourceInstallDialogState::Hidden)
	{
		const OnlineUpdate::ProgramUpdateCheck update =
			OnlineUpdate::checkProgramUpdate(
				onlineApplicationCatalog,
				JxqyBuildVersion::ProgramUpdateTarget,
				JxqyBuildVersion::EngineVersion);
		available = canUseOnlineProgramPackage(update);
	}
	if (!available)
	{
		if (programActionButton->visible || programActionButton->activated)
		{
			programActionButton->cancelPointerInteraction();
		}
		programActionButton->visible = false;
		programActionButton->activated = false;
		return;
	}

	const bool compact = panelWidth < HeaderActionCompactPanelWidth || compactMobileLayout;
	programActionButton->setFontSize(getExitButtonRect().w < HeaderActionButtonWidth
		? HeaderActionCompactFontSize : HeaderActionFontSize);
	const OnlineUpdate::ProgramUpdateCheck update =
		OnlineUpdate::checkProgramUpdate(
			onlineApplicationCatalog,
			JxqyBuildVersion::ProgramUpdateTarget,
			JxqyBuildVersion::EngineVersion);
	const bool updateAvailable = update.hasUpdate();
	programActionButton->setUTF8Str(
		updateAvailable
			? (compact ? u8"主程序" : u8"更新主程序")
			: (compact ? u8"重装" : u8"可选重装线上版本"));
	programActionButton->visible = true;
	programActionButton->activated = true;
	// Keep an active press across layout passes while the action stays available.
}

void ResourceSelectScene::exitApplication()
{
#if defined(__ANDROID__)
	if (Config::closeAndroidProcessOnExit)
	{
		auto* environment = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
		if (environment != nullptr)
		{
			jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
			if (activity != nullptr)
			{
				jclass activityClass = environment->GetObjectClass(activity);
				if (activityClass != nullptr)
				{
					const jmethodID method = environment->GetMethodID(
						activityClass, "requestProcessExitAfterGame", "()V");
					if (method != nullptr)
					{
						environment->CallVoidMethod(activity, method);
					}
					environment->DeleteLocalRef(activityClass);
				}
				environment->DeleteLocalRef(activity);
			}
			if (environment->ExceptionCheck())
			{
				environment->ExceptionClear();
				GameLog::write("ResourceSelectScene: failed to mark Android process exit\n");
			}
		}
	}
#endif
	stop(erExit);
}

void ResourceSelectScene::activateCheckUpdatesButton()
{
	if (catalogCheckRunner != nullptr || resourceInstallRunner != nullptr ||
		resourceInstallDialogState != ResourceInstallDialogState::Hidden)
	{
		return;
	}
	beginOnlineCatalogCheck();
}

void ResourceSelectScene::activateProgramActionButton()
{
	if (catalogCheckState != CatalogCheckState::Ready ||
		catalogCheckRunner != nullptr || resourceInstallRunner != nullptr ||
		resourceInstallDialogState != ResourceInstallDialogState::Hidden)
	{
		return;
	}
	const OnlineUpdate::ProgramUpdateCheck update =
		OnlineUpdate::checkProgramUpdate(
			onlineApplicationCatalog,
			JxqyBuildVersion::ProgramUpdateTarget,
			JxqyBuildVersion::EngineVersion);
	if (canUseOnlineProgramPackage(update))
	{
		beginProgramDownloadConfirmation();
	}
}

void ResourceSelectScene::refreshOnlineActionButton()
{
	if (onlineActionButton == nullptr)
	{
		return;
	}
	const bool available = !displaySettingsVisible && !cheatHelpVisible &&
		!resourcePackageImportSelectionPending &&
		!externalResourceDialogVisible &&
		resourceInstallDialogState == ResourceInstallDialogState::Hidden &&
		selectedDetails.packIndex >= 0 && selectedDetails.onlineAvailable &&
		!selectedDetails.onlineRequiresNewerEngine &&
		catalogCheckState == CatalogCheckState::Ready;
	onlineActionButton->visible = available;
	onlineActionButton->activated = available;
	if (available)
	{
		onlineActionButton->setUTF8Str(
			selectedDetails.onlineOnly
				? u8"下载此游戏"
				: selectedDetails.localVersionNewerThanOnline
					? u8"使用线上版本"
				: selectedDetails.hasPendingOnlineArtifacts
					? u8"继续更新"
				: selectedDetails.onlineVersionMatches
					? u8"重新下载" : u8"更新此游戏");
		onlineActionButton->rect = getOnlineActionButtonRect();
	}
	else
	{
		onlineActionButton->cancelPointerInteraction();
	}
	refreshResourceManagementButtons();
}

void ResourceSelectScene::refreshResourceManagementButtons()
{
	const bool dialogHidden = !displaySettingsVisible && !cheatHelpVisible &&
		!resourcePackageImportSelectionPending &&
		!externalResourceDialogVisible &&
		resourceInstallDialogState == ResourceInstallDialogState::Hidden;
	if (resourceRemoveButton != nullptr)
	{
		const bool removableSelection = dialogHidden &&
			ResourceManager::instance().isResourcePackRemovable(
				selectedDetails.localPackIndex);
		resourceRemoveButton->visible = removableSelection;
		resourceRemoveButton->activated = removableSelection;
		if (removableSelection)
		{
			resourceRemoveButton->rect = getResourceRemoveButtonRect();
		}
		else
		{
			resourceRemoveButton->cancelPointerInteraction();
		}
	}
	if (saveManagementButton != nullptr)
	{
		saveManagementButton->visible = dialogHidden;
		saveManagementButton->activated = dialogHidden;
		if (dialogHidden)
		{
			saveManagementButton->rect = getSaveManagementButtonRect();
		}
		else
		{
			saveManagementButton->cancelPointerInteraction();
		}
	}
}

void ResourceSelectScene::showResourcePackageImportMenu()
{
	if (!resourcePackageImportAvailable() ||
		resourcePackageImportSelectionPending ||
		resourceInstallRunner != nullptr ||
		resourceInstallDialogState != ResourceInstallDialogState::Hidden)
	{
		return;
	}
	cancelPointerInteraction();
	resourceInstallOperation = ResourceInstallOperation::ResourceImport;
	resourceInstallDialogState = ResourceInstallDialogState::ChoosingImportType;
	pendingResourceInstall = {};
	pendingImportedPackage = {};
	resourceInstallDialogMessage.clear();
	resourceInstallConfirmationPage = 0;
	setMainControlsAvailable(false);
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode("install-primary");
	updateFocusPresentation();
}

void ResourceSelectScene::beginResourcePackageImportSelection(
	ResourcePackageImportKind kind)
{
	if (!resourcePackageImportAvailable() ||
		resourcePackageImportSelectionPending ||
		resourceInstallRunner != nullptr ||
		resourceInstallDialogState !=
			ResourceInstallDialogState::ChoosingImportType)
	{
		return;
	}
	cancelPointerInteraction();
	if (!AndroidExternalStorage::requestResourcePackageImport())
	{
		catalogStatusText = u8"无法打开 Android 文件选择器";
		return;
	}
	resourcePackageImportKind = kind;
	resourcePackageImportSelectionPending = true;
	catalogStatusText = kind == ResourcePackageImportKind::Full
		? std::string(u8"请选择完整资源包或 common ZIP")
		: std::string(u8"请选择增量资源包 ZIP");
	setMainControlsAvailable(false);
	semanticFocusVisible = false;
	updateFocusPresentation();
}

void ResourceSelectScene::pollResourcePackageImportSelection()
{
	if (!resourcePackageImportSelectionPending)
	{
		return;
	}
	const AndroidExternalStorage::ResourcePackageImportSelection selection =
		AndroidExternalStorage::consumeResourcePackageImportSelection();
	using SelectionStatus =
		AndroidExternalStorage::ResourcePackageImportSelectionStatus;
	if (selection.status == SelectionStatus::Pending)
	{
		return;
	}
	resourcePackageImportSelectionPending = false;
	if (selection.status == SelectionStatus::Cancelled)
	{
		catalogStatusText = u8"已取消导入资源包";
		semanticFocusVisible = focusManager.focusNode(
			resourcePackageImportKind == ResourcePackageImportKind::Full
				? "install-primary" : "install-secondary");
		updateFocusPresentation();
		return;
	}
	if (selection.status == SelectionStatus::Failed)
	{
		catalogStatusText = selection.errorMessage.empty()
			? std::string(u8"无法读取所选资源包")
			: selection.errorMessage;
		semanticFocusVisible = focusManager.focusNode(
			resourcePackageImportKind == ResourcePackageImportKind::Full
				? "install-primary" : "install-secondary");
		updateFocusPresentation();
		return;
	}
	beginResourcePackageImportPreparation(selection.archivePath);
}

void ResourceSelectScene::beginResourcePackageImportPreparation(
	const std::string& archivePathText)
{
	std::filesystem::path archivePath;
	std::filesystem::path collectionRoot;
	try
	{
		archivePath = std::filesystem::u8path(archivePathText);
		collectionRoot = std::filesystem::u8path(
			ResourceManager::instance().getWritableResourceCollectionRoot());
	}
	catch (const std::exception&)
	{
		archivePath.clear();
		collectionRoot.clear();
	}
	std::error_code canonicalError;
	if (!collectionRoot.empty())
	{
		collectionRoot = std::filesystem::canonical(
			collectionRoot, canonicalError);
	}
	if (archivePath.empty() || !isPlainRegularFile(archivePath) ||
		collectionRoot.empty() || canonicalError ||
		!isPlainDirectory(collectionRoot))
	{
		resourceInstallOperation = ResourceInstallOperation::ResourceImport;
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
			u8"所选资源包或应用专属资源目录不可用";
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-primary");
		updateFocusPresentation();
		return;
	}

	std::error_code sizeError;
	const std::uintmax_t archiveSize =
		std::filesystem::file_size(archivePath, sizeError);
	const std::filesystem::space_info space =
		std::filesystem::space(collectionRoot, sizeError);
	if (sizeError || archiveSize == 0 ||
		archiveSize > std::numeric_limits<std::uint64_t>::max() ||
		archiveSize > std::numeric_limits<std::uint64_t>::max() -
			ResourceDownloadDiskHeadroom ||
		space.available < archiveSize + ResourceDownloadDiskHeadroom)
	{
		resourceInstallOperation = ResourceInstallOperation::ResourceImport;
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
			sizeError ? std::string(u8"无法检查资源包或磁盘空间")
				: std::string(u8"磁盘空间不足，无法导入资源包");
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-primary");
		updateFocusPresentation();
		return;
	}

	const std::filesystem::path updateDirectory =
		OnlineUpdate::resourceUpdateDirectoryPath(collectionRoot);
	const std::filesystem::path workspacePath =
		OnlineUpdate::resourceUpdateWorkspacePath(collectionRoot);
	const std::filesystem::path preparedRoot = workspacePath / "prepared";
	std::error_code error;
	const bool updateDirectoryExists =
		std::filesystem::exists(updateDirectory, error);
	if (error || (!updateDirectoryExists &&
		(!std::filesystem::create_directory(updateDirectory, error) || error)) ||
		!isPlainDirectory(updateDirectory) ||
		std::filesystem::exists(workspacePath, error) || error ||
		!std::filesystem::create_directories(preparedRoot, error) || error ||
		!isPlainDirectory(workspacePath) || !isPlainDirectory(preparedRoot))
	{
		resourceInstallOperation = ResourceInstallOperation::ResourceImport;
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
			u8"已有待处理资源更新，或无法创建安全的导入暂存目录";
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-primary");
		updateFocusPresentation();
		return;
	}

	resourceInstallOperation = ResourceInstallOperation::ResourceImport;
	pendingResourceInstall = {};
	pendingResourceInstall.collectionRoot = collectionRoot.generic_u8string();
	pendingResourceInstall.totalDownloadBytes =
		static_cast<std::uint64_t>(archiveSize);
	resourceInstallWorkerResult =
		std::make_shared<ResourceInstallWorkerResult>();
	resourceInstallWorkerResult->operation = resourceInstallOperation;
	resourceInstallWorkerResult->resourceImportStage =
		ResourceImportWorkerStage::PreparingArchive;
	resourceInstallWorkerResult->packageCount = 1;
	resourceInstallWorkerResult->totalBytes =
		pendingResourceInstall.totalDownloadBytes;
	resourceInstallWorkerResult->progressStage.store(
		ResourceInstallProgressStage::ValidatingAndExtracting,
		std::memory_order_release);
	const std::shared_ptr<ResourceInstallWorkerResult> workerResult =
		resourceInstallWorkerResult;
	const ResourcePackageImportKind importKind = resourcePackageImportKind;
	resourceInstallDialogState = ResourceInstallDialogState::Downloading;
	resourceInstallDialogMessage = importKind == ResourcePackageImportKind::Full
		? std::string(u8"正在校验并解压完整资源包")
		: std::string(u8"正在校验并解压增量资源包");
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode("install-secondary");
	resourceInstallRunner =
		std::make_unique<GameLoading::ExclusiveLoadingRunner>(
			[archivePath, workspacePath, workerResult, importKind](
				const GameLoading::LoadingCancellationToken& cancellationToken)
			{
				const std::filesystem::path preparedPackagePath =
					workspacePath / "prepared" /
					(importKind == ResourcePackageImportKind::Full
						? "package-0" : "overlay-0");
				workerResult->importedPackage = importKind ==
						ResourcePackageImportKind::Full
					? OnlineUpdate::prepareImportedFullResourcePackageArchive(
						archivePath, preparedPackagePath)
					: OnlineUpdate::
						prepareImportedIncrementalResourcePackageArchive(
							archivePath, preparedPackagePath);
				std::error_code archiveCleanupError;
				std::filesystem::remove(archivePath, archiveCleanupError);
				if (cancellationToken.isCancellationRequested())
				{
					std::error_code cleanupError;
					std::filesystem::remove_all(workspacePath, cleanupError);
					if (cleanupError)
					{
						workerResult->importedPackage.archive.status =
							OnlineUpdate::ResourcePackageArchiveStatus::CleanupFailed;
						return GameLoading::LoadingTaskResult::failure(
							"Cancelled resource import cleanup failed.");
					}
					return GameLoading::LoadingTaskResult::cancellation();
				}
				if (!workerResult->importedPackage.succeeded())
				{
					std::error_code cleanupError;
					std::filesystem::remove_all(workspacePath, cleanupError);
					if (cleanupError)
					{
						workerResult->importedPackage.archive.status =
							OnlineUpdate::ResourcePackageArchiveStatus::CleanupFailed;
					}
					return GameLoading::LoadingTaskResult::failure(
						"Imported resource package validation failed.");
				}
				workerResult->completedBytes.store(
					workerResult->totalBytes, std::memory_order_release);
				return GameLoading::LoadingTaskResult::success();
			});
}

bool ResourceSelectScene::buildResourceImportConfirmation(
	const OnlineUpdate::ImportedResourcePackageMetadata& package,
	ResourcePackageImportKind kind,
	ResourceInstallConfirmation& confirmation,
	std::string& errorText) const
{
	confirmation = {};
	errorText.clear();
	if ((!package.common &&
			!OnlineUpdate::isValidOnlineGameId(package.gameId)) ||
		(package.common && kind != ResourcePackageImportKind::Full))
	{
		errorText = u8"资源包身份无效";
		return false;
	}
	std::filesystem::path collectionRoot;
	try
	{
		collectionRoot = std::filesystem::canonical(
			std::filesystem::u8path(
				ResourceManager::instance().getWritableResourceCollectionRoot()));
	}
	catch (const std::exception&)
	{
		errorText = u8"应用专属资源目录无效";
		return false;
	}
	if (!isPlainDirectory(collectionRoot))
	{
		errorText = u8"应用专属资源目录不可用";
		return false;
	}
	if (package.common)
	{
		const std::filesystem::path commonRoot = collectionRoot / "common";
		std::error_code commonError;
		const bool replacing = std::filesystem::exists(commonRoot, commonError);
		if (commonError || (replacing && !isPlainDirectory(commonRoot)))
		{
			errorText = u8"现有 common 目录不可安全替换";
			return false;
		}
		confirmation.requestedGameId = "common";
		confirmation.collectionRoot = collectionRoot.generic_u8string();
		confirmation.totalDownloadBytes = package.artifactSize;
		confirmation.requestedResourceInstalled = replacing;
		confirmation.targets.push_back({ "common", "common" });
		ResourceInstallConfirmationItem item;
		item.title = u8"公共资源 common";
		item.version = package.displayVersion;
		item.targetDirectoryName = "common";
		item.replacing = replacing;
		item.releaseNotes = u8"common 版本：" +
			valueOrUndeclared(package.displayVersion) +
			u8"\n将完整替换应用专属 common。内容不兼容时，"
			u8"可重新导入正确 common 修复";
		confirmation.items.push_back(std::move(item));
		return true;
	}

	bool sameGameInstalled = false;
	bool sameVersionInstalled = false;
	bool overridingPackagedResource = false;
	std::string targetDirectoryName;
	std::filesystem::path installedResourceRoot;
	const auto& packs = ResourceManager::instance().getDiscoveredPacks();
	std::vector<std::string> warnings;
	ModRelease::ModReleaseMetadata releaseMetadata;
	releaseMetadata.minimumEngineVersion = package.minimumEngineVersion;
	const ModRelease::CompatibilityStatus compatibility =
		ModRelease::evaluateCompatibility(
			releaseMetadata, JxqyBuildVersion::EngineVersion).status;
	if (compatibility ==
		ModRelease::CompatibilityStatus::RequiresNewerEngine)
	{
		warnings.push_back(
			u8"警告：当前引擎版本过低；允许导入，但当前版本不能进入");
	}
	else if (compatibility ==
		ModRelease::CompatibilityStatus::InvalidMinimumEngineVersion)
	{
		warnings.push_back(u8"警告：兼容性声明无效，运行结果未知");
	}
	for (const std::string& dependencyId : package.dependencyGameIds)
	{
		const std::size_t dependencyCount = static_cast<std::size_t>(
			std::count_if(
				packs.begin(), packs.end(),
				[&dependencyId](const ResourceManager::ResourcePack& pack)
				{
					return OnlineUpdate::foldGameId(pack.manifest.id) ==
						OnlineUpdate::foldGameId(dependencyId);
				}));
		if (dependencyCount != 1)
		{
			warnings.push_back(dependencyCount == 0
				? std::string(u8"警告：缺少依赖 ") + dependencyId
				: std::string(u8"警告：依赖 ID 重复 ") + dependencyId);
		}
	}
	std::size_t sameIdentifierCount = 0;
	for (const ResourceManager::ResourcePack& pack : packs)
	{
		if (OnlineUpdate::foldGameId(pack.manifest.id) !=
			OnlineUpdate::foldGameId(package.gameId))
		{
			continue;
		}
		sameIdentifierCount++;
		sameGameInstalled = true;
		sameVersionInstalled = sameVersionInstalled ||
			pack.manifest.releaseMetadata.displayVersion ==
				package.displayVersion;
		std::error_code canonicalError;
		std::filesystem::path packRoot;
		try
		{
			packRoot = std::filesystem::canonical(
				std::filesystem::u8path(pack.rootPath), canonicalError);
		}
		catch (const std::exception&)
		{
			overridingPackagedResource = pack.sourceTag.empty();
			continue;
		}
		std::error_code equivalentError;
		if (canonicalError || !std::filesystem::equivalent(
			packRoot.parent_path(), collectionRoot, equivalentError) ||
			equivalentError)
		{
			overridingPackagedResource = pack.sourceTag.empty();
			continue;
		}
		if (!isPlainDirectory(packRoot))
		{
			errorText = u8"现有同 ID 资源目录不可安全替换";
			return false;
		}
		const std::string candidate =
			packRoot.filename().generic_u8string();
		if (!isSafeResourceDirectoryName(candidate) ||
			(!targetDirectoryName.empty() &&
				foldAscii(targetDirectoryName) != foldAscii(candidate)))
		{
			errorText = u8"存在多个同 ID 的可写资源目录";
			return false;
		}
		targetDirectoryName = candidate;
		installedResourceRoot = packRoot;
	}
	if (sameIdentifierCount > 1)
	{
		errorText = u8"存在多个同 ID 资源，无法确定导入目标";
		return false;
	}
	if (sameIdentifierCount == 1 && targetDirectoryName.empty() &&
		!(kind == ResourcePackageImportKind::Full &&
			overridingPackagedResource))
	{
		errorText = kind == ResourcePackageImportKind::Incremental
			? std::string(u8"增量包只能覆盖应用专属目录中的同 ID 基包")
			: std::string(u8"同 ID 资源位于只读或外部目录，无法安全替换");
		return false;
	}
	if (kind == ResourcePackageImportKind::Incremental &&
		(sameIdentifierCount != 1 || installedResourceRoot.empty()))
	{
		errorText = u8"增量包需要一个同 ID 的可写完整基包";
		return false;
	}

	if (kind == ResourcePackageImportKind::Full &&
		targetDirectoryName.empty())
	{
		std::set<std::string> occupiedNames;
		std::error_code directoryError;
		for (std::filesystem::directory_iterator iterator(
				collectionRoot,
				std::filesystem::directory_options::skip_permission_denied,
				directoryError), end;
			!directoryError && iterator != end;
			iterator.increment(directoryError))
		{
			occupiedNames.insert(foldAscii(
				iterator->path().filename().generic_u8string()));
		}
		if (directoryError)
		{
			errorText = u8"无法读取应用专属资源目录";
			return false;
		}
		if (!package.installDirectory.empty() &&
			!isSafeResourceDirectoryName(package.installDirectory))
		{
			errorText = u8"资源包声明的安装目录名不安全";
			return false;
		}
		const std::string baseName = !package.installDirectory.empty()
			? package.installDirectory
			: (isSafeResourceDirectoryName(package.gameId)
				? package.gameId : std::string("resource"));
		targetDirectoryName = baseName;
		for (int suffix = 2;
			occupiedNames.find(foldAscii(targetDirectoryName)) !=
				occupiedNames.end(); suffix++)
		{
			targetDirectoryName = baseName + "-" + std::to_string(suffix);
		}
	}

	confirmation.requestedGameId = package.gameId;
	confirmation.collectionRoot = collectionRoot.generic_u8string();
	confirmation.totalDownloadBytes = package.artifactSize;
	confirmation.requestedResourceInstalled = sameGameInstalled;
	confirmation.requestedVersionMatches = sameVersionInstalled;
	confirmation.targets.push_back({ package.gameId, targetDirectoryName });
	if (kind == ResourcePackageImportKind::Incremental)
	{
		confirmation.installedResourceRoots.emplace(
			package.gameId, installedResourceRoot);
	}
	ResourceInstallConfirmationItem item;
	item.title = package.displayName.empty()
		? package.gameId : package.displayName;
	item.version = package.displayVersion;
	item.targetDirectoryName = targetDirectoryName;
	item.replacing = sameGameInstalled;
	item.artifactKind = kind == ResourcePackageImportKind::Incremental
		? OnlineUpdate::ResourceDownloadPlan::ArtifactKind::Incremental
		: OnlineUpdate::ResourceDownloadPlan::ArtifactKind::Full;
	item.releaseNotes = kind == ResourcePackageImportKind::Incremental
		? std::string(u8"导入类型：增量包\n增量导入会保留 ZIP 中未覆盖的旧文件。"
			u8"如果误选了完整包，可能残留旧文件，可重新导入正确完整包修复")
		: std::string(u8"导入类型：完整包\n完整导入会完全替换同 ID 资源。"
			u8"如果选择的不是完整包，游戏可能无法运行，可重新导入正确完整包修复");
	if (overridingPackagedResource)
	{
		item.releaseNotes +=
			u8"\n内置资源不可修改，本次会在应用专属目录安装覆盖版本；"
			u8"删除覆盖版本后可恢复使用内置资源";
	}
	item.releaseNotes += u8"\n最低引擎版本：" +
		valueOrUndeclared(package.minimumEngineVersion);
	if (!package.author.empty())
	{
		item.releaseNotes += u8"\n作者：" + package.author;
	}
	if (!package.dependencyGameIds.empty())
	{
		item.releaseNotes += u8"\n依赖：";
		for (std::size_t index = 0;
			index < package.dependencyGameIds.size(); index++)
		{
			if (index != 0)
			{
				item.releaseNotes += ", ";
			}
			item.releaseNotes += package.dependencyGameIds[index];
		}
	}
	if (package.resourceOnly)
	{
		warnings.push_back(
			u8"提示：这是 ResourceOnly 资源包，不能作为独立游戏进入");
	}
	for (const std::string& warning : warnings)
	{
		item.releaseNotes += "\n" + warning;
	}
	confirmation.items.push_back(std::move(item));
	return true;
}

void ResourceSelectScene::startConfirmedResourceImport()
{
	if (resourceInstallOperation != ResourceInstallOperation::ResourceImport ||
		resourceInstallDialogState != ResourceInstallDialogState::Confirming ||
		resourceInstallRunner != nullptr ||
		pendingResourceInstall.targets.size() != 1)
	{
		return;
	}
	if (resourcePackageImportKind == ResourcePackageImportKind::Incremental)
	{
		const auto installedRoot =
			pendingResourceInstall.installedResourceRoots.find(
				pendingResourceInstall.requestedGameId);
		std::filesystem::path collectionRoot;
		try
		{
			collectionRoot = std::filesystem::u8path(
				pendingResourceInstall.collectionRoot);
		}
		catch (const std::exception&)
		{
			collectionRoot.clear();
		}
		std::uint64_t installedBytes = 0;
		std::error_code spaceError;
		const std::filesystem::space_info space = collectionRoot.empty()
			? std::filesystem::space_info{}
			: std::filesystem::space(collectionRoot, spaceError);
		if (installedRoot ==
				pendingResourceInstall.installedResourceRoots.end() ||
			collectionRoot.empty() || spaceError ||
			!calculatePlainDirectoryBytes(
				installedRoot->second, installedBytes) ||
			installedBytes > std::numeric_limits<std::uint64_t>::max() -
				ResourceDownloadDiskHeadroom ||
			space.available < installedBytes + ResourceDownloadDiskHeadroom)
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage = spaceError
				? std::string(u8"无法检查增量安装所需磁盘空间")
				: std::string(u8"增量安装需要复制完整基包，磁盘空间不足或基包不安全");
			refreshResourceInstallDialogControls();
			semanticFocusVisible = focusManager.focusNode("install-primary");
			updateFocusPresentation();
			return;
		}

		const std::filesystem::path workspacePath =
			OnlineUpdate::resourceUpdateWorkspacePath(collectionRoot);
		resourceInstallWorkerResult =
			std::make_shared<ResourceInstallWorkerResult>();
		resourceInstallWorkerResult->operation = resourceInstallOperation;
		resourceInstallWorkerResult->resourceImportStage =
			ResourceImportWorkerStage::MaterializingIncremental;
		resourceInstallWorkerResult->packageCount = 1;
		resourceInstallWorkerResult->totalBytes = installedBytes;
		resourceInstallWorkerResult->progressStage.store(
			ResourceInstallProgressStage::Staging,
			std::memory_order_release);
		const std::shared_ptr<ResourceInstallWorkerResult> workerResult =
			resourceInstallWorkerResult;
		const OnlineUpdate::ImportedResourcePackageMetadata package =
			pendingImportedPackage;
		const std::filesystem::path installedResourcePath =
			installedRoot->second;
		const std::string requestedGameId =
			pendingResourceInstall.requestedGameId;
		const std::vector<OnlineUpdate::ResourceInstallTarget> targets =
			pendingResourceInstall.targets;
		resourceInstallDialogState = ResourceInstallDialogState::Downloading;
		resourceInstallDialogMessage =
			u8"正在复制基包并应用增量资源";
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-secondary");
		resourceInstallRunner =
			std::make_unique<GameLoading::ExclusiveLoadingRunner>(
				[collectionRoot,
				 workspacePath,
				 installedResourcePath,
				 requestedGameId,
				 targets,
				 package,
				 workerResult](
					const GameLoading::LoadingCancellationToken& cancellationToken)
				{
					workerResult->importedMaterialization =
						OnlineUpdate::materializeImportedIncrementalResourcePackage(
							package,
							installedResourcePath,
							workspacePath / "prepared" / "overlay-0",
							workspacePath / "prepared" / "package-0");
					if (cancellationToken.isCancellationRequested())
					{
						std::error_code cleanupError;
						std::filesystem::remove_all(workspacePath, cleanupError);
						return cleanupError
							? GameLoading::LoadingTaskResult::failure(
								"Cancelled incremental import cleanup failed.")
							: GameLoading::LoadingTaskResult::cancellation();
					}
					if (!workerResult->importedMaterialization.succeeded())
					{
						return GameLoading::LoadingTaskResult::failure(
							"Imported incremental package materialization failed.");
					}
					workerResult->transaction =
						OnlineUpdate::stageResourceInstallTransaction(
							collectionRoot, requestedGameId, targets);
					if (workerResult->transaction.status !=
						OnlineUpdate::ResourceInstallTransactionStatus::Success)
					{
						return GameLoading::LoadingTaskResult::failure(
							"Imported incremental package staging failed.");
					}
					workerResult->completedBytes.store(
						workerResult->totalBytes, std::memory_order_release);
					return GameLoading::LoadingTaskResult::success();
				});
		return;
	}
	const OnlineUpdate::ResourceInstallTransactionResult transaction =
		OnlineUpdate::stageResourceInstallTransaction(
			std::filesystem::u8path(pendingResourceInstall.collectionRoot),
			pendingResourceInstall.requestedGameId,
			pendingResourceInstall.targets);
	if (transaction.status !=
		OnlineUpdate::ResourceInstallTransactionStatus::Success)
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
			resourceTransactionFailureText(transaction.status);
		cleanupPendingResourceImportWorkspace();
	}
	else
	{
		std::string activationError;
		if (ResourceManager::instance().activateStagedResourceInstall(
			activationError, true))
		{
			buildResourceList();
			configureFocus();
			resourceInstallDialogState = ResourceInstallDialogState::Completed;
			resourceInstallDialogMessage =
				u8"资源包已导入应用专属目录并刷新资源列表。"
				u8"关闭此提示后即可选择进入";
			catalogStatusText = u8"资源包导入完成";
		}
		else
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage = activationError.empty()
				? std::string(u8"资源包未能启用，请重启后重试")
				: activationError;
			catalogStatusText = u8"资源包导入失败";
		}
	}
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode("install-primary");
	updateFocusPresentation();
}

bool ResourceSelectScene::cleanupPendingResourceImportWorkspace()
{
	if (pendingResourceInstall.collectionRoot.empty())
	{
		return true;
	}
	std::filesystem::path collectionRoot;
	try
	{
		collectionRoot = std::filesystem::u8path(
			pendingResourceInstall.collectionRoot);
	}
	catch (const std::exception&)
	{
		return false;
	}
	const std::filesystem::path workspacePath =
		OnlineUpdate::resourceUpdateWorkspacePath(collectionRoot);
	if (!removePlainOwnedDirectoryIfPresent(workspacePath))
	{
		return false;
	}
	std::error_code error;
	std::filesystem::remove(
		OnlineUpdate::resourceUpdateDirectoryPath(collectionRoot), error);
	return true;
}

bool ResourceSelectScene::buildResourceInstallConfirmation(
	int selectedIndex,
	ResourceInstallConfirmation& confirmation,
	std::string& errorText,
	bool forceReinstallIfCurrent) const
{
	confirmation = {};
	errorText.clear();
	if (selectedIndex < 0 ||
		selectedIndex >= static_cast<int>(resourceEntries.size()))
	{
		errorText = u8"未选择线上资源";
		return false;
	}
	const ResourceSelectionEntry& selectedEntry =
		resourceEntries[selectedIndex];
	if (!selectedEntry.onlineAvailable || selectedEntry.gameId.empty())
	{
		errorText = u8"所选资源没有线上条目";
		return false;
	}
	const bool requestedResourceInstalled = !selectedEntry.isOnlineOnly();
	const bool requestedVersionMatches =
		requestedResourceInstalled && !selectedEntry.localVersion.empty() &&
		selectedEntry.localVersion == selectedEntry.onlineVersion;
	const InstalledResourceState installedState = installedResourceState();
	OnlineUpdate::RequestedResourceDownloadMode requestedDownloadMode =
		OnlineUpdate::RequestedResourceDownloadMode::IfNeeded;
	OnlineUpdate::ResourceDownloadPlan plan =
		OnlineUpdate::planResourceDownload(
			onlineCatalog,
			selectedEntry.gameId,
			JxqyBuildVersion::EngineVersion,
			installedState.artifacts,
			requestedDownloadMode);
	if (forceReinstallIfCurrent && plan.succeeded() &&
		(selectedEntry.localVersionNewerThanOnline ||
			(requestedVersionMatches && plan.downloadOrder.empty())))
	{
		requestedDownloadMode =
			OnlineUpdate::RequestedResourceDownloadMode::ForceFullPackage;
		plan = OnlineUpdate::planResourceDownload(
			onlineCatalog,
			selectedEntry.gameId,
			JxqyBuildVersion::EngineVersion,
			installedState.artifacts,
			requestedDownloadMode);
	}
	if (!plan.succeeded())
	{
		errorText = resourcePlanFailureText(
			plan.status, plan.blockingGameId);
		return false;
	}

	const std::string collectionRootText =
		ResourceManager::instance().getWritableResourceCollectionRoot();
	if (collectionRootText.empty())
	{
		errorText = u8"当前平台没有可写资源集合";
		return false;
	}
	std::filesystem::path collectionRoot;
	try
	{
		collectionRoot = std::filesystem::u8path(collectionRootText);
	}
	catch (const std::exception&)
	{
		errorText = u8"资源集合路径无效";
		return false;
	}
	std::error_code canonicalError;
	collectionRoot = std::filesystem::canonical(
		collectionRoot, canonicalError);
	if (canonicalError)
	{
		errorText = u8"资源集合路径无法解析";
		return false;
	}
	if (!isPlainDirectory(collectionRoot))
	{
		errorText = u8"资源集合目录不可用";
		return false;
	}
	const bool includeCommon = OnlineUpdate::commonPackageNeedsDownload(
		onlineCatalog, installedCommonArtifactCrc32(collectionRoot));
	std::uint64_t totalDownloadBytes = plan.totalDownloadBytes;
	if (includeCommon)
	{
		const std::uint64_t commonBytes =
			onlineCatalog.commonPackage->artifactSize;
		if (commonBytes >
			std::numeric_limits<std::uint64_t>::max() - totalDownloadBytes)
		{
			errorText = u8"线上资源下载大小无效";
			return false;
		}
		totalDownloadBytes += commonBytes;
		const std::filesystem::path commonRoot = collectionRoot / "common";
		std::error_code statusError;
		const std::filesystem::file_status commonStatus =
			std::filesystem::symlink_status(commonRoot, statusError);
		const bool replacingCommon = !statusError &&
			std::filesystem::exists(commonStatus);
		if ((statusError &&
				statusError != std::errc::no_such_file_or_directory) ||
			(replacingCommon &&
				!OnlineUpdate::isValidCommonResourceRoot(commonRoot)))
		{
			errorText = u8"现有游戏运行文件目录不可安全替换";
			return false;
		}
	}

	std::error_code spaceError;
	const std::filesystem::space_info space =
		std::filesystem::space(collectionRoot, spaceError);
	if (spaceError)
	{
		errorText = u8"无法检查资源目录磁盘空间";
		return false;
	}
	std::uint64_t remainingDownloadBytes = totalDownloadBytes;
#if defined(__ANDROID__)
	remainingDownloadBytes = OnlineUpdate::remainingResourceDownloadBytes(
		plan, includeCommon ? &*onlineCatalog.commonPackage : nullptr,
		OnlineUpdate::resourceUpdateDirectoryPath(collectionRoot) / "downloads");
#endif
#if defined(__ANDROID__) || defined(JXQY_TEST_ANDROID_EXTERNAL_RESOURCE_UI)
	confirmation.partialDownloadFiles = OnlineUpdate::resourceDownloadPartialFiles(
		plan, includeCommon ? &*onlineCatalog.commonPackage : nullptr,
		OnlineUpdate::resourceUpdateDirectoryPath(collectionRoot) / "downloads");
#endif
	if (remainingDownloadBytes >
		std::numeric_limits<std::uint64_t>::max() -
			ResourceDownloadDiskHeadroom ||
		space.available < remainingDownloadBytes +
			ResourceDownloadDiskHeadroom)
	{
		errorText = u8"设备空间不足。剩余下载 " + formatByteCount(remainingDownloadBytes) +
			u8"，当前可用 " + formatByteCount(space.available) +
			u8"，还需保留 64 MiB，下载后解压也要占空间。请到系统设置清理空间，再返回游戏下载";
		return false;
	}

	std::set<std::string> occupiedDirectoryNames;
	std::error_code directoryError;
	for (std::filesystem::directory_iterator iterator(
			collectionRoot,
			std::filesystem::directory_options::skip_permission_denied,
			directoryError), end;
		!directoryError && iterator != end;
		iterator.increment(directoryError))
	{
		occupiedDirectoryNames.insert(foldAscii(
			iterator->path().filename().generic_u8string()));
	}
	if (directoryError)
	{
		errorText = u8"无法读取资源集合目录";
		return false;
	}

	const auto& packs = ResourceManager::instance().getDiscoveredPacks();
	auto findWritableTargetName =
		[&packs, &collectionRoot, &errorText](
			const std::string& gameId,
			std::string& targetDirectoryName) -> bool
		{
			targetDirectoryName.clear();
			for (const ResourceManager::ResourcePack& pack : packs)
			{
				if (OnlineUpdate::foldGameId(pack.manifest.id) !=
					OnlineUpdate::foldGameId(gameId))
				{
					continue;
				}
				std::filesystem::path packRoot;
				try
				{
					packRoot = std::filesystem::u8path(pack.rootPath);
				}
				catch (const std::exception&)
				{
					continue;
				}
				std::error_code canonicalError;
				packRoot = std::filesystem::canonical(
					packRoot, canonicalError);
				if (canonicalError)
				{
					// APK、应用包等只读资源不一定是普通文件系统目录；
					// 它们不能原位替换，后续在可写集合中安装同 ID 副本。
					continue;
				}
				std::error_code equivalentError;
				const bool directChild = std::filesystem::equivalent(
					packRoot.parent_path(), collectionRoot, equivalentError);
				if (equivalentError || !directChild)
				{
					continue;
				}
				if (!isPlainDirectory(packRoot))
				{
					errorText = u8"可写资源目录不是普通目录：" + gameId;
					return false;
				}
				const std::string candidate =
					packRoot.filename().generic_u8string();
				if (!isSafeResourceDirectoryName(candidate))
				{
					errorText = u8"本地资源目录名不安全：" + candidate;
					return false;
				}
				if (!targetDirectoryName.empty() &&
					foldAscii(targetDirectoryName) != foldAscii(candidate))
				{
					errorText = u8"存在多个同 ID 的可写资源，无法确定替换目录：" +
						gameId;
					return false;
				}
				targetDirectoryName = candidate;
			}
			return true;
		};
	std::set<std::string> chosenTargets;
	confirmation.requestedGameId = selectedEntry.gameId;
	confirmation.collectionRoot = collectionRoot.generic_u8string();
	confirmation.totalDownloadBytes = totalDownloadBytes;
	confirmation.installedArtifacts = installedState.artifacts;
	confirmation.installedResourceRoots = installedState.roots;
	confirmation.requestedResourceInstalled = requestedResourceInstalled;
	confirmation.requestedVersionMatches = requestedVersionMatches;
	confirmation.requestedDownloadMode = requestedDownloadMode;
	confirmation.includesCommon = includeCommon;
	confirmation.targets.reserve(
		plan.downloadOrder.size() + (includeCommon ? 1U : 0U));
	confirmation.items.reserve(
		plan.downloadOrder.size() + (includeCommon ? 1U : 0U));
	for (const OnlineUpdate::ResourceDownloadPlan::Item& download :
		plan.downloadOrder)
	{
		const OnlineUpdate::ResourcePackage* package = download.package;
		if (package == nullptr)
		{
			errorText = u8"线上依赖计划包含无效资源";
			return false;
		}
		ResourceInstallConfirmationItem item;
		item.title = package->displayName.empty()
			? package->gameId : package->displayName;
		item.version = package->versionText;
		item.releaseNotes = package->releaseNotes;
		item.artifactKind = download.artifactKind;
		OnlineUpdate::ResourceInstallTarget target;
		target.gameId = package->gameId;
		if (!findWritableTargetName(
				package->gameId, target.targetDirectoryName))
		{
			return false;
		}
		if (!target.targetDirectoryName.empty())
		{
			item.replacing = true;
		}
		else
		{
			std::string baseName = package->installDirectory;
			try
			{
				if (baseName.empty())
				{
					baseName = std::filesystem::u8path(
						package->artifactPath).stem().generic_u8string();
				}
			}
			catch (const std::exception&)
			{
			}
			if (!isSafeResourceDirectoryName(baseName))
			{
				baseName = "resource";
			}
			target.targetDirectoryName = baseName;
			for (int suffix = 2;
				occupiedDirectoryNames.find(foldAscii(
					target.targetDirectoryName)) !=
					occupiedDirectoryNames.end(); suffix++)
			{
				target.targetDirectoryName = baseName + "-" +
					std::to_string(suffix);
			}
			occupiedDirectoryNames.insert(
				foldAscii(target.targetDirectoryName));
		}
		if (!chosenTargets.insert(
				foldAscii(target.targetDirectoryName)).second)
		{
			errorText = u8"多个资源指向同一安装目录：" +
				target.targetDirectoryName;
			return false;
		}
		item.targetDirectoryName = target.targetDirectoryName;
		confirmation.targets.push_back(std::move(target));
		confirmation.items.push_back(std::move(item));
	}
	if (includeCommon)
	{
		const std::filesystem::path commonRoot = collectionRoot / "common";
		std::error_code statusError;
		const std::filesystem::file_status commonStatus =
			std::filesystem::symlink_status(commonRoot, statusError);
		const bool replacing = !statusError &&
			std::filesystem::exists(commonStatus);
		confirmation.targets.push_back({"common", "common"});
		ResourceInstallConfirmationItem item;
		item.title = u8"游戏运行文件（自动）";
		item.version = onlineCatalog.commonPackage->versionText;
		item.releaseNotes = onlineCatalog.commonPackage->releaseNotes;
		item.targetDirectoryName = "common";
		item.replacing = replacing;
		confirmation.items.push_back(std::move(item));
	}
	if (confirmation.targets.empty())
	{
		if (forceReinstallIfCurrent)
		{
			errorText = u8"所选游戏、依赖和运行文件均已是当前线上制品";
		}
		return false;
	}
	return true;
}

bool ResourceSelectScene::beginResourceDownloadConfirmation(
	bool promptedByEntry)
{
	if (resourceInstallDialogState != ResourceInstallDialogState::Hidden ||
		resourceInstallRunner != nullptr || resourceList == nullptr)
	{
		return false;
	}
	ResourceInstallConfirmation confirmation;
	std::string errorText;
	if (!buildResourceInstallConfirmation(
			resourceList->getSelectedIndex(),
			confirmation,
			errorText,
			!promptedByEntry))
	{
		if (!errorText.empty())
		{
			catalogStatusText = errorText;
			GameLog::write(
				"ResourceSelectScene: resource download confirmation failed"
				" (entry=%d, reason=%s)\n",
				resourceList->getSelectedIndex(),
				catalogStatusText.c_str());
		}
		return false;
	}
	cancelPointerInteraction();
	resourceInstallOperation = ResourceInstallOperation::OnlineDownload;
	resourceUpdatePromptedByEntry = promptedByEntry;
	pendingResourceInstall = std::move(confirmation);
	pendingDownloadUsesMeteredNetwork =
		pendingResourceInstall.totalDownloadBytes > 0 &&
		MobileNetwork::getActiveConnectionCost() ==
			MobileNetwork::ConnectionCost::Metered;
	pendingMeteredDownloadConfirmed = false;
	resourceInstallDialogMessage.clear();
	resourceInstallConfirmationPage = 0;
	resourceInstallDialogState = ResourceInstallDialogState::Confirming;
	setMainControlsAvailable(false);
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode("install-secondary");
	updateFocusPresentation();
	return true;
}

void ResourceSelectScene::beginResourceRemovalConfirmation()
{
	if (resourceInstallDialogState != ResourceInstallDialogState::Hidden ||
		resourceInstallRunner != nullptr || resourceList == nullptr)
	{
		return;
	}
	const int selectedIndex = resourceList->getSelectedIndex();
	if (selectedIndex < 0 ||
		selectedIndex >= static_cast<int>(resourceEntries.size()) ||
		resourceEntries[selectedIndex].localPackIndex < 0)
	{
		catalogStatusText = u8"所选游戏尚未安装，不能删除";
		return;
	}
	ResourceManager::ResourceRemovalPlan plan =
		ResourceManager::instance().buildResourceRemovalPlan(
			resourceEntries[selectedIndex].localPackIndex);
	if (plan.status != ResourceManager::ResourceRemovalStatus::Success)
	{
		if (plan.status ==
			ResourceManager::ResourceRemovalStatus::DependencyBlocked)
		{
			catalogStatusText = u8"存在不可删除的依赖游戏，未执行删除";
		}
		else if (plan.status ==
			ResourceManager::ResourceRemovalStatus::NotRemovable)
		{
			catalogStatusText = u8"此游戏位于只读资源中，不能删除";
		}
		else
		{
			catalogStatusText = u8"资源目录已变化，请重新选择后再删除";
		}
		return;
	}
	cancelPointerInteraction();
	resourceInstallOperation = ResourceInstallOperation::ResourceRemoval;
	pendingResourceRemoval = std::move(plan);
	pendingResourceRemovalSavePolicy =
		ResourceManager::ResourceRemovalSavePolicy::Unselected;
	resourceInstallDialogMessage.clear();
	resourceInstallDialogState = ResourceInstallDialogState::Confirming;
	setMainControlsAvailable(false);
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode("install-secondary");
	updateFocusPresentation();
}

void ResourceSelectScene::beginSaveManagement()
{
	if (resourceInstallDialogState != ResourceInstallDialogState::Hidden ||
		resourceInstallRunner != nullptr)
	{
		return;
	}
	cancelPointerInteraction();
	resourceInstallOperation = ResourceInstallOperation::SaveManagement;
	saveNamespaceEntries = ResourceManager::instance().listSaveNamespaces();
	selectedSaveNamespaceIndex = 0;
	const auto& packs = ResourceManager::instance().getDiscoveredPacks();
	if (selectedDetails.localPackIndex >= 0 && selectedDetails.localPackIndex < static_cast<int>(packs.size()))
	{
		const auto& saveNamespace = packs[selectedDetails.localPackIndex].effectiveSaveNamespace;
		for (int index = 0; index < static_cast<int>(saveNamespaceEntries.size()); ++index)
		{
			if (OnlineUpdate::foldGameId(saveNamespaceEntries[index].saveNamespace) == OnlineUpdate::foldGameId(saveNamespace))
			{
				selectedSaveNamespaceIndex = index;
				break;
			}
		}
	}
	resourceInstallDialogMessage.clear();
	resourceInstallDialogState = ResourceInstallDialogState::BrowsingSaves;
	setMainControlsAvailable(false);
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode("save-export") ||
		focusManager.focusNode("save-import") || focusManager.focusNode("install-secondary");
	updateFocusPresentation();
}

void ResourceSelectScene::executeResourceRemoval()
{
	if (resourceInstallOperation != ResourceInstallOperation::ResourceRemoval ||
		resourceInstallDialogState != ResourceInstallDialogState::Confirming ||
		pendingResourceRemovalSavePolicy ==
			ResourceManager::ResourceRemovalSavePolicy::Unselected)
	{
		return;
	}
	const ResourceManager::ResourceRemovalResult result =
		ResourceManager::instance().removeResourceGroup(
			pendingResourceRemoval,
			pendingResourceRemovalSavePolicy);
	if (result.status == ResourceManager::ResourceRemovalStatus::Success)
	{
		resourceInstallDialogState = ResourceInstallDialogState::Completed;
		resourceInstallDialogMessage = u8"已删除 " +
			std::to_string(result.removedGameIds.size()) + u8" 个资源包";
		if (pendingResourceRemovalSavePolicy ==
			ResourceManager::ResourceRemovalSavePolicy::Delete)
		{
			resourceInstallDialogMessage += u8"，并删除 " +
				std::to_string(result.removedSaveNamespaces.size()) +
				u8" 个相关存档目录";
		}
		else
		{
			resourceInstallDialogMessage +=
				u8"；相关存档已保留，可稍后从存档管理清理";
		}
	}
	else
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage = u8"删除未完成";
		if (!result.failedPath.empty())
		{
			resourceInstallDialogMessage += u8"：" + result.failedPath;
		}
		resourceInstallDialogMessage += u8"。已停止后续删除并重新扫描资源";
	}
	buildResourceList();
	configureFocus();
	setMainControlsAvailable(false);
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode("install-primary");
	updateFocusPresentation();
}

void ResourceSelectScene::executeSaveRemoval()
{
	if (resourceInstallOperation != ResourceInstallOperation::SaveManagement ||
		resourceInstallDialogState !=
			ResourceInstallDialogState::ConfirmingSaveRemoval ||
		selectedSaveNamespaceIndex < 0 ||
		selectedSaveNamespaceIndex >=
			static_cast<int>(saveNamespaceEntries.size()))
	{
		return;
	}
	const std::string saveNamespace =
		saveNamespaceEntries[selectedSaveNamespaceIndex].saveNamespace;
	const ResourceManager::ResourceRemovalResult result =
		ResourceManager::instance().removeSaveNamespaces({ saveNamespace });
	if (result.status == ResourceManager::ResourceRemovalStatus::Success)
	{
		resourceInstallDialogState = ResourceInstallDialogState::Completed;
		resourceInstallDialogMessage = u8"已删除存档：" + saveNamespace;
	}
	else
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage = u8"存档删除失败";
		if (!result.failedPath.empty())
		{
			resourceInstallDialogMessage += u8"：" + result.failedPath;
		}
	}
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode("install-primary");
	updateFocusPresentation();
}

void ResourceSelectScene::activateResourceDialogPrimary()
{
	if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingDownloadRetention)
	{
		finishDownloadCancellation(false);
		return;
	}
	if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingSaveExport)
	{
		selectSaveFile(true);
		return;
	}
	if (resourceInstallDialogState == ResourceInstallDialogState::ConfirmingSaveImport)
	{
		saveTransferAction = SaveTransferAction::Import;
		startSaveTransfer("");
		return;
	}
	if (resourceInstallDialogState ==
		ResourceInstallDialogState::ChoosingImportType)
	{
		beginResourcePackageImportSelection(ResourcePackageImportKind::Full);
	}
	else if (resourceInstallDialogState == ResourceInstallDialogState::Confirming)
	{
		if (resourceInstallOperation == ResourceInstallOperation::ResourceRemoval)
		{
			executeResourceRemoval();
		}
		else
		{
			if (resourceInstallOperation ==
				ResourceInstallOperation::ResourceImport)
			{
				startConfirmedResourceImport();
				return;
			}
			if (pendingDownloadUsesMeteredNetwork &&
				!pendingMeteredDownloadConfirmed)
			{
				pendingMeteredDownloadConfirmed = true;
				refreshResourceInstallDialogControls();
				updateFocusPresentation();
				return;
			}
#if defined(__APPLE__) && TARGET_OS_IOS
			if (resourceInstallOperation ==
				ResourceInstallOperation::ProgramDownload)
			{
				startPreparedProgramUpdate();
				return;
			}
#endif
			startConfirmedResourceDownload();
		}
	}
	else if (resourceInstallDialogState ==
		ResourceInstallDialogState::BrowsingSaves)
	{
		if (!saveNamespaceEntries.empty())
		{
			resourceInstallDialogState =
				ResourceInstallDialogState::ConfirmingSaveRemoval;
			refreshResourceInstallDialogControls();
			semanticFocusVisible = focusManager.focusNode("install-secondary");
			updateFocusPresentation();
		}
	}
	else if (resourceInstallDialogState ==
		ResourceInstallDialogState::ConfirmingSaveRemoval)
	{
		executeSaveRemoval();
	}
	else if (resourceInstallDialogState ==
		ResourceInstallDialogState::ReadyToRestart)
	{
		if (resourceInstallOperation == ResourceInstallOperation::ProgramDownload)
		{
			startPreparedProgramUpdate();
		}
		else
		{
			stop(erExit);
		}
	}
	else if (resourceInstallDialogState == ResourceInstallDialogState::Failed ||
		resourceInstallDialogState == ResourceInstallDialogState::Completed)
	{
		if (resourceInstallOperation == ResourceInstallOperation::SaveTransfer)
			activateResourceDialogSecondary();
		else dismissResourceInstallDialog();
	}
}

void ResourceSelectScene::activateResourceDialogSecondary()
{
	if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingDownloadRetention)
	{
		finishDownloadCancellation(true);
		return;
	}
	if (resourceInstallDialogState == ResourceInstallDialogState::SelectingSaveFile ||
		resourceInstallDialogState == ResourceInstallDialogState::TransferringSaves) return;
	if (resourceInstallOperation == ResourceInstallOperation::SaveTransfer)
	{
		pendingSavePackage.reset();
		resourceInstallDialogMessage.clear();
		resourceInstallOperation = ResourceInstallOperation::SaveManagement;
		resourceInstallDialogState = ResourceInstallDialogState::BrowsingSaves;
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode(saveTransferAction == SaveTransferAction::Export
			? "save-export" : "save-import") || focusManager.focusNode("install-secondary");
		updateFocusPresentation();
		return;
	}
	if (resourceInstallDialogState ==
		ResourceInstallDialogState::ChoosingImportType)
	{
		beginResourcePackageImportSelection(
			ResourcePackageImportKind::Incremental);
		return;
	}
	if (resourceInstallDialogState ==
		ResourceInstallDialogState::ConfirmingSaveRemoval)
	{
		resourceInstallDialogState = ResourceInstallDialogState::BrowsingSaves;
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-primary");
		updateFocusPresentation();
		return;
	}
	if (resourceInstallDialogState == ResourceInstallDialogState::Confirming &&
		resourceInstallOperation == ResourceInstallOperation::OnlineDownload &&
		resourceUpdatePromptedByEntry &&
		!(pendingDownloadUsesMeteredNetwork &&
			pendingMeteredDownloadConfirmed))
	{
		const int selectedIndex = resourceList != nullptr
			? resourceList->getSelectedIndex() : -1;
		dismissResourceInstallDialog();
		enterSelectedResource(selectedIndex);
		return;
	}
	cancelResourceInstall();
}

void ResourceSelectScene::beginProgramDownloadConfirmation()
{
	if (resourceInstallDialogState != ResourceInstallDialogState::Hidden ||
		resourceInstallRunner != nullptr)
	{
		return;
	}
	if (catalogCheckState != CatalogCheckState::Ready)
	{
		if (catalogCheckRunner != nullptr ||
			catalogCheckState == CatalogCheckState::Checking)
		{
			catalogStatusText = u8"正在检查主程序版本";
			return;
		}
		beginOnlineCatalogCheck();
		if (catalogCheckState == CatalogCheckState::Checking)
		{
			catalogStatusText = u8"正在检查主程序版本";
		}
		return;
	}
	const OnlineUpdate::ProgramUpdateCheck update =
		OnlineUpdate::checkProgramUpdate(
			onlineApplicationCatalog,
			JxqyBuildVersion::ProgramUpdateTarget,
			JxqyBuildVersion::EngineVersion);
	if (!canUseOnlineProgramPackage(update))
	{
		switch (update.status)
		{
		case OnlineUpdate::ProgramUpdateStatus::UpToDate:
			catalogStatusText = u8"macOS 当前没有可安装的线上主程序";
			break;
		case OnlineUpdate::ProgramUpdateStatus::TargetNotFound:
			catalogStatusText = u8"线上暂未提供当前平台的主程序";
			break;
		case OnlineUpdate::ProgramUpdateStatus::InvalidInput:
		default:
			catalogStatusText = u8"无法判断当前主程序版本";
			break;
		}
		return;
	}
	pendingDownloadUsesMeteredNetwork = update.package != nullptr &&
		update.package->artifactSize > 0 &&
		MobileNetwork::getActiveConnectionCost() ==
			MobileNetwork::ConnectionCost::Metered;
	pendingMeteredDownloadConfirmed = false;

#if defined(__ANDROID__)
	const std::string updateDirectoryText =
		AndroidProgramUpdate::getApplicationUpdateDirectoryPath();
	if (updateDirectoryText.empty())
	{
		catalogStatusText = u8"Android 应用专属更新目录不可用";
		return;
	}
	std::filesystem::path updateDirectory;
	try
	{
		updateDirectory = std::filesystem::u8path(
			updateDirectoryText).lexically_normal();
	}
	catch (const std::exception&)
	{
		catalogStatusText = u8"Android 主程序更新路径无效";
		return;
	}
	if (!updateDirectory.is_absolute() ||
		!isPlainDirectory(updateDirectory.parent_path()))
	{
		catalogStatusText = u8"Android 应用专属下载目录不可用";
		return;
	}
	std::error_code error;
	const bool updateDirectoryExists =
		std::filesystem::exists(updateDirectory, error);
	if (error || (updateDirectoryExists &&
		!isPlainDirectory(updateDirectory)))
	{
		catalogStatusText = u8"Android 主程序更新目录不可安全使用";
		return;
	}
	const std::filesystem::path apkPath =
		updateDirectory / "jxqy-update.apk";
	bool apkExists = std::filesystem::exists(apkPath, error);
	if (error || (apkExists && !isPlainRegularFile(apkPath)))
	{
		catalogStatusText = u8"Android 主程序安装包路径存在冲突";
		return;
	}
	if (apkExists)
	{
		std::uint32_t apkChecksum = 0;
		std::uint64_t apkSize = 0;
		if (!OnlineUpdate::calculateFileCrc32(
				apkPath, apkChecksum, apkSize))
		{
			catalogStatusText = u8"无法读取已下载的 Android 安装包";
			return;
		}
		if (apkSize != update.package->artifactSize ||
			OnlineUpdate::crc32ToLowerHex(apkChecksum) !=
				update.package->crc32Hex)
		{
			const bool removed = std::filesystem::remove(apkPath, error);
			if (error || !removed)
			{
				catalogStatusText = u8"无法清理不完整的 Android 安装包";
				return;
			}
			apkExists = false;
		}
	}

	ResourceInstallConfirmation confirmation;
	confirmation.requestedGameId = JxqyBuildVersion::ProgramUpdateTarget;
	confirmation.collectionRoot = updateDirectory.generic_u8string();
	confirmation.totalDownloadBytes = update.package->artifactSize;
	ResourceInstallConfirmationItem item;
	item.title = u8"剑侠情缘 All-in-One Android 程序";
	item.version = update.package->versionText;
	item.releaseNotes = update.package->releaseNotes;
	item.targetDirectoryName = "Downloads/updates/jxqy-update.apk";
	item.replacing = true;
	confirmation.items.push_back(std::move(item));

	cancelPointerInteraction();
	resourceInstallOperation = ResourceInstallOperation::ProgramDownload;
	pendingProgramPackagePath = apkExists
		? apkPath.generic_u8string() : std::string();
	pendingResourceInstall = std::move(confirmation);
	resourceInstallDialogMessage.clear();
	resourceInstallConfirmationPage = 0;
	pendingDownloadUsesMeteredNetwork =
		pendingDownloadUsesMeteredNetwork && !apkExists;
	setMainControlsAvailable(false);
	if (apkExists)
	{
		resourceInstallDialogState =
			ResourceInstallDialogState::ReadyToRestart;
		resourceInstallDialogMessage =
			u8"Android 安装包已下载并校验完成。选择“打开安装确认”"
			u8"后由系统确认安装；当前资源和存档不会改变";
	}
	else
	{
		std::error_code spaceError;
		const std::filesystem::space_info space =
			std::filesystem::space(
				updateDirectory.parent_path(), spaceError);
		if (spaceError || update.package->artifactSize >
				std::numeric_limits<std::uint64_t>::max() -
					ResourceDownloadDiskHeadroom ||
			space.available < update.package->artifactSize +
				ResourceDownloadDiskHeadroom)
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage = spaceError
				? std::string(u8"无法检查 Android 下载目录磁盘空间")
				: std::string(u8"磁盘空间不足：至少需要安装包大小加 64 MiB 临时空间");
		}
		else
		{
			resourceInstallDialogState =
				ResourceInstallDialogState::Confirming;
		}
	}
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode(
		resourceInstallDialogState == ResourceInstallDialogState::Failed
			? "install-primary" : "install-secondary");
	updateFocusPresentation();
#elif defined(__APPLE__)
	std::string installPageUrl;
	if (onlineApplicationCatalogSources.catalogUrls.empty() ||
		!OnlineUpdate::buildHttpsArtifactUrl(
			onlineApplicationCatalogSources.catalogUrls.front(),
			update.package->artifactPath,
			installPageUrl))
	{
		catalogStatusText =
#if TARGET_OS_IOS
			u8"iOS 主程序下载页面地址无效";
#else
			u8"macOS Sparkle 更新目录地址无效";
#endif
		return;
	}

	ResourceInstallConfirmation confirmation;
	confirmation.requestedGameId = JxqyBuildVersion::ProgramUpdateTarget;
	confirmation.collectionRoot = installPageUrl;
	confirmation.totalDownloadBytes =
#if TARGET_OS_IOS
		update.package->artifactSize;
#else
		0;
#endif
	ResourceInstallConfirmationItem item;
	item.title =
#if TARGET_OS_IOS
		u8"剑侠情缘 All-in-One iOS 程序";
#else
		u8"剑侠情缘 All-in-One macOS 程序";
#endif
	item.version = update.package->versionText;
	item.releaseNotes = update.package->releaseNotes;
	item.targetDirectoryName =
#if TARGET_OS_IOS
		u8"程序下载页面";
#else
		u8"Sparkle appcast";
#endif
	item.replacing = true;
	confirmation.items.push_back(std::move(item));

	cancelPointerInteraction();
	resourceInstallOperation = ResourceInstallOperation::ProgramDownload;
	pendingProgramPackagePath = installPageUrl;
	pendingResourceInstall = std::move(confirmation);
	pendingDownloadUsesMeteredNetwork = false;
	resourceInstallDialogMessage =
#if TARGET_OS_IOS
		u8"确认版本和更新内容后，可选择“打开下载页面”交给系统浏览器继续处理";
#else
		u8"选择“检查并安装”后由 Sparkle 显示标准更新界面，"
		u8"当前资源和存档不会改变，也可以继续当前游戏";
#endif
	resourceInstallConfirmationPage = 0;
	resourceInstallDialogState =
#if TARGET_OS_IOS
		ResourceInstallDialogState::Confirming;
#else
		ResourceInstallDialogState::ReadyToRestart;
#endif
	setMainControlsAvailable(false);
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode("install-secondary");
	updateFocusPresentation();
#else
	DesktopProgramUpdatePaths paths;
	if (!resolveDesktopProgramUpdatePaths(paths))
	{
		catalogStatusText = u8"无法确定主程序下载位置";
		return;
	}
	std::error_code error;

	ResourceInstallConfirmation confirmation;
	confirmation.requestedGameId = JxqyBuildVersion::ProgramUpdateTarget;
	confirmation.collectionRoot = paths.releaseRoot.generic_u8string();
	confirmation.totalDownloadBytes = update.package->artifactSize;
	ResourceInstallConfirmationItem item;
	item.title = u8"剑侠情缘 All-in-One 主程序";
	item.version = update.package->versionText;
	item.releaseNotes = update.package->releaseNotes;
	item.targetDirectoryName = "bin/" + paths.helperTarget;
	item.replacing = true;
	confirmation.items.push_back(std::move(item));

	cancelPointerInteraction();
	resourceInstallOperation = ResourceInstallOperation::ProgramDownload;
	pendingResourceInstall = std::move(confirmation);
	resourceInstallDialogMessage.clear();
	resourceInstallConfirmationPage = 0;
	setMainControlsAvailable(false);
	if (isPreparedDesktopProgramUpdate(paths))
	{
		resourceInstallDialogState =
			ResourceInstallDialogState::ReadyToRestart;
		resourceInstallDialogMessage =
			u8"主程序已下载并校验完成。选择“安装并退出”后，"
			u8"独立更新助手会更新程序、引擎资源和公共资源；"
			u8"游戏资源与存档不会改变";
	}
	else
	{
		const bool workspaceExists =
			std::filesystem::exists(paths.workspacePath, error);
		if (error || (workspaceExists &&
			!isPlainDirectory(paths.workspacePath)))
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage = u8"主程序更新暂存目录不可用";
		}
		else
		{
			std::error_code spaceError;
			const std::filesystem::space_info space =
				std::filesystem::space(paths.releaseRoot, spaceError);
			if (spaceError || update.package->artifactSize >
					std::numeric_limits<std::uint64_t>::max() -
						ResourceDownloadDiskHeadroom ||
				space.available < update.package->artifactSize +
					ResourceDownloadDiskHeadroom)
			{
				resourceInstallDialogState =
					ResourceInstallDialogState::Failed;
				resourceInstallDialogMessage = spaceError
					? std::string(u8"无法检查程序目录磁盘空间")
					: std::string(u8"磁盘空间不足：至少需要安装包大小加 64 MiB 临时空间");
			}
			else
			{
				resourceInstallDialogState =
					ResourceInstallDialogState::Confirming;
			}
		}
	}
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode(
		resourceInstallDialogState == ResourceInstallDialogState::Failed
			? "install-primary" : "install-secondary");
	updateFocusPresentation();
#endif
}

void ResourceSelectScene::startConfirmedResourceDownload()
{
	if (resourceInstallDialogState == ResourceInstallDialogState::Confirming &&
		resourceInstallOperation == ResourceInstallOperation::ProgramDownload &&
		resourceInstallRunner == nullptr)
	{
#if defined(__ANDROID__)
		const std::string updateDirectoryText =
			AndroidProgramUpdate::getApplicationUpdateDirectoryPath();
		std::filesystem::path updateDirectory;
		try
		{
			updateDirectory = std::filesystem::u8path(
				updateDirectoryText).lexically_normal();
		}
		catch (const std::exception&)
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage = u8"Android 主程序更新路径无效";
			refreshResourceInstallDialogControls();
			return;
		}
		if (updateDirectoryText.empty() || !updateDirectory.is_absolute() ||
			updateDirectory.generic_u8string() !=
				pendingResourceInstall.collectionRoot ||
			!isPlainDirectory(updateDirectory.parent_path()))
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage = u8"Android 应用专属下载目录不可用";
			refreshResourceInstallDialogControls();
			return;
		}
		std::error_code error;
		const bool updateDirectoryExists =
			std::filesystem::exists(updateDirectory, error);
		if (error || (!updateDirectoryExists &&
			(!std::filesystem::create_directory(updateDirectory, error) ||
				error)) ||
			!isPlainDirectory(updateDirectory))
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage = u8"无法创建 Android 主程序更新目录";
			refreshResourceInstallDialogControls();
			return;
		}
		const std::filesystem::path apkPath =
			updateDirectory / "jxqy-update.apk";
		const std::filesystem::path downloadWorkspace =
			updateDirectory / "download";
		if (!removePlainOwnedFileIfPresent(apkPath))
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage =
				u8"无法安全清理上次遗留的 Android 安装包";
			refreshResourceInstallDialogControls();
			return;
		}
		if (!removePlainOwnedDirectoryIfPresent(downloadWorkspace))
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage =
				u8"无法安全清理上次中断的 Android 下载";
			refreshResourceInstallDialogControls();
			return;
		}

		resourceInstallWorkerResult =
			std::make_shared<ResourceInstallWorkerResult>();
		resourceInstallWorkerResult->operation = resourceInstallOperation;
		resourceInstallWorkerResult->packageCount = 1;
		resourceInstallWorkerResult->totalBytes =
			pendingResourceInstall.totalDownloadBytes;
		const std::shared_ptr<ResourceInstallWorkerResult> workerResult =
			resourceInstallWorkerResult;
		const OnlineUpdate::Catalog catalog = onlineApplicationCatalog;
		const OnlineUpdate::CatalogMirrorSources catalogSources =
			onlineApplicationCatalogSources;
		resourceInstallDialogState = ResourceInstallDialogState::Downloading;
		resourceInstallDialogMessage = u8"正在下载并校验 Android 安装包";
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-secondary");
		resourceInstallRunner =
			std::make_unique<GameLoading::ExclusiveLoadingRunner>(
				[catalog,
					catalogSources,
					downloadWorkspace,
					apkPath,
					workerResult](
						const GameLoading::LoadingCancellationToken&
							cancellationToken)
				{
					workerResult->programPreparation =
						OnlineUpdate::prepareProgramDownload(
							catalog,
							JxqyBuildVersion::ProgramUpdateTarget,
							JxqyBuildVersion::EngineVersion,
							catalogSources,
							downloadWorkspace,
							[workerResult, cancellationToken](
								std::uint64_t transferredBytes,
								std::uint64_t)
							{
								workerResult->completedBytes.store(
									transferredBytes,
									std::memory_order_release);
								return !cancellationToken.
									isCancellationRequested();
							});
					if (workerResult->programPreparation.status ==
							OnlineUpdate::ResourceDownloadPreparationStatus::
								Cancelled ||
						cancellationToken.isCancellationRequested())
					{
						std::error_code cleanupError;
						std::filesystem::remove_all(
							downloadWorkspace, cleanupError);
						return GameLoading::LoadingTaskResult::cancellation();
					}
					if (!workerResult->programPreparation.succeeded())
					{
						return GameLoading::LoadingTaskResult::failure(
							"Android program download preparation failed.");
					}
					std::error_code finalizeError;
					std::filesystem::rename(
						workerResult->programPreparation.artifactPath,
						apkPath,
						finalizeError);
					if (finalizeError)
					{
						workerResult->programFailureMessage =
							u8"无法保存 Android 安装包";
						std::error_code cleanupError;
						std::filesystem::remove_all(
							downloadWorkspace, cleanupError);
						return GameLoading::LoadingTaskResult::failure(
							"Android program package finalization failed.");
					}
					const bool workspaceRemoved = std::filesystem::remove(
						downloadWorkspace, finalizeError);
					if (finalizeError || !workspaceRemoved)
					{
						workerResult->programFailureMessage =
							u8"无法清理 Android 下载暂存目录";
						return GameLoading::LoadingTaskResult::failure(
							"Android program workspace cleanup failed.");
					}
					workerResult->preparedProgramPath =
						apkPath.generic_u8string();
					workerResult->programReady = true;
					workerResult->completedBytes.store(
						workerResult->totalBytes,
						std::memory_order_release);
					return GameLoading::LoadingTaskResult::success();
				});
		return;
#else
		DesktopProgramUpdatePaths paths;
		if (!resolveDesktopProgramUpdatePaths(paths) ||
			paths.releaseRoot.generic_u8string() !=
				pendingResourceInstall.collectionRoot)
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage = u8"主程序下载位置已改变，请重新确认";
			refreshResourceInstallDialogControls();
			return;
		}
		std::error_code error;
		const bool workspaceExists =
			std::filesystem::exists(paths.workspacePath, error);
		if (error || (!workspaceExists &&
			(!std::filesystem::create_directories(
				paths.workspacePath, error) || error)) ||
			!isPlainDirectory(paths.workspacePath))
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage = u8"主程序更新暂存目录存在冲突";
			refreshResourceInstallDialogControls();
			return;
		}
		const bool previousExists =
			std::filesystem::exists(paths.previousPath, error);
		if (error || previousExists)
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage =
				u8"主程序更新存在待恢复的旧版本，请重新运行更新助手";
			refreshResourceInstallDialogControls();
			return;
		}
		const bool stagingExists =
			std::filesystem::exists(paths.stagingPath, error);
		const bool stagingPrepared = stagingExists &&
			isPreparedDesktopProgramUpdate(paths);
		if (error || (stagingExists &&
			(stagingPrepared ||
				!removePlainOwnedDirectoryIfPresent(paths.stagingPath))))
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage = stagingPrepared
				? std::string(u8"主程序已经准备完成，请重新打开更新确认")
				: std::string(u8"无法安全清理未完成的主程序解压目录");
			refreshResourceInstallDialogControls();
			return;
		}
		const std::filesystem::path downloadWorkspace =
			paths.workspacePath / "download";
		if (!removePlainOwnedDirectoryIfPresent(downloadWorkspace))
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage =
				u8"无法安全清理上次中断的主程序下载";
			refreshResourceInstallDialogControls();
			return;
		}

		resourceInstallWorkerResult =
			std::make_shared<ResourceInstallWorkerResult>();
		resourceInstallWorkerResult->operation = resourceInstallOperation;
		resourceInstallWorkerResult->packageCount = 1;
		resourceInstallWorkerResult->totalBytes =
			pendingResourceInstall.totalDownloadBytes;
		const std::shared_ptr<ResourceInstallWorkerResult> workerResult =
			resourceInstallWorkerResult;
		const OnlineUpdate::Catalog catalog = onlineApplicationCatalog;
		const OnlineUpdate::CatalogMirrorSources catalogSources =
			onlineApplicationCatalogSources;
		resourceInstallDialogState = ResourceInstallDialogState::Downloading;
		resourceInstallDialogMessage = u8"正在下载并校验主程序";
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-secondary");
		resourceInstallRunner =
			std::make_unique<GameLoading::ExclusiveLoadingRunner>(
				[catalog,
					catalogSources,
					downloadWorkspace,
					stagingPath = paths.stagingPath,
					workerResult](
						const GameLoading::LoadingCancellationToken&
							cancellationToken)
				{
					workerResult->programPreparation =
						OnlineUpdate::prepareProgramDownload(
							catalog,
							JxqyBuildVersion::ProgramUpdateTarget,
							JxqyBuildVersion::EngineVersion,
							catalogSources,
							downloadWorkspace,
							[workerResult, cancellationToken](
								std::uint64_t transferredBytes,
								std::uint64_t)
							{
								workerResult->completedBytes.store(
									transferredBytes,
									std::memory_order_release);
								return !cancellationToken.
									isCancellationRequested();
							});
					if (workerResult->programPreparation.status ==
							OnlineUpdate::ResourceDownloadPreparationStatus::
								Cancelled ||
						cancellationToken.isCancellationRequested())
					{
						std::error_code cleanupError;
						std::filesystem::remove_all(
							downloadWorkspace, cleanupError);
						return GameLoading::LoadingTaskResult::cancellation();
					}
					if (!workerResult->programPreparation.succeeded())
					{
						return GameLoading::LoadingTaskResult::failure(
							"Program download preparation failed.");
					}
					workerResult->progressStage.store(
						ResourceInstallProgressStage::ValidatingAndExtracting,
						std::memory_order_release);
					workerResult->programPackageResult =
						OnlineUpdate::prepareDesktopProgramPackageArchive(
							workerResult->programPreparation.package,
							workerResult->programPreparation.artifactPath,
							stagingPath);
					std::error_code cleanupError;
					std::filesystem::remove_all(
						downloadWorkspace, cleanupError);
					if (cancellationToken.isCancellationRequested())
					{
						std::error_code stagingCleanupError;
						std::filesystem::remove_all(
							stagingPath, stagingCleanupError);
						if (cleanupError || stagingCleanupError)
						{
							workerResult->programPackageResult.status =
								OnlineUpdate::ResourcePackageArchiveStatus::
									CleanupFailed;
							return GameLoading::LoadingTaskResult::failure(
								"Cancelled program package cleanup failed.");
						}
						return GameLoading::LoadingTaskResult::cancellation();
					}
					if (cleanupError)
					{
						workerResult->programPackageResult.status =
							OnlineUpdate::ResourcePackageArchiveStatus::
								CleanupFailed;
					}
					if (!workerResult->programPackageResult.succeeded())
					{
						return GameLoading::LoadingTaskResult::failure(
							"Program package extraction failed.");
					}
					workerResult->completedBytes.store(
						workerResult->totalBytes,
						std::memory_order_release);
					return GameLoading::LoadingTaskResult::success();
				});
		return;
#endif
	}
	if (resourceInstallDialogState != ResourceInstallDialogState::Confirming ||
		resourceInstallOperation != ResourceInstallOperation::OnlineDownload ||
		resourceInstallRunner != nullptr ||
		pendingResourceInstall.targets.empty())
	{
		return;
	}
	std::filesystem::path collectionRoot;
	try
	{
		collectionRoot = std::filesystem::u8path(
			pendingResourceInstall.collectionRoot);
	}
	catch (const std::exception&)
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage = u8"资源集合路径无效";
		refreshResourceInstallDialogControls();
		return;
	}
	if (!isPlainDirectory(collectionRoot))
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage = u8"资源集合目录不可用";
		refreshResourceInstallDialogControls();
		return;
	}
	const std::filesystem::path updateDirectory =
		OnlineUpdate::resourceUpdateDirectoryPath(collectionRoot);
	std::error_code error;
	const bool updateDirectoryExists =
		std::filesystem::exists(updateDirectory, error);
	if (error || (!updateDirectoryExists &&
		(!std::filesystem::create_directory(updateDirectory, error) || error)) ||
		!isPlainDirectory(updateDirectory))
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage = u8"无法创建安全的资源更新暂存目录";
		refreshResourceInstallDialogControls();
		return;
	}
	const std::filesystem::path workspacePath =
		OnlineUpdate::resourceUpdateWorkspacePath(collectionRoot);
	if (std::filesystem::exists(workspacePath, error) || error)
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
			u8"已有待处理资源更新，请退出并重新启动游戏";
		refreshResourceInstallDialogControls();
		return;
	}

	std::filesystem::path partialDownloadDirectory;
	manualResourceDownloadCancellation = false;
#if defined(__ANDROID__)
	partialDownloadDirectory = updateDirectory / "downloads";
#endif

	resourceInstallWorkerResult =
		std::make_shared<ResourceInstallWorkerResult>();
	resourceInstallWorkerResult->operation = resourceInstallOperation;
	resourceInstallWorkerResult->packageCount =
		pendingResourceInstall.targets.size();
	resourceInstallWorkerResult->totalBytes =
		pendingResourceInstall.totalDownloadBytes;
	const std::shared_ptr<ResourceInstallWorkerResult> workerResult =
		resourceInstallWorkerResult;
	const OnlineUpdate::Catalog catalog = onlineCatalog;
	const std::string requestedGameId =
		pendingResourceInstall.requestedGameId;
	const OnlineUpdate::CatalogMirrorSources catalogSources =
		onlineResourceCatalogSources;
	const std::vector<OnlineUpdate::ResourceInstallTarget> targets =
		pendingResourceInstall.targets;
	const OnlineUpdate::InstalledResourceArtifactMap installedArtifacts =
		pendingResourceInstall.installedArtifacts;
	const OnlineUpdate::InstalledResourceRootMap installedResourceRoots =
		pendingResourceInstall.installedResourceRoots;
	const OnlineUpdate::RequestedResourceDownloadMode requestedDownloadMode =
		pendingResourceInstall.requestedDownloadMode;
	const bool includesCommon = pendingResourceInstall.includesCommon;
	resourceInstallDialogState = ResourceInstallDialogState::Downloading;
	resourceInstallDialogMessage = u8"正在下载游戏资源";
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode("install-secondary");

	resourceInstallRunner =
		std::make_unique<GameLoading::ExclusiveLoadingRunner>(
		[catalog,
			requestedGameId,
			catalogSources,
			collectionRoot,
			workspacePath,
			partialDownloadDirectory,
			targets,
			installedArtifacts,
			installedResourceRoots,
			requestedDownloadMode,
			includesCommon,
			workerResult](
				const GameLoading::LoadingCancellationToken& cancellationToken)
		{
			workerResult->preparation =
				OnlineUpdate::prepareResourceDownload(
					catalog,
					requestedGameId,
					JxqyBuildVersion::EngineVersion,
					catalogSources,
					workspacePath,
					installedArtifacts,
					installedResourceRoots,
					requestedDownloadMode,
					[workerResult, cancellationToken](
						const OnlineUpdate::ResourceDownloadPreparationProgress&
							progress)
					{
						workerResult->completedBytes.store(
							progress.completedBytes,
							std::memory_order_release);
						workerResult->packageIndex.store(
							progress.packageIndex,
							std::memory_order_release);
						workerResult->progressStage.store(
							progress.stage == OnlineUpdate::
								ResourceDownloadPreparationProgress::Stage::
									ValidatingAndExtracting
								? ResourceInstallProgressStage::
									ValidatingAndExtracting
								: ResourceInstallProgressStage::Downloading,
							std::memory_order_release);
						return !cancellationToken.isCancellationRequested();
					}, {}, {}, partialDownloadDirectory);
			if (workerResult->preparation.status ==
					OnlineUpdate::ResourceDownloadPreparationStatus::Cancelled ||
				cancellationToken.isCancellationRequested())
			{
				std::error_code cleanupError;
				std::filesystem::remove_all(workspacePath, cleanupError);
				if (cleanupError)
				{
					workerResult->preparation.status =
						OnlineUpdate::ResourceDownloadPreparationStatus::
							CleanupFailed;
					return GameLoading::LoadingTaskResult::failure(
						"Cancelled resource download cleanup failed.");
				}
				return GameLoading::LoadingTaskResult::cancellation();
			}
			if (!workerResult->preparation.succeeded())
			{
				return GameLoading::LoadingTaskResult::failure(
					"Resource download preparation failed.");
			}
			const std::size_t resourcePackageCount = targets.size() -
				(includesCommon ? 1U : 0U);
			if (workerResult->preparation.preparedResources.size() !=
				resourcePackageCount)
			{
				if (!removePlainOwnedDirectoryIfPresent(workspacePath))
				{
					workerResult->preparation.status =
						OnlineUpdate::ResourceDownloadPreparationStatus::
							CleanupFailed;
					return GameLoading::LoadingTaskResult::failure(
						"Prepared resource count cleanup failed.");
				}
				return GameLoading::LoadingTaskResult::failure(
					"Prepared resource count does not match install targets.");
			}
			if (includesCommon)
			{
				const std::filesystem::path commonWorkspace =
					workspacePath / "common-download";
				const std::uint64_t resourceBytes =
					workerResult->preparation.totalDownloadBytes;
				workerResult->commonPreparation =
					OnlineUpdate::prepareCommonDownload(
						catalog,
						catalogSources,
						commonWorkspace,
						[workerResult, cancellationToken, resourceBytes](
							const OnlineUpdate::
								ResourceDownloadPreparationProgress& progress)
						{
							workerResult->completedBytes.store(
								resourceBytes + progress.completedBytes,
								std::memory_order_release);
							workerResult->packageIndex.store(
								workerResult->preparation.preparedResources.size(),
								std::memory_order_release);
							workerResult->progressStage.store(
								progress.stage == OnlineUpdate::
									ResourceDownloadPreparationProgress::Stage::
										ValidatingAndExtracting
									? ResourceInstallProgressStage::
										ValidatingAndExtracting
									: ResourceInstallProgressStage::Downloading,
								std::memory_order_release);
							return !cancellationToken.
								isCancellationRequested();
						}, {}, {}, partialDownloadDirectory);
				if (workerResult->commonPreparation.status ==
						OnlineUpdate::ResourceDownloadPreparationStatus::
							Cancelled ||
					cancellationToken.isCancellationRequested())
				{
					std::error_code cleanupError;
					std::filesystem::remove_all(workspacePath, cleanupError);
					if (cleanupError)
					{
						workerResult->commonPreparation.status =
							OnlineUpdate::ResourceDownloadPreparationStatus::
								CleanupFailed;
						return GameLoading::LoadingTaskResult::failure(
							"Cancelled common download cleanup failed.");
					}
					return GameLoading::LoadingTaskResult::cancellation();
				}
				if (!workerResult->commonPreparation.succeeded())
				{
					if (!removePlainOwnedDirectoryIfPresent(workspacePath))
					{
						workerResult->commonPreparation.status =
							OnlineUpdate::ResourceDownloadPreparationStatus::
								CleanupFailed;
					}
					return GameLoading::LoadingTaskResult::failure(
						"Common download preparation failed.");
				}
				const std::filesystem::path combinedCommonPath =
					workspacePath / "prepared" /
						("package-" + std::to_string(resourcePackageCount));
				std::error_code moveError;
				std::filesystem::rename(
					workerResult->commonPreparation.preparedCommonPath,
					combinedCommonPath,
					moveError);
				std::error_code cleanupError;
				std::filesystem::remove_all(commonWorkspace, cleanupError);
				if (moveError || cleanupError)
				{
					workerResult->commonPreparation.status =
						OnlineUpdate::ResourceDownloadPreparationStatus::
							CleanupFailed;
					std::filesystem::remove_all(workspacePath, cleanupError);
					return GameLoading::LoadingTaskResult::failure(
						"Common package merge failed.");
				}
			}
			if (cancellationToken.isCancellationRequested())
			{
				std::error_code cleanupError;
				std::filesystem::remove_all(workspacePath, cleanupError);
				if (cleanupError)
				{
					workerResult->preparation.status =
						OnlineUpdate::ResourceDownloadPreparationStatus::
							CleanupFailed;
					return GameLoading::LoadingTaskResult::failure(
						"Cancelled prepared resource cleanup failed.");
				}
				return GameLoading::LoadingTaskResult::cancellation();
			}
			workerResult->progressStage.store(
				ResourceInstallProgressStage::Staging,
				std::memory_order_release);
			workerResult->transaction =
				OnlineUpdate::stageResourceInstallTransaction(
					collectionRoot, requestedGameId, targets);
			if (workerResult->transaction.status !=
				OnlineUpdate::ResourceInstallTransactionStatus::Success)
			{
				if (!removePlainOwnedDirectoryIfPresent(workspacePath))
				{
					workerResult->transaction.status =
						OnlineUpdate::ResourceInstallTransactionStatus::
							CleanupFailed;
					return GameLoading::LoadingTaskResult::failure(
						"Resource install staging cleanup failed.");
				}
				return GameLoading::LoadingTaskResult::failure(
					"Resource install transaction staging failed.");
			}
			workerResult->completedBytes.store(
				workerResult->totalBytes,
				std::memory_order_release);
			return GameLoading::LoadingTaskResult::success();
		});
}

void ResourceSelectScene::pollResourceInstall()
{
	if (resourceInstallRunner == nullptr)
	{
		return;
	}
	const GameLoading::ExclusiveLoadingPollStatus status =
		resourceInstallRunner->poll(
			{},
			[this](const GameLoading::ExclusiveLoadingCompletion& completion)
			{
				finishResourceInstall(completion);
			});
	if (status == GameLoading::ExclusiveLoadingPollStatus::Finalized)
	{
		resourceInstallRunner.reset();
		resourceInstallWorkerResult.reset();
		refreshCheckUpdatesButton();
		refreshOnlineActionButton();
	}
}

void ResourceSelectScene::finishResourceInstall(
	const GameLoading::ExclusiveLoadingCompletion& completion)
{
	if (resourceInstallWorkerResult && resourceInstallWorkerResult->operation == ResourceInstallOperation::SaveTransfer)
	{
		finishSaveTransfer(completion);
		return;
	}
	if (resourceInstallWorkerResult == nullptr)
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage = u8"资源操作结果不可用";
	}
	else if (resourceInstallWorkerResult->operation ==
		ResourceInstallOperation::ResourceImport)
	{
		if (completion.taskResult.status ==
			GameLoading::LoadingTaskStatus::Cancelled)
		{
			cleanupPendingResourceImportWorkspace();
			catalogStatusText = u8"资源包导入已取消，现有资源未改变";
			resourceInstallDialogState = ResourceInstallDialogState::Hidden;
			pendingResourceInstall = {};
			resourceInstallDialogMessage.clear();
			resourceInstallConfirmationPage = 0;
			refreshResourceInstallDialogControls();
			setMainControlsAvailable(true);
			semanticFocusVisible = focusManager.focusNode("enable-external");
			updateFocusPresentation();
			return;
		}
		if (resourceInstallWorkerResult->resourceImportStage ==
			ResourceImportWorkerStage::MaterializingIncremental)
		{
			if (completion.taskResult.succeeded() &&
				resourceInstallWorkerResult->importedMaterialization.succeeded() &&
				resourceInstallWorkerResult->transaction.status ==
					OnlineUpdate::ResourceInstallTransactionStatus::Success)
			{
				std::string activationError;
				if (ResourceManager::instance().activateStagedResourceInstall(
					activationError, true))
				{
					buildResourceList();
					configureFocus();
					resourceInstallDialogState =
						ResourceInstallDialogState::Completed;
					resourceInstallDialogMessage =
						u8"增量包已覆盖到同 ID 基包并刷新资源列表";
					catalogStatusText = u8"增量资源包导入完成";
				}
				else
				{
					resourceInstallDialogState =
						ResourceInstallDialogState::Failed;
					resourceInstallDialogMessage = activationError.empty()
						? std::string(u8"增量资源未能启用，请重启后重试")
						: activationError;
					catalogStatusText = u8"增量资源包导入失败";
				}
			}
			else
			{
				resourceInstallDialogState = ResourceInstallDialogState::Failed;
				if (!resourceInstallWorkerResult->importedMaterialization.succeeded())
				{
					resourceInstallDialogMessage = importedResourcePackageFailureText(
						resourceInstallWorkerResult->importedMaterialization.status);
				}
				else
				{
					resourceInstallDialogMessage = resourceTransactionFailureText(
						resourceInstallWorkerResult->transaction.status);
				}
				cleanupPendingResourceImportWorkspace();
				catalogStatusText =
					u8"增量资源包导入失败，现有资源未改变";
			}
		}
		else
		{
			std::string confirmationError;
			ResourceInstallConfirmation confirmation;
			if (completion.taskResult.succeeded() &&
				resourceInstallWorkerResult->importedPackage.succeeded() &&
				buildResourceImportConfirmation(
					resourceInstallWorkerResult->importedPackage.package,
					resourcePackageImportKind,
					confirmation,
					confirmationError))
			{
				pendingImportedPackage =
					resourceInstallWorkerResult->importedPackage.package;
				pendingResourceInstall = std::move(confirmation);
				resourceInstallDialogState =
					ResourceInstallDialogState::Confirming;
				resourceInstallDialogMessage.clear();
				resourceInstallConfirmationPage = 0;
			}
			else
			{
				resourceInstallDialogState = ResourceInstallDialogState::Failed;
				resourceInstallDialogMessage = !confirmationError.empty()
					? confirmationError
					: importedResourcePackageFailureText(
						resourceInstallWorkerResult->importedPackage.archive.status);
				cleanupPendingResourceImportWorkspace();
				catalogStatusText = u8"资源包校验失败，现有资源未改变";
			}
		}
	}
	else if (resourceInstallWorkerResult->operation ==
		ResourceInstallOperation::ProgramDownload)
	{
		if (completion.taskResult.status ==
				GameLoading::LoadingTaskStatus::Cancelled ||
			resourceInstallWorkerResult->programPreparation.status ==
				OnlineUpdate::ResourceDownloadPreparationStatus::Cancelled)
		{
			catalogStatusText = u8"主程序下载已取消，当前程序未改变";
			resourceInstallDialogState = ResourceInstallDialogState::Hidden;
			pendingResourceInstall = {};
			resourceInstallDialogMessage.clear();
			resourceInstallConfirmationPage = 0;
			refreshResourceInstallDialogControls();
			setMainControlsAvailable(true);
			semanticFocusVisible = focusManager.focusNode("resource-list");
			updateFocusPresentation();
			return;
		}
		const bool programReady =
#if defined(__ANDROID__)
			resourceInstallWorkerResult->programReady;
#else
			resourceInstallWorkerResult->programPackageResult.succeeded();
#endif
		if (completion.taskResult.succeeded() &&
			resourceInstallWorkerResult->programPreparation.succeeded() &&
			programReady)
		{
			resourceInstallDialogState =
				ResourceInstallDialogState::ReadyToRestart;
#if defined(__ANDROID__)
			pendingProgramPackagePath =
				resourceInstallWorkerResult->preparedProgramPath;
			resourceInstallDialogMessage =
				u8"Android 安装包已下载并校验完成。选择“打开安装确认”"
				u8"后由系统确认安装；当前资源和存档不会改变";
			catalogStatusText =
				u8"Android 安装包已准备完成，可安装或继续当前游戏";
#else
			resourceInstallDialogMessage =
				u8"主程序已下载并校验完成。选择“安装并退出”后，"
				u8"独立更新助手会更新程序、引擎资源和公共资源；"
				u8"游戏资源与存档不会改变";
			catalogStatusText = u8"主程序已准备完成，可安装或继续当前游戏";
#endif
		}
		else
		{
			resourceInstallDialogState = ResourceInstallDialogState::Failed;
			if (!resourceInstallWorkerResult->programPreparation.succeeded())
			{
				resourceInstallDialogMessage = programPreparationFailureText(
					resourceInstallWorkerResult->programPreparation);
			}
#if defined(__ANDROID__)
			else if (!resourceInstallWorkerResult->programFailureMessage.empty())
			{
				resourceInstallDialogMessage =
					resourceInstallWorkerResult->programFailureMessage;
			}
			else
			{
				resourceInstallDialogMessage =
					u8"Android 安装包未能准备完成，当前程序没有改变";
			}
#else
			else
			{
				resourceInstallDialogMessage = programPackageFailureText(
					resourceInstallWorkerResult->programPackageResult.status);
			}
#endif
		}
	}
	else if (completion.taskResult.status ==
		GameLoading::LoadingTaskStatus::Cancelled ||
		resourceInstallWorkerResult->preparation.status ==
			OnlineUpdate::ResourceDownloadPreparationStatus::Cancelled ||
		(pendingResourceInstall.includesCommon &&
			resourceInstallWorkerResult->commonPreparation.status ==
				OnlineUpdate::ResourceDownloadPreparationStatus::Cancelled))
	{
		if (manualResourceDownloadCancellation)
		{
			manualResourceDownloadCancellation = false;
			showDownloadRetentionChoice();
			return;
		}
		catalogStatusText = u8"资源下载已取消，现有资源未改变";
#if defined(__ANDROID__)
		catalogStatusText = u8"下载已取消，已下载部分保留；再次下载同一游戏可尝试继续";
#endif
		resourceInstallDialogState = ResourceInstallDialogState::Hidden;
		pendingResourceInstall = {};
		resourceInstallDialogMessage.clear();
		resourceInstallConfirmationPage = 0;
		refreshResourceInstallDialogControls();
		setMainControlsAvailable(true);
		semanticFocusVisible = focusManager.focusNode("resource-list");
		updateFocusPresentation();
		return;
	}
	else if (completion.taskResult.succeeded() &&
		resourceInstallWorkerResult->preparation.succeeded() &&
		(!pendingResourceInstall.includesCommon ||
			resourceInstallWorkerResult->commonPreparation.succeeded()) &&
		resourceInstallWorkerResult->transaction.status ==
			OnlineUpdate::ResourceInstallTransactionStatus::Success)
	{
		std::string activationError;
		if (ResourceManager::instance().activateStagedResourceInstall(
			activationError))
		{
			buildResourceList();
			resourceInstallDialogState =
				ResourceInstallDialogState::Completed;
			resourceInstallDialogMessage =
				u8"游戏资源及运行所需文件已下载、解压并启用。"
				u8"资源列表已刷新，请关闭此提示后选择要进入的游戏";
			catalogStatusText = u8"资源已更新，请选择要进入的游戏";
		}
		else
		{
			resourceInstallDialogState =
				ResourceInstallDialogState::Failed;
			resourceInstallDialogMessage = activationError.empty()
				? std::string(u8"资源已下载，但未能刷新资源列表")
				: activationError;
			catalogStatusText = u8"资源刷新失败，请按提示处理";
		}
	}
	else
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		if (!resourceInstallWorkerResult->preparation.succeeded())
		{
			resourceInstallDialogMessage = resourcePreparationFailureText(
				resourceInstallWorkerResult->preparation);
		}
		else if (pendingResourceInstall.includesCommon &&
			!resourceInstallWorkerResult->commonPreparation.succeeded())
		{
			resourceInstallDialogMessage = commonPreparationFailureText(
				resourceInstallWorkerResult->commonPreparation);
		}
		else
		{
			resourceInstallDialogMessage = resourceTransactionFailureText(
				resourceInstallWorkerResult->transaction.status);
		}
	}
#if defined(__ANDROID__) || defined(JXQY_TEST_ANDROID_EXTERNAL_RESOURCE_UI)
	if (resourceInstallDialogState == ResourceInstallDialogState::Failed &&
		resourceInstallOperation == ResourceInstallOperation::OnlineDownload &&
		(resourceInstallWorkerResult->preparation.status == OnlineUpdate::ResourceDownloadPreparationStatus::DownloadFailed ||
		 resourceInstallWorkerResult->commonPreparation.status == OnlineUpdate::ResourceDownloadPreparationStatus::DownloadFailed))
	{
		resourceInstallDialogMessage += u8"\n已下载部分保留。关闭提示，再次下载同一游戏可尝试继续";
	}
#endif

	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode(
		resourceInstallDialogState == ResourceInstallDialogState::ReadyToRestart ||
			resourceInstallDialogState == ResourceInstallDialogState::Confirming
			? "install-secondary" : "install-primary");
	updateFocusPresentation();
}

void ResourceSelectScene::startPreparedProgramUpdate()
{
	const bool readyToStart =
#if defined(__APPLE__) && TARGET_OS_IOS
		resourceInstallDialogState == ResourceInstallDialogState::Confirming ||
		resourceInstallDialogState == ResourceInstallDialogState::ReadyToRestart;
#else
		resourceInstallDialogState == ResourceInstallDialogState::ReadyToRestart;
#endif
	if (!readyToStart ||
		resourceInstallOperation != ResourceInstallOperation::ProgramDownload ||
		resourceInstallRunner != nullptr)
	{
		return;
	}
#if defined(__ANDROID__)
	const std::string expectedDirectoryText =
		AndroidProgramUpdate::getApplicationUpdateDirectoryPath();
	std::filesystem::path expectedPath;
	std::filesystem::path preparedPath;
	try
	{
		expectedPath = (std::filesystem::u8path(expectedDirectoryText) /
			"jxqy-update.apk").lexically_normal();
		preparedPath = std::filesystem::u8path(
			pendingProgramPackagePath).lexically_normal();
	}
	catch (const std::exception&)
	{
		expectedPath.clear();
		preparedPath.clear();
	}
	if (expectedDirectoryText.empty() || !expectedPath.is_absolute() ||
		preparedPath != expectedPath || !isPlainRegularFile(preparedPath))
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
			u8"已准备的 Android 安装包不可用，当前程序没有改变";
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-primary");
		updateFocusPresentation();
		return;
	}
	if (!AndroidProgramUpdate::requestPackageInstall(
			preparedPath.generic_u8string()))
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
			u8"无法打开 Android 系统安装流程，当前程序没有改变";
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-primary");
		updateFocusPresentation();
		return;
	}
	GameLog::write(
		"ResourceSelectScene: Android PackageInstaller requested (apk=%s)\n",
		preparedPath.generic_u8string().c_str());
	catalogStatusText =
		u8"已打开 Android 系统安装流程，当前游戏仍可继续";
	dismissResourceInstallDialog();
#elif defined(__APPLE__)
	const OnlineUpdate::ProgramUpdateCheck update =
		OnlineUpdate::checkProgramUpdate(
			onlineApplicationCatalog,
			JxqyBuildVersion::ProgramUpdateTarget,
			JxqyBuildVersion::EngineVersion);
	std::string expectedInstallPageUrl;
	if (!canUseOnlineProgramPackage(update) ||
		onlineApplicationCatalogSources.catalogUrls.empty() ||
		!OnlineUpdate::buildHttpsArtifactUrl(
			onlineApplicationCatalogSources.catalogUrls.front(),
			update.package->artifactPath,
			expectedInstallPageUrl) ||
		expectedInstallPageUrl != pendingProgramPackagePath ||
		expectedInstallPageUrl != pendingResourceInstall.collectionRoot)
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
#if TARGET_OS_IOS
			u8"iOS 主程序下载页面已改变，请重新检查更新";
#else
			u8"macOS Sparkle 更新目录已改变，请重新检查更新";
#endif
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-primary");
		updateFocusPresentation();
		return;
	}
#if TARGET_OS_IOS
	if (!SDL_OpenURL(expectedInstallPageUrl.c_str()))
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
			u8"无法打开 iOS 主程序下载页面，当前程序没有改变";
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-primary");
		updateFocusPresentation();
		GameLog::write(
			"ResourceSelectScene: failed to open iOS program download page: %s\n",
			SDL_GetError());
		return;
	}
	GameLog::write(
		"ResourceSelectScene: opened iOS program download page (%s)\n",
		expectedInstallPageUrl.c_str());
	catalogStatusText =
		u8"已打开 iOS 主程序下载页面，当前游戏仍可继续";
#else
	if (!MacProgramUpdate::requestUpdateCheck(expectedInstallPageUrl))
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
			u8"无法启动 Sparkle 更新检查，当前程序没有改变";
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-primary");
		updateFocusPresentation();
		return;
	}
	GameLog::write(
		"ResourceSelectScene: requested Sparkle update check (%s)\n",
		expectedInstallPageUrl.c_str());
	catalogStatusText =
		u8"已打开 Sparkle 更新界面，当前游戏仍可继续";
#endif
	dismissResourceInstallDialog();
#else
	DesktopProgramUpdatePaths paths;
	std::error_code error;
	if (!resolveDesktopProgramUpdatePaths(paths) ||
		paths.releaseRoot.generic_u8string() !=
			pendingResourceInstall.collectionRoot ||
		!isPreparedDesktopProgramUpdate(paths) ||
		std::filesystem::exists(paths.previousPath, error) || error)
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
			u8"已准备的主程序或更新目录不可用，当前程序没有改变";
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-primary");
		updateFocusPresentation();
		return;
	}
	if (!startDesktopProgramUpdater(paths))
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
			u8"无法启动独立更新助手，当前程序没有改变";
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-primary");
		updateFocusPresentation();
		return;
	}
	GameLog::write(
		"ResourceSelectScene: desktop program updater started"
		" (target=%s, release-root=%s)\n",
		paths.helperTarget.c_str(),
		paths.releaseRoot.generic_u8string().c_str());
	stop(erExit);
#endif
}

void ResourceSelectScene::cancelResourceInstall()
{
	if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingDownloadRetention)
	{
		finishDownloadCancellation(false);
		return;
	}
	if (resourceInstallDialogState == ResourceInstallDialogState::Confirming &&
		pendingDownloadUsesMeteredNetwork && pendingMeteredDownloadConfirmed)
	{
		pendingMeteredDownloadConfirmed = false;
		refreshResourceInstallDialogControls();
		updateFocusPresentation();
		return;
	}
	if (resourceInstallDialogState == ResourceInstallDialogState::Downloading)
	{
		if (resourceInstallRunner != nullptr)
		{
#if defined(__ANDROID__) || defined(JXQY_TEST_ANDROID_EXTERNAL_RESOURCE_UI)
			manualResourceDownloadCancellation = resourceInstallOperation == ResourceInstallOperation::OnlineDownload;
#endif
			resourceInstallRunner->requestCancellation();
			resourceInstallDialogState =
				ResourceInstallDialogState::Cancelling;
			resourceInstallDialogMessage = resourceInstallOperation ==
					ResourceInstallOperation::ResourceImport
				? std::string(u8"正在取消导入")
				: std::string(u8"正在取消下载");
			refreshResourceInstallDialogControls();
			updateFocusPresentation();
		}
		return;
	}
	if (resourceInstallDialogState == ResourceInstallDialogState::Cancelling)
	{
		return;
	}
	dismissResourceInstallDialog();
}

void ResourceSelectScene::showDownloadRetentionChoice()
{
	std::uint64_t bytes = 0;
	bool spaceKnown = true;
	for (const auto& file : pendingResourceInstall.partialDownloadFiles)
	{
		std::uint64_t size = 0;
		if (!readDownloadPartialSize(file.first, size) || size > std::numeric_limits<std::uint64_t>::max() - bytes)
		{
			spaceKnown = false;
			continue;
		}
		bytes += size;
	}
	resourceInstallDialogState = ResourceInstallDialogState::ChoosingDownloadRetention;
	resourceInstallDialogMessage = spaceKnown
		? u8"已下载文件占用 " + formatByteCount(bytes)
		: std::string(u8"暂时无法统计已下载文件占用空间");
	resourceInstallDialogMessage += u8"\n保留进度：下次下载同一游戏可继续。\n取消并清理：删除这些文件，下次重新下载";
	refreshResourceInstallDialogControls();
	semanticFocusVisible = focusManager.focusNode("install-primary");
	updateFocusPresentation();
}

void ResourceSelectScene::finishDownloadCancellation(bool clearFiles)
{
	if (resourceInstallRunner != nullptr || resourceInstallDialogState != ResourceInstallDialogState::ChoosingDownloadRetention)
	{
		return;
	}
	if (clearFiles)
	{
		std::uint64_t removedBytes = 0;
		bool cleaned = true;
		for (const auto& file : pendingResourceInstall.partialDownloadFiles)
		{
			std::uint64_t size = 0;
			if (!readDownloadPartialSize(file.first, size))
			{
				cleaned = false;
				continue;
			}
			std::error_code error;
			if (std::filesystem::remove(file.first, error)) removedBytes += size;
			cleaned = !error && cleaned;
		}
		if (!cleaned)
		{
			showDownloadRetentionChoice();
			resourceInstallDialogMessage = u8"部分临时文件未能清理。请检查存储空间或存储卡后再点“取消并清理”，也可选择“保留进度”稍后处理";
			return;
		}
		catalogStatusText = u8"下载已取消，已清理 " + formatByteCount(removedBytes) + u8"；下次重新下载";
	}
	else
	{
		catalogStatusText = u8"下载已暂停，断点文件已保留；再次下载同一游戏可继续";
	}
	dismissResourceInstallDialog();
}

void ResourceSelectScene::dismissResourceInstallDialog()
{
	if (resourceInstallRunner != nullptr)
	{
		return;
	}
	if (resourceInstallOperation == ResourceInstallOperation::ResourceImport &&
		!cleanupPendingResourceImportWorkspace())
	{
		resourceInstallDialogState = ResourceInstallDialogState::Failed;
		resourceInstallDialogMessage =
			u8"无法清理资源包导入暂存目录，请重启后重试";
		refreshResourceInstallDialogControls();
		semanticFocusVisible = focusManager.focusNode("install-primary");
		updateFocusPresentation();
		return;
	}
	const bool returningFromSaves = resourceInstallOperation == ResourceInstallOperation::SaveManagement ||
		resourceInstallOperation == ResourceInstallOperation::SaveTransfer;
	resourceInstallDialogState = ResourceInstallDialogState::Hidden;
	resourceInstallOperation = ResourceInstallOperation::OnlineDownload;
	pendingResourceInstall = {};
	resourcePackageImportKind = ResourcePackageImportKind::Full;
	manualResourceDownloadCancellation = false;
	pendingImportedPackage = {};
	pendingProgramPackagePath.clear();
	pendingSavePackage.reset();
	resourceInstallDialogMessage.clear();
	resourceInstallConfirmationPage = 0;
	pendingDownloadUsesMeteredNetwork = false;
	pendingMeteredDownloadConfirmed = false;
	resourceUpdatePromptedByEntry = false;
	resourceInstallWorkerResult.reset();
	refreshResourceInstallDialogControls();
	setMainControlsAvailable(true);
	semanticFocusVisible = focusManager.focusNode(returningFromSaves ? "save-management" : "resource-list");
	updateFocusPresentation();
}

void ResourceSelectScene::refreshResourceInstallDialogControls()
{
	if (resourceInstallPrimaryButton == nullptr ||
		resourceInstallSecondaryButton == nullptr ||
		resourceInstallBackButton == nullptr ||
		resourceInstallPreviousPageButton == nullptr ||
		resourceInstallNextPageButton == nullptr)
	{
		return;
	}
	const auto setButtonAvailability = [](
		const std::shared_ptr<FlatTextButton>& button,
		bool visible,
		bool activated)
	{
		if ((!visible || !activated) &&
			(button->visible || button->activated))
		{
			button->cancelPointerInteraction();
		}
		button->visible = visible;
		button->activated = activated;
	};
	const bool entryBackAvailable =
		resourceInstallDialogState == ResourceInstallDialogState::Confirming &&
		resourceInstallOperation == ResourceInstallOperation::OnlineDownload &&
		resourceUpdatePromptedByEntry &&
		!(pendingDownloadUsesMeteredNetwork && pendingMeteredDownloadConfirmed);
	setButtonAvailability(resourceInstallBackButton, entryBackAvailable, entryBackAvailable);
	if (saveExportButton && saveImportButton)
	{
		bool browsing = resourceInstallDialogState == ResourceInstallDialogState::BrowsingSaves;
#if defined(__APPLE__) && TARGET_OS_IPHONE
		// SDL's current document dialogs support macOS, but not iOS.
		browsing = false;
#endif
		const bool hasSavedSlot = selectedSaveNamespaceIndex >= 0 &&
			selectedSaveNamespaceIndex < static_cast<int>(saveNamespaceEntries.size()) &&
			saveNamespaceEntries[selectedSaveNamespaceIndex].saveSlotCount > 0;
		setButtonAvailability(saveExportButton, browsing, browsing && hasSavedSlot);
		setButtonAvailability(saveImportButton, browsing, browsing);
		Rect area = getResourceInstallPrimaryButtonRect();
		area.y = getResourceInstallPreviousPageButtonRect().y - 48;
		area.h = 36;
		const Rect dialog = getResourceInstallDialogRect();
		area.x = dialog.x + dialog.w / 2 - 6 - area.w;
		saveExportButton->rect = area;
		area.x = dialog.x + dialog.w / 2 + 6;
		saveImportButton->rect = area;
	}
	bool primaryVisible = false;
	bool primaryActivated = false;
	bool secondaryVisible = false;
	bool secondaryActivated = false;
	bool previousVisible = false;
	bool previousActivated = false;
	bool nextVisible = false;
	bool nextActivated = false;
	resourceInstallPreviousPageButton->setFontSize(
		resourceInstallDialogState == ResourceInstallDialogState::ChoosingImportType
			? 19 : 16);
	if (resourceInstallDialogState == ResourceInstallDialogState::Hidden)
	{
		setButtonAvailability(
			resourceInstallPrimaryButton, false, false);
		setButtonAvailability(
			resourceInstallSecondaryButton, false, false);
		setButtonAvailability(
			resourceInstallPreviousPageButton, false, false);
		setButtonAvailability(
			resourceInstallNextPageButton, false, false);
		return;
	}
	if (resourceInstallDialogState ==
		ResourceInstallDialogState::ChoosingImportType)
	{
		resourceInstallPrimaryButton->setUTF8Str(u8"导入完整包");
		resourceInstallSecondaryButton->setUTF8Str(u8"导入增量包");
		resourceInstallPreviousPageButton->setUTF8Str(u8"返回");
		primaryVisible = true;
		primaryActivated = true;
		secondaryVisible = true;
		secondaryActivated = true;
		previousVisible = true;
		previousActivated = true;
	}
	else if (resourceInstallDialogState == ResourceInstallDialogState::Confirming)
	{
		if (resourceInstallOperation ==
			ResourceInstallOperation::ResourceRemoval)
		{
			resourceInstallPrimaryButton->setUTF8Str(u8"确认删除");
			resourceInstallPreviousPageButton->setUTF8Str(
				pendingResourceRemovalSavePolicy ==
						ResourceManager::ResourceRemovalSavePolicy::Delete
					? u8"● 删除存档" : u8"○ 删除存档");
			resourceInstallNextPageButton->setUTF8Str(
				pendingResourceRemovalSavePolicy ==
						ResourceManager::ResourceRemovalSavePolicy::Preserve
					? u8"● 保留存档" : u8"○ 保留存档");
			primaryActivated = pendingResourceRemovalSavePolicy !=
				ResourceManager::ResourceRemovalSavePolicy::Unselected;
			previousVisible = true;
			previousActivated = true;
			nextVisible = true;
			nextActivated = true;
		}
		else
		{
			if (pendingDownloadUsesMeteredNetwork &&
				pendingMeteredDownloadConfirmed)
			{
				resourceInstallPrimaryButton->setUTF8Str(u8"继续下载");
			}
			else if (resourceInstallOperation ==
				ResourceInstallOperation::ProgramDownload)
			{
#if defined(__APPLE__) && TARGET_OS_IOS
				resourceInstallPrimaryButton->setUTF8Str(u8"打开下载页面");
#else
				const OnlineUpdate::ProgramUpdateCheck update =
					OnlineUpdate::checkProgramUpdate(
						onlineApplicationCatalog,
						JxqyBuildVersion::ProgramUpdateTarget,
						JxqyBuildVersion::EngineVersion);
				resourceInstallPrimaryButton->setUTF8Str(
					update.hasUpdate() ? u8"下载并更新" : u8"确认重装");
#endif
			}
			else if (resourceInstallOperation ==
				ResourceInstallOperation::ResourceImport)
			{
				const bool replacing =
					!pendingResourceInstall.items.empty() &&
					pendingResourceInstall.items.front().replacing;
				resourceInstallPrimaryButton->setUTF8Str(
					replacing ? u8"确认替换" : u8"确认导入");
			}
			else
			{
				resourceInstallPrimaryButton->setUTF8Str(
					resourceUpdatePromptedByEntry
						? u8"更新此游戏" : u8"开始下载");
			}
			resourceInstallPreviousPageButton->setUTF8Str(u8"上一页");
			resourceInstallNextPageButton->setUTF8Str(u8"下一页");
			primaryActivated = true;
			const int pageCount = std::max(1,
				(static_cast<int>(pendingResourceInstall.items.size()) +
					ResourceInstallItemsPerPage - 1) /
					ResourceInstallItemsPerPage);
			previousVisible = pageCount > 1;
			previousActivated =
				resourceInstallConfirmationPage > 0;
			nextVisible = pageCount > 1;
			nextActivated =
				resourceInstallConfirmationPage + 1 < pageCount;
		}
		resourceInstallSecondaryButton->setUTF8Str(
			pendingDownloadUsesMeteredNetwork &&
					pendingMeteredDownloadConfirmed
				? u8"返回"
				: resourceInstallOperation ==
						ResourceInstallOperation::ProgramDownload &&
					iosProgramUpdatePageAvailable()
					? u8"继续游戏"
				: resourceUpdatePromptedByEntry
					? u8"仍然进入" : u8"取消");
		primaryVisible = true;
		secondaryVisible = true;
		secondaryActivated = true;
	}
	else if (resourceInstallDialogState ==
		ResourceInstallDialogState::BrowsingSaves)
	{
		resourceInstallPrimaryButton->setUTF8Str(u8"删除全部存档");
		resourceInstallSecondaryButton->setUTF8Str(u8"关闭");
		resourceInstallPreviousPageButton->setUTF8Str(u8"上一游戏");
		resourceInstallNextPageButton->setUTF8Str(u8"下一游戏");
		primaryVisible = true;
		primaryActivated = !saveNamespaceEntries.empty();
		secondaryVisible = true;
		secondaryActivated = true;
		previousVisible = saveNamespaceEntries.size() > 1;
		previousActivated = selectedSaveNamespaceIndex > 0;
		nextVisible = saveNamespaceEntries.size() > 1;
		nextActivated = selectedSaveNamespaceIndex + 1 <
			static_cast<int>(saveNamespaceEntries.size());
	}
	else if (resourceInstallDialogState ==
		ResourceInstallDialogState::ConfirmingSaveRemoval)
	{
		resourceInstallPrimaryButton->setUTF8Str(u8"确认删除");
		resourceInstallSecondaryButton->setUTF8Str(u8"返回");
		primaryVisible = true;
		primaryActivated = true;
		secondaryVisible = true;
		secondaryActivated = true;
	}
	else if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingSaveExport ||
		resourceInstallDialogState == ResourceInstallDialogState::ConfirmingSaveImport)
	{
		const bool exporting = resourceInstallDialogState == ResourceInstallDialogState::ChoosingSaveExport;
		resourceInstallPrimaryButton->setUTF8Str(exporting ? u8"导出存档"
			: saveImportWillOverwrite ? u8"确认覆盖并导入" : u8"确认导入");
		resourceInstallSecondaryButton->setUTF8Str(u8"返回");
		resourceInstallPreviousPageButton->setUTF8Str(u8"上一档位");
		resourceInstallNextPageButton->setUTF8Str(u8"下一档位");
		primaryVisible = secondaryVisible = secondaryActivated = true;
		primaryActivated = !exporting || !saveExportSlots.empty();
		previousVisible = nextVisible = exporting ? saveExportSlots.size() > 1
			: pendingSavePackage && pendingSavePackage->slots().size() == 1;
		previousActivated = nextActivated = previousVisible;
	}
	else if (resourceInstallDialogState == ResourceInstallDialogState::SelectingSaveFile ||
		resourceInstallDialogState == ResourceInstallDialogState::TransferringSaves)
	{
		// The system picker owns cancellation. An import already applying to a
		// slot finishes before this dialog can be closed.
	}
	else if (resourceInstallDialogState ==
		ResourceInstallDialogState::Downloading)
	{
		resourceInstallSecondaryButton->setUTF8Str(
			resourceInstallOperation == ResourceInstallOperation::ResourceImport
				? u8"取消导入" : u8"取消下载");
		secondaryVisible = true;
		secondaryActivated = true;
	}
	else if (resourceInstallDialogState ==
		ResourceInstallDialogState::Cancelling)
	{
		resourceInstallSecondaryButton->setUTF8Str(u8"正在取消");
		secondaryVisible = true;
	}
	else if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingDownloadRetention)
	{
		resourceInstallPrimaryButton->setUTF8Str(u8"保留进度");
		resourceInstallSecondaryButton->setUTF8Str(u8"取消并清理");
		primaryVisible = primaryActivated = secondaryVisible = secondaryActivated = true;
	}
	else if (resourceInstallDialogState ==
		ResourceInstallDialogState::ReadyToRestart)
	{
		if (resourceInstallOperation ==
			ResourceInstallOperation::ProgramDownload)
		{
			if (androidProgramPackageInstallAvailable())
			{
				resourceInstallPrimaryButton->setUTF8Str(u8"打开安装确认");
			}
			else if (iosProgramUpdatePageAvailable())
			{
				resourceInstallPrimaryButton->setUTF8Str(u8"打开下载页面");
			}
			else if (macProgramUpdateAvailable())
			{
				resourceInstallPrimaryButton->setUTF8Str(u8"检查并安装");
			}
			else
			{
				resourceInstallPrimaryButton->setUTF8Str(u8"安装并退出");
			}
		}
		else
		{
			resourceInstallPrimaryButton->setUTF8Str(u8"退出游戏");
		}
		resourceInstallSecondaryButton->setUTF8Str(
			resourceInstallOperation ==
					ResourceInstallOperation::ProgramDownload
				? u8"继续游戏" : u8"稍后重启");
		primaryVisible = true;
		primaryActivated = true;
		secondaryVisible = true;
		secondaryActivated = true;
	}
	else
	{
		resourceInstallPrimaryButton->setUTF8Str(resourceInstallOperation == ResourceInstallOperation::SaveTransfer
			? u8"返回存档管理" : u8"关闭");
		primaryVisible = true;
		primaryActivated = true;
	}
	setButtonAvailability(resourceInstallPrimaryButton,
		primaryVisible, primaryActivated);
	setButtonAvailability(resourceInstallSecondaryButton,
		secondaryVisible, secondaryActivated);
	setButtonAvailability(resourceInstallPreviousPageButton,
		previousVisible, previousActivated);
	setButtonAvailability(resourceInstallNextPageButton,
		nextVisible, nextActivated);
	resourceInstallPrimaryButton->rect =
		getResourceInstallPrimaryButtonRect();
	resourceInstallSecondaryButton->rect =
		getResourceInstallSecondaryButtonRect();
	resourceInstallBackButton->rect =
		getResourceInstallBackButtonRect();
	resourceInstallPreviousPageButton->rect =
		getResourceInstallPreviousPageButtonRect();
	resourceInstallNextPageButton->rect =
		getResourceInstallNextPageButtonRect();
}

void ResourceSelectScene::moveResourceInstallConfirmationPage(int offset)
{
	if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingSaveExport && !saveExportSlots.empty())
	{
		selectedTransferSlot = (selectedTransferSlot + offset + static_cast<int>(saveExportSlots.size())) % static_cast<int>(saveExportSlots.size());
		refreshResourceInstallDialogControls();
		return;
	}
	if (resourceInstallDialogState == ResourceInstallDialogState::ConfirmingSaveImport &&
		pendingSavePackage && pendingSavePackage->slots().size() == 1)
	{
		selectedTransferSlot = (selectedTransferSlot - 1 + offset + SavePackage::AutomaticSlot) % SavePackage::AutomaticSlot + 1;
		saveImportWillOverwrite = saveImportOverwrites();
		refreshResourceInstallDialogControls();
		return;
	}
	if (offset == 0)
	{
		return;
	}
	if (resourceInstallDialogState ==
		ResourceInstallDialogState::ChoosingImportType)
	{
		dismissResourceInstallDialog();
		return;
	}
	if (resourceInstallDialogState == ResourceInstallDialogState::Confirming &&
		resourceInstallOperation == ResourceInstallOperation::ResourceRemoval)
	{
		pendingResourceRemovalSavePolicy = offset < 0
			? ResourceManager::ResourceRemovalSavePolicy::Delete
			: ResourceManager::ResourceRemovalSavePolicy::Preserve;
		refreshResourceInstallDialogControls();
		return;
	}
	if (resourceInstallDialogState ==
		ResourceInstallDialogState::BrowsingSaves)
	{
		if (!saveNamespaceEntries.empty())
		{
			const auto focused = focusManager.getFocusedElement();
			selectedSaveNamespaceIndex = std::clamp(
				selectedSaveNamespaceIndex + offset,
				0,
				static_cast<int>(saveNamespaceEntries.size()) - 1);
			refreshResourceInstallDialogControls();
			if (focused == resourceInstallPreviousPageButton && !focused->activated)
				focusManager.focusNode("install-next");
			else if (focused == resourceInstallNextPageButton && !focused->activated)
				focusManager.focusNode("install-previous");
			updateFocusPresentation();
		}
		return;
	}
	if (resourceInstallDialogState != ResourceInstallDialogState::Confirming)
	{
		return;
	}
	const int pageCount = std::max(1,
		(static_cast<int>(pendingResourceInstall.items.size()) +
			ResourceInstallItemsPerPage - 1) /
			ResourceInstallItemsPerPage);
	resourceInstallConfirmationPage = std::clamp(
		resourceInstallConfirmationPage + offset, 0, pageCount - 1);
	refreshResourceInstallDialogControls();
}

bool ResourceSelectScene::onInitial()
{
	freeResource();

	int width = 0;
	int height = 0;
	engine->getWindowSize(width, height);
	rect.w = width;
	rect.h = height;
	updateLayout(width, height);

	loadSceneImages();
	createControls();
	buildResourceList();
	configureFocus();
	if (Config::automaticUpdateCheckEnabled)
	{
		beginOnlineCatalogCheck();
	}

	initTime();
	return true;
}

void ResourceSelectScene::onRun()
{
	// Ignore pointer input queued while resources and scene controls loaded,
	// before the selection page could be seen. Keep window/lifecycle events.
	SDL_PumpEvents();
	SDL_FlushEvents(SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_WHEEL);
	SDL_FlushEvents(SDL_EVENT_FINGER_DOWN, SDL_EVENT_FINGER_CANCELED);
}

void ResourceSelectScene::configureFocus()
{
	focusManager.clear();
	if (resourceList == nullptr)
	{
		return;
	}
	focusManager.addLinearGroup("save-transfer-actions", UIFocusLinearAxis::Horizontal,
		{
			{ "save-export", saveExportButton, [this]() { chooseSaveExport(); }, {}, {},
				[this](UIFocusDirection direction)
				{
					return direction == UIFocusDirection::Down &&
						(focusManager.focusNode("install-previous") || focusManager.focusNode("install-primary"));
				} },
			{ "save-import", saveImportButton, [this]() { selectSaveFile(false); }, {}, {},
				[this](UIFocusDirection direction)
				{
					return direction == UIFocusDirection::Down &&
						(focusManager.focusNode("install-next") || focusManager.focusNode("install-secondary"));
				} }
		}, false);
	focusManager.addNode(
		"resource-list",
		resourceList,
		{ "resource-selection", 0, 0 },
		[this]() { confirmSelection(); },
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction) { return navigateResourceSelection(direction); });
	focusManager.addNode(
		"online-action",
		onlineActionButton,
		{ "resource-selection", 1, 0 },
		[this]() { beginResourceDownloadConfirmation(); },
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Left ||
				direction == UIFocusDirection::Down)
			{
				return focusManager.focusNode("resource-list");
			}
			if (direction == UIFocusDirection::Right)
			{
				return resourceRemoveButton != nullptr &&
						resourceRemoveButton->visible
					? focusManager.focusNode("resource-remove")
					: focusManager.focusNode("save-management");
			}
			if (direction == UIFocusDirection::Up)
			{
				return focusManager.focusNode("check-updates");
			}
			return false;
		});
	focusManager.addNode(
		"resource-remove",
		resourceRemoveButton,
		{ "resource-selection", 2, 0 },
		[this]() { beginResourceRemovalConfirmation(); },
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Left)
			{
				return onlineActionButton != nullptr &&
						onlineActionButton->visible
					? focusManager.focusNode("online-action")
					: focusManager.focusNode("resource-list");
			}
			if (direction == UIFocusDirection::Right)
			{
				return focusManager.focusNode("save-management");
			}
			if (direction == UIFocusDirection::Down)
			{
				return focusManager.focusNode("resource-list");
			}
			if (direction == UIFocusDirection::Up)
			{
				return focusManager.focusNode("check-updates");
			}
			return false;
		});
	focusManager.addNode(
		"save-management",
		saveManagementButton,
		{ "resource-actions", 1, 0 },
		[this]() { beginSaveManagement(); },
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Left)
			{
				return focusManager.focusNode("cheat-help");
			}
			if (direction == UIFocusDirection::Down)
			{
				return !compactMobileLayout && programActionButton != nullptr &&
						programActionButton->visible &&
						programActionButton->activated
					? focusManager.focusNode("program-action")
					: focusManager.focusNode("resource-list");
			}
			if (direction == UIFocusDirection::Right)
			{
				if (compactMobileLayout && displaySettingsButton == nullptr && focusManager.focusNode("program-action")) return true;
				return displaySettingsButton != nullptr
					? focusManager.focusNode("display-settings")
					: focusManager.focusNode("check-updates");
			}
			return false;
		});
	focusManager.addNode(
		"cheat-help",
		cheatHelpButton,
		{ "resource-actions", 0, 0 },
		[this]() { showCheatHelp(true); },
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Right)
			{
				return focusManager.focusNode("save-management");
			}
			if (direction == UIFocusDirection::Down)
			{
				return focusManager.focusNode("resource-list");
			}
			return false;
		});
	focusManager.addNode(
		"display-settings",
		displaySettingsButton,
		{ "resource-actions", 2, 0 },
		[this]() { showDisplaySettings(true); },
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Left)
			{
				return focusManager.focusNode("save-management");
			}
			if (direction == UIFocusDirection::Right)
			{
				if (compactMobileLayout && focusManager.focusNode("program-action")) return true;
				return focusManager.focusNode("check-updates");
			}
			if (direction == UIFocusDirection::Down)
			{
				return focusManager.focusNode("resource-list");
			}
			return false;
		});
	focusManager.addNode(
		"check-updates",
		checkUpdatesButton,
		{ "resource-actions", 3, 0 },
		[this]() { activateCheckUpdatesButton(); },
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Left)
			{
				if (compactMobileLayout && focusManager.focusNode("program-action")) return true;
				return displaySettingsButton != nullptr
					? focusManager.focusNode("display-settings")
					: focusManager.focusNode("save-management");
			}
			if (direction == UIFocusDirection::Right)
			{
				return focusManager.focusNode("exit");
			}
			if (direction == UIFocusDirection::Down)
			{
				return !compactMobileLayout && programActionButton != nullptr &&
						programActionButton->visible &&
						programActionButton->activated
					? focusManager.focusNode("program-action")
					: focusManager.focusNode("resource-list");
			}
			return false;
		});
	focusManager.addNode(
		"program-action",
		programActionButton,
		{ "program-action", 0, 0 },
		[this]() { activateProgramActionButton(); },
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (compactMobileLayout && direction == UIFocusDirection::Up) return true;
			if (direction == UIFocusDirection::Down)
			{
				return focusManager.focusNode("resource-list");
			}
			if (direction == UIFocusDirection::Up ||
				direction == UIFocusDirection::Right)
			{
				return focusManager.focusNode("check-updates");
			}
			if (direction == UIFocusDirection::Left)
			{
				if (compactMobileLayout && focusManager.focusNode("display-settings")) return true;
				return focusManager.focusNode("save-management");
			}
			return false;
		});
	focusManager.addNode(
		"exit",
		exitButton,
		{ "resource-actions", 4, 0 },
		[this]() { exitApplication(); },
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Left)
			{
				return focusManager.focusNode("check-updates");
			}
			if (direction == UIFocusDirection::Down)
			{
				return focusManager.focusNode("resource-list");
			}
			return false;
		});
	for (int row = 0; row < DisplaySettingsRowCount; row++)
	{
		const int currentRow = row;
		focusManager.addNode(
			"display-settings-previous-" + std::to_string(row),
			displaySettingsPreviousButtons[row],
			{ "display-settings-rows", row, 0 },
			[this, currentRow]()
			{
				cycleDisplaySetting(currentRow, -1);
			});
		focusManager.addNode(
			"display-settings-next-" + std::to_string(row),
			displaySettingsNextButtons[row],
			{ "display-settings-rows", row, 1 },
			[this, currentRow]()
			{
				cycleDisplaySetting(currentRow, 1);
			});
	}
	focusManager.addNode(
		"display-settings-apply",
		displaySettingsApplyButton,
		{ "display-settings-actions", 0, 0 },
		[this]() { applyPendingDisplaySettings(); });
	focusManager.addNode(
		"display-settings-default",
		displaySettingsDefaultButton,
		{ "display-settings-actions", 0, 1 },
		[this]() { resetPendingDisplaySettings(); });
	focusManager.addNode(
		"display-settings-clear-cache",
		displaySettingsClearCacheButton,
		{ "display-settings-actions", 0, 2 },
		[this]() { clearDownloadCache(); });
	focusManager.addNode(
		"display-settings-back",
		displaySettingsBackButton,
		{ "display-settings-actions", 0, 3 },
		[this]() { hideDisplaySettings(true); });
	focusManager.addNode(
		"cheat-help-close",
		cheatHelpCloseButton,
		{ "resource-cheat-help", 0, 0 },
		[this]() { hideCheatHelp(true); },
		[this]() { hideCheatHelp(true); },
		[](UIFocusDirection) { return true; });
	if (descriptionFocusArea != nullptr)
	{
		descriptionFocusArea->activated = false;
		focusManager.addNode("resource-description", descriptionFocusArea);
	}
	focusManager.addNode(
		"external-resource-confirm",
		externalResourceConfirmButton,
		{ "external-resource-dialog", 0, 0 },
		[this]() { confirmExternalResourceDialog(); },
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			return direction == UIFocusDirection::Right
				? focusManager.focusNode("external-resource-cancel") : true;
		});
	focusManager.addNode(
		"external-resource-cancel",
		externalResourceCancelButton,
		{ "external-resource-dialog", 1, 0 },
		[this]() { hideExternalResourceDialog(true); },
		[this]() { hideExternalResourceDialog(true); },
		[this](UIFocusDirection direction)
		{
			return direction == UIFocusDirection::Left
				? focusManager.focusNode("external-resource-confirm") : true;
		});
	focusManager.addNode(
		"install-primary",
		resourceInstallPrimaryButton,
		{ "resource-install-actions", 0, 0 },
		[this]()
		{
			activateResourceDialogPrimary();
		},
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Right)
			{
				return focusManager.focusNode("install-secondary");
			}
			if (direction == UIFocusDirection::Up)
			{
				if (resourceInstallDialogState == ResourceInstallDialogState::BrowsingSaves)
					return focusManager.focusNode("install-previous") || focusManager.focusNode("save-export");
				return focusManager.focusNode("install-previous");
			}
			return false;
		});
	focusManager.addNode(
		"install-secondary",
		resourceInstallSecondaryButton,
		{ "resource-install-actions", 1, 0 },
		[this]() { activateResourceDialogSecondary(); },
		[this]() { activateResourceDialogSecondary(); },
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Left)
			{
				return focusManager.focusNode("install-primary");
			}
			if (direction == UIFocusDirection::Right)
			{
				return focusManager.focusNode("install-back");
			}
			if (direction == UIFocusDirection::Up)
			{
				if (resourceInstallDialogState == ResourceInstallDialogState::BrowsingSaves)
					return focusManager.focusNode("install-next") || focusManager.focusNode("save-import");
				return focusManager.focusNode("install-next");
			}
			return false;
		});
	focusManager.addNode(
		"install-back",
		resourceInstallBackButton,
		{ "resource-install-actions", 2, 0 },
		[this]() { dismissResourceInstallDialog(); },
		[this]() { dismissResourceInstallDialog(); },
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Left)
			{
				return focusManager.focusNode("install-secondary");
			}
			if (direction == UIFocusDirection::Up)
			{
				return focusManager.focusNode("install-next") || focusManager.focusNode("install-previous");
			}
			return false;
		});
	focusManager.addNode(
		"install-previous",
		resourceInstallPreviousPageButton,
		{ "resource-install-pages", 0, 0 },
		[this]() { moveResourceInstallConfirmationPage(-1); },
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Up && resourceInstallDialogState == ResourceInstallDialogState::BrowsingSaves)
				return focusManager.focusNode("save-export");
			if (direction == UIFocusDirection::Right)
			{
				return focusManager.focusNode("install-next");
			}
			if (direction == UIFocusDirection::Down)
			{
				return focusManager.focusNode("install-primary");
			}
			return false;
		});
	focusManager.addNode(
		"install-next",
		resourceInstallNextPageButton,
		{ "resource-install-pages", 1, 0 },
		[this]() { moveResourceInstallConfirmationPage(1); },
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Up && resourceInstallDialogState == ResourceInstallDialogState::BrowsingSaves)
				return focusManager.focusNode("save-import");
			if (direction == UIFocusDirection::Left)
			{
				return focusManager.focusNode("install-previous");
			}
			if (direction == UIFocusDirection::Down)
			{
				return focusManager.focusNode("install-secondary");
			}
			return false;
		});
	if (enableExternalButton != nullptr)
	{
		focusManager.addNode(
			"enable-external",
			enableExternalButton,
			{ "resource-actions", 1, 0 },
			[this]()
			{
				if (externalResourceToggleAvailable())
				{
					showExternalResourceDialog(true);
				}
				else
				{
					showResourcePackageImportMenu();
				}
			},
			UIFocusManager::ActionHandler(),
			[this](UIFocusDirection direction)
			{
				if (direction == UIFocusDirection::Up)
				{
					return focusManager.focusNode("resource-list");
				}
				if (direction == UIFocusDirection::Down)
				{
					return focusManager.focusNode("external-link-0");
				}
				if (direction == UIFocusDirection::Right)
				{
					return focusManager.focusNode("check-updates");
				}
				return false;
			});
	}
	std::vector<UIFocusNodeBinding> externalLinkBindings;
	externalLinkBindings.reserve(externalLinkButtons.size());
	for (int linkIndex = 0;
		linkIndex < static_cast<int>(externalLinkButtons.size());
		linkIndex++)
	{
		externalLinkBindings.push_back(
		{
			"external-link-" + std::to_string(linkIndex),
			externalLinkButtons[linkIndex],
			[this, linkIndex]() { openExternalLink(linkIndex); },
			UIFocusManager::ActionHandler(),
			UIFocusManager::ActionHandler(),
			[this](UIFocusDirection direction)
			{
				if (direction == UIFocusDirection::Up)
				{
					// 移动端竖直顺序：resource-list → footer action → external-links。
					// 桌面端：resource-list → external-links（无中间节点）。
					if (enableExternalButton != nullptr)
					{
						return focusManager.focusNode("enable-external");
					}
					return focusManager.focusNode("resource-list");
				}
				return false;
			}
		});
	}
	focusManager.addLinearGroup(
		"external-links",
		UIFocusLinearAxis::Horizontal,
		externalLinkBindings,
		false);
	focusManager.setDefaultFocus("resource-list");
	focusManager.setCancelHandler([this]() { stop(erExit); });
	focusManager.setPagePreviousHandler([this]()
	{
		moveSelection(resourceList != nullptr ? -resourceList->getVisibleItemCount() : -1);
	});
	focusManager.setPageNextHandler([this]()
	{
		moveSelection(resourceList != nullptr ? resourceList->getVisibleItemCount() : 1);
	});
	focusManager.setPanelPreviousHandler([this]()
	{
		moveSelection(resourceList != nullptr ? -resourceList->getVisibleItemCount() : -1);
	});
	focusManager.setPanelNextHandler([this]()
	{
		moveSelection(resourceList != nullptr ? resourceList->getVisibleItemCount() : 1);
	});
	semanticFocusVisible = focusManager.focusDefault();
	keyboardSemanticFocus = false;
	if (engine == nullptr || !engine->inputActions().hasActiveGamepad())
	{
		hideSemanticFocus();
	}
	else
	{
		updateFocusPresentation();
	}
}

bool ResourceSelectScene::navigateResourceSelection(UIFocusDirection direction)
{
	if (resourceList == nullptr || resourceEntries.empty())
	{
		return false;
	}

	const int selectedIndex = resourceList->getSelectedIndex();
	if (direction == UIFocusDirection::Up)
	{
		if (selectedIndex > 0)
		{
			moveSelection(-1);
			return true;
		}
		return programActionButton != nullptr &&
				programActionButton->visible &&
				programActionButton->activated
			? focusManager.focusNode("program-action")
			: focusManager.focusNode("check-updates");
	}
	if (direction == UIFocusDirection::Down)
	{
		if (selectedIndex + 1 < static_cast<int>(resourceEntries.size()))
		{
			moveSelection(1);
			return true;
		}
		if (enableExternalButton != nullptr)
		{
			return focusManager.focusNode("enable-external");
		}
		if (!externalLinkButtons.empty())
		{
			return focusManager.focusNode("external-link-0");
		}
		// 列表末尾无可达的下方控件时，保持末张卡片焦点；退出按钮仍可在
		// 首张卡片上方/列表右侧触达。
		return true;
	}
	if (direction == UIFocusDirection::Left)
	{
		return focusManager.focusNode("cheat-help");
	}
	if (direction == UIFocusDirection::Right)
	{
		if (onlineActionButton != nullptr &&
			onlineActionButton->visible && onlineActionButton->activated)
		{
			return focusManager.focusNode("online-action");
		}
		if (resourceRemoveButton != nullptr &&
			resourceRemoveButton->visible && resourceRemoveButton->activated)
		{
			return focusManager.focusNode("resource-remove");
		}
		if (saveManagementButton != nullptr &&
			saveManagementButton->visible && saveManagementButton->activated)
		{
			return focusManager.focusNode("save-management");
		}
		return focusManager.focusNode("check-updates");
	}
	return false;
}

void ResourceSelectScene::showCheatHelp(bool keepSemanticFocus)
{
	if (cheatHelpVisible || cheatHelpCloseButton == nullptr)
	{
		return;
	}
	const bool wasKeyboardSemanticFocus = keyboardSemanticFocus;
	cancelPointerInteraction();
	cheatHelpVisible = true;
	setMainControlsAvailable(false);
	cheatHelpCloseButton->visible = true;
	cheatHelpCloseButton->activated = true;
	cheatHelpCloseButton->rect = getCheatHelpCloseButtonRect();
	semanticFocusVisible = focusManager.focusNode("cheat-help-close");
	keyboardSemanticFocus = keepSemanticFocus
		? wasKeyboardSemanticFocus : false;
	if (!keepSemanticFocus)
	{
		hideSemanticFocus();
	}
	else
	{
		updateFocusPresentation();
	}
}

void ResourceSelectScene::hideCheatHelp(bool keepSemanticFocus)
{
	if (!cheatHelpVisible)
	{
		return;
	}
	const bool wasKeyboardSemanticFocus = keyboardSemanticFocus;
	cancelPointerInteraction();
	cheatHelpVisible = false;
	cheatHelpCloseButton->visible = false;
	cheatHelpCloseButton->activated = false;
	setMainControlsAvailable(true);
	semanticFocusVisible = focusManager.focusNode("cheat-help");
	keyboardSemanticFocus = keepSemanticFocus
		? wasKeyboardSemanticFocus : false;
	if (!keepSemanticFocus)
	{
		hideSemanticFocus();
	}
	else
	{
		updateFocusPresentation();
	}
}

bool ResourceSelectScene::canExitFromMainList() const
{
	return Element::isCurrentRunOwner(this) && exitButton && exitButton->visible && exitButton->activated;
}

void ResourceSelectScene::setMainControlsAvailable(bool available)
{
	if (!available)
	{
		inlineDescriptionArea = {};
		descriptionTouchId = TOUCH_UNTOUCHEDID;
		updateDescriptionScrollbar({}, 0, 1);
	}
	if (descriptionFocusArea != nullptr)
	{
		descriptionFocusArea->visible = available;
	}
	if (resourceList != nullptr)
	{
		resourceList->visible = available;
		resourceList->activated = available;
	}
	if (exitButton != nullptr)
	{
		exitButton->visible = available;
		exitButton->activated = available;
	}
	if (cheatHelpButton != nullptr)
	{
		cheatHelpButton->visible = available;
		cheatHelpButton->activated = available;
	}
	if (checkUpdatesButton != nullptr)
	{
		checkUpdatesButton->visible = available;
		if (available)
		{
			refreshCheckUpdatesButton();
		}
		else
		{
			checkUpdatesButton->activated = false;
			checkUpdatesButton->cancelPointerInteraction();
		}
	}
	if (displaySettingsButton != nullptr)
	{
		displaySettingsButton->visible = available;
		displaySettingsButton->activated = available;
		if (!available)
		{
			displaySettingsButton->cancelPointerInteraction();
		}
	}
	if (programActionButton != nullptr)
	{
		if (available)
		{
			refreshProgramActionButton();
		}
		else
		{
			programActionButton->visible = false;
			programActionButton->activated = false;
			programActionButton->cancelPointerInteraction();
		}
	}
	if (onlineActionButton != nullptr)
	{
		if (available)
		{
			refreshOnlineActionButton();
		}
		else
		{
			onlineActionButton->visible = false;
			onlineActionButton->activated = false;
			onlineActionButton->cancelPointerInteraction();
		}
	}
	if (resourceRemoveButton != nullptr)
	{
		if (available)
		{
			refreshResourceManagementButtons();
		}
		else
		{
			resourceRemoveButton->visible = false;
			resourceRemoveButton->activated = false;
			resourceRemoveButton->cancelPointerInteraction();
		}
	}
	if (saveManagementButton != nullptr)
	{
		if (available)
		{
			refreshResourceManagementButtons();
		}
		else
		{
			saveManagementButton->visible = false;
			saveManagementButton->activated = false;
			saveManagementButton->cancelPointerInteraction();
		}
	}
	if (enableExternalButton != nullptr)
	{
		enableExternalButton->visible = available;
		enableExternalButton->activated = available;
	}
	for (const auto& button : externalLinkButtons)
	{
		if (button != nullptr)
		{
			button->visible = available;
			button->activated = available;
			if (!button->visible)
			{
				button->cancelPointerInteraction();
			}
		}
	}
}

void ResourceSelectScene::moveSelection(int offset)
{
	if (resourceList == nullptr || resourceEntries.empty() || offset == 0)
	{
		return;
	}
	const int packCount = static_cast<int>(resourceEntries.size());
	int selectedIndex = resourceList->getSelectedIndex();
	selectedIndex = (selectedIndex + offset) % packCount;
	if (selectedIndex < 0)
	{
		selectedIndex += packCount;
	}
	resourceList->setSelectedIndex(selectedIndex);
	resourceList->ensureSelectedVisible();
}

void ResourceSelectScene::confirmSelection()
{
	if (resourceList == nullptr || resourceEntries.empty())
	{
		// 空列表或无资源包时不做任何动作；退出只能通过退出按钮/窗口关闭。
		return;
	}
	const int selectedIndex = resourceList->getSelectedIndex();
	if (selectedIndex < 0 ||
		selectedIndex >= static_cast<int>(resourceEntries.size()))
	{
		return;
	}
	const ResourceSelectionEntry& entry = resourceEntries[selectedIndex];
	if (entry.configurationError)
	{
		catalogStatusText = u8"资源配置错误，不能进入：" + entry.title;
		return;
	}
	if (entry.requiresNewerEngine ||
		(entry.isOnlineOnly() && entry.onlineRequiresNewerEngine))
	{
		catalogStatusText = u8"当前引擎版本过低，不能进入：" + entry.title;
		return;
	}
	if (entry.isOnlineOnly())
	{
		beginResourceDownloadConfirmation();
		return;
	}
	if (entry.onlineAvailable && !entry.onlineRequiresNewerEngine &&
		!entry.localVersionNewerThanOnline &&
		beginResourceDownloadConfirmation(true))
	{
		return;
	}
	enterSelectedResource(selectedIndex);
}

void ResourceSelectScene::enterSelectedResource(int selectedIndex)
{
	if (selectedIndex < 0 ||
		selectedIndex >= static_cast<int>(resourceEntries.size()))
	{
		return;
	}
	const ResourceSelectionEntry& entry = resourceEntries[selectedIndex];
	if (entry.configurationError || entry.requiresNewerEngine ||
		entry.localPackIndex < 0)
	{
		return;
	}
	if (!ResourceManager::instance().setActiveResourcePack(
			entry.localPackIndex))
	{
		GameLog::write(
			"ResourceSelectScene: failed to install routing"
			" for local index %d (entry=%d)\n",
			entry.localPackIndex,
			selectedIndex);
		return;
	}
	ResourceManager::instance().rememberResourcePackSelection(
		entry.localPackIndex);
	GameLog::write(
		"ResourceSelectScene: user selected local index %d (entry=%d)\n",
		entry.localPackIndex,
		selectedIndex);
	logicRunning = false;
}

void ResourceSelectScene::hideSemanticFocus()
{
	if (semanticFocusVisible)
	{
		focusManager.suspendFocus();
	}
	semanticFocusVisible = false;
	keyboardSemanticFocus = false;
	updateFocusPresentation();
}

void ResourceSelectScene::showExternalResourceDialog(bool keepSemanticFocus)
{
	if (externalResourceDialogVisible || enableExternalButton == nullptr ||
		externalResourceConfirmButton == nullptr ||
		externalResourceCancelButton == nullptr)
	{
		return;
	}
	const bool wasKeyboardSemanticFocus = keyboardSemanticFocus;
	cancelPointerInteraction();
	externalResourceDialogVisible = true;
	setMainControlsAvailable(false);
	externalResourceConfirmButton->setUTF8Str(
		externalResourcePresentationState ==
				ExternalResourcePresentationState::Enabled
			? u8"确认关闭" : u8"确认开启");
	externalResourceConfirmButton->visible = true;
	externalResourceConfirmButton->activated = true;
	externalResourceCancelButton->visible = true;
	externalResourceCancelButton->activated = true;
	semanticFocusVisible = focusManager.focusNode("external-resource-cancel");
	keyboardSemanticFocus = keepSemanticFocus && wasKeyboardSemanticFocus;
	updateFocusPresentation();
}

void ResourceSelectScene::hideExternalResourceDialog(bool keepSemanticFocus)
{
	if (!externalResourceDialogVisible)
	{
		return;
	}
	const bool wasKeyboardSemanticFocus = keyboardSemanticFocus;
	externalResourceDialogVisible = false;
	externalResourceConfirmButton->visible = false;
	externalResourceConfirmButton->activated = false;
	externalResourceConfirmButton->cancelPointerInteraction();
	externalResourceCancelButton->visible = false;
	externalResourceCancelButton->activated = false;
	externalResourceCancelButton->cancelPointerInteraction();
	setMainControlsAvailable(true);
	semanticFocusVisible = focusManager.focusNode("enable-external");
	keyboardSemanticFocus = keepSemanticFocus && wasKeyboardSemanticFocus;
	updateFocusPresentation();
}

void ResourceSelectScene::confirmExternalResourceDialog()
{
	if (!externalResourceDialogVisible)
	{
		return;
	}
	hideExternalResourceDialog(true);
	toggleExternalResources();
}

void ResourceSelectScene::showDisplaySettings(bool keepSemanticFocus)
{
	if (displaySettingsVisible || displaySettingsButton == nullptr ||
		engine == nullptr)
	{
		return;
	}
	const bool wasKeyboardSemanticFocus = keyboardSemanticFocus;
#if !defined(__MOBILE__)
	desktopDisplays = engine->getDesktopDisplays();
#endif
	fontChoices = ResourceFonts::loadChoices();
	pendingFontId = Config::fontId;
	pendingAutomaticUpdateCheckEnabled = Config::automaticUpdateCheckEnabled;
#if defined(__ANDROID__)
	pendingCloseAndroidProcessOnExit = Config::closeAndroidProcessOnExit;
#endif
	if (std::none_of(fontChoices.begin(), fontChoices.end(), [this](const ResourceFonts::FontChoice& choice)
		{
			return choice.id == pendingFontId;
		}))
	{
		pendingFontId = ResourceFonts::DefaultFontId;
	}
	cancelPointerInteraction();
	pendingDisplaySettings = engine->getDesktopDisplaySettings();
	if (pendingDisplaySettings.fullScreenSolutionMode ==
		FullScreenSolutionMode::original)
	{
		pendingDisplaySettings.fullScreenSolutionMode =
			FullScreenSolutionMode::adjust;
	}
	displaySettingsStatusText.clear();
	displaySettingsVisible = true;
	setMainControlsAvailable(false);
	refreshDisplaySettingsOptions();
	setDisplaySettingsControlsVisible(true);
	semanticFocusVisible = focusManager.focusNode(
		firstDisplaySettingsRow() == FontSettingsRow ? "display-settings-next-4" : desktopDisplays.size() > 1
			? "display-settings-next-0"
			: "display-settings-next-1");
	if (!semanticFocusVisible)
	{
		semanticFocusVisible = focusManager.focusNode(
			"display-settings-next-" + std::to_string(AutomaticUpdateCheckSettingsRow));
	}
	keyboardSemanticFocus = keepSemanticFocus && wasKeyboardSemanticFocus;
	if (!keepSemanticFocus)
	{
		hideSemanticFocus();
	}
	else
	{
		updateFocusPresentation();
	}
	updateLayout(rect.w, rect.h);
}

void ResourceSelectScene::hideDisplaySettings(bool keepSemanticFocus)
{
	if (!displaySettingsVisible)
	{
		return;
	}
	const bool wasKeyboardSemanticFocus = keyboardSemanticFocus;
	displaySettingsVisible = false;
	setDisplaySettingsControlsVisible(false);
	setMainControlsAvailable(true);
	semanticFocusVisible = focusManager.focusNode("display-settings");
	keyboardSemanticFocus = keepSemanticFocus && wasKeyboardSemanticFocus;
	if (!keepSemanticFocus)
	{
		hideSemanticFocus();
	}
	else
	{
		updateFocusPresentation();
	}
	updateLayout(rect.w, rect.h);
}

void ResourceSelectScene::refreshDisplaySettingsOptions()
{
	if (desktopDisplays.empty())
	{
		return;
	}
	auto displayIterator = std::find_if(
		desktopDisplays.begin(), desktopDisplays.end(),
		[this](const DesktopDisplayInfo& info)
		{
			return info.index == pendingDisplaySettings.displayIndex;
		});
	if (displayIterator == desktopDisplays.end())
	{
		pendingDisplaySettings.displayIndex = desktopDisplays.front().index;
	}
	rebuildDisplayResolutionOptions();
	setDisplaySettingsControlsVisible(displaySettingsVisible);
}

void ResourceSelectScene::rebuildDisplayResolutionOptions()
{
	displayResolutionOptions.clear();
	if (desktopDisplays.empty())
	{
		return;
	}
	const auto displayIterator = std::find_if(
		desktopDisplays.begin(), desktopDisplays.end(),
		[this](const DesktopDisplayInfo& info)
		{
			return info.index == pendingDisplaySettings.displayIndex;
		});
	const DesktopDisplayInfo& display = displayIterator != desktopDisplays.end()
		? *displayIterator : desktopDisplays.front();

	// Keep reported display modes even when the taskbar reduces the work area.
	displayResolutionOptions = display.fullscreenResolutions;
	if (pendingDisplaySettings.fullScreenMode ==
		FullScreenMode::fullScreen)
	{
		if (displayResolutionOptions.empty())
		{
			pendingDisplaySettings.fullScreenMode =
				FullScreenMode::windowFullScreen;
			rebuildDisplayResolutionOptions();
			return;
		}
	}
	else
	{
		const bool windowed = pendingDisplaySettings.fullScreenMode ==
			FullScreenMode::window;
		const int maximumWidth = windowed && display.usableWidth > 0
			? display.usableWidth : display.desktopWidth;
		const int maximumHeight = windowed && display.usableHeight > 0
			? display.usableHeight : display.desktopHeight;
		for (const DesktopDisplayResolution& preset : WindowResolutionPresets)
		{
			if ((maximumWidth <= 0 || preset.width <= maximumWidth) &&
				(maximumHeight <= 0 || preset.height <= maximumHeight))
			{
				displayResolutionOptions.push_back(preset);
			}
		}
		displayResolutionOptions.push_back(
			{
				LogicalResolutionPolicy::constrainWidth(
					pendingDisplaySettings.width),
				LogicalResolutionPolicy::constrainHeight(
					pendingDisplaySettings.height)
			});
	}

	std::sort(displayResolutionOptions.begin(),
		displayResolutionOptions.end(),
		[](const DesktopDisplayResolution& left,
			const DesktopDisplayResolution& right)
		{
			return left.width != right.width
				? left.width < right.width : left.height < right.height;
		});
	displayResolutionOptions.erase(
		std::unique(displayResolutionOptions.begin(),
			displayResolutionOptions.end()),
		displayResolutionOptions.end());
	if (displayResolutionOptions.empty())
	{
		return;
	}

	const auto exact = std::find(
		displayResolutionOptions.begin(), displayResolutionOptions.end(),
		DesktopDisplayResolution
		{
			pendingDisplaySettings.width,
			pendingDisplaySettings.height
		});
	if (exact == displayResolutionOptions.end())
	{
		const auto closest = std::min_element(
			displayResolutionOptions.begin(), displayResolutionOptions.end(),
			[this](const DesktopDisplayResolution& left,
				const DesktopDisplayResolution& right)
			{
				const long long leftDistance =
					std::llabs(static_cast<long long>(left.width) -
						pendingDisplaySettings.width) +
					std::llabs(static_cast<long long>(left.height) -
						pendingDisplaySettings.height);
				const long long rightDistance =
					std::llabs(static_cast<long long>(right.width) -
						pendingDisplaySettings.width) +
					std::llabs(static_cast<long long>(right.height) -
						pendingDisplaySettings.height);
				return leftDistance < rightDistance;
			});
		pendingDisplaySettings.width = closest->width;
		pendingDisplaySettings.height = closest->height;
	}
}

void ResourceSelectScene::cycleDisplaySetting(int row, int offset)
{
	if (!displaySettingsVisible || offset == 0)
	{
		return;
	}
	if (row == AutomaticUpdateCheckSettingsRow)
	{
		pendingAutomaticUpdateCheckEnabled = !pendingAutomaticUpdateCheckEnabled;
		displaySettingsStatusText.clear();
		return;
	}
#if defined(__ANDROID__)
	if (row == AndroidExitSettingsRow)
	{
		pendingCloseAndroidProcessOnExit = !pendingCloseAndroidProcessOnExit;
		displaySettingsStatusText.clear();
		return;
	}
#endif
	if (row == FontSettingsRow)
	{
		if (fontChoices.empty())
		{
			return;
		}
		auto found = std::find_if(fontChoices.begin(), fontChoices.end(), [this](const ResourceFonts::FontChoice& choice)
			{
				return choice.id == pendingFontId;
			});
		int index = found == fontChoices.end() ? 0 : static_cast<int>(found - fontChoices.begin());
		const int count = static_cast<int>(fontChoices.size());
		index = ((index + offset) % count + count) % count;
		pendingFontId = fontChoices[index].id;
		displaySettingsStatusText.clear();
		return;
	}
	if (desktopDisplays.empty())
	{
		return;
	}
	if (row == 0)
	{
		auto iterator = std::find_if(
			desktopDisplays.begin(), desktopDisplays.end(),
			[this](const DesktopDisplayInfo& info)
			{
				return info.index == pendingDisplaySettings.displayIndex;
			});
		int position = iterator == desktopDisplays.end()
			? 0 : static_cast<int>(iterator - desktopDisplays.begin());
		position = (position + offset) % static_cast<int>(desktopDisplays.size());
		if (position < 0)
		{
			position += static_cast<int>(desktopDisplays.size());
		}
		pendingDisplaySettings.displayIndex = desktopDisplays[position].index;
		rebuildDisplayResolutionOptions();
	}
	else if (row == 1)
	{
		int mode = static_cast<int>(pendingDisplaySettings.fullScreenMode);
		for (int attempt = 0; attempt < 3; attempt++)
		{
			mode = (mode + offset) % 3;
			if (mode < 0)
			{
				mode += 3;
			}
			if (mode != static_cast<int>(FullScreenMode::fullScreen))
			{
				break;
			}
			const auto displayIterator = std::find_if(
				desktopDisplays.begin(), desktopDisplays.end(),
				[this](const DesktopDisplayInfo& info)
				{
					return info.index == pendingDisplaySettings.displayIndex;
				});
			if (displayIterator != desktopDisplays.end() &&
				!displayIterator->fullscreenResolutions.empty())
			{
				break;
			}
		}
		pendingDisplaySettings.fullScreenMode =
			static_cast<FullScreenMode>(mode);
		if (pendingDisplaySettings.fullScreenMode != FullScreenMode::window &&
			pendingDisplaySettings.fullScreenSolutionMode ==
				FullScreenSolutionMode::original)
		{
			pendingDisplaySettings.fullScreenSolutionMode =
				FullScreenSolutionMode::adjust;
		}
		rebuildDisplayResolutionOptions();
	}
	else if (row == 2 && !displayResolutionOptions.empty())
	{
		const DesktopDisplayResolution current =
		{
			pendingDisplaySettings.width,
			pendingDisplaySettings.height
		};
		auto iterator = std::find(
			displayResolutionOptions.begin(), displayResolutionOptions.end(),
			current);
		int position = iterator == displayResolutionOptions.end()
			? 0 : static_cast<int>(iterator - displayResolutionOptions.begin());
		position = (position + offset) %
			static_cast<int>(displayResolutionOptions.size());
		if (position < 0)
		{
			position += static_cast<int>(displayResolutionOptions.size());
		}
		pendingDisplaySettings.width =
			displayResolutionOptions[position].width;
		pendingDisplaySettings.height =
			displayResolutionOptions[position].height;
	}
	else if (row == 3)
	{
		pendingDisplaySettings.fullScreenSolutionMode =
			pendingDisplaySettings.fullScreenSolutionMode ==
				FullScreenSolutionMode::forceToUseSetting
			? FullScreenSolutionMode::adjust
			: FullScreenSolutionMode::forceToUseSetting;
	}
	displaySettingsStatusText.clear();
	setDisplaySettingsControlsVisible(true);
}

void ResourceSelectScene::applyPendingDisplaySettings()
{
	if (!displaySettingsVisible || engine == nullptr)
	{
		return;
	}
	if (pendingFontId != ResourceFonts::DefaultFontId)
	{
		std::unique_ptr<char[]> data;
		int length = 0;
		if (!ResourceFonts::readChoice(pendingFontId, data, length))
		{
			displaySettingsStatusText = u8"字体不可用，请更新公共资源或选择默认字体";
			return;
		}
	}
#if !defined(__MOBILE__)
	if (!desktopDisplays.empty() && !engine->applyDesktopDisplaySettings(pendingDisplaySettings))
	{
		displaySettingsStatusText = u8"应用失败，已恢复原来的显示设置";
		return;
	}
	if (!desktopDisplays.empty())
	{
		pendingDisplaySettings = engine->getDesktopDisplaySettings();
		Config::setDesktopDisplaySettings(pendingDisplaySettings);
	}
#endif
	const bool fontChanged = Config::fontId != pendingFontId;
	Config::fontId = pendingFontId;
	Config::automaticUpdateCheckEnabled = pendingAutomaticUpdateCheckEnabled;
#if defined(__ANDROID__)
	Config::closeAndroidProcessOnExit = pendingCloseAndroidProcessOnExit;
#endif
	const bool settingsSaved = Config::save();
#if !defined(__MOBILE__)
	desktopDisplays = engine->getDesktopDisplays();
	refreshDisplaySettingsOptions();
#endif
	if (!settingsSaved)
	{
		displaySettingsStatusText = u8"设置保存失败，请重试";
		return;
	}
	displaySettingsStatusText = fontChanged
		? u8"已保存，字体在进入游戏后生效" : u8"设置已应用并保存";
}

void ResourceSelectScene::resetPendingDisplaySettings()
{
	if (!displaySettingsVisible)
	{
		return;
	}
	pendingFontId = ResourceFonts::DefaultFontId;
	pendingAutomaticUpdateCheckEnabled = true;
#if defined(__ANDROID__)
	pendingCloseAndroidProcessOnExit = false;
#endif
	if (!desktopDisplays.empty())
	{
		pendingDisplaySettings = {};
		pendingDisplaySettings.displayIndex = desktopDisplays.front().index;
		pendingDisplaySettings.width = DEFAULT_WINDOW_WIDTH;
		pendingDisplaySettings.height = DEFAULT_WINDOW_HEIGHT;
		pendingDisplaySettings.fullScreenMode = FullScreenMode::window;
		pendingDisplaySettings.fullScreenSolutionMode = FullScreenSolutionMode::adjust;
		rebuildDisplayResolutionOptions();
	}
	displaySettingsStatusText = u8"已恢复默认选项，点击“应用”后生效";
	setDisplaySettingsControlsVisible(true);
}

void ResourceSelectScene::clearDownloadCache()
{
	if (!displaySettingsVisible)
	{
		return;
	}
	if (resourceInstallRunner != nullptr ||
		resourceInstallDialogState != ResourceInstallDialogState::Hidden)
	{
		displaySettingsStatusText = u8"请先结束下载或安装，再清理缓存";
		return;
	}
	bool cleared = true;
	try
	{
		const auto root = std::filesystem::u8path(
			ResourceManager::instance().getWritableResourceCollectionRoot());
		const auto updateDirectory = OnlineUpdate::resourceUpdateDirectoryPath(root);
		std::error_code error;
		const bool exists = std::filesystem::exists(updateDirectory, error);
		if (root.empty() || !isPlainDirectory(root) || error ||
			(exists && !isPlainDirectory(updateDirectory)))
		{
			cleared = false;
		}
		else if (exists)
		{
			cleared = removePlainOwnedDirectoryIfPresent(updateDirectory / "downloads");
			const auto workspace = OnlineUpdate::resourceUpdateWorkspacePath(root);
			bool pendingTransaction = false;
			for (const char* marker : { "install.ini", "install.ini.tmp", "previous" })
			{
				if (std::filesystem::exists(workspace / marker, error) || error)
				{
					pendingTransaction = true;
					break;
				}
			}
			if (pendingTransaction)
			{
				cleared = false;
			}
			else
			{
				cleared = removePlainOwnedDirectoryIfPresent(workspace) && cleared;
			}
			if (std::filesystem::is_empty(updateDirectory, error) && !error)
			{
				std::filesystem::remove(updateDirectory, error);
			}
			cleared = !error && cleared;
		}
	}
	catch (const std::exception&)
	{
		cleared = false;
	}
	cleared = cleanupProgramUpdateCache() && cleared;
	displaySettingsStatusText = cleared
		? u8"缓存已清理"
		: u8"部分缓存清理失败，请结束更新后重试";
}

void ResourceSelectScene::setDisplaySettingsControlsVisible(bool visible)
{
	for (int row = 0; row < DisplaySettingsRowCount; row++)
	{
		const bool rowVisible = visible && row >= firstDisplaySettingsRow();
		const bool rowAvailable = rowVisible &&
			(row != 0 || desktopDisplays.size() > 1) &&
			(row != 2 || displayResolutionOptions.size() > 1) &&
			(row != FontSettingsRow || fontChoices.size() > 1);
		if (displaySettingsPreviousButtons[row] != nullptr)
		{
			displaySettingsPreviousButtons[row]->visible = rowVisible;
			displaySettingsPreviousButtons[row]->activated = rowAvailable;
			if (!rowAvailable)
			{
				displaySettingsPreviousButtons[row]->cancelPointerInteraction();
			}
		}
		if (displaySettingsNextButtons[row] != nullptr)
		{
			displaySettingsNextButtons[row]->visible = rowVisible;
			displaySettingsNextButtons[row]->activated = rowAvailable;
			if (!rowAvailable)
			{
				displaySettingsNextButtons[row]->cancelPointerInteraction();
			}
		}
	}
	for (const auto& button :
		{ displaySettingsApplyButton, displaySettingsDefaultButton, displaySettingsClearCacheButton,
			displaySettingsBackButton })
	{
		if (button != nullptr)
		{
			button->visible = visible;
			button->activated = visible;
			if (!visible)
			{
				button->cancelPointerInteraction();
			}
		}
	}
}

bool ResourceSelectScene::restoreSemanticFocus()
{
	if (semanticFocusVisible)
	{
		return true;
	}
	semanticFocusVisible = focusManager.restoreFocus();
	updateFocusPresentation();
	return semanticFocusVisible;
}

void ResourceSelectScene::updateFocusPresentation()
{
	if (resourceList != nullptr)
	{
		// The selected resource candidate is persistent scene state, not an
		// input-focus decoration. Pointer takeover may suspend keyboard or
		// gamepad focus, but it must not hide the selected card frame.
		resourceList->setSelectionIndicatorVisible(true);
	}
}

void ResourceSelectScene::synchronizeSemanticFocusWithInput()
{
	if (semanticFocusVisible && !keyboardSemanticFocus
		&& (engine == nullptr || !engine->inputActions().hasActiveGamepad()))
	{
		hideSemanticFocus();
	}
}

void ResourceSelectScene::updateLayout(int width, int height)
{
	const int horizontalMargin = width <= 720
		? 24
		: std::min(80, 24 + (width - 720) / 2);
	panelWidth = clampInt(width - horizontalMargin * 2, 360, 780);
	if (panelWidth > width - 24)
	{
		panelWidth = std::max(320, width - 24);
	}

	panelPadding = width < 560 ? 20 : 32;
	contentWidth = panelWidth - panelPadding * 2;
	if (contentWidth < 280)
	{
		contentWidth = 280;
	}
	panelX = (width - panelWidth) / 2;
	if (displaySettingsVisible)
	{
		const int availableHeight = getDialogAvailableHeight();
		const int rowCount = DisplaySettingsRowCount - firstDisplaySettingsRow();
		const int desiredHeight = DisplaySettingsFirstRowTopOffset +
			rowCount * DisplaySettingsRowHeight + DisplaySettingsFooterSpacing +
			DisplaySettingsActionButtonHeight + DisplaySettingsBottomPadding;
		panelHeight = std::min(desiredHeight, std::max(1, availableHeight - DisplaySettingsFrameWidth * 2));
		panelY = std::max(DisplaySettingsFrameWidth, (availableHeight - panelHeight) / 2);
		updateDisplaySettingsControlLayout();
		return;
	}

	const std::size_t visibleResourceCount = resourceEntries.empty()
		? ResourceManager::instance().getDiscoveredPacks().size()
		: resourceEntries.size();
	const int packCount = std::max(
		1, static_cast<int>(visibleResourceCount));
	compactVerticalLayout = height < 520;
	// Short desktop windows need the same contained cards and footer as mobile.
	compactMobileLayout = compactVerticalLayout;
	const int resourcePackItemHeight = compactMobileLayout
		? CompactMobileResourcePackItemHeight : ResourcePackItemHeight;
	const int desiredListHeight = packCount * resourcePackItemHeight;
	wideDetailLayout = panelWidth >= 620 && contentWidth >= 556;
	const int listColumnWidth = clampInt(contentWidth * 45 / 100, 260, 330);
	const int detailPadding = wideDetailLayout ? 12 : 8;
	const int verticalPadding = compactVerticalLayout ? 4 : detailPadding;
	minimumListHeight = compactMobileLayout
		? CompactMobileResourcePackItemHeight
		: compactVerticalLayout ? 64 : MinimumListHeight;
	narrowDetailHeight = compactVerticalLayout ? 64 : NarrowDetailHeight;
	detailGap = compactVerticalLayout ? 8 : DetailGap;
	if (compactMobileLayout && !wideDetailLayout && height < 400)
	{
		narrowDetailHeight = 48;
		detailGap = 5;
	}
	const int detailWidth = wideDetailLayout
		? contentWidth - listColumnWidth - detailGap : contentWidth;
	const int titleHeight = layoutDetailTitle(detailWidth - 2 * detailPadding);
	const int titleSpace = titleHeight > 0 ? titleHeight + 4 : 0;
	narrowDetailHeight = std::max(narrowDetailHeight,
		verticalPadding * 2 + titleSpace + ActionButtonHeight);
	const int desiredContentHeight = wideDetailLayout
		? std::max(desiredListHeight, 220)
		: desiredListHeight + narrowDetailHeight + detailGap;
	const int minimumContentHeight = wideDetailLayout
		? minimumListHeight
		: minimumListHeight + narrowDetailHeight + detailGap;
	const int reservedFooterHeight = compactMobileLayout
		? CompactMobilePanelListTopOffset +
			(mobileResourceFooterActionAvailable()
				? CompactMobileExternalFooterHeight
				: CompactMobileCreditsFooterHeight)
		: footerReservedHeight() -
			(compactVerticalLayout && mobileResourceFooterActionAvailable()
				? 12
				: 0);
	const int desiredPanelHeight =
		desiredContentHeight + reservedFooterHeight;
	// Keep the panel frame visible in short landscape windows.
	const int verticalMargin = height < 520 ? 3 : 48;
	const int maximumPanelHeight = std::max(1, height - verticalMargin * 2);
	const int minimumPanelHeight = std::min(
		minimumContentHeight + reservedFooterHeight,
		maximumPanelHeight);
	panelHeight = std::clamp(desiredPanelHeight, minimumPanelHeight, maximumPanelHeight);
	const int availableContentHeight =
		std::max(1, panelHeight - reservedFooterHeight);
	listHeight = wideDetailLayout
		? availableContentHeight
		: std::max(1,
			availableContentHeight - narrowDetailHeight - detailGap);

	panelY = std::max(verticalMargin, (height - panelHeight) / 2);
	startX = panelX + panelPadding;
	startY = panelY + (compactMobileLayout
		? CompactMobilePanelListTopOffset : PanelListTopOffset);
	if (wideDetailLayout)
	{
		resourceListArea =
			{ startX, startY, listColumnWidth, listHeight };
		detailArea =
		{
			startX + listColumnWidth + detailGap,
			startY,
			std::max(1, contentWidth - listColumnWidth - detailGap),
			listHeight
		};
	}
	else
	{
		detailArea =
			{ startX, startY, contentWidth, narrowDetailHeight };
		resourceListArea =
		{
			startX,
			startY + narrowDetailHeight + detailGap,
			contentWidth,
			listHeight
		};
	}

	detailTitleArea =
	{
		detailArea.x + detailPadding, detailArea.y + verticalPadding,
		detailArea.w - 2 * detailPadding, titleHeight
	};
	detailBodyArea =
	{
		detailTitleArea.x, detailTitleArea.y + titleSpace, detailTitleArea.w,
		std::max(1, detailArea.h - 2 * verticalPadding - titleSpace)
	};
	const int maximumCoverSize = wideDetailLayout ? 132 : 80;
	int coverWidth = detailBodyArea.w / 3;
	if (resourceRemoveButton != nullptr && resourceRemoveButton->visible)
	{
		coverWidth = std::min(coverWidth,
			getResourceRemoveButtonRect().x - detailBodyArea.x - 8);
	}
	const int coverSize = std::max(1,
		std::min({ maximumCoverSize, coverWidth, detailBodyArea.h }));
	coverArea = { detailBodyArea.x, detailBodyArea.y, coverSize, coverSize };

	updateControlLayout();
}

void ResourceSelectScene::updateControlLayout()
{
	if (descriptionFocusArea != nullptr)
	{
		descriptionFocusArea->rect = detailArea;
	}
	const bool compactHeader = getExitButtonRect().w < HeaderActionButtonWidth;
	const int headerFontSize = compactHeader
		? HeaderActionCompactFontSize : HeaderActionFontSize;
	if (exitButton != nullptr)
	{
		exitButton->setFontSize(headerFontSize);
		exitButton->setUTF8Str(u8"退出");
	}
	if (cheatHelpButton != nullptr)
	{
		cheatHelpButton->setFontSize(headerFontSize);
		cheatHelpButton->setUTF8Str(
			compactHeader ? u8"作弊" : u8"作弊说明");
	}
	if (saveManagementButton != nullptr)
	{
		saveManagementButton->setFontSize(headerFontSize);
		saveManagementButton->setUTF8Str(
			compactHeader ? u8"存档" : u8"存档管理");
	}
	if (displaySettingsButton != nullptr)
	{
		displaySettingsButton->setFontSize(headerFontSize);
		displaySettingsButton->setUTF8Str(u8"设置");
	}
	refreshCheckUpdatesButton();

	if (resourceList != nullptr)
	{
		const int resourcePackItemHeight = compactMobileLayout
			? CompactMobileResourcePackItemHeight : ResourcePackItemHeight;
		resourceList->setItemMetrics(std::min(resourcePackItemHeight, listHeight),
			compactMobileLayout ? CompactMobileItemGap : 10);
		resourceList->setLayout(
			resourceListArea,
			getScrollbarRect());
		resourceList->ensureSelectedVisible();
	}
	if (exitButton != nullptr)
	{
		exitButton->rect = getExitButtonRect();
	}
	if (cheatHelpButton != nullptr)
	{
		cheatHelpButton->rect = getCheatHelpButtonRect();
	}
	if (checkUpdatesButton != nullptr)
	{
		checkUpdatesButton->rect = getCheckUpdatesButtonRect();
	}
	if (programActionButton != nullptr)
	{
		programActionButton->rect = getProgramActionButtonRect();
	}
	if (onlineActionButton != nullptr)
	{
		onlineActionButton->rect = getOnlineActionButtonRect();
	}
	if (resourceRemoveButton != nullptr)
	{
		resourceRemoveButton->rect = getResourceRemoveButtonRect();
	}
	if (saveManagementButton != nullptr)
	{
		saveManagementButton->rect = getSaveManagementButtonRect();
	}
	if (displaySettingsButton != nullptr)
	{
		displaySettingsButton->rect = getDisplaySettingsButtonRect();
	}
	updateDisplaySettingsControlLayout();
	if (cheatHelpCloseButton != nullptr)
	{
		cheatHelpCloseButton->rect = getCheatHelpCloseButtonRect();
	}
	if (externalResourceConfirmButton != nullptr)
	{
		externalResourceConfirmButton->rect =
			getExternalResourceConfirmButtonRect();
	}
	if (externalResourceCancelButton != nullptr)
	{
		externalResourceCancelButton->rect =
			getExternalResourceCancelButtonRect();
	}
	if (resourceInstallDialogState != ResourceInstallDialogState::Hidden)
	{
		refreshResourceInstallDialogControls();
	}
	if (enableExternalButton != nullptr)
	{
		enableExternalButton->rect = getEnableExternalButtonRect();
	}
	for (int linkIndex = 0; linkIndex < static_cast<int>(externalLinkButtons.size()); linkIndex++)
	{
		const auto& button = externalLinkButtons[linkIndex];
		const bool compactLinkLabel = panelWidth < 460;
		button->setFontSize(compactLinkLabel ? 14 : 18);
		button->setUTF8Str(compactLinkLabel
			? ExternalLinks[linkIndex].compactLabel
			: ExternalLinks[linkIndex].label);
		button->rect = getExternalLinkRect(linkIndex);
		const bool mainControlsVisible = resourceList != nullptr &&
			resourceList->visible;
		button->visible = mainControlsVisible;
		button->activated = mainControlsVisible;
		if (!button->visible)
		{
			button->cancelPointerInteraction();
		}
	}
}

Rect ResourceSelectScene::getExitButtonRect() const
{
	int buttonWidth = HeaderActionButtonWidth;
	const bool extraProgramAction = compactMobileLayout && displaySettingsButton != nullptr &&
		programActionButton != nullptr && programActionButton->visible;
	if (panelWidth < HeaderActionCompactPanelWidth || extraProgramAction)
	{
		buttonWidth = HeaderActionCompactButtonWidth;
		const int buttonCount = extraProgramAction ? 6 : 5;
		const int gap = 6;
		const int availableWidth = std::max(
			1, panelWidth - panelPadding * 2 - gap * (buttonCount - 1));
		buttonWidth = std::max(
			1, std::min(buttonWidth, availableWidth / buttonCount));
	}
	return
	{
		panelX + panelWidth - panelPadding - buttonWidth,
		panelY + (compactMobileLayout
			? CompactMobileHeaderActionTopOffset : HeaderActionTopOffset),
		buttonWidth,
		ActionButtonHeight
	};
}

Rect ResourceSelectScene::getCheatHelpButtonRect() const
{
	Rect buttonRect = getExitButtonRect();
	buttonRect.x = panelX + panelPadding;
	return buttonRect;
}

Rect ResourceSelectScene::getCheckUpdatesButtonRect() const
{
	Rect buttonRect = getExitButtonRect();
	const int gap = panelWidth < HeaderActionCompactPanelWidth ? 6 : 10;
	const int checkButtonWidth = panelWidth < HeaderActionCompactPanelWidth || compactMobileLayout
		? buttonRect.w : HeaderCheckUpdatesButtonWidth;
	buttonRect.x -= checkButtonWidth + gap;
	buttonRect.w = checkButtonWidth;
	return buttonRect;
}

Rect ResourceSelectScene::getDisplaySettingsButtonRect() const
{
	const Rect checkButtonRect = getCheckUpdatesButtonRect();
	Rect buttonRect = getExitButtonRect();
	const int gap = panelWidth < HeaderActionCompactPanelWidth ? 6 : 10;
	buttonRect.x = checkButtonRect.x - buttonRect.w - gap;
	if (compactMobileLayout && programActionButton != nullptr && programActionButton->visible)
		buttonRect.x -= buttonRect.w + gap;
	return buttonRect;
}

Rect ResourceSelectScene::getProgramActionButtonRect() const
{
	if (compactMobileLayout)
	{
		const Rect checkButtonRect = getCheckUpdatesButtonRect();
		Rect buttonRect = getExitButtonRect();
		const int gap = panelWidth < HeaderActionCompactPanelWidth ? 6 : 10;
		buttonRect.x = checkButtonRect.x - buttonRect.w - gap;
		return buttonRect;
	}
	const bool compact = panelWidth < HeaderActionCompactPanelWidth;
	const int buttonWidth = compact
		? getExitButtonRect().w : ProgramActionButtonWidth;
	return
	{
		panelX + panelWidth - panelPadding - buttonWidth,
		panelY + ProgramActionTopOffset,
		buttonWidth,
		ActionButtonHeight
	};
}

Rect ResourceSelectScene::getSaveManagementButtonRect() const
{
	Rect buttonRect = getCheatHelpButtonRect();
	const int gap = panelWidth < HeaderActionCompactPanelWidth ? 6 : 10;
	buttonRect.x += buttonRect.w + gap;
	return buttonRect;
}

Rect ResourceSelectScene::getDisplaySettingsRowValueRect(int row) const
{
	const Rect previous = getDisplaySettingsPreviousButtonRect(row);
	const Rect next = getDisplaySettingsNextButtonRect(row);
	return
	{
		previous.x + previous.w + 8,
		previous.y,
		std::max(1, next.x - previous.x - previous.w - 16),
		previous.h
	};
}

int ResourceSelectScene::firstDisplaySettingsRow() const
{
	return desktopDisplays.empty() ? FontSettingsRow : FirstDisplaySettingsRow;
}

Rect ResourceSelectScene::getDisplaySettingsPreviousButtonRect(int row) const
{
	const int labelWidth = std::clamp(contentWidth * 28 / 100, 100, 170);
	const int firstRow = DisplaySettingsFirstRowTopOffset;
	const int rowHeight = std::min(DisplaySettingsRowHeight,
		std::max(24, (getDisplaySettingsApplyButtonRect().y - panelY - firstRow - DisplaySettingsFooterSpacing) /
			(DisplaySettingsRowCount - firstDisplaySettingsRow())));
	return
	{
		panelX + panelPadding + labelWidth,
		panelY + firstRow + (row - firstDisplaySettingsRow()) * rowHeight,
		DisplaySettingsArrowButtonWidth,
		rowHeight - 6
	};
}

Rect ResourceSelectScene::getDisplaySettingsNextButtonRect(int row) const
{
	Rect result = getDisplaySettingsPreviousButtonRect(row);
	result.x = panelX + panelWidth - panelPadding - DisplaySettingsArrowButtonWidth;
	return result;
}

Rect ResourceSelectScene::getDisplaySettingsApplyButtonRect() const
{
	const int gap = 10;
	const int buttonWidth = std::max(1,
		(contentWidth - gap * 3) / 4);
	return
	{
		panelX + panelPadding,
		panelY + panelHeight - DisplaySettingsActionButtonHeight - DisplaySettingsBottomPadding,
		buttonWidth,
		DisplaySettingsActionButtonHeight
	};
}

Rect ResourceSelectScene::getDisplaySettingsDefaultButtonRect() const
{
	Rect result = getDisplaySettingsApplyButtonRect();
	result.x += result.w + 10;
	return result;
}

Rect ResourceSelectScene::getDisplaySettingsBackButtonRect() const
{
	Rect result = getDisplaySettingsClearCacheButtonRect();
	result.x += result.w + 10;
	return result;
}

Rect ResourceSelectScene::getDisplaySettingsClearCacheButtonRect() const
{
	Rect result = getDisplaySettingsDefaultButtonRect();
	result.x += result.w + 10;
	return result;
}

void ResourceSelectScene::updateDisplaySettingsControlLayout()
{
	for (int row = 0; row < DisplaySettingsRowCount; row++)
	{
		if (displaySettingsPreviousButtons[row] != nullptr)
		{
			displaySettingsPreviousButtons[row]->rect =
				getDisplaySettingsPreviousButtonRect(row);
		}
		if (displaySettingsNextButtons[row] != nullptr)
		{
			displaySettingsNextButtons[row]->rect =
				getDisplaySettingsNextButtonRect(row);
		}
	}
	if (displaySettingsApplyButton != nullptr)
	{
		displaySettingsApplyButton->rect = getDisplaySettingsApplyButtonRect();
	}
	if (displaySettingsDefaultButton != nullptr)
	{
		displaySettingsDefaultButton->rect = getDisplaySettingsDefaultButtonRect();
	}
	if (displaySettingsBackButton != nullptr)
	{
		displaySettingsBackButton->rect = getDisplaySettingsBackButtonRect();
	}
	if (displaySettingsClearCacheButton != nullptr)
	{
		displaySettingsClearCacheButton->rect = getDisplaySettingsClearCacheButtonRect();
	}
}

Rect ResourceSelectScene::getHeaderTitleRect() const
{
	if (compactMobileLayout)
	{
		const int versionLaneWidth = std::min(84, contentWidth / 4);
		return
		{
			panelX + panelPadding,
			panelY + HeaderTitleTopOffset,
			std::max(1, contentWidth - versionLaneWidth - 6),
			CompactMobileHeaderActionTopOffset - HeaderTitleTopOffset - 4
		};
	}
	return
	{
		panelX + panelPadding,
		panelY + HeaderTitleTopOffset,
		contentWidth,
		HeaderActionTopOffset - HeaderTitleTopOffset - 5
	};
}

Rect ResourceSelectScene::getOnlineActionButtonRect() const
{
	const int buttonWidth = std::max(1, std::min(
		detailBodyArea.w,
		detailArea.w < 340 ? 82 : 96));
	const int buttonHeight = std::max(1, std::min(
		ActionButtonHeight, detailBodyArea.h));
	return
	{
		detailBodyArea.x + detailBodyArea.w - buttonWidth,
		detailBodyArea.y,
		buttonWidth,
		buttonHeight
	};
}

Rect ResourceSelectScene::getResourceRemoveButtonRect() const
{
	Rect buttonRect = getOnlineActionButtonRect();
	if (onlineActionButton != nullptr && onlineActionButton->visible)
	{
		buttonRect.x -= buttonRect.w + 6;
	}
	return buttonRect;
}

int ResourceSelectScene::getDialogAvailableHeight() const
{
	return shouldShowControllerPrompts() ? ControllerPromptPresenter::bottomBarOptions(engine).y : rect.h;
}

Rect ResourceSelectScene::getCheatHelpDialogRect() const
{
	const int dialogWidth = std::max(1, std::min(620, rect.w - 24));
	const int availableHeight = getDialogAvailableHeight();
	const int dialogHeight = std::max(1, std::min(360, availableHeight - 24));
	return
	{
		(rect.w - dialogWidth) / 2,
		(availableHeight - dialogHeight) / 2,
		dialogWidth,
		dialogHeight
	};
}

Rect ResourceSelectScene::getCheatHelpCloseButtonRect() const
{
	const Rect dialogRect = getCheatHelpDialogRect();
	const int buttonWidth = std::max(1, std::min(180, dialogRect.w - 32));
	const int buttonHeight = std::max(1, std::min(40, dialogRect.h - 16));
	return
	{
		dialogRect.x + (dialogRect.w - buttonWidth) / 2,
		dialogRect.y + dialogRect.h - buttonHeight - 12,
		buttonWidth,
		buttonHeight
	};
}

Rect ResourceSelectScene::getExternalResourceDialogRect() const
{
	const int dialogWidth = std::max(1, std::min(620, rect.w - 24));
	const int availableHeight = getDialogAvailableHeight();
	const int dialogHeight = std::max(1, std::min(330, availableHeight - 24));
	return
	{
		(rect.w - dialogWidth) / 2,
		(availableHeight - dialogHeight) / 2,
		dialogWidth,
		dialogHeight
	};
}

Rect ResourceSelectScene::getExternalResourceConfirmButtonRect() const
{
	const Rect dialog = getExternalResourceDialogRect();
	const int gap = 12;
	const int buttonWidth = std::max(1, std::min(
		160, (dialog.w - 48 - gap) / 2));
	const int buttonHeight = std::max(1, std::min(42, dialog.h - 16));
	return
	{
		dialog.x + dialog.w / 2 - gap / 2 - buttonWidth,
		dialog.y + dialog.h - buttonHeight - 14,
		buttonWidth,
		buttonHeight
	};
}

Rect ResourceSelectScene::getExternalResourceCancelButtonRect() const
{
	Rect button = getExternalResourceConfirmButtonRect();
	button.x = getExternalResourceDialogRect().x +
		getExternalResourceDialogRect().w / 2 + 6;
	return button;
}

Rect ResourceSelectScene::getResourceInstallDialogRect() const
{
	const int dialogWidth = std::max(1, std::min(660, rect.w - 24));
	const int availableHeight = getDialogAvailableHeight();
	const int dialogHeight = std::max(1, std::min(440, availableHeight - 24));
	return
	{
		(rect.w - dialogWidth) / 2,
		(availableHeight - dialogHeight) / 2,
		dialogWidth,
		dialogHeight
	};
}

Rect ResourceSelectScene::getResourceInstallPrimaryButtonRect() const
{
	const Rect dialog = getResourceInstallDialogRect();
	const int gap = 12;
	const int actionCount = resourceInstallBackButton != nullptr && resourceInstallBackButton->visible ? 3 : 2;
	const int buttonWidth = std::max(1, std::min(
		160, (dialog.w - 48 - gap * (actionCount - 1)) / actionCount));
	const int buttonHeight = std::max(1, std::min(42, dialog.h - 16));
	const bool centered = resourceInstallSecondaryButton == nullptr ||
		!resourceInstallSecondaryButton->visible;
	return
	{
		centered
			? dialog.x + (dialog.w - buttonWidth) / 2
			: dialog.x + (dialog.w - buttonWidth * actionCount - gap * (actionCount - 1)) / 2,
		dialog.y + dialog.h - buttonHeight - 14,
		buttonWidth,
		buttonHeight
	};
}

Rect ResourceSelectScene::getResourceInstallSecondaryButtonRect() const
{
	if (resourceInstallBackButton != nullptr && resourceInstallBackButton->visible)
	{
		Rect area = getResourceInstallPrimaryButtonRect();
		area.x += area.w + 12;
		return area;
	}
	const Rect dialog = getResourceInstallDialogRect();
	const int gap = 12;
	const int buttonWidth = std::max(1, std::min(
		160, (dialog.w - 48 - gap) / 2));
	const int buttonHeight = std::max(1, std::min(42, dialog.h - 16));
	return
	{
		dialog.x + dialog.w / 2 + gap / 2,
		dialog.y + dialog.h - buttonHeight - 14,
		buttonWidth,
		buttonHeight
	};
}

Rect ResourceSelectScene::getResourceInstallBackButtonRect() const
{
	Rect area = getResourceInstallSecondaryButtonRect();
	area.x += area.w + 12;
	return area;
}

Rect ResourceSelectScene::getResourceInstallPreviousPageButtonRect() const
{
	const Rect dialog = getResourceInstallDialogRect();
	const int width = std::max(1, std::min(96, (dialog.w - 48) / 2));
	return
	{
		dialog.x + dialog.w / 2 - width - 6,
		getResourceInstallPrimaryButtonRect().y - 38,
		width,
		30
	};
}

Rect ResourceSelectScene::getResourceInstallNextPageButtonRect() const
{
	const Rect dialog = getResourceInstallDialogRect();
	const int width = std::max(1, std::min(96, (dialog.w - 48) / 2));
	return
	{
		dialog.x + dialog.w / 2 + 6,
		getResourceInstallSecondaryButtonRect().y - 38,
		width,
		30
	};
}

Rect ResourceSelectScene::getEnableExternalButtonRect() const
{
	// 先说明权限类型和固定目录，再提供授权/开关操作，避免用户误以为
	// 必须授权才能游玩内置资源。
	const int buttonWidth = std::min(
		contentWidth,
		panelWidth < HeaderActionCompactPanelWidth ? 190 : 220);
	const int x = startX + (contentWidth - buttonWidth) / 2;
	if (compactMobileLayout)
	{
		return
		{
			std::max(panelX + panelPadding, x),
			panelY + panelHeight -
				CompactMobileExternalButtonBottomOffset,
			std::max(1, buttonWidth),
			34
		};
	}
	const int compactShift = compactVerticalLayout ? 8 : 0;
	return
	{
		std::max(panelX + panelPadding, x),
		panelY + panelHeight - (139 - compactShift),
		std::max(1, buttonWidth),
		34
	};
}

Rect ResourceSelectScene::getExternalResourcePathHintRect() const
{
	if (compactMobileLayout)
	{
		return { 0, 0, 0, 0 };
	}
	const int compactShift = compactVerticalLayout ? 8 : 0;
	return
	{
		startX,
		panelY + panelHeight - (188 - compactShift),
		std::max(1, contentWidth),
		42
	};
}

Rect ResourceSelectScene::getCreditsTextAreaRect() const
{
	if (compactMobileLayout)
	{
		const int footerHeight = enableExternalButton != nullptr
			? CompactMobileExternalFooterHeight
			: CompactMobileCreditsFooterHeight;
		return
		{
			startX,
			panelY + panelHeight - footerHeight + 4,
			std::max(1, contentWidth),
			CompactMobileCreditsHeight
		};
	}
	const int compactShift =
		enableExternalButton != nullptr && compactVerticalLayout ? 8 : 0;
	return
	{
		startX,
		panelY + panelHeight -
			(enableExternalButton != nullptr
				? 98 - compactShift
				: 136),
		std::max(1, contentWidth),
		enableExternalButton != nullptr ? 50 : 61
	};
}

Rect ResourceSelectScene::getExternalLinkRect(int index) const
{
	if (index < 0 || index >= static_cast<int>(ExternalLinks.size()))
	{
		return { 0, 0, 0, 0 };
	}
	const int gap = panelWidth < 460 ? 5 : 9;
	const int linkCount = static_cast<int>(ExternalLinks.size());
	const int totalGap = gap * (linkCount - 1);
	const int availableWidth = std::max(linkCount, contentWidth - totalGap);
	const int baseWidth = availableWidth / linkCount;
	const int remainder = availableWidth % linkCount;
	const int linkWidth = baseWidth + (index < remainder ? 1 : 0);
	const int linkX = startX + index * baseWidth + std::min(index, remainder) + index * gap;
	// 四个外部入口始终固定在主界面底部；窄屏只缩短标签，不隐藏入口。
	const int linkY = compactMobileLayout
		? panelY + panelHeight - CompactMobileExternalLinkBottomOffset
		: panelY + panelHeight -
			(48 - (enableExternalButton != nullptr && compactVerticalLayout
				? 8 : 0));
	return { linkX, linkY, linkWidth, ActionButtonHeight };
}

void ResourceSelectScene::openExternalLink(int index)
{
	if (index < 0 || index >= static_cast<int>(ExternalLinks.size()))
	{
		return;
	}

	const char* url = ExternalLinks[index].url;
	const std::string securePrefix = "https://";
	if (std::string(url).compare(0, securePrefix.size(), securePrefix) != 0)
	{
		GameLog::write("ResourceSelectScene: rejected non-HTTPS external link\n");
		return;
	}

	if (!SDL_OpenURL(url))
	{
		GameLog::write("ResourceSelectScene: failed to open %s: %s\n",
			ExternalLinks[index].label, SDL_GetError());
	}
}

Rect ResourceSelectScene::getScrollbarRect() const
{
	const int resourcePackItemHeight = std::max(1, std::min(listHeight, compactMobileLayout
		? CompactMobileResourcePackItemHeight : ResourcePackItemHeight));
	const int visibleCount =
		std::max(1, listHeight / resourcePackItemHeight);
	const int trackHeight = std::max(
		24, visibleCount * resourcePackItemHeight -
			(compactMobileLayout ? CompactMobileItemGap : 10));
	const int trackWidth = 8;
	const int touchPadding = 12;
	const int trackX = resourceListArea.x + resourceListArea.w
		- std::max(10, panelPadding / 3);
	return
	{
		trackX - touchPadding,
		resourceListArea.y,
		trackWidth + touchPadding * 2,
		trackHeight
	};
}

void ResourceSelectScene::toggleExternalResources()
{
	pendingExternalRescan = false;
	if (externalResourcePresentationState ==
		ExternalResourcePresentationState::Enabled)
	{
		Config::externalResourcesEnabled = false;
		Config::save();
		externalResourcePresentationState =
			ExternalResourcePresentationState::Disabled;
		refreshExternalResourcePresentation();
		performExternalRescan();
		return;
	}

	if (AndroidExternalStorage::isAllFilesAccessGranted())
	{
		completeExternalPermissionRequest(true);
		return;
	}

	// 权限尚未授予时，配置保持关闭；按钮显示“等待授权”，而不是提前
	// 显示“已开启”。用户从系统设置返回后才提交实际开启状态。
	if (Config::externalResourcesEnabled)
	{
		Config::externalResourcesEnabled = false;
		Config::save();
	}
	externalResourcePresentationState =
		ExternalResourcePresentationState::WaitingForPermission;
	refreshExternalResourcePresentation();
	GameLog::write(
		"ResourceSelectScene: external resources require all-files access; place packs under %s\n",
		externalResourceDirectoryPath.empty()
			? "<unknown>" : externalResourceDirectoryPath.c_str());
	pendingExternalRescan = true;
	AndroidExternalStorage::requestAllFilesAccess();
}

void ResourceSelectScene::completeExternalPermissionRequest(
	bool permissionGranted)
{
	pendingExternalRescan = false;
	if (Config::externalResourcesEnabled != permissionGranted)
	{
		Config::externalResourcesEnabled = permissionGranted;
		Config::save();
	}
	externalResourcePresentationState = permissionGranted
		? ExternalResourcePresentationState::Enabled
		: ExternalResourcePresentationState::PermissionRequired;
	refreshExternalResourceDirectoryPath();
	refreshExternalResourcePresentation();
	performExternalRescan();
}

void ResourceSelectScene::refreshExternalResourcePresentation()
{
	if (enableExternalButton == nullptr)
	{
		return;
	}
	switch (externalResourcePresentationState)
	{
	case ExternalResourcePresentationState::Enabled:
		enableExternalButton->setUTF8Str(u8"外部资源：已开启");
		break;
	case ExternalResourcePresentationState::WaitingForPermission:
		enableExternalButton->setUTF8Str(u8"外部资源：等待权限");
		break;
	case ExternalResourcePresentationState::PermissionRequired:
		enableExternalButton->setUTF8Str(u8"外部资源：需要授权");
		break;
	case ExternalResourcePresentationState::Disabled:
	default:
		enableExternalButton->setUTF8Str(u8"外部资源：未开启");
		break;
	}
}

void ResourceSelectScene::refreshExternalResourceDirectoryPath()
{
	externalResourceDirectoryPath =
		AndroidExternalStorage::getExternalResourceDirectoryPath();
	if (externalResourceDirectoryPath.empty())
	{
		// 桌面移动替身无法查询 Android 的公开存储根；仍展示标准设备端
		// 固定绝对路径，真实 Android 构建会显示系统返回的公开存储根。
		externalResourceDirectoryPath =
			"/storage/emulated/0/Download/jxqy/assets/";
	}
}

void ResourceSelectScene::performExternalRescan()
{
	ResourceManager::instance().rescanExternalResourceDirectory();
	buildResourceList();
	configureFocus();
}

void ResourceSelectScene::onDraw()
{
	pollSaveFileSelection();
	pollOnlineCatalogCheck();
	presentPendingProgramUpdateDialog();
	pollResourcePackageImportSelection();
	pollResourceInstall();
	// 权限设置页返回后只检查一次；只有实际授权成功才提交“已开启”。
	if (pendingExternalRescan &&
		AndroidExternalStorage::consumeAllFilesAccessRequestCompleted())
	{
		completeExternalPermissionRequest(
			AndroidExternalStorage::isAllFilesAccessGranted());
	}
	synchronizeSemanticFocusWithInput();
	int width = 0;
	int height = 0;
	engine->getWindowSize(width, height);
	rect.w = width;
	rect.h = height;
	updateLayout(width, height);

	drawBackground(width, height);
	if (displaySettingsVisible)
	{
		drawDisplaySettingsPage();
	}
	else
	{
		drawPanel();
	}
	if (cheatHelpVisible)
	{
		drawCheatHelpOverlay();
	}
	else if (externalResourceDialogVisible)
	{
		drawExternalResourceOverlay();
	}
	else if (resourceInstallDialogState !=
		ResourceInstallDialogState::Hidden)
	{
		drawResourceInstallOverlay();
	}
}

bool ResourceSelectScene::shouldShowControllerPrompts() const
{
	return visible && engine != nullptr
		&& Element::isCurrentRunOwner(this)
		&& semanticFocusVisible && !keyboardSemanticFocus
		&& shouldPresentGamepadFocus(engine);
}

void ResourceSelectScene::onDrawEnd()
{
	if (!shouldShowControllerPrompts())
	{
		return;
	}
	using GameInput::InputAction;
	const bool resourceInstallDialogVisible =
		resourceInstallDialogState != ResourceInstallDialogState::Hidden;
	if (resourceInstallDialogState == ResourceInstallDialogState::SelectingSaveFile ||
		resourceInstallDialogState == ResourceInstallDialogState::TransferringSaves) return;
	std::vector<ControllerPromptItem> items;
	if (cheatHelpVisible)
	{
		items =
		{
			{ InputAction::Confirm, "关闭", { InputAction::Cancel } }
		};
	}
	else if (displaySettingsVisible)
	{
		items =
		{
			{ InputAction::NavigateUp, "选择" },
			{ InputAction::Confirm, "确认" },
			{ InputAction::Cancel, "返回" }
		};
	}
	else if (externalResourceDialogVisible)
	{
		items =
		{
			{ InputAction::NavigateLeft, "选择" },
			{ InputAction::Confirm, "确认" },
			{ InputAction::Cancel, "返回" }
		};
	}
	else if (resourceInstallDialogVisible &&
		resourceInstallDialogState != ResourceInstallDialogState::Cancelling)
	{
		items =
			{
				{ InputAction::NavigateUp, "选择" },
				{ InputAction::Confirm, "确认" },
				{ InputAction::Cancel,
					resourceInstallDialogState ==
						ResourceInstallDialogState::Downloading
						? resourceInstallOperation ==
								ResourceInstallOperation::ResourceImport
							? "取消导入" : "取消下载"
						: "返回" }
			};
	}
	else if (!resourceInstallDialogVisible && focusManager.getFocusedNodeId() == "resource-description")
	{
		if (selectedDetails.descriptionPageCount > 1)
		{
			items.push_back({ InputAction::NavigateUp, "翻页",
				{ InputAction::PreviousPage, InputAction::NextPage } });
		}
		items.push_back({ InputAction::Cancel, "返回列表", { InputAction::Confirm } });
	}
	else if (!resourceInstallDialogVisible)
	{
		items =
		{
			{ InputAction::NavigateUp, "选择" },
			{ InputAction::Confirm, "确认" },
			{ InputAction::PreviousPage, "翻页",
				{ InputAction::NextPage } },
			{ InputAction::Cancel, "退出" }
		};
		if (selectedDetails.packIndex >= 0)
		{
			items.insert(items.begin() + 2, { InputAction::ShowDetails, "简介" });
		}
	}
	ControllerPromptPresenter::draw(
		engine, engine->inputActions(), items, controllerPromptOptions(), controllerPromptTextureCache);
}

ControllerPromptDrawOptions ResourceSelectScene::controllerPromptOptions() const
{
	auto options = ControllerPromptPresenter::bottomBarOptions(engine);
	if (!cheatHelpVisible && !displaySettingsVisible && !externalResourceDialogVisible &&
		resourceInstallDialogState == ResourceInstallDialogState::Hidden)
	{
		// Share the existing credits area instead of shrinking the resource list
		// or painting a window-bottom overlay across the external-link buttons.
		const Rect footer = getCreditsTextAreaRect();
		options.x = footer.x;
		options.y = footer.y;
		options.width = footer.w;
		options.height = footer.h;
		if (compactMobileLayout)
		{
			options.fontSize = 12;
			options.verticalPadding = 2;
		}
	}
	return options;
}

void ResourceSelectScene::drawBackground(int width, int height)
{
	if (backgroundImage != nullptr)
	{
		Rect backgroundRect = { 0, 0, width, height };
		engine->drawImage(backgroundImage, nullptr, &backgroundRect);
		engine->fillRect(0, 0, width, height, 0, 0, 0, 48);
		engine->fillRect(0, 0, width, 3, 214, 184, 112, 180);
		engine->fillRect(0, height - 3, width, 3, 174, 132, 78, 150);
		return;
	}

	engine->fillRect(0, 0, width, height, 18, 14, 12, 255);
	const int bandHeight = std::max(1, height / 18);
	for (int y = 0; y < height; y += bandHeight)
	{
		const int shade = y * 42 / std::max(1, height);
		engine->fillRect(0, y, width, bandHeight,
			static_cast<uint8_t>(26 + shade / 4),
			static_cast<uint8_t>(20 + shade / 5),
			static_cast<uint8_t>(16 + shade / 6), 255);
	}
	const int sideWidth = clampInt(width / 12, 48, 112);
	engine->fillRect(0, 0, sideWidth, height, 80, 28, 22, 88);
	engine->fillRect(width - sideWidth, 0, sideWidth, height, 80, 28, 22, 72);
	engine->fillRect(0, 0, width, height, 0, 0, 0, 64);
	engine->fillRect(0, 0, width, 3, 214, 184, 112, 220);
	engine->fillRect(0, height - 3, width, 3, 174, 132, 78, 180);
}

void ResourceSelectScene::drawPanel()
{
	engine->fillRect(panelX - 3, panelY - 3, panelWidth + 6, panelHeight + 6, 216, 184, 112, 120);
	engine->fillRect(panelX, panelY, panelWidth, panelHeight, 18, 14, 12, 174);
	engine->fillRect(panelX + 1, panelY + 1, panelWidth - 2, panelHeight - 2, 56, 42, 28, 96);
	engine->fillRect(panelX + panelPadding,
		panelY + (compactMobileLayout
			? CompactMobileHeaderSeparatorOffset : HeaderSeparatorOffset),
		contentWidth, 1, 216, 184, 112, 120);
	const bool hasExternalResourceControls = enableExternalButton != nullptr;
	const int centerX = panelX + panelWidth / 2;
	if (compactMobileLayout)
	{
		const int compactFooterHeight = hasExternalResourceControls
			? CompactMobileExternalFooterHeight
			: CompactMobileCreditsFooterHeight;
		engine->fillRect(panelX + panelPadding,
			panelY + panelHeight - compactFooterHeight,
			contentWidth, 1, 216, 184, 112, 90);
		drawResourceDetails();
		const Rect titleRect = getHeaderTitleRect();
		drawCenteredText(
			ResourceSelectTitle,
			titleRect.x + titleRect.w / 2,
			panelY + HeaderTitleTopOffset,
			26,
			0xFFFFE7B0,
			titleRect.w,
			14);
		const int versionLaneX = titleRect.x + titleRect.w + 6;
		const int versionLaneWidth = std::max(
			1, startX + contentWidth - versionLaneX);
		drawCenteredText(
			resourceSelectVersionSubtitle(true),
			versionLaneX + versionLaneWidth / 2,
			panelY + 10,
			16,
			0xFFFFFFFF,
			versionLaneWidth,
			14);
		drawCenteredText(
			JxqyBuildVersion::ReleaseStage,
			versionLaneX + versionLaneWidth / 2,
			panelY + 27,
			11,
			0xFFD8C59A,
			versionLaneWidth,
			10);
		if (!shouldShowControllerPrompts())
		{
			const Rect creditsRect = getCreditsTextAreaRect();
			drawCenteredText(
				u8"引擎作者：Upwinded",
				centerX,
				creditsRect.y,
				11,
				0xFFD8C59A,
				creditsRect.w,
				10);
			drawCenteredText(
				u8"感谢：偶像（Weyl、BT、scarsty、SB500）、小试刀剑",
				centerX,
				creditsRect.y + 10,
				11,
				0xFFB9AA87,
				creditsRect.w,
				10);
			drawCenteredText(
				u8"铁血丹心论坛、剑侠情缘贴吧、目为思之眼",
				centerX,
				creditsRect.y + 20,
				11,
				0xFFB9AA87,
				creditsRect.w,
				10);
		}
	}
	else
	{
		const int compactFooterShift =
			hasExternalResourceControls && compactVerticalLayout ? 8 : 0;
		const int footerSeparatorOffset =
			hasExternalResourceControls
				? 102 - compactFooterShift
				: 145;
		engine->fillRect(panelX + panelPadding,
			panelY + panelHeight - footerSeparatorOffset,
			contentWidth, 1, 216, 184, 112, 90);
		drawResourceDetails();

		const Rect titleRect = getHeaderTitleRect();
		const int titleCenterX = titleRect.x + titleRect.w / 2;
		const int titleMaximumWidth = titleRect.w;
		drawCenteredText(
			ResourceSelectTitle, titleCenterX,
			panelY + HeaderTitleTopOffset, 28,
			0xFFFFE7B0, titleMaximumWidth, 14);
		drawCenteredText(resourceSelectVersionSubtitle(
			panelWidth < HeaderActionCompactPanelWidth),
			titleCenterX, panelY + HeaderSubtitleTopOffset, 16,
			0xFFFFFFFF, titleMaximumWidth, 14);
		if (!shouldShowControllerPrompts())
		{
			const int authorOffset = hasExternalResourceControls
				? 98 - compactFooterShift
				: 136;
			const int specialThanksOffset = hasExternalResourceControls
				? 79 - compactFooterShift
				: 111;
			const int communityThanksOffset = hasExternalResourceControls
				? 62 - compactFooterShift
				: 91;
			drawCenteredText("引擎作者：Upwinded", centerX,
				panelY + panelHeight - authorOffset,
				hasExternalResourceControls ? 18 : 20,
				0xFFD8C59A, contentWidth,
				hasExternalResourceControls ? 14 : 16);
			drawCenteredText("特别感谢：偶像（Weyl、BT、scarsty、SB500）、小试刀剑",
				centerX, panelY + panelHeight - specialThanksOffset,
				hasExternalResourceControls ? 14 : 16,
				0xFFB9AA87, contentWidth,
				14);
			drawCenteredText("铁血丹心论坛、剑侠情缘贴吧、目为思之眼",
				centerX, panelY + panelHeight - communityThanksOffset,
				hasExternalResourceControls ? 14 : 16,
				0xFFB9AA87, contentWidth,
				14);
		}
		if (enableExternalButton != nullptr)
		{
			const Rect pathHintRect = getExternalResourcePathHintRect();
			drawCenteredText(
				externalResourceToggleAvailable()
					? ExternalResourceCollectionInstruction
					: ResourcePackageImportInstruction,
				centerX,
				pathHintRect.y,
				17,
				0xFFD8C59A,
				pathHintRect.w,
				14);
			if (externalResourceToggleAvailable())
			{
				drawCenteredText(
					externalResourceDirectoryPath,
					centerX,
					pathHintRect.y + 21,
					18,
					0xFFFFE7B0,
					pathHintRect.w,
					14);
			}
		}
	}

	if (resourceList != nullptr
		&& static_cast<int>(resourceEntries.size()) >
			resourceList->getVisibleItemCount())
	{
		const int firstIndex = resourceList->getFirstVisibleIndex();
		const int endIndex = std::min(
			static_cast<int>(resourceEntries.size()),
			firstIndex + resourceList->getVisibleItemCount());
		const std::string pageText = std::to_string(firstIndex + 1) + "-" +
			std::to_string(endIndex) + " / " +
			std::to_string(resourceEntries.size());
		if (catalogStatusText.empty())
		{
			const Rect programRect = getProgramActionButtonRect();
			const int statusRight = !compactMobileLayout &&
				programActionButton != nullptr &&
					programActionButton->visible
				? programRect.x - 8 : startX + contentWidth;
			const int statusWidth = std::max(1, statusRight - startX);
			drawCenteredText(pageText, startX + statusWidth / 2,
				panelY + (compactMobileLayout
					? CompactMobileHeaderStatusTopOffset : HeaderStatusTopOffset), 15,
				0xFF9BA4AF, statusWidth, 14);
		}
	}
	if (!catalogStatusText.empty())
	{
		const Rect programRect = getProgramActionButtonRect();
		const int statusRight = !compactMobileLayout &&
			programActionButton != nullptr &&
				programActionButton->visible
			? programRect.x - 8 : startX + contentWidth;
		const int statusWidth = std::max(1, statusRight - startX);
		drawCenteredText(catalogStatusText, startX + statusWidth / 2,
			panelY + (compactMobileLayout
				? CompactMobileHeaderStatusTopOffset : HeaderStatusTopOffset), 15,
			catalogCheckState == CatalogCheckState::Failed
				? 0xFFFFB0A0 : 0xFFC8D8B0,
			statusWidth, 14);
	}
	if (resourceEntries.empty())
	{
		// 零包时仍保留统一的更新检查和退出入口。
		const int listCenterY = resourceListArea.y +
			std::max(minimumListHeight, resourceListArea.h) / 2;
		drawCenteredText(EmptyResourceListPrimary, centerX, listCenterY - 18,
			22, 0xFFFFE7B0, contentWidth, 14);
		drawCenteredText(emptyResourceListHint(), centerX, listCenterY + 16,
			16, 0xFFFFFFFF, contentWidth, 14);
	}
}

void ResourceSelectScene::drawDisplaySettingsPage()
{
	engine->fillRect(panelX - DisplaySettingsFrameWidth, panelY - DisplaySettingsFrameWidth,
		panelWidth + DisplaySettingsFrameWidth * 2, panelHeight + DisplaySettingsFrameWidth * 2,
		216, 184, 112, 120);
	engine->fillRect(panelX, panelY,
		panelWidth, panelHeight, 18, 14, 12, 226);
	engine->fillRect(panelX + 1, panelY + 1,
		panelWidth - 2, panelHeight - 2, 56, 42, 28, 96);
	drawCenteredText(u8"设置",
		panelX + panelWidth / 2, panelY + 18,
		28, 0xFFFFE7B0, contentWidth, 18);
	drawCenteredText(
		u8"字体进入游戏后生效，MOD 自带字体优先",
		panelX + panelWidth / 2, panelY + 58,
		16, 0xFFD8C59A, contentWidth, 14);
	engine->fillRect(panelX + panelPadding, panelY + DisplaySettingsFirstRowTopOffset - 8,
		contentWidth, 1, 216, 184, 112, 120);

	std::array<std::string, DisplaySettingsRowCount> labels =
	{
		u8"显示器", u8"显示模式", u8"分辨率", u8"画面适配", u8"游戏字体",
		u8"自动检查更新",
#if defined(__ANDROID__)
		u8"退出行为"
#endif
	};
	std::array<std::string, DisplaySettingsRowCount> values;
	values[AutomaticUpdateCheckSettingsRow] = pendingAutomaticUpdateCheckEnabled
		? u8"开启" : u8"关闭";
#if defined(__ANDROID__)
	values[AndroidExitSettingsRow] = pendingCloseAndroidProcessOnExit
		? u8"清除最近任务" : u8"正常退出";
#endif
	auto displayIterator = std::find_if(
		desktopDisplays.begin(), desktopDisplays.end(),
		[this](const DesktopDisplayInfo& info)
		{
			return info.index == pendingDisplaySettings.displayIndex;
		});
	if (displayIterator != desktopDisplays.end())
	{
		values[0] = std::to_string(displayIterator->index + 1);
		if (!displayIterator->name.empty())
		{
			values[0] += "  " + displayIterator->name;
		}
	}
	else
	{
		values[0] = u8"默认显示器";
	}
	switch (pendingDisplaySettings.fullScreenMode)
	{
	case FullScreenMode::windowFullScreen:
		values[1] = u8"无边框全屏";
		break;
	case FullScreenMode::fullScreen:
		values[1] = u8"独占全屏";
		break;
	case FullScreenMode::window:
	default:
		values[1] = u8"窗口";
		break;
	}
	values[2] = std::to_string(pendingDisplaySettings.width) + u8" × " +
		std::to_string(pendingDisplaySettings.height);
	const DesktopDisplayResolution selectedResolution
	{
		pendingDisplaySettings.width,
		pendingDisplaySettings.height
	};
	if (pendingDisplaySettings.fullScreenMode != FullScreenMode::fullScreen &&
		std::find(WindowResolutionPresets.begin(),
			WindowResolutionPresets.end(), selectedResolution) ==
			WindowResolutionPresets.end() &&
		(displayIterator == desktopDisplays.end() ||
			std::find(displayIterator->fullscreenResolutions.begin(),
				displayIterator->fullscreenResolutions.end(), selectedResolution) ==
				displayIterator->fullscreenResolutions.end()))
	{
		values[2] += u8"（自定义）";
	}
	switch (pendingDisplaySettings.fullScreenSolutionMode)
	{
	case FullScreenSolutionMode::adjust:
		values[3] = u8"保持设定比例";
		break;
	case FullScreenSolutionMode::forceToUseSetting:
		values[3] = u8"固定设定分辨率";
		break;
	case FullScreenSolutionMode::original:
	default:
		values[3] = u8"保持设定比例";
		break;
	}

	for (const auto& choice : fontChoices)
	{
		if (choice.id == pendingFontId)
		{
			values[FontSettingsRow] = choice.name;
		}
	}
	for (int row = firstDisplaySettingsRow(); row < DisplaySettingsRowCount; row++)
	{
		const Rect previous = getDisplaySettingsPreviousButtonRect(row);
		const Rect valueRect = getDisplaySettingsRowValueRect(row);
		const int labelX = panelX + panelPadding;
		const int labelWidth = std::max(1, previous.x - labelX - 12);
		const int fontSize = previous.h < 36 ? 14 : 17;
		const int textY = previous.y + (previous.h - fontSize) / 2;
		drawTextLine(labels[row], labelX, textY,
			fontSize, 0xFFD8C59A, labelWidth, 14);
		engine->fillRect(valueRect.x, valueRect.y,
			valueRect.w, valueRect.h, 12, 10, 9, 150);
		drawCenteredText(values[row],
			valueRect.x + valueRect.w / 2, textY,
			fontSize, 0xFFFFFFFF, valueRect.w - 10, 13);
	}
#if defined(__ANDROID__)
	if (pendingCloseAndroidProcessOnExit)
	{
		const Rect exitRow = getDisplaySettingsRowValueRect(AndroidExitSettingsRow);
		drawTextLine(u8"退出后从最近任务中移除游戏",
			panelX + panelPadding, exitRow.y + exitRow.h + 8,
			14, 0xFFD8C59A, contentWidth, 13);
	}
#endif

	{
		const Rect applyRect = getDisplaySettingsApplyButtonRect();
		drawCenteredText(displaySettingsStatusText.empty()
				? u8"清理缓存会删除安装包和未完成下载" : displaySettingsStatusText,
			panelX + panelWidth / 2, applyRect.y - 29,
			16,
			displaySettingsStatusText.find(u8"失败") != std::string::npos
				? 0xFFFFB0A0 : 0xFFC8D8B0,
			contentWidth, 14);
	}
}

void ResourceSelectScene::drawCheatHelpOverlay()
{
	const Rect dialogRect = getCheatHelpDialogRect();
	const Rect closeButtonRect = getCheatHelpCloseButtonRect();
	engine->fillRect(0, 0, rect.w, rect.h, 0, 0, 0, 196);
	engine->fillRect(dialogRect.x - 3, dialogRect.y - 3,
		dialogRect.w + 6, dialogRect.h + 6, 216, 184, 112, 220);
	engine->fillRect(dialogRect.x, dialogRect.y,
		dialogRect.w, dialogRect.h, 24, 18, 14, 250);
	drawCenteredText(u8"作弊说明",
		dialogRect.x + dialogRect.w / 2,
		dialogRect.y + 16,
		26, 0xFFFFE7B0, std::max(1, dialogRect.w - 32), 18);
	engine->fillRect(dialogRect.x + 16, dialogRect.y + 52,
		std::max(1, dialogRect.w - 32), 1, 216, 184, 112, 120);
	const Rect textRect =
	{
		dialogRect.x + 24,
		dialogRect.y + 68,
		std::max(1, dialogRect.w - 48),
		std::max(1, closeButtonRect.y - dialogRect.y - 80)
	};
	drawWrappedDescription(
		CheatHelpText,
		textRect,
		dialogRect.h < 320 ? 14 : 16,
		0xFFFFFFFF);
}

void ResourceSelectScene::drawExternalResourceOverlay()
{
	const Rect dialog = getExternalResourceDialogRect();
	engine->fillRect(0, 0, rect.w, rect.h, 0, 0, 0, 196);
	engine->fillRect(dialog.x - 3, dialog.y - 3,
		dialog.w + 6, dialog.h + 6, 216, 184, 112, 220);
	engine->fillRect(dialog.x, dialog.y,
		dialog.w, dialog.h, 24, 18, 14, 250);
	drawCenteredText(
		u8"外部资源读取",
		dialog.x + dialog.w / 2,
		dialog.y + 14,
		25,
		0xFFFFE7B0,
		std::max(1, dialog.w - 32),
		17);
	engine->fillRect(dialog.x + 16, dialog.y + 50,
		std::max(1, dialog.w - 32), 1, 216, 184, 112, 120);

	std::string explanation =
		u8"此功能只读取你手动放入固定目录的外部 MOD，不影响程序下载的线上游戏资源。\n"
		u8"读取目录：" + externalResourceDirectoryPath + u8"\n";
	if (externalResourcePresentationState ==
		ExternalResourcePresentationState::Enabled)
	{
		explanation +=
			u8"当前已开启。关闭后只停止扫描外部目录，不会删除目录中的文件";
	}
	else
	{
		explanation +=
			u8"开启后会申请 Android 所有文件访问权限，并重新扫描该目录；"
			u8"拒绝授权不会影响内置或在线下载的游戏资源";
	}
	drawWrappedDescription(
		explanation,
		{
			dialog.x + 24,
			dialog.y + 68,
			std::max(1, dialog.w - 48),
			std::max(1,
				getExternalResourceConfirmButtonRect().y - dialog.y - 82)
		},
		17,
		0xFFFFFFFF);
}

void ResourceSelectScene::drawResourceInstallOverlay()
{
	const Rect dialog = getResourceInstallDialogRect();
	engine->fillRect(0, 0, rect.w, rect.h, 0, 0, 0, 196);
	engine->fillRect(dialog.x - 3, dialog.y - 3,
		dialog.w + 6, dialog.h + 6, 216, 184, 112, 220);
	engine->fillRect(dialog.x, dialog.y,
		dialog.w, dialog.h, 24, 18, 14, 250);

	std::string title;
	switch (resourceInstallDialogState)
	{
	case ResourceInstallDialogState::ChoosingImportType:
		title = u8"导入资源包";
		break;
	case ResourceInstallDialogState::Confirming:
		if (pendingDownloadUsesMeteredNetwork &&
			pendingMeteredDownloadConfirmed &&
			resourceInstallOperation !=
				ResourceInstallOperation::ResourceRemoval)
		{
			title = u8"再次确认移动网络下载";
			break;
		}
		if (resourceInstallOperation ==
			ResourceInstallOperation::ResourceRemoval)
		{
			title = u8"确认删除游戏资源";
		}
		else if (resourceInstallOperation ==
			ResourceInstallOperation::ResourceImport)
		{
			title = u8"确认导入资源包";
		}
		else if (resourceInstallOperation ==
			ResourceInstallOperation::ProgramDownload)
		{
			const OnlineUpdate::ProgramUpdateCheck update =
				OnlineUpdate::checkProgramUpdate(
					onlineApplicationCatalog,
					JxqyBuildVersion::ProgramUpdateTarget,
					JxqyBuildVersion::EngineVersion);
			title = update.hasUpdate()
				? u8"确认更新主程序" : u8"确认可选重装";
		}
		else if (!pendingResourceInstall.requestedResourceInstalled)
		{
			title = u8"确认下载此游戏";
		}
		else if (pendingResourceInstall.requestedVersionMatches &&
			pendingResourceInstall.requestedDownloadMode ==
				OnlineUpdate::RequestedResourceDownloadMode::ForceFullPackage)
		{
			title = u8"确认重新下载此游戏";
		}
		else if (pendingResourceInstall.requestedResourceInstalled &&
			pendingResourceInstall.requestedDownloadMode ==
				OnlineUpdate::RequestedResourceDownloadMode::ForceFullPackage)
		{
			title = u8"确认使用线上版本";
		}
		else
		{
			title = resourceUpdatePromptedByEntry
				? u8"发现游戏资源更新" : u8"确认更新此游戏";
		}
		break;
	case ResourceInstallDialogState::BrowsingSaves:
		title = u8"存档管理";
		break;
	case ResourceInstallDialogState::ChoosingSaveExport:
		title = u8"导出存档";
		break;
	case ResourceInstallDialogState::ConfirmingSaveImport:
		title = u8"导入存档";
		break;
	case ResourceInstallDialogState::SelectingSaveFile:
	case ResourceInstallDialogState::TransferringSaves:
		title = u8"存档传输";
		break;
	case ResourceInstallDialogState::ConfirmingSaveRemoval:
		title = u8"确认删除存档";
		break;
	case ResourceInstallDialogState::Downloading:
		title = resourceInstallOperation ==
				ResourceInstallOperation::ProgramDownload
			? u8"正在准备主程序"
			: resourceInstallOperation ==
					ResourceInstallOperation::ResourceImport
				? u8"正在校验资源包"
				: u8"正在准备游戏资源";
		break;
	case ResourceInstallDialogState::Cancelling:
		title = resourceInstallOperation ==
				ResourceInstallOperation::ResourceImport
			? u8"正在取消导入" : u8"正在取消下载";
		break;
	case ResourceInstallDialogState::ChoosingDownloadRetention:
		title = u8"下载已停止";
		break;
	case ResourceInstallDialogState::ReadyToRestart:
		title = resourceInstallOperation ==
				ResourceInstallOperation::ProgramDownload
			? u8"主程序准备完成" : u8"资源准备完成";
		break;
	case ResourceInstallDialogState::Completed:
		if (resourceInstallOperation == ResourceInstallOperation::SaveTransfer)
		{
			title = u8"存档操作完成";
		}
		else if (resourceInstallOperation ==
			ResourceInstallOperation::SaveManagement)
		{
			title = u8"存档删除完成";
		}
		else if (resourceInstallOperation ==
			ResourceInstallOperation::ResourceRemoval)
		{
			title = u8"资源删除完成";
		}
		else if (resourceInstallOperation ==
			ResourceInstallOperation::ResourceImport)
		{
			title = u8"资源包导入完成";
		}
		else
		{
			title = u8"资源更新完成";
		}
		break;
	case ResourceInstallDialogState::Failed:
		if (resourceInstallOperation == ResourceInstallOperation::SaveTransfer)
		{
			title = u8"存档操作未完成";
		}
		else if (resourceInstallOperation ==
			ResourceInstallOperation::ProgramDownload)
		{
			title = u8"主程序处理失败";
		}
		else if (resourceInstallOperation ==
			ResourceInstallOperation::ResourceRemoval)
		{
			title = u8"资源删除失败";
		}
		else if (resourceInstallOperation ==
			ResourceInstallOperation::SaveManagement)
		{
			title = u8"存档删除失败";
		}
		else if (resourceInstallOperation ==
			ResourceInstallOperation::ResourceImport)
		{
			title = u8"资源包导入失败";
		}
		else
		{
			title = u8"资源准备失败";
		}
		break;
	case ResourceInstallDialogState::Hidden:
	default:
		return;
	}
	drawCenteredText(title,
		dialog.x + dialog.w / 2,
		dialog.y + 14,
		25, 0xFFFFE7B0, std::max(1, dialog.w - 32), 17);
	engine->fillRect(dialog.x + 16, dialog.y + 50,
		std::max(1, dialog.w - 32), 1, 216, 184, 112, 120);
	if (resourceInstallDialogState ==
		ResourceInstallDialogState::ChoosingImportType)
	{
		drawCenteredText(
			u8"请选择要导入的资源包类型",
			dialog.x + dialog.w / 2,
			dialog.y + 82,
			21, 0xFFFFE7B0, dialog.w - 48, 16);
		drawWrappedDescription(
			u8"请先下载完整游戏包或增量补丁包，再选择对应类型导入。\n\n"
			u8"导入会覆盖现有资源",
			{ dialog.x + 36, dialog.y + 122,
				std::max(1, dialog.w - 72),
				std::max(1,
					getResourceInstallPreviousPageButtonRect().y -
						dialog.y - 142) },
			16, 0xFFFFFFFF);
		return;
	}

	if (resourceInstallDialogState == ResourceInstallDialogState::Confirming)
	{
		if (pendingDownloadUsesMeteredNetwork &&
			pendingMeteredDownloadConfirmed &&
			resourceInstallOperation !=
				ResourceInstallOperation::ResourceRemoval)
		{
			drawCenteredText(
				u8"当前正在使用移动网络",
				dialog.x + dialog.w / 2,
				dialog.y + 86,
				20, 0xFFFFB080, dialog.w - 44, 16);
			drawCenteredText(
				u8"继续后将使用 " + formatByteCount(
					pendingResourceInstall.totalDownloadBytes) +
					u8" 移动数据",
				dialog.x + dialog.w / 2,
				dialog.y + 126,
				17, 0xFFFFFFFF, dialog.w - 44, 14);
			drawCenteredText(
				u8"请再次确认是否继续下载",
				dialog.x + dialog.w / 2,
				dialog.y + 166,
				17, 0xFFBFE2B4, dialog.w - 44, 14);
			return;
		}
		if (resourceInstallOperation ==
			ResourceInstallOperation::ResourceRemoval)
		{
			drawTextLine(
				u8"以下游戏及公共资源会按依赖顺序删除。请选择是否删除相关存档",
				dialog.x + 22, dialog.y + 62, 16, 0xFFFFFFFF,
				std::max(1, dialog.w - 44), 14);
			int lineY = dialog.y + 92;
			const int choiceHintY = getResourceInstallPreviousPageButtonRect().y - 26;
			const int lineCount = std::max(1, (choiceHintY - lineY - 4) / 24);
			const int maximumVisibleEntries = static_cast<int>(pendingResourceRemoval.entries.size()) > lineCount
				? lineCount - 1 : lineCount;
			const int visibleCount = std::min(
				static_cast<int>(pendingResourceRemoval.entries.size()),
				maximumVisibleEntries);
			for (int index = 0; index < visibleCount; index++)
			{
				const ResourceManager::ResourceRemovalEntry& entry =
					pendingResourceRemoval.entries[index];
				std::string line = u8"删除：" + entry.name;
				if (entry.resourceOnly)
				{
					line += u8"（公共资源）";
				}
				if (!entry.version.empty())
				{
					line += u8"    版本：" + entry.version;
				}
				if (entry.saveExists)
				{
					line += u8"    存档：" + entry.saveNamespace;
				}
				drawTextLine(line,
					dialog.x + 26, lineY, 15, 0xFFFFD39A,
					std::max(1, dialog.w - 52), 13);
				lineY += 24;
			}
			if (visibleCount <
				static_cast<int>(pendingResourceRemoval.entries.size()))
			{
				drawTextLine(
					u8"其余 " + std::to_string(
						pendingResourceRemoval.entries.size() - visibleCount) +
						u8" 个资源包也会删除",
					dialog.x + 26, lineY, 14, 0xFFB9AA87,
					std::max(1, dialog.w - 52), 13);
			}
			drawCenteredText(
				u8"必须手动选择一项，程序不会替你决定是否保留存档",
				dialog.x + dialog.w / 2,
				choiceHintY,
				14, 0xFFBFE2B4, dialog.w - 40, 13);
			return;
		}
		if (resourceInstallOperation ==
			ResourceInstallOperation::ProgramDownload)
		{
			const bool compactDialog = dialog.h < 340;
			const ResourceInstallConfirmationItem* item =
				pendingResourceInstall.items.empty()
					? nullptr : &pendingResourceInstall.items.front();
			const OnlineUpdate::ProgramUpdateCheck update =
				OnlineUpdate::checkProgramUpdate(
					onlineApplicationCatalog,
					JxqyBuildVersion::ProgramUpdateTarget,
					JxqyBuildVersion::EngineVersion);
			drawTextLine(
				update.hasUpdate()
					? std::string(u8"线上版本高于当前版本；确认后下载并更新主程序")
					: std::string(
						u8"当前版本不低于线上版本，无需更新；仅在你主动确认时重装线上版本"),
				dialog.x + 22, dialog.y + 62, 15, 0xFFFFFFFF,
				std::max(1, dialog.w - 44), 14);
			int lineY = dialog.y + (compactDialog ? 84 : 96);
			drawTextLine(
				u8"当前：" + std::string(JxqyBuildVersion::EngineVersion) +
					(compactDialog && item != nullptr ? u8" → 线上：" + valueOrUndeclared(item->version) : std::string()),
				dialog.x + 26, lineY, 14, 0xFFD8C59A,
				std::max(1, dialog.w - 52), 14);
			lineY += 22;
			if (item != nullptr)
			{
				if (!compactDialog)
				{
					drawTextLine(
						u8"线上：" + valueOrUndeclared(item->version),
						dialog.x + 26, lineY, 14, 0xFFFFD39A,
						std::max(1, dialog.w - 52), 14);
					lineY += 22;
				}
				drawTextLine(
					u8"平台：" + programTargetDisplayName(
						pendingResourceInstall.requestedGameId),
					dialog.x + 26, lineY, 14, 0xFFB9AA87,
					std::max(1, dialog.w - 52), 14);
				lineY += 22;
			}
			drawTextLine(
				std::string(compactDialog && pendingDownloadUsesMeteredNetwork ? u8"移动数据：" : u8"下载：") + formatByteCount(
					pendingResourceInstall.totalDownloadBytes),
				dialog.x + 26, lineY, 14, 0xFFB9AA87,
				std::max(1, dialog.w - 52), 14);
			lineY += 24;
			if (pendingDownloadUsesMeteredNetwork && !compactDialog)
			{
				drawTextLine(
					u8"当前为移动网络，本次下载会使用 " +
						formatByteCount(
							pendingResourceInstall.totalDownloadBytes) +
						u8" 移动数据",
					dialog.x + 26, lineY, 14, 0xFFFFB080,
					std::max(1, dialog.w - 52), 14);
				lineY += 22;
			}
			if (!compactDialog)
			{
				drawTextLine(u8"主要更新：",
					dialog.x + 26, lineY, 14, 0xFFFFD39A,
					std::max(1, dialog.w - 52), 14);
				lineY += 20;
			}
			const int footerY = getResourceInstallPrimaryButtonRect().y - 28;
			drawWrappedDescription(
				item == nullptr || item->releaseNotes.empty()
					? std::string(u8"未提供当前平台的更新说明")
					: item->releaseNotes,
				{ dialog.x + 38, lineY,
					std::max(1, dialog.w - 64),
					std::max(1, footerY - lineY - 8) },
				14, 0xFFFFFFFF);
			drawTextLine(
				iosProgramUpdatePageAvailable()
					? std::string(
						u8"确认后打开系统浏览器下载页面；游戏不会自行下载或替换主程序")
					: androidProgramPackageInstallAvailable()
					? std::string(
						u8"下载完成后由 Android 系统确认是否允许安装；当前游戏仍可继续")
					: std::string(
						u8"下载完成后仍由你决定是否安装；assets 和 save 不会改变"),
				dialog.x + 26, footerY, 13, 0xFFBFE2B4,
				std::max(1, dialog.w - 52), 12);
			return;
		}
		if (resourceInstallOperation ==
			ResourceInstallOperation::ResourceImport)
		{
			const ResourceInstallConfirmationItem* item =
				pendingResourceInstall.items.empty()
					? nullptr : &pendingResourceInstall.items.front();
			if (item == nullptr)
			{
				drawCenteredText(
					u8"资源包信息不可用",
					dialog.x + dialog.w / 2,
					dialog.y + 112,
					18, 0xFFFFB0A0, dialog.w - 48, 14);
				return;
			}
			drawTextLine(
				item->replacing
					? std::string(
						u8"已存在相同 Game.Id；确认后才会原子替换，失败会恢复原资源")
					: std::string(
						u8"确认后安装到应用专属目录；失败不会改变现有资源"),
				dialog.x + 22, dialog.y + 62, 16,
				item->replacing ? 0xFFFFD39A : 0xFFBFE2B4,
				std::max(1, dialog.w - 44), 14);
			int lineY = dialog.y + 98;
			drawTextLine(
				(resourcePackageImportKind ==
						ResourcePackageImportKind::Incremental
					? std::string(u8"增量：")
					: item->replacing ? std::string(u8"替换：")
						: std::string(u8"新增：")) +
					item->title + u8"    版本：" +
					valueOrUndeclared(item->version),
				dialog.x + 26, lineY, 16, 0xFFFFE7B0,
				std::max(1, dialog.w - 52), 14);
			lineY += 24;
			drawTextLine(
				u8"Game.Id：" + pendingResourceInstall.requestedGameId,
				dialog.x + 38, lineY, 14, 0xFFB9AA87,
				std::max(1, dialog.w - 64), 13);
			lineY += 22;
			drawTextLine(
				u8"目录：assets/" + item->targetDirectoryName + "/",
				dialog.x + 38, lineY, 14, 0xFFB9AA87,
				std::max(1, dialog.w - 64), 13);
			lineY += 22;
			drawTextLine(
				u8"压缩包：" + formatByteCount(
					pendingResourceInstall.totalDownloadBytes),
				dialog.x + 38, lineY, 14, 0xFFB9AA87,
				std::max(1, dialog.w - 64), 13);
			lineY += 28;
			drawWrappedDescription(
				item->releaseNotes,
				{ dialog.x + 38, lineY,
					std::max(1, dialog.w - 64),
					std::max(1,
						getResourceInstallPrimaryButtonRect().y - lineY - 12) },
				14, 0xFFFFFFFF);
			return;
		}
		std::string actionDescription;
		if (!pendingResourceInstall.requestedResourceInstalled)
		{
			actionDescription = u8"将下载此游戏及缺失依赖";
		}
		else if (pendingResourceInstall.requestedDownloadMode ==
			OnlineUpdate::RequestedResourceDownloadMode::ForceFullPackage)
		{
			actionDescription = u8"将重新下载此游戏的当前线上版本";
		}
		else if (pendingResourceInstall.requestedVersionMatches)
		{
			actionDescription = u8"将补齐此游戏及依赖所需的线上制品";
		}
		else
		{
			actionDescription = u8"将更新此游戏及版本不足的依赖";
		}
		if (pendingResourceInstall.includesCommon)
		{
			actionDescription += u8"，并自动更新运行所需文件";
		}
		const std::string summary = actionDescription + u8"；共 " +
			std::to_string(pendingResourceInstall.items.size()) +
			u8" 项、" +
			formatByteCount(pendingResourceInstall.totalDownloadBytes) +
			u8"。下载完成后立即启用并刷新资源列表";
		drawTextLine(summary,
			dialog.x + 22, dialog.y + 62, 16, 0xFFFFFFFF,
			std::max(1, dialog.w - 44), 14);

		const int pageCount = std::max(1,
			(static_cast<int>(pendingResourceInstall.items.size()) +
				ResourceInstallItemsPerPage - 1) /
				ResourceInstallItemsPerPage);
		const int firstItem = resourceInstallConfirmationPage *
			ResourceInstallItemsPerPage;
		const int endItem = std::min(
			static_cast<int>(pendingResourceInstall.items.size()),
			firstItem + ResourceInstallItemsPerPage);
		int lineY = dialog.y + 90;
		if (pendingDownloadUsesMeteredNetwork)
		{
			drawTextLine(
				u8"当前为移动网络，确认后将使用 " +
					formatByteCount(
						pendingResourceInstall.totalDownloadBytes) +
					u8" 移动数据",
				dialog.x + 26, lineY, 14, 0xFFFFB080,
				std::max(1, dialog.w - 52), 14);
			lineY += 22;
		}
		for (int itemIndex = firstItem; itemIndex < endItem; itemIndex++)
		{
			const ResourceInstallConfirmationItem& item =
				pendingResourceInstall.items[itemIndex];
			std::string operationPrefix;
			if (item.artifactKind == OnlineUpdate::ResourceDownloadPlan::
				ArtifactKind::Incremental)
			{
				operationPrefix = u8"增量：";
			}
			else if (item.artifactKind == OnlineUpdate::ResourceDownloadPlan::
				ArtifactKind::FullAndIncremental)
			{
				operationPrefix = u8"完整+增量：";
			}
			else
			{
				operationPrefix = item.replacing ? u8"替换：" : u8"新增：";
			}
			const std::string firstLine = operationPrefix +
				item.title + u8"    版本：" + valueOrUndeclared(item.version);
			drawTextLine(firstLine,
				dialog.x + 26, lineY, 15,
				item.replacing ? 0xFFFFD39A : 0xFFBFE2B4,
				std::max(1, dialog.w - 52), 14);
			lineY += 20;
			drawTextLine(
				u8"目录：assets/" + item.targetDirectoryName + "/",
				dialog.x + 38, lineY, 14, 0xFFB9AA87,
				std::max(1, dialog.w - 64), 14);
			lineY += 24;
			drawTextLine(u8"本项主要更新：",
				dialog.x + 38, lineY, 14, 0xFFFFD39A,
				std::max(1, dialog.w - 64), 14);
			lineY += 20;
			const int notesBottom = pageCount > 1
				? getResourceInstallPreviousPageButtonRect().y - 30
				: getResourceInstallPrimaryButtonRect().y - 16;
			drawWrappedDescription(
				item.releaseNotes.empty()
					? std::string(u8"未提供本项更新说明")
					: item.releaseNotes,
				{ dialog.x + 38, lineY,
					std::max(1, dialog.w - 64),
					std::max(1, notesBottom - lineY) },
				14, 0xFFFFFFFF);
		}
		if (pageCount > 1)
		{
			drawCenteredText(
				u8"第 " + std::to_string(resourceInstallConfirmationPage + 1) +
				u8" / " + std::to_string(pageCount) + u8" 页",
				dialog.x + dialog.w / 2,
				getResourceInstallPreviousPageButtonRect().y - 18,
				14, 0xFFB9AA87, dialog.w - 40, 14);
		}
		return;
	}

	if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingSaveExport ||
		resourceInstallDialogState == ResourceInstallDialogState::ConfirmingSaveImport)
	{
		const bool exporting = resourceInstallDialogState == ResourceInstallDialogState::ChoosingSaveExport;
		drawCenteredText(saveTransferGame.name, dialog.x + dialog.w / 2,
			dialog.y + 60, 18, 0xFFFFE7B0, dialog.w - 56, 14);
		const auto drawLine = [&](const std::string& text, int row, unsigned int color = 0xFFFFFFFF)
		{
			drawTextLine(text, dialog.x + 28, dialog.y + 84 + row * 22,
				15, color, dialog.w - 56, 13);
		};
		if (exporting)
		{
			drawLine(saveExportSlots.empty() ? u8"未找到可导出的存档档位"
				: SavePackage::slotLabel(saveExportSlots[selectedTransferSlot]), 0);
			if (!saveExportSlots.empty()) drawLine(u8"包含档位文件及对应截图", 1);
		}
		else if (pendingSavePackage)
		{
			const auto& slots = pendingSavePackage->slots();
			std::string source = u8"来源：";
			for (std::size_t index = 0; index < slots.size(); ++index)
			{
				if (index != 0) source += u8"、";
				source += slots[index].index == SavePackage::AutomaticSlot ? u8"自动" : std::to_string(slots[index].index);
			}
			drawLine(source, 0);
			const bool sameVersions = std::all_of(slots.begin(), slots.end(), [&](const SavePackage::Slot& slot)
			{
				return slot.engineVersion == slots.front().engineVersion && slot.resourceVersion == slots.front().resourceVersion;
			});
			drawLine(sameVersions ? u8"引擎 " + slots.front().engineVersion + u8" / 资源 " + slots.front().resourceVersion
				: std::string(u8"各档位保存版本不同，均可兼容"), 1);
			drawLine(u8"目标：" + (selectedTransferSlot == SavePackage::AllSlots
				? std::string(u8"按原档位编号导入") : SavePackage::slotLabel(selectedTransferSlot)), 2);
			drawLine(saveImportWillOverwrite ? u8"目标已有存档，确认后覆盖" : u8"目标为空，可直接导入",
				3, saveImportWillOverwrite ? 0xFFFFB0A0 : 0xFFD8C59A);
		}
		return;
	}
	if (resourceInstallDialogState == ResourceInstallDialogState::SelectingSaveFile ||
		resourceInstallDialogState == ResourceInstallDialogState::TransferringSaves)
	{
		drawWrappedDescription(resourceInstallDialogMessage,
			{ dialog.x + 28, dialog.y + 80, dialog.w - 56, dialog.h - 110 }, 18, 0xFFFFFFFF);
		return;
	}
	if (resourceInstallDialogState == ResourceInstallDialogState::BrowsingSaves)
	{
		if (saveNamespaceEntries.empty())
		{
			drawCenteredText(
				saveImportButton->visible ? u8"暂无游戏存档，可从其他设备导入" : u8"暂无游戏存档",
				dialog.x + dialog.w / 2,
				dialog.y + 112,
				18, 0xFFFFFFFF, dialog.w - 48, 14);
			return;
		}
		const ResourceManager::SaveNamespaceInfo& info =
			saveNamespaceEntries[selectedSaveNamespaceIndex];
		const std::string displayName = info.resourceName.empty()
			? std::string(u8"已删除或未识别的游戏") : info.resourceName;
		drawCenteredText(displayName,
			dialog.x + dialog.w / 2, dialog.y + 60,
			20, 0xFFFFE7B0, dialog.w - 48, 14);
		drawCenteredText(
			u8"存档目录：" + info.saveNamespace,
			dialog.x + dialog.w / 2, dialog.y + 86,
			14, 0xFFD8C59A, dialog.w - 48, 14);
		drawCenteredText(
			std::to_string(selectedSaveNamespaceIndex + 1) + "/" + std::to_string(saveNamespaceEntries.size()) +
				u8"  ·  存档槽：" + std::to_string(info.saveSlotCount) +
				u8"    占用：" +
				(info.bytes == std::numeric_limits<std::uint64_t>::max()
					? std::string(u8"大小未知")
					: formatByteCount(info.bytes)),
			dialog.x + dialog.w / 2, dialog.y + 108,
			14, 0xFFB9AA87, dialog.w - 48, 14);
		return;
	}

	if (resourceInstallDialogState ==
		ResourceInstallDialogState::ConfirmingSaveRemoval)
	{
		if (selectedSaveNamespaceIndex >= 0 &&
			selectedSaveNamespaceIndex <
				static_cast<int>(saveNamespaceEntries.size()))
		{
			const ResourceManager::SaveNamespaceInfo& info =
				saveNamespaceEntries[selectedSaveNamespaceIndex];
			drawWrappedDescription(
				u8"将永久删除“" + (info.resourceName.empty() ? info.saveNamespace : info.resourceName) +
					u8"”的全部手动、自动存档及运行记录。\n资源文件和其他游戏存档保留",
				{ dialog.x + 32, dialog.y + 88,
					std::max(1, dialog.w - 64), 120 },
				18, 0xFFFFB0A0);
		}
		return;
	}

	if (resourceInstallDialogState == ResourceInstallDialogState::Downloading ||
		resourceInstallDialogState == ResourceInstallDialogState::Cancelling)
	{
		std::uint64_t completedBytes = 0;
		std::uint64_t totalBytes = pendingResourceInstall.totalDownloadBytes;
		std::size_t packageIndex = 0;
		std::size_t packageCount = pendingResourceInstall.items.size();
		ResourceInstallProgressStage progressStage =
			ResourceInstallProgressStage::Downloading;
		if (resourceInstallWorkerResult != nullptr)
		{
			completedBytes = resourceInstallWorkerResult->completedBytes.load(
				std::memory_order_acquire);
			totalBytes = resourceInstallWorkerResult->totalBytes;
			packageIndex = resourceInstallWorkerResult->packageIndex.load(
				std::memory_order_acquire);
			packageCount = resourceInstallWorkerResult->packageCount;
			progressStage = resourceInstallWorkerResult->progressStage.load(
				std::memory_order_acquire);
		}
		completedBytes = std::min(completedBytes, totalBytes);
		std::string progressMessage = resourceInstallDialogMessage;
		if (resourceInstallDialogState ==
				ResourceInstallDialogState::Downloading)
		{
			if (progressStage ==
				ResourceInstallProgressStage::ValidatingAndExtracting)
			{
				progressMessage = resourceInstallOperation ==
						ResourceInstallOperation::ProgramDownload
					? std::string(u8"下载完成，正在校验并解压主程序")
					: resourceInstallOperation ==
							ResourceInstallOperation::ResourceImport
						? std::string(u8"正在校验并解压所选资源包")
						: std::string(u8"下载完成，正在校验并解压当前资源");
			}
			else if (progressStage == ResourceInstallProgressStage::Staging)
			{
				progressMessage = resourceInstallOperation ==
						ResourceInstallOperation::ResourceImport
					? std::string(u8"正在复制基包、应用增量并准备原子替换")
					: std::string(u8"解压完成，正在启用并刷新资源列表");
			}
		}
		drawCenteredText(progressMessage,
			dialog.x + dialog.w / 2, dialog.y + 88,
			18, 0xFFFFFFFF, dialog.w - 48, 14);
		const std::string progressText =
			formatByteCount(completedBytes) + " / " + formatByteCount(totalBytes) +
			(resourceInstallOperation ==
					ResourceInstallOperation::ProgramDownload
				? std::string(u8"    程序包 ") : std::string(u8"    资源 ")) +
			std::to_string(std::min(packageIndex + 1, packageCount)) +
			" / " + std::to_string(packageCount);
		drawCenteredText(progressText,
			dialog.x + dialog.w / 2, dialog.y + 126,
			16, 0xFFD8C59A, dialog.w - 48, 14);
		const Rect bar =
		{
			dialog.x + 32,
			dialog.y + 164,
			std::max(1, dialog.w - 64),
			18
		};
		engine->fillRect(bar.x, bar.y, bar.w, bar.h, 66, 52, 40, 255);
		const int filledWidth = totalBytes == 0 ? 0 : static_cast<int>(
			static_cast<long double>(completedBytes) * bar.w / totalBytes);
		if (filledWidth > 0)
		{
			engine->fillRect(bar.x, bar.y,
				std::min(bar.w, filledWidth), bar.h,
				210, 170, 88, 255);
		}
		return;
	}

	const Rect messageArea =
	{
		dialog.x + 32,
		dialog.y + 84,
		std::max(1, dialog.w - 64),
		std::max(1,
			getResourceInstallPrimaryButtonRect().y - dialog.y - 104)
	};
	drawWrappedDescription(
		resourceInstallDialogMessage,
		messageArea,
		17,
		resourceInstallDialogState == ResourceInstallDialogState::Failed
			? 0xFFFFB0A0 : 0xFFFFFFFF);
}

int ResourceSelectScene::layoutDetailTitle(int width)
{
	if (selectedDetails.name.empty() || width <= 0)
	{
		return 0;
	}
	const int fontSize = wideDetailLayout ? 20 : 16;
	if (selectedDetails.titleWidth != width || selectedDetails.titleFontSize != fontSize)
	{
		selectedDetails.titleWidth = width;
		selectedDetails.titleFontSize = fontSize;
		selectedDetails.titleStartTime = getTime();
		int lineHeight = fontSize;
		selectedDetails.titleLines = TextLayout::wrapUtf8Text(
			selectedDetails.name, width, [&](const std::string& run)
			{
				int measuredWidth = 0;
				int measuredHeight = 0;
				if (engine != nullptr && engine->measureText(run, fontSize, measuredWidth, measuredHeight))
				{
					lineHeight = std::max(lineHeight, measuredHeight);
					return measuredWidth;
				}
				return static_cast<int>(TextLayout::countUtf8Characters(run)) * fontSize;
			});
		selectedDetails.titleLineHeight = lineHeight;
	}
	const int rows = std::min(DetailTitleRows, static_cast<int>(selectedDetails.titleLines.size()));
	return rows * selectedDetails.titleLineHeight;
}

void ResourceSelectScene::drawResourceDetails()
{
	inlineDescriptionArea = {};
	if (detailArea.w <= 0 || detailArea.h <= 0
		|| selectedDetails.packIndex < 0)
	{
		updateDescriptionScrollbar({}, 0, 1);
		return;
	}

	engine->fillRect(detailArea.x - 1, detailArea.y - 1,
		detailArea.w + 2, detailArea.h + 2, 152, 126, 78, 120);
	engine->fillRect(detailArea.x, detailArea.y,
		detailArea.w, detailArea.h, 24, 20, 18, 226);
	const int lineCount = static_cast<int>(selectedDetails.titleLines.size());
	if (lineCount > 0)
	{
		const int pages = (lineCount + DetailTitleRows - 1) / DetailTitleRows;
		const int firstLine = static_cast<int>(
			((getTime() - selectedDetails.titleStartTime) / DetailTitlePageDuration) % pages) * DetailTitleRows;
		for (int row = 0; row < DetailTitleRows && firstLine + row < lineCount; ++row)
		{
			drawTextLine(selectedDetails.titleLines[firstLine + row], detailTitleArea.x,
				detailTitleArea.y + row * selectedDetails.titleLineHeight,
				selectedDetails.titleFontSize, 0xFFFFF2C8, 0, selectedDetails.titleFontSize);
		}
	}
	drawCover();

	const int textX = coverArea.x + coverArea.w
		+ (wideDetailLayout ? 12 : 10);
	const int textRight = detailBodyArea.x + detailBodyArea.w;
	const int bodyBottom = detailBodyArea.y + detailBodyArea.h;
	int actionLeft = textRight;
	int actionBottom = detailBodyArea.y;
	const std::array<std::shared_ptr<FlatTextButton>, 2> detailButtons =
	{
		onlineActionButton,
		resourceRemoveButton
	};
	for (const auto& button : detailButtons)
	{
		if (button != nullptr && button->visible)
		{
			actionLeft = std::min(actionLeft, button->rect.x - 8);
			actionBottom = std::max(actionBottom, button->rect.y + button->rect.h + 4);
		}
	}
	const std::string author = selectedDetails.author.empty()
		? std::string(u8"作者：未声明") : selectedDetails.author;
	std::string versionComparison;
	if (selectedDetails.onlineOnly)
	{
		versionComparison = u8"线上版本：" + selectedDetails.onlineVersion +
			u8"    当前未安装";
	}
	else if (selectedDetails.onlineAvailable)
	{
		versionComparison = u8"当前版本：" + selectedDetails.version +
			u8"    线上版本：" + selectedDetails.onlineVersion;
	}
	else
	{
		versionComparison = u8"当前版本：" + selectedDetails.version;
	}
	const std::string releaseMetadata =
		u8"ID：" + selectedDetails.resourceId
		+ u8"    发布：" + selectedDetails.releaseDate
		+ (selectedDetails.wasRecentlySelected
			? std::string(u8"    上次选择") : std::string());
	const std::string statusMetadata =
		u8"状态：" + selectedDetails.runStatus;

	int lineY = wideDetailLayout ? actionBottom : detailBodyArea.y;
	const auto drawMetadata = [&](const std::string& text, int fontSize, unsigned int color)
	{
		const int width = (lineY < actionBottom ? actionLeft : textRight) - textX;
		if (width > 0 && lineY + fontSize + 2 <= bodyBottom)
		{
			drawTextLine(text, textX, lineY, fontSize, color, width, 14);
		}
		lineY += fontSize + 4;
	};
	if (!wideDetailLayout)
	{
		drawInlineResourceDescription(
			{ textX, lineY, actionLeft - textX, InlineDescriptionLineHeight }, 0xFFFFF2C8);
		lineY += InlineDescriptionLineHeight;
		if (detailBodyArea.h >= 56)
		{
			drawMetadata(releaseMetadata, 14, 0xFFC4B48E);
		}
		drawMetadata(statusMetadata, 14, 0xFFAAA28E);
		return;
	}
	drawMetadata(author, 15, 0xFFD8C59A);
	drawMetadata(versionComparison, 15, 0xFFD8C59A);
	drawMetadata(releaseMetadata, 14, 0xFFC4B48E);
	drawMetadata(statusMetadata, 14, 0xFFAAA28E);

	const int descriptionY = std::max(
		coverArea.y + coverArea.h + 8, lineY);
	const Rect descriptionArea =
	{
		detailBodyArea.x, descriptionY, detailBodyArea.w,
		std::max(0, bodyBottom - descriptionY)
	};
	drawInlineResourceDescription(descriptionArea, 0xFFB9AA87);
}

void ResourceSelectScene::drawInlineResourceDescription(const Rect& area, unsigned int color)
{
	const int width = area.w - DescriptionScrollbarWidth - DescriptionScrollbarGap;
	if (width <= 0 || area.h < InlineDescriptionLineHeight)
	{
		updateDescriptionScrollbar({}, 0, 1);
		return;
	}
	inlineDescriptionArea = area;
	const int rows = area.h / InlineDescriptionLineHeight;
	auto& details = selectedDetails;
	if (details.descriptionWidth != width || (details.descriptionRows == 1) != (rows == 1))
	{
		details.descriptionWidth = width;
		details.descriptionLines = TextLayout::wrapUtf8Text(
			u8"简介：" + details.description, width, [this](const std::string& line)
			{
				int measuredWidth = 0;
				int measuredHeight = 0;
				return engine->measureText(line, InlineDescriptionFontSize, measuredWidth, measuredHeight)
					? measuredWidth : static_cast<int>(TextLayout::countUtf8Characters(line)) * InlineDescriptionFontSize;
			});
		if (rows == 1)
		{
			auto& lines = details.descriptionLines;
			lines.erase(std::remove_if(lines.begin(), lines.end(), [](const std::string& line)
			{
				return line.find_first_not_of(" \t\r\n") == std::string::npos;
			}), lines.end());
		}
	}
	const int lastFirstLine = details.descriptionPage * details.descriptionRows;
	const int lineCount = static_cast<int>(details.descriptionLines.size());
	details.descriptionRows = rows;
	details.descriptionPageCount = std::max(1,
		(lineCount + details.descriptionRows - 1) / details.descriptionRows);
	details.descriptionPage = std::min(
		lastFirstLine / details.descriptionRows, details.descriptionPageCount - 1);
	const Rect scrollbarArea =
	{
		area.x + area.w - DescriptionScrollbarWidth, area.y,
		DescriptionScrollbarWidth, area.h
	};
	updateDescriptionScrollbar(scrollbarArea, details.descriptionPage,
		resourceList != nullptr && resourceList->activated ? details.descriptionPageCount : 1);
	if (descriptionFocusArea != nullptr && descriptionFocusArea->isFocused())
	{
		engine->fillRect(area.x - 4, area.y, 2, area.h, 224, 190, 116, 208);
	}
	const int firstLine = details.descriptionPage * details.descriptionRows;
	for (int row = 0; row < details.descriptionRows && firstLine + row < lineCount; ++row)
	{
		drawTextLine(details.descriptionLines[firstLine + row],
			area.x, area.y + row * InlineDescriptionLineHeight,
			InlineDescriptionFontSize, color, width, InlineDescriptionFontSize);
	}
}

void ResourceSelectScene::updateDescriptionScrollbar(const Rect& area, int page, int pageCount)
{
	if (descriptionScrollbar == nullptr)
	{
		return;
	}
	const bool available = area.w > 0 && area.h > 0 && pageCount > 1;
	if (!available && descriptionScrollbar->visible)
	{
		descriptionScrollbar->cancelPointerInteraction();
	}
	descriptionScrollbar->visible = available;
	descriptionScrollbar->activated = available;
	descriptionScrollbar->rect = area;
	descriptionScrollbar->setRange(0, pageCount - 1);
	descriptionScrollbar->setMinimumThumbLength(area.h < 30 ? 6 : 20);
	descriptionScrollbar->setPosition(page);
}

void ResourceSelectScene::drawCover()
{
	if (coverArea.w <= 0 || coverArea.h <= 0)
	{
		return;
	}

	engine->fillRect(coverArea.x - 1, coverArea.y - 1,
		coverArea.w + 2, coverArea.h + 2, 176, 145, 88, 180);
	engine->fillRect(coverArea.x, coverArea.y,
		coverArea.w, coverArea.h, 38, 32, 28, 255);

	int imageWidth = 0;
	int imageHeight = 0;
	if (detailCoverImage != nullptr
		&& engine->getImageSize(
			detailCoverImage, imageWidth, imageHeight)
		&& imageWidth > 0 && imageHeight > 0)
	{
		int drawWidth = coverArea.w;
		int drawHeight = static_cast<int>(
			static_cast<long long>(imageHeight) * drawWidth / imageWidth);
		if (drawHeight > coverArea.h)
		{
			drawHeight = coverArea.h;
			drawWidth = static_cast<int>(
				static_cast<long long>(imageWidth) * drawHeight / imageHeight);
		}
		Rect target =
		{
			coverArea.x + (coverArea.w - drawWidth) / 2,
			coverArea.y + (coverArea.h - drawHeight) / 2,
			std::max(1, drawWidth),
			std::max(1, drawHeight)
		};
		engine->drawImage(detailCoverImage, nullptr, &target);
		return;
	}

	drawCenteredText(u8"暂无封面",
		coverArea.x + coverArea.w / 2,
		coverArea.y + std::max(0, (coverArea.h - 14) / 2),
		14, 0xFF9B927F, std::max(1, coverArea.w - 8), 10);
}

void ResourceSelectScene::drawTextLine(
	const std::string& text, int x, int y, int fontSize,
	unsigned int color, int maxWidth, int minimumFontSize)
{
	const CachedTextImage* cached = getCachedTextImage(
		text, fontSize, color, maxWidth, minimumFontSize);
	if (cached != nullptr)
	{
		engine->drawImage(cached->image, x, y);
	}
}

void ResourceSelectScene::drawWrappedDescription(
	const std::string& text, const Rect& target,
	int fontSize, unsigned int color)
{
	if (text.empty() || target.w <= 0 || target.h <= 0)
	{
		return;
	}

	const int lineGap = 2;
	const int lineStep = fontSize + lineGap;
	const int maximumLines = std::max(0, target.h / lineStep);
	if (maximumLines == 0)
	{
		return;
	}
	std::vector<std::string> lines = TextLayout::wrapUtf8Text(
		text, TextLayout::charactersPerLineForWidth(target.w, fontSize));
	const bool truncated =
		static_cast<int>(lines.size()) > maximumLines;
	if (static_cast<int>(lines.size()) > maximumLines)
	{
		lines.resize(static_cast<std::size_t>(maximumLines));
	}
	if (truncated && !lines.empty())
	{
		lines.back() += u8"…";
	}
	for (int lineIndex = 0;
		lineIndex < static_cast<int>(lines.size());
		lineIndex++)
	{
		drawTextLine(lines[lineIndex],
			target.x, target.y + lineIndex * lineStep,
			fontSize, color, target.w, std::max(9, fontSize - 2));
	}
}

const ResourceSelectScene::CachedTextImage* ResourceSelectScene::getCachedTextImage(
	const std::string& text, int fontSize, unsigned int color, int maxWidth, int minimumFontSize)
{
	if (text.empty())
	{
		return nullptr;
	}

	int drawSize = fontSize;
	_shared_image image = nullptr;
	int textWidth = 0;
	int textHeight = 0;
	minimumFontSize = std::max(1, std::min(fontSize, minimumFontSize));
	const std::string cacheKey = text + "\n" + std::to_string(fontSize) + "\n" +
		std::to_string(color) + "\n" + std::to_string(maxWidth) + "\n" +
		std::to_string(minimumFontSize);
	const auto cacheIterator = textCache.find(cacheKey);
	if (cacheIterator != textCache.end())
	{
		return cacheIterator->second.image != nullptr ? &cacheIterator->second : nullptr;
	}

	while (true)
	{
		image = engine->createText(text, drawSize, color);
		if (image == nullptr || !engine->getImageSize(image, textWidth, textHeight))
		{
			return nullptr;
		}
		if (maxWidth <= 0 || textWidth <= maxWidth || drawSize <= minimumFontSize)
		{
			break;
		}
		drawSize = std::max(minimumFontSize, drawSize - 2);
	}
	if (maxWidth > 0 && textWidth > maxWidth)
	{
		std::vector<size_t> characterEnds;
		for (size_t offset = 0; offset < text.size();)
		{
			offset++;
			while (offset < text.size()
				&& (static_cast<unsigned char>(text[offset]) & 0xC0) == 0x80)
			{
				offset++;
			}
			characterEnds.push_back(offset);
		}

		const std::string ellipsis = u8"…";
		_shared_image fittedImage = nullptr;
		int fittedWidth = 0;
		int fittedHeight = 0;
		int low = 0;
		int high = static_cast<int>(characterEnds.size());
		while (low <= high)
		{
			const int characterCount = low + (high - low) / 2;
			const size_t prefixLength = characterCount > 0 ? characterEnds[characterCount - 1] : 0;
			const std::string candidate = text.substr(0, prefixLength) + ellipsis;
			_shared_image candidateImage = engine->createText(candidate, drawSize, color);
			int candidateWidth = 0;
			int candidateHeight = 0;
			if (candidateImage == nullptr
				|| !engine->getImageSize(candidateImage, candidateWidth, candidateHeight))
			{
				return nullptr;
			}
			if (candidateWidth <= maxWidth)
			{
				fittedImage = candidateImage;
				fittedWidth = candidateWidth;
				fittedHeight = candidateHeight;
				low = characterCount + 1;
			}
			else
			{
				high = characterCount - 1;
			}
		}
		if (fittedImage == nullptr)
		{
			return nullptr;
		}
		image = fittedImage;
		textWidth = fittedWidth;
		textHeight = fittedHeight;
	}

	CachedTextImage cached;
	cached.image = image;
	cached.width = textWidth;
	cached.height = textHeight;
	const auto inserted = textCache.emplace(cacheKey, cached);
	return &inserted.first->second;
}

void ResourceSelectScene::drawCenteredText(const std::string& text, int centerX, int y,
	int fontSize, unsigned int color, int maxWidth, int minimumFontSize)
{
	const CachedTextImage* cached = getCachedTextImage(
		text, fontSize, color, maxWidth, minimumFontSize);
	if (cached != nullptr)
	{
		engine->drawImage(cached->image, centerX - cached->width / 2, y);
	}
}

void ResourceSelectScene::onChildCallBack(PElement child)
{
	if (child == nullptr)
	{
		return;
	}
	const unsigned int childResult = child->getResult();
	if (child == descriptionScrollbar)
	{
		if ((childResult & erScrollbarSlided) != 0)
		{
			hideSemanticFocus();
			turnInlineResourceDescriptionPage(
				descriptionScrollbar->getPosition() - selectedDetails.descriptionPage);
		}
		return;
	}
	if ((childResult & erClick) == 0)
	{
		return;
	}
	if (child == saveExportButton)
	{
		chooseSaveExport();
		return;
	}
	if (child == saveImportButton)
	{
		selectSaveFile(false);
		return;
	}
	if (child == exitButton)
	{
		exitApplication();
		return;
	}
	if (child == cheatHelpButton)
	{
		showCheatHelp(false);
		return;
	}
	if (child == checkUpdatesButton)
	{
		activateCheckUpdatesButton();
		return;
	}
	if (child == programActionButton)
	{
		activateProgramActionButton();
		return;
	}
	if (child == onlineActionButton)
	{
		beginResourceDownloadConfirmation();
		return;
	}
	if (child == resourceRemoveButton)
	{
		beginResourceRemovalConfirmation();
		return;
	}
	if (child == saveManagementButton)
	{
		beginSaveManagement();
		return;
	}
	if (child == displaySettingsButton)
	{
		showDisplaySettings(false);
		return;
	}
	for (int row = 0; row < DisplaySettingsRowCount; row++)
	{
		if (child == displaySettingsPreviousButtons[row])
		{
			cycleDisplaySetting(row, -1);
			return;
		}
		if (child == displaySettingsNextButtons[row])
		{
			cycleDisplaySetting(row, 1);
			return;
		}
	}
	if (child == displaySettingsApplyButton)
	{
		applyPendingDisplaySettings();
		return;
	}
	if (child == displaySettingsDefaultButton)
	{
		resetPendingDisplaySettings();
		return;
	}
	if (child == displaySettingsBackButton)
	{
		hideDisplaySettings(false);
		return;
	}
	if (child == displaySettingsClearCacheButton)
	{
		clearDownloadCache();
		return;
	}
	if (child == cheatHelpCloseButton)
	{
		hideCheatHelp(false);
		return;
	}
	if (child == externalResourceConfirmButton)
	{
		confirmExternalResourceDialog();
		return;
	}
	if (child == externalResourceCancelButton)
	{
		hideExternalResourceDialog(false);
		return;
	}
	if (child == resourceInstallPrimaryButton)
	{
		activateResourceDialogPrimary();
		return;
	}
	if (child == resourceInstallSecondaryButton)
	{
		activateResourceDialogSecondary();
		return;
	}
	if (child == resourceInstallBackButton)
	{
		dismissResourceInstallDialog();
		return;
	}
	if (child == resourceInstallPreviousPageButton)
	{
		moveResourceInstallConfirmationPage(-1);
		return;
	}
	if (child == resourceInstallNextPageButton)
	{
		moveResourceInstallConfirmationPage(1);
		return;
	}
	if (child == resourceList)
	{
		confirmSelection();
		return;
	}
	if (child == enableExternalButton)
	{
		if (externalResourceToggleAvailable())
		{
			showExternalResourceDialog(false);
		}
		else
		{
			showResourcePackageImportMenu();
		}
		return;
	}
	for (int linkIndex = 0; linkIndex < static_cast<int>(externalLinkButtons.size()); linkIndex++)
	{
		if (child == externalLinkButtons[linkIndex])
		{
			openExternalLink(linkIndex);
			return;
		}
	}
}

void ResourceSelectScene::turnInlineResourceDescriptionPage(int offset)
{
	auto& details = selectedDetails;
	details.descriptionPage = clampInt(details.descriptionPage + offset,
		0, details.descriptionPageCount - 1);
	if (descriptionScrollbar != nullptr)
	{
		descriptionScrollbar->setPosition(details.descriptionPage);
	}
}

bool ResourceSelectScene::onHandleMouseWheel(AEvent& event)
{
	const Rect& area = inlineDescriptionArea;
	if (resourceList == nullptr || !resourceList->activated ||
		event.eventX < area.x || event.eventX >= area.x + area.w ||
		event.eventY < area.y || event.eventY >= area.y + area.h)
	{
		return false;
	}
	hideSemanticFocus();
	const int delta = static_cast<int>(event.eventData);
	if (delta != 0)
	{
		turnInlineResourceDescriptionPage(delta > 0 ? 1 : -1);
	}
	return true;
}

bool ResourceSelectScene::handleResourceDescriptionTouch(AEvent& event)
{
	if (event.eventType == ET_FINGERDOWN)
	{
		if (descriptionScrollbar != nullptr && descriptionScrollbar->visible &&
			descriptionScrollbar->rect.PointInRect(event.eventX, event.eventY))
		{
			return true;
		}
		if (resourceList == nullptr || !resourceList->activated ||
			!inlineDescriptionArea.PointInRect(event.eventX, event.eventY))
		{
			return false;
		}
		if (descriptionTouchId == TOUCH_UNTOUCHEDID)
		{
			descriptionTouchId = event.eventData;
			descriptionTouchStart = { event.eventX, event.eventY };
		}
		return true;
	}
	if (descriptionTouchId == TOUCH_UNTOUCHEDID || event.eventData != descriptionTouchId)
	{
		return false;
	}
	if (event.eventType == ET_FINGERUP)
	{
		descriptionTouchId = TOUCH_UNTOUCHEDID;
		const int deltaY = descriptionTouchStart.y - event.eventY;
		const int deltaX = descriptionTouchStart.x - event.eventX;
		if (event.eventX >= 0 && event.eventY >= 0 &&
			std::abs(deltaY) >= DescriptionSwipeThreshold && std::abs(deltaY) > std::abs(deltaX))
		{
			turnInlineResourceDescriptionPage(deltaY > 0 ? 1 : -1);
		}
		return true;
	}
	return event.eventType == ET_FINGERMOTION;
}

bool ResourceSelectScene::onPointerInteractionCanceled(EventTouchID pointerId)
{
	if (descriptionTouchId == TOUCH_UNTOUCHEDID || pointerId != descriptionTouchId)
	{
		return false;
	}
	descriptionTouchId = TOUCH_UNTOUCHEDID;
	return true;
}

void ResourceSelectScene::onAllPointerInteractionsCanceled()
{
	descriptionTouchId = TOUCH_UNTOUCHEDID;
}

bool ResourceSelectScene::onHandleEvent(AEvent& event)
{
	if (isPointerTakeoverEvent(event))
	{
		hideSemanticFocus();
	}
	if (handleResourceDescriptionTouch(event))
	{
		return true;
	}
	// 零包时不直接退出场景：用户仍可检查线上资源或主程序版本。
	// 只有窗口关闭/退出请求才结束场景。
	if (event.eventType == ET_QUIT || event.eventType == ET_WINDOWCLOSE)
	{
		if (resourceInstallRunner != nullptr)
		{
			resourceInstallRunner->requestCancellation();
		}
		stop(erExit);
		return true;
	}

	if (resourceList != nullptr)
	{
		dispatchingKeyboardUIAction = event.eventType == ET_KEYDOWN;
		const bool keyboardActionHandled = dispatchKeyboardUIAction(event, *this);
		dispatchingKeyboardUIAction = false;
		if (keyboardActionHandled)
		{
			return true;
		}
	}
	return cheatHelpVisible || externalResourceDialogVisible ||
		displaySettingsVisible ||
		resourcePackageImportSelectionPending ||
		resourceInstallDialogState != ResourceInstallDialogState::Hidden;
}

bool ResourceSelectScene::onHandleUIAction(UIAction action)
{
	keyboardSemanticFocus = dispatchingKeyboardUIAction;
	if (resourceInstallDialogState == ResourceInstallDialogState::SelectingSaveFile ||
		resourceInstallDialogState == ResourceInstallDialogState::TransferringSaves) return true;
	if (resourcePackageImportSelectionPending)
	{
		return true;
	}
	if (displaySettingsVisible)
	{
		if (action == UIAction::Cancel)
		{
			hideDisplaySettings(true);
			return true;
		}
		if (!restoreSemanticFocus())
		{
			return false;
		}
		const bool handled = focusManager.handleAction(action);
		updateFocusPresentation();
		return handled;
	}
	if (cheatHelpVisible)
	{
		if (action == UIAction::Confirm || action == UIAction::Cancel)
		{
			hideCheatHelp(true);
		}
		return true;
	}
	if (externalResourceDialogVisible)
	{
		if (action == UIAction::Cancel)
		{
			hideExternalResourceDialog(true);
			return true;
		}
		if (!restoreSemanticFocus())
		{
			return false;
		}
		const bool handled = focusManager.handleAction(action);
		updateFocusPresentation();
		return handled;
	}
	if (resourceInstallDialogState != ResourceInstallDialogState::Hidden)
	{
		if (resourceInstallDialogState ==
				ResourceInstallDialogState::Confirming ||
			resourceInstallDialogState ==
				ResourceInstallDialogState::BrowsingSaves ||
			resourceInstallDialogState == ResourceInstallDialogState::ChoosingSaveExport ||
			resourceInstallDialogState == ResourceInstallDialogState::ConfirmingSaveImport)
		{
			if (action == UIAction::PagePrevious ||
				action == UIAction::PanelPrevious)
			{
				moveResourceInstallConfirmationPage(-1);
				return true;
			}
			if (action == UIAction::PageNext ||
				action == UIAction::PanelNext)
			{
				moveResourceInstallConfirmationPage(1);
				return true;
			}
		}
		if (action == UIAction::Cancel)
		{
			if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingDownloadRetention)
			{
				finishDownloadCancellation(false);
				return true;
			}
			if (resourceInstallDialogState ==
				ResourceInstallDialogState::ChoosingImportType)
			{
				dismissResourceInstallDialog();
				return true;
			}
			if (resourceInstallDialogState ==
					ResourceInstallDialogState::Confirming &&
				resourceInstallOperation ==
					ResourceInstallOperation::OnlineDownload &&
				resourceUpdatePromptedByEntry &&
				!(pendingDownloadUsesMeteredNetwork &&
					pendingMeteredDownloadConfirmed))
			{
				dismissResourceInstallDialog();
				return true;
			}
			activateResourceDialogSecondary();
			return true;
		}
		if (!restoreSemanticFocus())
		{
			return false;
		}
		const bool handled = focusManager.handleAction(action);
		updateFocusPresentation();
		return handled;
	}
	if (!restoreSemanticFocus())
	{
		return false;
	}
	if (focusManager.getFocusedNodeId() == "resource-description")
	{
		switch (action)
		{
		case UIAction::PagePrevious:
		case UIAction::PanelPrevious:
		case UIAction::ScrollUp:
		case UIAction::NavigateUp:
			turnInlineResourceDescriptionPage(-1);
			break;
		case UIAction::PageNext:
		case UIAction::PanelNext:
		case UIAction::ScrollDown:
		case UIAction::NavigateDown:
			turnInlineResourceDescriptionPage(1);
			break;
		case UIAction::Confirm:
		case UIAction::Cancel:
		case UIAction::NavigateLeft:
			semanticFocusVisible = focusManager.focusNode("resource-list");
			descriptionFocusArea->activated = false;
			updateFocusPresentation();
			break;
		default:
			break;
		}
		return true;
	}
	if (action == UIAction::Details && selectedDetails.packIndex >= 0 &&
		descriptionFocusArea != nullptr && resourceList != nullptr && resourceList->activated)
	{
		descriptionFocusArea->activated = true;
		semanticFocusVisible = focusManager.focusNode("resource-description");
		descriptionFocusArea->activated = semanticFocusVisible;
		updateFocusPresentation();
		return semanticFocusVisible;
	}
	const bool handled = focusManager.handleAction(action);
	updateFocusPresentation();
	return handled;
}

void ResourceSelectScene::onWindowResize(int width, int height)
{
	rect.w = width;
	rect.h = height;
	textCache.clear();
	selectedDetails.titleWidth = 0;
	selectedDetails.descriptionWidth = 0;
	inlineDescriptionArea = {};
	descriptionTouchId = TOUCH_UNTOUCHEDID;
	updateDescriptionScrollbar({}, 0, 1);
	if (displaySettingsVisible && engine != nullptr &&
		pendingDisplaySettings.fullScreenMode == FullScreenMode::window)
	{
		const DesktopDisplaySettings actualSettings =
			engine->getDesktopDisplaySettings();
		if (actualSettings.fullScreenMode == FullScreenMode::window)
		{
			pendingDisplaySettings.width = actualSettings.width;
			pendingDisplaySettings.height = actualSettings.height;
			rebuildDisplayResolutionOptions();
		}
	}
	updateLayout(width, height);
}

void ResourceSelectScene::onExit()
{
	freeResource();
}
