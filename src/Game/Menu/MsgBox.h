#pragma once
#include "../../Component/Component.h"
#include <deque>
#include <optional>

class MsgBox :
	public ConfigDrivenPanel
{
public:
	MsgBox();
	virtual ~MsgBox();

	std::shared_ptr<Label> label = nullptr;
	bool showed = false;
	UTime beginTime = 0;
	UTime showinUTime = 3500;
	std::string currentMessage;
	void showMessage(const std::string & str, UTime duration = 0);
	virtual void onUpdate() override;
	virtual void init() override;
	void freeResource();
	virtual void onWindowResize(int width, int height) override;

private:
	struct PendingMessage
	{
		std::string text;
		UTime duration;
	};

	std::deque<PendingMessage> pendingMessages;
	std::optional<UTime> waitingSince;
	Point configuredPosition{};

	void loadLayout();
	void startMessage(const std::string& text, UTime duration);
	bool updatePlacement();
};
