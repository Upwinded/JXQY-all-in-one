#include "StateMenu.h"
#include "../GameManager/GameManager.h"
#include "EquipMenu.h"
#include "../../libconvert/libconvert.h"
#include "../../Engine/Engine.h"
#include "../Data/Global.h"

#include <algorithm>
#include <array>

namespace
{
void compactStatusLabels(StateMenu& menu)
{
	constexpr int MaximumFontSize = 16;
	constexpr int MinimumFontSize = 12;
	constexpr int RightPadding = 4;
	constexpr std::array<const char*, 10> LabelNames = {
		"labLevel", "labExp", "labExpUp", "labAttack", "labDefend",
		"labEvade", "labLife", "labThew", "labMana", "labRage"
	};

	const int contentRight = std::max(0, menu.rect.w - RightPadding);
	for (const char* labelName : LabelNames)
	{
		auto label = menu.getComponentByName<Label>(labelName);
		if (label == nullptr)
		{
			continue;
		}
		label->fontSize = std::min(label->fontSize, MaximumFontSize);
		label->minimumFontSize = std::min(label->fontSize, MinimumFontSize);
		label->autoShrink = true;
		label->rect.w = std::min(
			label->rect.w,
			std::max(0, contentRight - label->rect.x));
		label->rect.h = std::max(label->rect.h, label->fontSize);
		label->invalidateTextLayout();
	}
}
}

StateMenu::StateMenu()
{
	name = "StateMenu";
	visible = false;
	needEvents = true;
	init();
}

StateMenu::~StateMenu()
{
	freeResource();
}

void StateMenu::updateLabel()
{
	if (!gm || !gm->player) return;
	const auto equipment = gm->menu ? gm->menu->equipMenu : nullptr;
	const auto partner = equipment ? equipment->getSelectedPartner() : nullptr;
	if (visible && partner && !canDisplayPartner(*partner))
	{
		equipment->selectPartner(nullptr, false);
		return;
	}
	updateAttributePointEntry();
	updatePanelImage();
	const auto character = partner ? partner : std::static_pointer_cast<NPC>(gm->player);
	if (characterSelector && equipment)
	{
		equipment->updateCharacterSelector(*characterSelector, false);
	}

	auto labLevel = getComponentByName<Label>("labLevel");
	auto labExp = getComponentByName<Label>("labExp");
	auto labExpUp = getComponentByName<Label>("labExpUp");
	auto labAttack = getComponentByName<Label>("labAttack");
	auto labDefend = getComponentByName<Label>("labDefend");
	auto labEvade = getComponentByName<Label>("labEvade");
	auto labLife = getComponentByName<Label>("labLife");
	auto labThew = getComponentByName<Label>("labThew");
	auto labMana = getComponentByName<Label>("labMana");
	auto labRage = getComponentByName<Label>("labRage");

	if (labLevel) labLevel->setStr(convert::formatString("%d", character->level));
	if (labExp) labExp->setStr(convert::formatString("%d", character->exp));
	if (labExpUp) labExpUp->setStr(convert::formatString("%d", character->levelUpExp));
	if (labAttack) labAttack->setStr(convert::formatString("%d", character->getAttack()));
	if (labDefend) labDefend->setStr(convert::formatString("%d", character->getDefend()));
	if (labEvade) labEvade->setStr(convert::formatString("%d", character->getEvade()));
	if (labLife) labLife->setStr(convert::formatString("%d/%d", character->life, character->getLifeMax()));
	if (labThew) labThew->setStr(convert::formatString("%d/%d", character->thew, character->getThewMax()));
	if (labMana) labMana->setStr(convert::formatString("%d/%d", character->mana, character->getManaMax()));
	if (labRage)
	{
		labRage->visible = gm->global.feature.rageSystem && !partner;
		labRage->setStr(convert::formatString("%d/%d", gm->player->rage, gm->player->rageMax));
	}
}

_shared_imp StateMenu::statusFrame(int index)
{
	if (index == 0 && defaultStatusFrame) return defaultStatusFrame;
	if (index < 0 || index >= 26) return nullptr;
	const auto found = statusFrames.find(index);
	if (found != statusFrames.end()) return found->second;
	const auto file = index == 0 ? "panel5.asf" : convert::formatString("panel5%c.asf", 'a' + index);
	return statusFrames.emplace(index, IMP::createIMPImage("asf/ui/common/" + file)).first->second;
}

void StateMenu::loadPartnerArt()
{
	if (partnerArt) return;
	partnerArt = std::make_unique<INIReader>("ini/ui/state/partnerportraits.ini");
	const auto readRect = [&](const char* section)
	{
		return Rect{ static_cast<int>(partnerArt->GetInteger(section, "Left", 0)),
			static_cast<int>(partnerArt->GetInteger(section, "Top", 0)),
			static_cast<int>(partnerArt->GetInteger(section, "Width", 0)),
			static_cast<int>(partnerArt->GetInteger(section, "Height", 0)) };
	};
	portraitArea = readRect("PortraitArea");
	paperSample = readRect("Paper");
	const auto paper = partnerArt->Get("Paper", "Image", "");
	if (!paper.empty()) partnerPaper = IMP::createIMPImage(paper);
}

bool StateMenu::canDisplayPartner(NPC& partner)
{
	if (!gm->global.feature.characterPanelImages) return true;
	return image && (statusFrame(partner.getPartnerCharacterIndex()) || canReuseDefaultStatusFrame());
}

bool StateMenu::canReuseDefaultStatusFrame()
{
	if (!defaultStatusFrame || !image) return false;
	loadPartnerArt();
	return portraitArea.x >= 0 && portraitArea.y >= 0
		&& portraitArea.w > 0 && portraitArea.h > 0 && portraitArea.x <= image->rect.w - portraitArea.w
		&& portraitArea.y <= image->rect.h - portraitArea.h;
}

void StateMenu::updatePanelImage()
{
	if (gm == nullptr || !gm->global.feature.characterPanelImages || image == nullptr)
	{
		return;
	}

	const auto partner = gm->menu != nullptr && gm->menu->equipMenu != nullptr
		? gm->menu->equipMenu->getSelectedPartner() : nullptr;
	const int panelIndex = partner ? partner->getPartnerCharacterIndex() : std::max(0, gm->global.data.characterIndex);
	const std::string characterName = partner ? partner->npcName : (gm->player ? gm->player->npcName : "");
	if (loadedPanelIndex == panelIndex && loadedPanelName == characterName)
	{
		return;
	}
	loadedPanelIndex = panelIndex;
	loadedPanelName = characterName;
	usingPortraitOverlay = false;
	partnerPortrait.reset();
	image->impImage = statusFrame(panelIndex);
	if (image->impImage || !canReuseDefaultStatusFrame()) return;

	usingPortraitOverlay = true;
	image->impImage = defaultStatusFrame;
	auto portrait = partnerArt->Get("Portraits", characterName, "");
	if (portrait.empty() && !characterName.empty() && characterName.find_first_of("/\\:") == std::string::npos)
		portrait = "asf/ui/littlehead/" + characterName + ".asf";
	if (!portrait.empty()) partnerPortrait = IMP::createIMPImage(portrait);
}

void StateMenu::onDrawEnd()
{
	ConfigDrivenPanel::onDrawEnd();
	if (!usingPortraitOverlay || !image->impImage) return;

	Rect area = portraitArea;
	if (image->stretch)
	{
		int width = 0, height = 0;
		if (!engine->getImageSize(IMP::loadImage(image->impImage, 0), width, height) || width <= 0 || height <= 0) return;
		const int right = (area.x + area.w) * image->rect.w / width;
		const int bottom = (area.y + area.h) * image->rect.h / height;
		area.x = area.x * image->rect.w / width;
		area.y = area.y * image->rect.h / height;
		area.w = right - area.x;
		area.h = bottom - area.y;
	}
	area.x += image->rect.x;
	area.y += image->rect.y;
	// Cover the baked-in face even when either optional image is missing or transparent.
	engine->fillRect(area.x, area.y, area.w, area.h, 222, 216, 188, 255);
	const auto paper = partnerPaper ? IMP::loadImage(partnerPaper, 0) : nullptr;
	if (paper && paperSample.w > 0 && paperSample.h > 0) engine->drawImage(paper, &paperSample, &area);
	const auto portrait = partnerPortrait ? IMP::loadImage(partnerPortrait, 0) : nullptr;
	int width = 0, height = 0;
	if (!portrait || !engine->getImageSize(portrait, width, height) || width <= 0 || height <= 0) return;
	const float scale = std::min({ 1.0f, static_cast<float>(area.w) / width, static_cast<float>(area.h) / height });
	if (scale <= 0) return;
	Rect dest = { 0, 0, static_cast<int>(width * scale), static_cast<int>(height * scale) };
	dest.x = area.x + (area.w - dest.w) / 2;
	dest.y = area.y + (area.h - dest.h) / 2;
	engine->drawImage(portrait, nullptr, &dest);
}

void StateMenu::init()
{
	freeResource();
	loadMenuDefinition("ini\\ui\\state\\state.menu.ini");
	image = getComponentByName<ImageContainer>("image");
	defaultStatusFrame = image ? image->impImage : nullptr;
	characterSelector = getComponentByName<TextButton>("characterSelector");
	if (gm != nullptr && !gm->global.feature.qingyuUi &&
		gm->global.feature.menuResourceProfile == mrpDefault)
	{
		compactStatusLabels(*this);
	}
	updatePanelImage();
	setChildRectReferToParent();
}

void StateMenu::onUpdate()
{
	updateLabel();
}

void StateMenu::freeResource()
{
	attributePointEntryFocused = false;
	attributePointEntry.reset();
	characterSelectorFocused = false;
	characterSelector.reset();
	image = nullptr;
	loadedPanelIndex = -2;
	loadedPanelName.clear();
	partnerPortrait.reset();
	partnerPaper.reset();
	partnerArt.reset();
	defaultStatusFrame.reset();
	usingPortraitOverlay = false;
	statusFrames.clear();
	ConfigDrivenPanel::freeResource();
}

void StateMenu::onEvent()
{
	ConfigDrivenPanel::onEvent();
	if (attributePointEntry && attributePointEntry->visible && attributePointEntry->getResult(erClick))
	{
		gm->menu->openAttributePoints(shared_from_this(), attributePointEntry);
		return;
	}
	if (visible && characterSelector && characterSelector->getResult(erClick)
		&& gm && gm->menu && gm->menu->equipMenu)
	{
		gm->menu->equipMenu->cycleCharacter(false);
	}
	updateLabel();
}

bool StateMenu::activateControllerFocus(ControllerFocusTarget target)
{
	updateLabel();
	return target == ControllerFocusTarget::Default && focusControllerElement(
		attributePointEntry && attributePointEntry->visible ? PElement(attributePointEntry) : PElement(characterSelector));
}

bool StateMenu::isControllerFocusActive() const
{
	return (attributePointEntryFocused && attributePointEntry && attributePointEntry->visible)
		|| (characterSelectorFocused && characterSelector && characterSelector->visible && characterSelector->activated);
}

void StateMenu::deactivateControllerFocus()
{
	attributePointEntryFocused = false;
	if (attributePointEntry) attributePointEntry->setFocused(false);
	characterSelectorFocused = false;
	if (characterSelector) characterSelector->setFocused(false);
}

PElement StateMenu::controllerFocusedElement() const
{
	if (attributePointEntryFocused) return attributePointEntry;
	return isControllerFocusActive() ? characterSelector : nullptr;
}

std::vector<PElement> StateMenu::controllerFocusCandidates() const
{
	auto candidates = characterSelector && characterSelector->visible && characterSelector->activated
		? std::vector<PElement>{ characterSelector } : std::vector<PElement>{};
	if (attributePointEntry && attributePointEntry->visible) candidates.push_back(attributePointEntry);
	return candidates;
}

bool StateMenu::focusControllerElement(const PElement& element)
{
	if (element && element == attributePointEntry && element->visible && element->activated)
	{
		deactivateControllerFocus();
		attributePointEntryFocused = true;
		element->setFocused(true);
		return true;
	}
	if (!element || element != characterSelector || !element->visible || !element->activated) return false;
	deactivateControllerFocus();
	characterSelectorFocused = true;
	element->setFocused(true);
	return true;
}

bool StateMenu::onHandleUIAction(UIAction action)
{
	if (attributePointEntryFocused && action == UIAction::Confirm && gm && gm->menu)
		return gm->menu->openAttributePoints(shared_from_this(), attributePointEntry);
	if (action != UIAction::Confirm || !isControllerFocusActive()
		|| !gm || !gm->menu || !gm->menu->equipMenu) return false;
	return gm->menu->equipMenu->cycleCharacter(false);
}

void StateMenu::updateAttributePointEntry()
{
	const bool available = gm && gm->menu && gm->global.attributePointRules.enabled
		&& (!gm->menu->equipMenu || !gm->menu->equipMenu->getSelectedPartner());
	if (!attributePointEntry && available)
	{
		attributePointEntry = std::make_shared<FlatTextButton>();
		attributePointEntry->setUTF8Str(u8"属性分配");
		attributePointEntry->setFontSize(16);
		addChild(attributePointEntry);
	}
	if (attributePointEntry)
	{
		attributePointEntry->visible = attributePointEntry->activated = available;
		attributePointEntry->rect = { rect.x + std::max(0, rect.w - 100), rect.y + 8, 88, 44 };
		if (!available) { attributePointEntryFocused = false; attributePointEntry->setFocused(false); }
	}
}

void StateMenu::onSetChildRect()
{
	updateAttributePointEntry();
}
