#include "Item.h"
#include "../Engine/Engine.h"
#include "ComponentRegistry.h"
#include "ItemTouchPolicy.h"

#include <algorithm>
#include <cmath>

namespace
{
	bool registeredItem = []
	{
		ComponentRegistry::getInstance().registerType("Item",
			[]() -> std::shared_ptr<BaseComponent> { return std::make_shared<Item>(); });
		return true;
	}();
}

Item::Item()
{
	setPriority(epItem);
	name = "Item";
	elementType = etItem;
	canDrag = true;
	coverMouse = true;
	canDrop = true;
}

Item::~Item()
{
	freeResource();
}

void Item::initFromIni(INIReader & ini)
{
	freeResource();

	rect.x = ini.GetInteger("Init", "Left", rect.x);
	rect.y = ini.GetInteger("Init", "Top", rect.y);
	rect.w = ini.GetInteger("Init", "Width", rect.w);
	rect.h = ini.GetInteger("Init", "Height", rect.h);
	name = ini.Get("Init", "Name", name);
	fontSize = ini.GetInteger("Init", "Font", fontSize);
	stretch = ini.GetBoolean("Init", "Stretch", stretch);
	keepAspect = ini.GetBoolean("Init", "KeepAspect", keepAspect);
	centerImageConfigured = ini.HasKey("Init", "CenterImage");
	centerImage = ini.GetBoolean("Init", "CenterImage", false);
	drawSlot = ini.GetBoolean("Init", "DrawSlot", false);
	frameIndex = ini.GetInteger("Init", "Frame", frameIndex);
	std::string impName = ini.Get("Init", "Image", "");
	if (impName.empty())
	{
		impName = ini.Get("Init", "Bitmap", "");
	}
	impImage = loadRes(impName);
	backImage[0] = loadRes(ini.Get("Init", "BackImage1", ""));
	backImage[1] = loadRes(ini.Get("Init", "BackImage2", ""));
	color = ini.GetColor("Init", "Color", color);
}

void Item::applyDefaultImageCentering()
{
	if (!centerImageConfigured)
	{
		centerImage = true;
	}
}

void Item::setStr(const std::string & s)
{
	if (str.compare(s) != 0)
	{
		str = s;
		if (strImage != nullptr)
		{
			//engine->freeImage(strImage);
			strImage = nullptr;
		}
		strImage = engine->createText(str, fontSize, color);
	}
}

void Item::resetHint()
{
	showHint = false;
	moveInTime = getTime();
}

void Item::setGoodsCooldown(float fraction, const std::string& seconds)
{
	cooldownFraction = fraction;
	if (goodsCooldownSeconds != seconds)
	{
		goodsCooldownSeconds = seconds;
		goodsCountdownImage = nullptr;
	}
}

void Item::freeResource()
{
	transferSelected = false;
	cooldownFraction = 0.0f;
	goodsCooldownSeconds.clear();
	goodsCountdownImage = nullptr;
	impImage = nullptr;
	backImage[0] = nullptr;
	backImage[1] = nullptr;

	if (strImage != nullptr)
	{
		//engine->freeImage(strImage);
		strImage = nullptr;
	}
	ImageContainer::freeResource();
}

void Item::drawItemStr()
{
	if (str != "")
	{
		if (strImage == nullptr)
		{
			strImage = engine->createText(str, fontSize, color);
		}
		int textWidth = 0;
		int textHeight = 0;
		engine->getImageSize(strImage, textWidth, textHeight);
		if ((backImage[0] != nullptr || drawSlot) && textWidth > 0 && textHeight > 0)
		{
			engine->drawImage(strImage, rect.x + rect.w - textWidth, rect.y + rect.h - textHeight);
		}
		else
		{
			engine->drawImage(strImage, rect.x, rect.y);
		}
	}	
}

void Item::onDrop(PElement src, int param1, int param2)
{
	if (src.get() != nullptr && src.get() != this)
	{
		result |= erDropped;
		dropType = src->dragType;
		dropIndex = src->dragIndex;
	}
}

void Item::onUpdate()
{
}

void Item::onEvent()
{
	if (canShowHint && currentDragItem == nullptr && touchingID != TOUCH_UNTOUCHEDID
		&& getTime() - moveInTime > beginShowHintTime)
	{
		if (!showHint)
		{
			showHint = true;
			result |= erShowHint;
		}
		
	}
	else
	{
		if (showHint)
		{
			showHint = false;
			result |= erHideHint;
		}
	}
}

void Item::onMouseMoveIn(int x, int y)
{
	moveInTime = getTime();
}

void Item::onMouseMoving(int x, int y)
{
	if (canShowHint && touchingDownID != TOUCH_UNTOUCHEDID && touchingDownID != TOUCH_MOUSEID)
	{
		const Point moveDelta = getTouchingDownMoveDelta(x, y);
		const int tolerance = ItemTouchPolicy::calculateLongPressMoveTolerance(
			rect.w,
			rect.h);
		dragRange = ItemTouchPolicy::isWithinLongPressMoveTolerance(
			moveDelta.x,
			moveDelta.y,
			tolerance)
			? tolerance + 1
			: 1;
		return;
	}
	dragRange = 1;
}

bool Item::shouldKeepTouchWhenPointerLeaves(int x, int y)
{
	if (canShowHint && touchingDownID != TOUCH_UNTOUCHEDID && touchingDownID != TOUCH_MOUSEID)
	{
		const Point moveDelta = getTouchingDownMoveDelta(x, y);
		const int tolerance = ItemTouchPolicy::calculateLongPressMoveTolerance(
			rect.w,
			rect.h);
		return ItemTouchPolicy::isWithinLongPressMoveTolerance(
			moveDelta.x,
			moveDelta.y,
			tolerance);
	}
	return false;
}

void Item::onDraw()
{
	_shared_imp currentBackImage = nullptr;
	if (drawSlot)
	{
		engine->fillRect(rect.x, rect.y, rect.w, rect.h, 151, 134, 96, 255);
		Rect inner = { rect.x + 1, rect.y + 1, std::max(0, rect.w - 2), std::max(0, rect.h - 2) };
		engine->fillRect(inner.x, inner.y, inner.w, inner.h, 213, 216, 191, 255);
	}
	if (touchingID != TOUCH_UNTOUCHEDID && backImage[1] != nullptr)
	{
		currentBackImage = backImage[1];
	}
	else
	{
		currentBackImage = backImage[0];
	}
	if (currentBackImage != nullptr)
	{
		auto backgroundImage = IMP::loadImageForTime(currentBackImage, getTime());
		engine->drawImage(backgroundImage, nullptr, &rect);
	}

	if (dragging > TOUCH_UNTOUCHEDID && currentDragItem.get() == this)
	{
		return;
	}

	drawItemImage(rect.x, rect.y);
	if (!goodsCooldownSeconds.empty())
	{
		drawGoodsCooldown();
	}
	else if (cooldownFraction > 0.0f)
	{
		drawCooldown(rect);
	}
	else
	{
		drawItemStr();
	}
	if (transferSelected && rect.w >= 4 && rect.h >= 4)
	{
		constexpr int TransferBorderWidth = 3;
		constexpr uint8_t TransferRed = 82;
		constexpr uint8_t TransferGreen = 210;
		constexpr uint8_t TransferBlue = 255;
		constexpr uint8_t TransferAlpha = 245;
		engine->fillRect(rect.x, rect.y, rect.w, TransferBorderWidth,
			TransferRed, TransferGreen, TransferBlue, TransferAlpha);
		engine->fillRect(rect.x, rect.y + rect.h - TransferBorderWidth,
			rect.w, TransferBorderWidth,
			TransferRed, TransferGreen, TransferBlue, TransferAlpha);
		engine->fillRect(rect.x, rect.y, TransferBorderWidth, rect.h,
			TransferRed, TransferGreen, TransferBlue, TransferAlpha);
		engine->fillRect(rect.x + rect.w - TransferBorderWidth, rect.y,
			TransferBorderWidth, rect.h,
			TransferRed, TransferGreen, TransferBlue, TransferAlpha);
	}
	if (isFocused() && rect.w >= 6 && rect.h >= 6)
	{
		constexpr int FocusBorderWidth = 2;
		constexpr int FocusInset = 3;
		constexpr uint8_t FocusRed = 255;
		constexpr uint8_t FocusGreen = 214;
		constexpr uint8_t FocusBlue = 92;
		constexpr uint8_t FocusAlpha = 240;
		const int focusWidth = rect.w - FocusInset * 2;
		const int focusHeight = rect.h - FocusInset * 2;
		engine->fillRect(rect.x + FocusInset, rect.y + FocusInset,
			focusWidth, FocusBorderWidth,
			FocusRed, FocusGreen, FocusBlue, FocusAlpha);
		engine->fillRect(rect.x + FocusInset,
			rect.y + rect.h - FocusInset - FocusBorderWidth,
			focusWidth, FocusBorderWidth,
			FocusRed, FocusGreen, FocusBlue, FocusAlpha);
		engine->fillRect(rect.x + FocusInset, rect.y + FocusInset,
			FocusBorderWidth, focusHeight,
			FocusRed, FocusGreen, FocusBlue, FocusAlpha);
		engine->fillRect(rect.x + rect.w - FocusInset - FocusBorderWidth,
			rect.y + FocusInset, FocusBorderWidth, focusHeight,
			FocusRed, FocusGreen, FocusBlue, FocusAlpha);
	}
}

void Item::drawGoodsCooldown()
{
	const int countdownFont = std::min(fontSize, std::max(1, rect.h / 3));
	if (goodsCountdownImage == nullptr || countdownFont != goodsCountdownFont)
	{
		goodsCountdownImage = engine->createText(goodsCooldownSeconds, countdownFont, 0xFFFFFFFF);
		goodsCountdownFont = countdownFont;
	}
	drawCooldown(rect, cooldownFraction, goodsCountdownImage);
	drawCooldownQuantity();
}

void Item::drawCooldownQuantity()
{
	if (str.empty() || rect.w < 4 || rect.h < 6)
	{
		return;
	}
	if (strImage == nullptr)
	{
		strImage = engine->createText(str, fontSize, color);
	}
	int width = 0, height = 0;
	if (!engine->getImageSize(strImage, width, height) || width <= 0 || height <= 0)
	{
		return;
	}
	const double scale = std::min({ 1.0, static_cast<double>(rect.w - 4) / width,
		static_cast<double>(rect.h / 3) / height });
	width = std::max(1, static_cast<int>(width * scale));
	height = std::max(1, static_cast<int>(height * scale));
	Rect quantityRect{ rect.x + rect.w - width - 2, rect.y + rect.h - height - 1, width, height };
	const unsigned int brightness = ((color >> 16) & 255) * 3 + ((color >> 8) & 255) * 6 + (color & 255);
	const uint8_t background = brightness >= 1280 ? 0 : 245;
	engine->fillRect(quantityRect.x - 1, quantityRect.y, width + 2, height, background, background, background, 230);
	engine->drawImage(strImage, nullptr, &quantityRect);
}

void Item::drawCooldown(const Rect& destination)
{
	if (cooldownFraction <= 0.0f || destination.w <= 0 || destination.h <= 0)
	{
		return;
	}
	if (strImage == nullptr && !str.empty())
	{
		strImage = engine->createText(str, fontSize, color);
	}
	drawCooldown(destination, cooldownFraction, strImage);
}

void Item::drawCooldown(const Rect& destination, float fraction, const _shared_image& countdownImage) const
{
	if (fraction <= 0.0f || destination.w <= 0 || destination.h <= 0)
	{
		return;
	}
	const int height = static_cast<int>(std::ceil(destination.h * std::min(1.0f, fraction)));
	engine->fillRect(destination.x, destination.y + destination.h - height, destination.w, height, 0, 0, 0, 170);
	int width = 0, textHeight = 0;
	engine->getImageSize(countdownImage, width, textHeight);
	if (width > 0 && textHeight > 0)
	{
		const double scale = std::min({ 1.0, static_cast<double>(destination.w) / width,
			static_cast<double>(destination.h) / textHeight });
		width = std::max(1, static_cast<int>(width * scale));
		textHeight = std::max(1, static_cast<int>(textHeight * scale));
		Rect textRect{ destination.x + (destination.w - width) / 2,
			destination.y + (destination.h - textHeight) / 2, width, textHeight };
		engine->fillRect(textRect.x, textRect.y, width, textHeight, 0, 0, 0, 170);
		engine->drawImage(countdownImage, nullptr, &textRect);
	}
}

void Item::drawItemImage(int x, int y)
{
	Rect destination = { x, y, rect.w, rect.h };
	_shared_image img = frameIndex >= 0
		? IMP::loadImage(impImage, frameIndex)
		: IMP::loadImageForTime(impImage, getTime());
	if (img != nullptr)
	{
		if (stretch)
		{
			engine->drawImage(img, nullptr, &destination);
		}
		else
		{
			int imageWidth = 0;
			int imageHeight = 0;
			engine->getImageSize(img, imageWidth, imageHeight);
			if (imageWidth > destination.w || imageHeight > destination.h)
			{
				double scale = std::min(
					static_cast<double>(destination.w) / static_cast<double>(imageWidth),
					static_cast<double>(destination.h) / static_cast<double>(imageHeight));
				Rect drawRect =
				{
					destination.x + (destination.w - std::max(1, static_cast<int>(std::round(imageWidth * scale)))) / 2,
					destination.y + (destination.h - std::max(1, static_cast<int>(std::round(imageHeight * scale)))) / 2,
					std::max(1, static_cast<int>(std::round(imageWidth * scale))),
					std::max(1, static_cast<int>(std::round(imageHeight * scale)))
				};
				engine->drawImage(img, nullptr, &drawRect);
			}
			else if (backImage[0] != nullptr || centerImage)
			{
				engine->drawImage(img, destination.x + (destination.w - imageWidth) / 2, destination.y + (destination.h - imageHeight) / 2);
			}
			else
			{
				engine->drawImage(img, destination.x, destination.y);
			}
		}
	}
}

void Item::onDrawDrag(int x, int y)
{
	drawItemImage(x, y);
}

bool Item::onHandleEvent(AEvent & e)
{
	if (touchingID != TOUCH_UNTOUCHEDID && e.eventType == ET_MOUSEDOWN)
	{
		if (e.eventData == MBC_MOUSE_RIGHT)
		{
			result |= erMouseRDown;
			return true;
		}
	}
	return false;
}

void Item::onClick()
{
	if (showHint && touchingDownID != TOUCH_MOUSEID)
	{
		return;
	}
	result |= erClick;
}
