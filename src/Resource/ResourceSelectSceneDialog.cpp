#include "ResourceSelectScene.h"
#include "ResourceDisplayText.h"
#include "../Engine/Engine.h"
#include "../Component/TextLayout.h"
#include "../JxqyEngineVersion.h"
#include "../Update/ResourceDownloadPlanner.h"
#include <algorithm>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

using ResourceDisplay::formatByteCount;
using ResourceDisplay::valueOrUndeclared;

namespace
{
constexpr int InstalledUpdateRowHeight = 30;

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

struct ResourceSelectScene::InstallButtonLayout
{
	Rect primary;
	Rect secondary;
	Rect back;
	Rect previous;
	Rect next;
	Rect saveExport;
	Rect saveImport;
	int pageFontSize = 16;
};

ResourceSelectScene::InstallButtonLayout ResourceSelectScene::getInstallButtonLayout() const
{
	const Rect dialog = getResourceInstallDialogRect();
	const bool hasPrimary = resourceInstallPrimaryButton && resourceInstallPrimaryButton->visible;
	const bool hasSecondary = resourceInstallSecondaryButton && resourceInstallSecondaryButton->visible;
	const bool hasBack = resourceInstallBackButton && resourceInstallBackButton->visible;
	const bool browsingSaves = resourceInstallDialogState == ResourceInstallDialogState::BrowsingSaves;
	const bool choosingSavePolicy = resourceInstallDialogState == ResourceInstallDialogState::Confirming &&
		resourceInstallOperation == ResourceInstallOperation::ResourceRemoval;
	const int count = hasPrimary + hasSecondary + hasBack;
	const int columns = std::max(2, count);
	const int gap = 12;
	const int rowGap = 8;
	const int bottom = dialog.y + dialog.h - 14;
	const int width = std::max(1, std::min(160, (dialog.w - 48 - gap * (columns - 1)) / columns));
	// Keep the three save rows below the game details, even with the controller hint bar.
	const int availableHeight = browsingSaves ? (bottom - dialog.y - 132 - 2 * rowGap) / 3 : dialog.h - 16;
	const int height = std::clamp(availableHeight, 1, 42);
	const int y = bottom - height;
	const int center = dialog.x + dialog.w / 2;
	const int first = dialog.x + (dialog.w - width * count - gap * (count - 1)) / 2;
	const int stride = width + gap;
	const int above = y - height - rowGap;

	InstallButtonLayout layout{};
	layout.primary = { first, y, width, height };
	layout.secondary = { first + hasPrimary * stride, y, width, height };
	layout.back = { first + (hasPrimary + hasSecondary) * stride, y, width, height };
	layout.saveExport = { first, above, width, height };
	layout.saveImport = { first + stride, above, width, height };
	if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingImportType)
	{
		layout.previous = { dialog.x + (dialog.w - width) / 2, above, width, height };
		layout.pageFontSize = 19;
	}
	else if (browsingSaves || choosingSavePolicy)
	{
		const int pageY = browsingSaves ? std::min(dialog.y + 144, above - height - rowGap) : above;
		layout.previous = { first, pageY, width, height };
		layout.next = { first + stride, pageY, width, height };
		layout.pageFontSize = 19;
	}
	else
	{
		const int pageWidth = std::max(1, std::min(96, (dialog.w - 48) / 2));
		layout.previous = { center - pageWidth - gap / 2, y - 38, pageWidth, 30 };
		layout.next = { center + gap / 2, y - 38, pageWidth, 30 };
	}
	return layout;
}

Rect ResourceSelectScene::getResourceInstallPrimaryButtonRect() const
{
	return getInstallButtonLayout().primary;
}

Rect ResourceSelectScene::getResourceInstallPreviousPageButtonRect() const
{
	return getInstallButtonLayout().previous;
}

void ResourceSelectScene::refreshResourceInstallDialogControls()
{
	if (resourceInstallDialogState != ResourceInstallDialogState::Downloading &&
		resourceInstallDialogState != ResourceInstallDialogState::Cancelling)
	{
		installProgressCache = {};
	}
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
		if (visible && (!button->visible || button->activated != activated))
		{
			button->setStyle(makeHeaderActionButtonStyle(activated));
		}
		button->visible = visible;
		button->activated = activated;
	};
	const bool entryBackAvailable =
		resourceInstallDialogState == ResourceInstallDialogState::Confirming &&
		resourceInstallOperation == ResourceInstallOperation::OnlineDownload &&
		(resourceUpdatePromptedByEntry || pendingResourceInstall.updateInstalled) &&
		!(pendingDownloadUsesMeteredNetwork && pendingMeteredDownloadConfirmed);
	resourceInstallBackButton->setUTF8Str(pendingResourceInstall.updateInstalled ? u8"重新检查" : u8"返回");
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
	}
	struct Action
	{
		std::string label;
		bool visible = false;
		bool activated = false;
	};
	Action primary, secondary, previous, next;
	if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingImportType)
	{
		primary.label = u8"导入完整包";
		secondary.label = u8"导入增量包";
		previous.label = u8"返回";
		primary.visible = true;
		primary.activated = true;
		secondary.visible = true;
		secondary.activated = true;
		previous.visible = true;
		previous.activated = true;
	}
	else if (resourceInstallDialogState == ResourceInstallDialogState::Confirming)
	{
		if (resourceInstallOperation ==
			ResourceInstallOperation::ResourceRemoval)
		{
			primary.label = u8"确认删除";
			previous.label =
				pendingResourceRemovalSavePolicy ==
						ResourceManager::ResourceRemovalSavePolicy::Delete
					? u8"● 删除存档" : u8"○ 删除存档";
			next.label =
				pendingResourceRemovalSavePolicy ==
						ResourceManager::ResourceRemovalSavePolicy::Preserve
					? u8"● 保留存档" : u8"○ 保留存档";
			primary.activated = pendingResourceRemovalSavePolicy !=
				ResourceManager::ResourceRemovalSavePolicy::Unselected;
			previous.visible = true;
			previous.activated = true;
			next.visible = true;
			next.activated = true;
		}
		else
		{
			if (pendingDownloadUsesMeteredNetwork &&
				pendingMeteredDownloadConfirmed)
			{
				primary.label = u8"继续下载";
			}
			else if (resourceInstallOperation ==
				ResourceInstallOperation::ProgramDownload)
			{
#if defined(__APPLE__) && TARGET_OS_IOS
				primary.label = u8"打开下载页面";
#else
				const OnlineUpdate::ProgramUpdateCheck update =
					OnlineUpdate::checkProgramUpdate(
						onlineApplicationCatalog,
						JxqyBuildVersion::ProgramUpdateTarget,
						JxqyBuildVersion::EngineVersion);
				primary.label =
					update.hasUpdate() ? u8"下载并更新" : u8"确认重装";
#endif
			}
			else if (resourceInstallOperation ==
				ResourceInstallOperation::ResourceImport)
			{
				const bool replacing =
					!pendingResourceInstall.items.empty() &&
					pendingResourceInstall.items.front().replacing;
				primary.label =
					replacing ? u8"确认替换" : u8"确认导入";
			}
			else
			{
				primary.label =
					pendingResourceInstall.updateInstalled ? u8"开始更新" : resourceUpdatePromptedByEntry
						? u8"更新此游戏" : u8"开始下载";
			}
			previous.label = u8"上一页";
			next.label = u8"下一页";
			primary.activated = true;
			const int itemsPerPage = resourceInstallItemsPerPage();
			const int pageCount = std::max(1, (static_cast<int>(pendingResourceInstall.items.size()) + itemsPerPage - 1) / itemsPerPage);
			resourceInstallConfirmationPage = std::min(resourceInstallConfirmationPage, pageCount - 1);
			previous.visible = pageCount > 1;
			previous.activated =
				resourceInstallConfirmationPage > 0;
			next.visible = pageCount > 1;
			next.activated =
				resourceInstallConfirmationPage + 1 < pageCount;
		}
		secondary.label =
			pendingDownloadUsesMeteredNetwork &&
					pendingMeteredDownloadConfirmed
				? u8"返回"
				: resourceInstallOperation ==
						ResourceInstallOperation::ProgramDownload &&
					iosProgramUpdatePageAvailable()
					? u8"继续游戏"
				: resourceUpdatePromptedByEntry
					? u8"仍然进入" : u8"取消";
		primary.visible = true;
		secondary.visible = true;
		secondary.activated = true;
	}
	else if (resourceInstallDialogState ==
		ResourceInstallDialogState::BrowsingSaves)
	{
		primary.label = u8"删除全部存档";
		secondary.label = u8"关闭";
		previous.label = u8"上一游戏";
		next.label = u8"下一游戏";
		primary.visible = true;
		primary.activated = !saveNamespaceEntries.empty();
		secondary.visible = true;
		secondary.activated = true;
		previous.visible = saveNamespaceEntries.size() > 1;
		previous.activated = selectedSaveNamespaceIndex > 0;
		next.visible = saveNamespaceEntries.size() > 1;
		next.activated = selectedSaveNamespaceIndex + 1 <
			static_cast<int>(saveNamespaceEntries.size());
	}
	else if (resourceInstallDialogState ==
		ResourceInstallDialogState::ConfirmingSaveRemoval)
	{
		primary.label = u8"确认删除";
		secondary.label = u8"返回";
		primary.visible = true;
		primary.activated = true;
		secondary.visible = true;
		secondary.activated = true;
	}
	else if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingSaveExport ||
		resourceInstallDialogState == ResourceInstallDialogState::ConfirmingSaveImport)
	{
		const bool exporting = resourceInstallDialogState == ResourceInstallDialogState::ChoosingSaveExport;
		primary.label = exporting ? u8"导出存档"
			: saveImportWillOverwrite ? u8"确认覆盖并导入" : u8"确认导入";
		secondary.label = u8"返回";
		previous.label = u8"上一档位";
		next.label = u8"下一档位";
		primary.visible = secondary.visible = secondary.activated = true;
		primary.activated = !exporting || !saveExportSlots.empty();
		previous.visible = next.visible = exporting ? saveExportSlots.size() > 1
			: pendingSavePackage && pendingSavePackage->slots().size() == 1;
		previous.activated = next.activated = previous.visible;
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
		secondary.label =
			resourceInstallOperation == ResourceInstallOperation::ResourceImport
				? u8"取消导入" : u8"取消下载";
		secondary.visible = true;
		secondary.activated = true;
	}
	else if (resourceInstallDialogState ==
		ResourceInstallDialogState::Cancelling)
	{
		secondary.label = u8"正在取消";
		secondary.visible = true;
	}
	else if (resourceInstallDialogState == ResourceInstallDialogState::ChoosingDownloadRetention)
	{
		primary.label = u8"保留进度";
		secondary.label = u8"取消并清理";
		primary.visible = primary.activated = secondary.visible = secondary.activated = true;
	}
	else if (resourceInstallDialogState ==
		ResourceInstallDialogState::ReadyToRestart)
	{
		if (resourceInstallOperation ==
			ResourceInstallOperation::ProgramDownload)
		{
			if (androidProgramPackageInstallAvailable())
			{
				primary.label = u8"打开安装确认";
			}
			else if (iosProgramUpdatePageAvailable())
			{
				primary.label = u8"打开下载页面";
			}
			else if (macProgramUpdateAvailable())
			{
				primary.label = u8"检查并安装";
			}
			else
			{
				primary.label = u8"安装并退出";
			}
		}
		else
		{
			primary.label = u8"退出游戏";
		}
		secondary.label =
			resourceInstallOperation ==
					ResourceInstallOperation::ProgramDownload
				? u8"继续游戏" : u8"稍后重启";
		primary.visible = true;
		primary.activated = true;
		secondary.visible = true;
		secondary.activated = true;
	}
	else if (resourceInstallDialogState != ResourceInstallDialogState::Hidden)
	{
		primary.label = resourceInstallOperation == ResourceInstallOperation::SaveTransfer
			? u8"返回存档管理" : u8"关闭";
		primary.visible = true;
		primary.activated = true;
		if (pendingResourceInstall.updateInstalled && resourceInstallDialogState == ResourceInstallDialogState::Failed)
		{
			secondary.label = u8"重试剩余项目";
			secondary.visible = secondary.activated = true;
		}
	}

	const auto apply = [&](const std::shared_ptr<FlatTextButton>& button, const Action& action)
	{
		if (!action.label.empty()) button->setUTF8Str(action.label);
		setButtonAvailability(button, action.visible, action.activated);
	};
	apply(resourceInstallPrimaryButton, primary);
	apply(resourceInstallSecondaryButton, secondary);
	apply(resourceInstallPreviousPageButton, previous);
	apply(resourceInstallNextPageButton, next);

	const auto layout = getInstallButtonLayout();
	resourceInstallPrimaryButton->rect = layout.primary;
	resourceInstallSecondaryButton->rect = layout.secondary;
	resourceInstallBackButton->rect = layout.back;
	resourceInstallPreviousPageButton->setFontSize(layout.pageFontSize);
	resourceInstallNextPageButton->setFontSize(layout.pageFontSize);
	resourceInstallPreviousPageButton->rect = layout.previous;
	resourceInstallNextPageButton->rect = layout.next;
	if (saveExportButton && saveImportButton)
	{
		saveExportButton->rect = layout.saveExport;
		saveImportButton->rect = layout.saveImport;
	}
}

int ResourceSelectScene::resourceInstallItemsPerPage() const
{
	if (!pendingResourceInstall.updateInstalled) return 1;
	const int firstRowY = getResourceInstallDialogRect().y + 90 + (pendingDownloadUsesMeteredNetwork ? 22 : 0);
	const int bottom = getResourceInstallPreviousPageButtonRect().y - 22;
	return std::max(1, (bottom - firstRowY) / InstalledUpdateRowHeight);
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
	const int itemsPerPage = resourceInstallItemsPerPage();
	const int pageCount = std::max(1, (static_cast<int>(pendingResourceInstall.items.size()) + itemsPerPage - 1) / itemsPerPage);
	resourceInstallConfirmationPage = std::clamp(
		resourceInstallConfirmationPage + offset, 0, pageCount - 1);
	refreshResourceInstallDialogControls();
}

void ResourceSelectScene::configureInstallDialogFocus()
{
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
					return focusManager.focusNode("save-export") || focusManager.focusNode("save-import") ||
						focusManager.focusNode("install-previous") || focusManager.focusNode("install-next");
				return focusManager.focusNode("install-previous");
			}
			return false;
		});
	focusManager.addNode(
		"install-secondary",
		resourceInstallSecondaryButton,
		{ "resource-install-actions", 1, 0 },
		[this]()
		{
			activateResourceDialogSecondary();
		},
		[this]()
		{
			activateResourceDialogSecondary();
		},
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
					return focusManager.focusNode("save-import") || focusManager.focusNode("install-next") ||
						focusManager.focusNode("install-previous");
				return focusManager.focusNode("install-next");
			}
			return false;
		});
	focusManager.addNode(
		"install-back",
		resourceInstallBackButton,
		{ "resource-install-actions", 2, 0 },
		[this]()
		{
			activateResourceDialogBack();
		},
		[this]()
		{
			dismissResourceInstallDialog();
		},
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
		[this]()
		{
			moveResourceInstallConfirmationPage(-1);
		},
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Right)
			{
				return focusManager.focusNode("install-next");
			}
			if (direction == UIFocusDirection::Down)
			{
				if (resourceInstallDialogState == ResourceInstallDialogState::BrowsingSaves)
					return focusManager.focusNode("save-export") || focusManager.focusNode("save-import") ||
						focusManager.focusNode("install-primary");
				return focusManager.focusNode("install-primary");
			}
			return false;
		});
	focusManager.addNode(
		"install-next",
		resourceInstallNextPageButton,
		{ "resource-install-pages", 1, 0 },
		[this]()
		{
			moveResourceInstallConfirmationPage(1);
		},
		UIFocusManager::ActionHandler(),
		[this](UIFocusDirection direction)
		{
			if (direction == UIFocusDirection::Left)
			{
				return focusManager.focusNode("install-previous");
			}
			if (direction == UIFocusDirection::Down)
			{
				if (resourceInstallDialogState == ResourceInstallDialogState::BrowsingSaves)
					return focusManager.focusNode("save-import") || focusManager.focusNode("install-secondary");
				return focusManager.focusNode("install-secondary");
			}
			return false;
		});
}

void ResourceSelectScene::drawResourceInstallOverlay()
{
	const Rect dialog = getResourceInstallDialogRect();
	const auto layout = getInstallButtonLayout();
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
		else if (pendingResourceInstall.updateInstalled)
		{
			title = u8"更新已装资源";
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
		const int backTop = layout.previous.y;
		// Reserve four lines for the wrapped instructions, blank line and overwrite warning.
		const bool compact = backTop - dialog.y < 122 + 4 * 18 + 8;
		const int descriptionTop = dialog.y + (compact ? 90 : 122);
		drawCenteredText(
			u8"请选择要导入的资源包类型",
			dialog.x + dialog.w / 2,
			dialog.y + (compact ? 60 : 82),
			21, 0xFFFFE7B0, dialog.w - 48, 16);
		drawWrappedDescription(
			u8"请先下载完整游戏包或增量补丁包，再选择对应类型导入。\n\n"
			u8"导入会覆盖现有资源",
			{ dialog.x + 36, descriptionTop,
				std::max(1, dialog.w - 72),
				backTop - descriptionTop - 8 },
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
			const int choiceHintY = layout.previous.y - 26;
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
			const int footerY = layout.primary.y - 28;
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
						layout.primary.y - lineY - 12) },
				14, 0xFFFFFFFF);
			return;
		}
		std::string actionDescription;
		if (pendingResourceInstall.updateInstalled)
		{
			actionDescription = u8"已安装游戏、MOD 及所需资源";
		}
		else if (!pendingResourceInstall.requestedResourceInstalled)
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
		if (pendingResourceInstall.includesCommon && !pendingResourceInstall.updateInstalled)
		{
			actionDescription += u8"，并自动更新运行所需文件";
		}
		const std::string summary = actionDescription + u8"；共 " +
			std::to_string(pendingResourceInstall.items.size()) +
			u8" 项、" +
			formatByteCount(pendingResourceInstall.totalDownloadBytes) +
			(pendingResourceInstall.updateInstalled ? "" : u8"。下载完成后立即启用并刷新资源列表");
		drawTextLine(summary,
			dialog.x + 22, dialog.y + 62, 16, 0xFFFFFFFF,
			std::max(1, dialog.w - 44), 14);

		const int itemsPerPage = resourceInstallItemsPerPage();
		const int itemCount = static_cast<int>(pendingResourceInstall.items.size());
		const int pageCount = std::max(1, (itemCount + itemsPerPage - 1) / itemsPerPage);
		const int firstItem = resourceInstallConfirmationPage * itemsPerPage;
		const int endItem = std::min(itemCount, firstItem + itemsPerPage);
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
			if (pendingResourceInstall.updateInstalled)
			{
				const int sizeColumn = std::min(152, dialog.w / 3);
				drawTextLine(item.title, dialog.x + 26, lineY, 16, 0xFFFFD39A, dialog.w - 52 - sizeColumn, 14);
				const auto kind = item.artifactKind == OnlineUpdate::ResourceDownloadPlan::ArtifactKind::Incremental ? u8"增量" :
					item.artifactKind == OnlineUpdate::ResourceDownloadPlan::ArtifactKind::FullAndIncremental ? u8"完整+增量" : u8"完整";
				drawTextLine(kind + std::string("  ") + formatByteCount(item.downloadSize),
					dialog.x + dialog.w - sizeColumn - 26, lineY, 15, 0xFFDFD2B4, sizeColumn, 13);
				lineY += InstalledUpdateRowHeight;
				continue;
			}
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
				? layout.previous.y - 30
				: layout.primary.y - 16;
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
				layout.previous.y - 18,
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
		if (pendingResourceInstall.updateInstalled)
		{
			packageIndex = pendingResourceInstall.completedItems;
			packageCount = pendingResourceInstall.items.size();
			completedBytes += pendingResourceInstall.completedBytes;
			totalBytes = pendingResourceInstall.totalDownloadBytes;
			if (packageIndex < packageCount)
				drawCenteredText(pendingResourceInstall.items[packageIndex].title,
					dialog.x + dialog.w / 2, dialog.y + 58, 17, 0xFFFFD39A, dialog.w - 48, 14);
		}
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
			16, 0xFFD8C59A, dialog.w - 48, 14, &installProgressCache);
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
			layout.primary.y - dialog.y - 104)
	};
	std::string resultText = resourceInstallDialogMessage;
	if (resourceInstallDialogState == ResourceInstallDialogState::Failed && pendingResourceInstall.updateInstalled &&
		pendingResourceInstall.completedItems < pendingResourceInstall.items.size())
	{
		resultText = u8"停在「" + pendingResourceInstall.items[pendingResourceInstall.completedItems].title +
			u8"」，已完成 " + std::to_string(pendingResourceInstall.completedItems) + u8" 项。\n" + resultText;
	}
	drawWrappedDescription(
		resultText,
		messageArea,
		17,
		resourceInstallDialogState == ResourceInstallDialogState::Failed
			? 0xFFFFB0A0 : 0xFFFFFFFF);
}
