#pragma once
#include "ImageContainer.h"
class Item :
	public ImageContainer
{
public:
	Item();
	virtual ~Item();

	unsigned int beginShowHintTime = 300;

	bool canShowHint = false;
	bool showHint = false;
	bool centerImage = false;
	bool drawSlot = false;
	float cooldownFraction = 0.0f;
	int fontSize = 18;

	_shared_image strImage = nullptr;

	unsigned int color = 0xFFFFFFFF;
	_shared_imp backImage[2] = { nullptr, nullptr };
	virtual void initFromIni(INIReader & ini);

	virtual void setStr(const std::string & s);
	
	void resetHint();
	void applyDefaultImageCentering();
	void setGoodsCooldown(float fraction, const std::string& seconds);
	void setTransferSelected(bool value) { transferSelected = value; }
	bool isTransferSelected() const { return transferSelected; }
	const std::string & getStr() const { return str; }
protected:
	std::string str = "";
	bool transferSelected = false;

	virtual void freeResource() override;

	virtual void drawItemStr();
	virtual void onDrop(PElement src, int param1, int param2);
	UTime moveInTime = 0;
	virtual void onEvent();
	virtual void onUpdate();
	virtual void onMouseMoveIn(int x, int y);
	virtual void onMouseMoving(int x, int y) override;
	virtual bool shouldKeepTouchWhenPointerLeaves(int x, int y) override;

	void drawItemImage(int x, int y);
	virtual void onDrawDrag(int x, int y);
	virtual bool onHandleEvent(AEvent & e);
	virtual void onClick();
public:
	virtual void onDraw();
	void drawCooldown(const Rect& destination);
	void drawCooldown(const Rect& destination, float fraction, const _shared_image& countdownImage) const;
private:
	void drawGoodsCooldown();
	void drawCooldownQuantity();
	std::string goodsCooldownSeconds;
	_shared_image goodsCountdownImage;
	int goodsCountdownFont = 0;
	bool centerImageConfigured = false;
};
