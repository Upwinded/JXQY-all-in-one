#pragma once
#include "Button.h"
#include <vector>
#include "Item.h"

class RoundButton :
	public Button
{
public:
	RoundButton() { stretch = true; }
	virtual ~RoundButton() { freeResource(); }
protected:
	int roundRange = 50;
	float layoutImageScale = 1.0f;
	void rememberAuthoredLayout();
private:
	int authoredRange = 50;
	bool authoredStretch = true;
	std::string _text = "";
#define _textImageCount 2
	_shared_image _textImage[_textImageCount] = { nullptr, nullptr };
	const unsigned int _textColor[_textImageCount] = {0xFF000000, 0xFFFF0000};
public:
	void freeResource();
	void setText(const std::string& text);
	void setIcon(const std::string& icon);
	void setIconImage(const std::string& fileName);
	void setRange(int range);
	void setLayoutRect(const Rect& bounds, bool useLayoutSize = true);
	bool drawLayoutPreview(const Rect& bounds, bool useLayoutSize);
	int distanceToCenter(int x, int y);
protected:
	virtual bool mouseInRect(int x, int y);
	virtual void onDraw();
	virtual void onClick();
	virtual bool drawIcon();
	virtual void drawItemCooldown(const Rect& destination);
public:
	virtual void initFromIni(INIReader & ini);
	virtual void onMouseLeftDown(int x, int y);
	std::shared_ptr<Item> drawItem = nullptr;
private:
	std::string _icon = "";
	_shared_imp _iconImage = nullptr;
};
