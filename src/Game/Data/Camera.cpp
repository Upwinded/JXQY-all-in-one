#include "Camera.h"
#include "../../Engine/Engine.h"
#include "Map.h"
#include "../GameManager/GameManager.h"

Camera::Camera()
{
	setPriority(epCamera);
	needEvents = true;
}


Camera::~Camera()
{
}

void Camera::flyTo(int dir, int distance, int speed)
{
	if (distance >= 0)
	{
		setFlyTo(dir, distance, std::clamp(speed, 0, 1000));
		run();
	}
}

void Camera::flyToEx(int dir, int distance, int speed)
{
	if (distance >= 0)
	{
		setFlyTo(dir, distance, std::clamp(speed, 0, 1000));
	}
}

bool Camera::flyToPosition(int x, int y, int speed)
{
	setFollowPlayer(false);
	clearDirectionalFrameMove();
	distanceToFly = { 0.0, 0.0 };
	distanceFlied = { 0.0, 0.0 };
	flyStartPosition = position;
	flyStartOffset = offset;
	flySpeed = normalizeFlySpeed(speed);
	Point targetPixel = Map::getTilePosition({ x, y }, position, { 0, 0 }, offset);
	distanceToFly.x = (float)targetPixel.x;
	distanceToFly.y = (float)targetPixel.y;
	if (isZeroFlightDistance(distanceToFly))
	{
		flying = false;
		logicRunning = false;
		return false;
	}
	flying = true;
	return true;
}

void Camera::setFlyTo(int dir, int distance, int speed)
{
	// All three native interpreters move before testing the pre-decrement count.
	setDirectionalFrameMove(dir, distance >= 0 ? static_cast<double>(distance) + 1.0 : 0.0, speed, false);
}

void Camera::setDirectionalFrameMove(int dir, double frames, int speed, bool csharpProtocol)
{
	setFollowPlayer(false);
	clearDirectionalFrameMove();
	distanceToFly = { 0.0, 0.0 };
	distanceFlied = { 0.0, 0.0 };
	flying = false;
	directionalMoveDirection = dir;
	directionalMoveFramesRemaining = std::max(0.0, frames);
	directionalMoveSpeed = speed;
	csharpDirectionalMove = csharpProtocol;
}

void Camera::moveForFrameCount(int dir, int frameCount, int speed)
{
	if (frameCount <= 0)
	{
		return;
	}

	setDirectionalFrameMove(dir, frameCount, speed, true);
	run();
}

void Camera::setFollowPlayer(bool enabled)
{
	scriptPlacementFollowTarget.reset();
	followPlayer = enabled;
}

std::shared_ptr<NPC> Camera::resolveFollowTarget()
{
	if (gm == nullptr)
	{
		return nullptr;
	}

	std::shared_ptr<NPC> npcPlayer = gm->player;
	auto followNPCPtr = followNPC.lock();
	if (followNPCPtr && gm->npcManager && gm->npcManager->findNPC(std::dynamic_pointer_cast<NPC>(followNPCPtr)))
	{
		npcPlayer = std::dynamic_pointer_cast<NPC>(followNPCPtr);
	}
	else
	{
		followNPC.reset();
	}
	return npcPlayer;
}

void Camera::preserveViewForScriptPosition(const std::shared_ptr<NPC>& character)
{
	if (!followPlayer || character == nullptr || character != resolveFollowTarget())
	{
		return;
	}
	scriptPlacementFollowTarget = character;
	scriptPlacementLastWorldPosition = Map::getTilePositionEx(
		character->getPosition(), { 0, 0 }, { 0, 0 }, { 0, 0 }) + character->getOffset();
}

void Camera::snapToFollowTarget()
{
	scriptPlacementFollowTarget.reset();
	if (gm == nullptr || gm->map == nullptr || gm->map->data == nullptr)
	{
		return;
	}
	const auto npcPlayer = resolveFollowTarget();
	if (npcPlayer == nullptr)
	{
		return;
	}

	position = npcPlayer->getPosition();
	offset = npcPlayer->getOffset();
	clampToMapBounds();
}

void Camera::updateFollowTarget()
{
	if (gm == nullptr || gm->map == nullptr || gm->map->data == nullptr)
	{
		return;
	}
	const auto placedCharacter = scriptPlacementFollowTarget.lock();
	if (placedCharacter == nullptr)
	{
		snapToFollowTarget();
		return;
	}
	const auto character = resolveFollowTarget();
	if (character != placedCharacter)
	{
		snapToFollowTarget();
		return;
	}
	const PointEx characterWorldPosition = Map::getTilePositionEx(
		character->getPosition(), { 0, 0 }, { 0, 0 }, { 0, 0 }) + character->getOffset();
	const PointEx movement = characterWorldPosition - scriptPlacementLastWorldPosition;
	const PointEx cameraWorldPosition = Map::getTilePositionEx(
		position, { 0, 0 }, { 0, 0 }, { 0, 0 }) + offset;
	// Native SetNpcPos leaves the view in place. Subsequent movement scrolls
	// only away from the view center, rather than recentering on that placement.
	if ((movement.x > 0 && characterWorldPosition.x >= cameraWorldPosition.x)
		|| (movement.x < 0 && characterWorldPosition.x <= cameraWorldPosition.x))
	{
		offset.x += movement.x;
	}
	if ((movement.y > 0 && characterWorldPosition.y >= cameraWorldPosition.y)
		|| (movement.y < 0 && characterWorldPosition.y <= cameraWorldPosition.y))
	{
		offset.y += movement.y;
	}
	scriptPlacementLastWorldPosition = characterWorldPosition;
	updatePosition();
	clampToMapBounds();
}

void Camera::clampToMapBounds()
{
	if (gm == nullptr || gm->map == nullptr || gm->map->data == nullptr)
	{
		return;
	}
	int mapw = gm->map->data->head.width;
	int maph = gm->map->data->head.height;
	if (mapw <= 0 || maph <= 0)
	{
		return;
	}

	const Point viewportSize = gm->worldViewportSize();

	auto clampInt = [](int value, int minValue, int maxValue) {
		if (value < minValue)
		{
			return minValue;
		}
		if (value > maxValue)
		{
			return maxValue;
		}
		return value;
	};

	PointEx cameraWorldPosition = Map::getTilePositionEx(position, { 0, 0 }, { 0, 0 }, { 0, 0 }) + offset;

	cameraWorldPosition.y = clampVerticalWorldPosition(cameraWorldPosition.y, maph, viewportSize.y);
	position.y = clampInt((int)round(cameraWorldPosition.y / ((float)TILE_HEIGHT / 2.0f)), 0, maph > 0 ? maph - 1 : 0);
	offset.y = cameraWorldPosition.y - (float)position.y * ((float)TILE_HEIGHT / 2.0f);

	cameraWorldPosition.x = clampHorizontalWorldPosition(cameraWorldPosition.x, mapw, maph, viewportSize.x,
		gm->map->data->leftEmptyColumns, gm->map->data->rightEmptyColumns);
	int line = std::abs(position.y) % 2;
	if (line == 0)
	{
		position.x = clampInt((int)round(cameraWorldPosition.x / (float)TILE_WIDTH), 0, mapw > 0 ? mapw - 1 : 0);
	}
	else
	{
		position.x = clampInt((int)round((cameraWorldPosition.x - (float)TILE_WIDTH / 2.0f) / (float)TILE_WIDTH), 0, mapw > 0 ? mapw - 1 : 0);
	}
	PointEx cameraTileWorldPosition = Map::getTilePositionEx(position, { 0, 0 }, { 0, 0 }, { 0, 0 });
	offset.x = cameraWorldPosition.x - cameraTileWorldPosition.x;
	offset.y = cameraWorldPosition.y - cameraTileWorldPosition.y;
}

void Camera::resetView()
{
	clearVibrationOffset();
	vibratingDegree = 0;
	followPlayer = true;
	followNPC.reset();
	flying = false;
	clearDirectionalFrameMove();
	snapToFollowTarget();
	// Map changes are teleports; do not send a large camera delta to visual systems.
	differencePosition = { 0.0, 0.0 };
}

void Camera::vibrate(int degree)
{
	vibratingDegree = resolveVibrationDegree(vibratingDegree, degree);
}

void Camera::clearVibrationOffset()
{
	removeVibrationOffset();
	vibrationOffset = { 0.0f, 0.0f };
}

void Camera::removeVibrationOffset()
{
	if (vibrationOffset.x == 0.0f && vibrationOffset.y == 0.0f)
	{
		return;
	}
	offset.x -= vibrationOffset.x;
	offset.y -= vibrationOffset.y;
}

void Camera::updateVibrationOffset()
{
	if (vibratingDegree <= 0 || engine == nullptr)
	{
		return;
	}

	int xSign = engine->getRand(1) == 0 ? -1 : 1;
	int ySign = engine->getRand(1) == 0 ? -1 : 1;
	PointEx proposedAddition =
	{
		(float)(xSign * engine->getRand(vibratingDegree)),
		(float)(ySign * engine->getRand(vibratingDegree))
	};
	vibrationOffset = resolveVibrationOffsetAfterFrame(
		vibrationOffset,
		vibratingDegree,
		proposedAddition);
	offset.x += vibrationOffset.x;
	offset.y += vibrationOffset.y;
	vibratingDegree = decayVibrationDegreeAfterFrame(vibratingDegree);
}

void Camera::clearDirectionalFrameMove()
{
	directionalMoveDirection = 0;
	directionalMoveFramesRemaining = 0;
	directionalMoveSpeed = 0;
	directionalMoveRemainder = { 0.0, 0.0 };
	csharpDirectionalMove = false;
}

void Camera::updateDirectionalFrameMove(UTime frameTime)
{
	const double frames = std::min(directionalMoveFramesRemaining,
		static_cast<double>(getLegacyMovementFrameCount(static_cast<float>(frameTime), Config::getGameSpeed())));
	const DirectionalFrameMoveStep step =
		calculateDirectionalFrameMoveStep(
			directionalMoveRemainder,
			directionalMoveDirection,
			directionalMoveSpeed,
			frames,
			csharpDirectionalMove);
	directionalMoveRemainder = step.remainder;
	offset.x += static_cast<float>(step.distance.x);
	offset.y += static_cast<float>(step.distance.y);
	updatePosition();
	clampToMapBounds();

	directionalMoveFramesRemaining -= frames;
	if (directionalMoveFramesRemaining <= 0)
	{
		// JxqyHD carries integer pixels between updates and drops the final fraction.
		if (!csharpDirectionalMove)
		{
			offset.x += static_cast<float>(directionalMoveRemainder.x);
			offset.y += static_cast<float>(directionalMoveRemainder.y);
		}
		updatePosition();
		clampToMapBounds();
		clearDirectionalFrameMove();
		logicRunning = false;
		if (gm != nullptr && gm->player != nullptr &&
			position == gm->player->getPosition())
		{
			setFollowPlayer();
		}
	}
}

void Camera::reArrangeNPC()
{
	gm->npcManager->sortChildrenByY();
}

void Camera::onUpdate()
{
	auto frameTime = getFrameTime();
	auto lastPosition = position;
	auto lastOffset = offset;
	removeVibrationOffset();
	if (followPlayer)
	{
		updateFollowTarget();
	}
	else if (directionalMoveFramesRemaining > 0)
	{
		updateDirectionalFrameMove(frameTime);
	}
	else if (flying)
	{
		float l = hypot(distanceToFly.x, distanceToFly.y);
		if (l <= 0.0001f)
		{
			l = 1.0f;
		}
		const float distance = getProjectedMagicFrameDistance(
			static_cast<float>(flySpeed), static_cast<float>(frameTime), Config::getGameSpeed());
		PointEx frameFlyDistance = { distanceToFly.x / l * distance, distanceToFly.y / l * distance };
		distanceFlied = distanceFlied + frameFlyDistance;
		offset = flyStartOffset + distanceFlied;
		position = flyStartPosition;
		if (std::abs(distanceFlied.x) >= std::abs(distanceToFly.x) && std::abs(distanceFlied.y) >= std::abs(distanceToFly.y))
		{
			flying = false;
			logicRunning = false;
			offset = flyStartOffset + distanceToFly;
			position = flyStartPosition;
			distanceToFly = { 0.0, 0.0 };
			distanceFlied = { 0.0, 0.0 };
		}
		updatePosition();
		clampToMapBounds();
		if (!flying)
		{
			if (position == gm->player->getPosition())
			{
				setFollowPlayer();
			}
		}
	}
	updateVibrationOffset();
	auto differencePoint = gm->map->getTilePosition(position, lastPosition);
	differencePosition.y = ((float)differencePoint.y) - lastOffset.y + offset.y;
	differencePosition.x = ((float)differencePoint.x) - lastOffset.x + offset.x;

}

void Camera::onEvent()
{
	reArrangeNPC();
}

void Camera::onWindowResize(int width, int height)
{
	(void)width;
	(void)height;

	// A resize can be dispatched while a nested system menu has paused gameplay,
	// so the regular update loop cannot be relied on to apply the new map bounds.
	reclampForViewportChange();
}

void Camera::reclampForViewportChange()
{
	clearVibrationOffset();
	if (followPlayer)
	{
		updateFollowTarget();
	}
	else
	{
		clampToMapBounds();
	}

	// Keep viewport boundary correction out of the weather camera delta.
	differencePosition = { 0.0, 0.0 };
}
