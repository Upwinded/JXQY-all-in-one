#include "../Engine/Engine.h"
#include "../Game/Config/Config.h"
#include "../Game/GameManager/GameManager.h"
#include "../Game/Data/ProjectedMovement.h"
#include "../Game/Data/NPCAction/NPCActionManager.h"
#include "../Game/Data/NPCAction/ActionReleaseTiming.h"
#include "SpatialRuntimeFixture.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <set>
#include <utility>

class OriginalMovementRuntimeTestAccess
{
public:
	static std::array<int, 3> takeRandomDraw()
	{
		return std::exchange(Engine::lastRandomDrawForTests, std::array<int, 3>{-1, -1, -1});
	}
	static void advance(Effect& effect, UTime elapsed)
	{
		effect.frameTime = elapsed;
		effect.setTime(effect.getTime() + elapsed);
		effect.onUpdate();
	}
	static double remaining(const Effect& effect) { return effect.flightClock.framesRemaining; }
	static void advance(NPC& npc, UTime elapsed)
	{
		npc.setTime(npc.getTime() + elapsed);
		npc.actionManager->update(elapsed);
	}
	static void setCSharpMove(Camera& camera, int direction, int frames, int speed)
	{
		camera.setDirectionalFrameMove(direction, frames, speed, true);
	}
	static double remaining(const Camera& camera) { return camera.directionalMoveFramesRemaining; }
	static void advance(Camera& camera, UTime elapsed)
	{
		camera.frameTime = elapsed;
		camera.onUpdate();
	}
	static bool isMoving(const Camera& camera)
	{
		return camera.flying || camera.directionalMoveFramesRemaining > 0.0f;
	}
};

namespace
{
bool check(bool condition, const char* message)
{
	if (!condition)
	{
		std::cerr << "FAILED: " << message << '\n';
	}
	return condition;
}

PointEx displacement(const GameElement& element, Point origin)
{
	const Point delta = Map::getTilePosition(element.position, origin);
	return { static_cast<float>(delta.x) + element.offset.x,
		static_cast<float>(delta.y) + element.offset.y };
}

bool near(PointEx actual, PointEx expected)
{
	return std::abs(actual.x - expected.x) < 0.02f
		&& std::abs(actual.y - expected.y) < 0.02f;
}

bool checkWorldZoomRendering()
{
	constexpr Point nativeMarker = { 770, 350 };
	constexpr Point zoomedMarker = { 825, 375 };
	constexpr Point hudMarker = { 950, 100 };
	class WorldMarker final : public Weather
	{
		void onDraw() override
		{
			engine->fillRect(766, 346, 8, 8, 255, 0, 0, 255);
		}
	};
	class HudMarker final : public Element
	{
		void onDraw() override
		{
			engine->fillRect(948, 98, 4, 4, 0, 255, 0, 255);
		}
	};

	auto surface = make_shared_surface(SDL_CreateSurface(1100, 500, SDL_PIXELFORMAT_ARGB8888));
	SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
	if (!check(renderer != nullptr, "set up a software renderer for world zoom composition")) return false;
	const auto previousRenderer = SpatialCoverageTestAccess::exchangeRenderer(renderer);
	const Point previousSize = SpatialCoverageTestAccess::exchangeLogicalSize({ 1100, 500 });
	const int previousZoom = std::exchange(Config::worldZoomPercent, 100);
	bool ok = true;
	{
		SpatialRuntimeFixture::Scene scene(SpatialRuntimeFixture::Role::Player, { 20, 20 });
		GameManager& game = scene.game;
		game.removeChild(game.weather);
		game.weather = std::make_shared<WorldMarker>();
		game.addChild(game.weather);
		game.addChild(std::make_shared<HudMarker>());
		game.camera->snapToFollowTarget();
		const auto draw = [&]()
		{
			Engine::getInstance()->renderClear(0, 0, 0, 255);
			game.drawAll();
			SDL_RenderPresent(renderer);
		};
		const auto pixelIs = [&](Point point, Uint8 red, Uint8 green)
		{
			Uint8 r = 0, g = 0, b = 0;
			return SDL_ReadSurfacePixel(surface.get(), point.x, point.y, &r, &g, &b, nullptr)
				&& r == red && g == green && b == 0;
		};
		constexpr int spriteSize = 12;
		std::array<std::uint32_t, spriteSize * spriteSize> spritePixels{};
		for (int row = 0; row < spriteSize; ++row)
		{
			std::fill_n(spritePixels.begin() + row * spriteSize, spriteSize / 2, 0xFFFFFFFFu);
		}
		const auto sprite = IMP::createIMPImageFromImage(Engine::getInstance()->createImageFromPixelData(
			reinterpret_cast<const std::uint8_t*>(spritePixels.data()), spriteSize, spriteSize));
		NPC npc;
		npc.res.stand.imagePackage = sprite;
		npc.beginStand();
		npc.rect = { 767, 344, spriteSize, spriteSize };
		Object object;
		object.setKind(okBox);
		object.res.image = sprite;
		object.rect = { 683, 396, spriteSize, spriteSize };
		const auto pickAsDrawn = [&](Element& target, int localX)
		{
			const auto point = game.worldCanvasToScreen(
				{ target.rect.x + static_cast<float>(localX) + 0.5f, target.rect.y + 5.5f });
			return target.findPointerHitTargetInTree(static_cast<int>(std::lround(point.x)),
				static_cast<int>(std::lround(point.y)));
		};
		const auto correctSpriteHits = [&]()
		{
			return pickAsDrawn(npc, 2) == &npc && pickAsDrawn(npc, 9) == nullptr
				&& pickAsDrawn(object, 2) == &object && pickAsDrawn(object, 9) == nullptr;
		};
		draw();
		const Point nativeTile = game.getMousePoint(nativeMarker.x, nativeMarker.y);
		ok = check(game.isWorldPointerReady() && pixelIs(nativeMarker, 255, 0) && pixelIs(hudMarker, 0, 255),
			"the native world and HUD render their markers before changing zoom") && ok;
		ok = check(correctSpriteHits(), "100 percent NPC and Object hit opaque sprite pixels and skip transparent ones") && ok;
		Config::worldZoomPercent = 125;
		ok = check(!game.isWorldPointerReady(), "a pending zoom change blocks old world hit coordinates") && ok;
		draw();
		ok = check(game.isWorldPointerReady() && game.worldViewportSize() == Point{ 880, 400 }
			&& pixelIs(zoomedMarker, 255, 0) && pixelIs(nativeMarker, 0, 0) && pixelIs(hudMarker, 0, 255)
			&& game.getMousePoint(zoomedMarker.x, zoomedMarker.y) == nativeTile,
			"the composited marker moves on screen at 125 percent while its tile and the HUD position agree") && ok;
		ok = check(correctSpriteHits(), "125 percent NPC and Object hit testing follows the enlarged sprite mask") && ok;
		game.scriptAPI.setMapPos(20, 16);
		draw();
		ok = check(!game.camera->followPlayer && game.isWorldPointerReady()
			&& game.worldViewportSize() == Point{ 880, 400 }
			&& pixelIs(zoomedMarker, 255, 0) && pixelIs(nativeMarker, 0, 0) && pixelIs(hudMarker, 0, 255)
			&& game.getMousePoint(zoomedMarker.x, zoomedMarker.y) == game.worldCanvasToTile({ 770.0f, 350.0f })
			&& correctSpriteHits(),
			"fixed script placement retains the selected render scale and uses the new camera for world picking") && ok;
		game.scriptAPI.setPlayerScn();
		draw();
		ok = check(game.isWorldPointerReady() && pixelIs(zoomedMarker, 255, 0)
			&& game.getMousePoint(zoomedMarker.x, zoomedMarker.y) == nativeTile,
			"returning to follow retains the selected render and hit transform") && ok;
		Config::worldZoomPercent = 150;
		draw();
		const auto nearMarker = game.worldCanvasToScreen({ 770.0f, 350.0f });
		ok = check(game.isWorldPointerReady() && correctSpriteHits()
			&& game.getMousePoint(static_cast<int>(std::lround(nearMarker.x)),
				static_cast<int>(std::lround(nearMarker.y))) == nativeTile,
			"150 percent preserves ground selection and the opaque and transparent NPC and Object masks") && ok;

		const Point edgeTile = { 1, 20 };
		const auto cameraCenter = [&]() { return displacement(*game.camera, { 0, 0 }); };
		const Point rightEdgeTile = { game.map->data->head.width - 1, 20 };
		for (const int zoom : { 100, 125, 150 })
		{
			game.player->setPosition(edgeTile, false);
			game.scriptAPI.setPlayerScn();
			Config::worldZoomPercent = zoom;
			draw();
			const Point viewport = game.worldViewportSize();
			const PointEx center = cameraCenter();
			ok = check(std::abs(center.x - viewport.x / 2.0f) < 0.02f,
				"the follow camera starts at the left edge of the selected crop") && ok;
			game.camera->setFlyTo(2, 10, 1);
			draw();
			ok = check(!game.camera->followPlayer && near(cameraCenter(), center)
				&& game.worldViewportSize() == viewport,
				"starting a directional script pan keeps the same viewport and edge position") && ok;
			OriginalMovementRuntimeTestAccess::advance(*game.camera, 1000);
			draw();
			ok = check(!OriginalMovementRuntimeTestAccess::isMoving(*game.camera)
				&& near(cameraCenter(), center) && game.worldViewportSize() == viewport,
				"a directional pan past the map edge clamps at the same boundary") && ok;
			ok = check(game.camera->flyToPosition(edgeTile.x, edgeTile.y, 100),
				"start a MoveScreenEx flight to a tile beyond the viewport boundary") && ok;
			OriginalMovementRuntimeTestAccess::advance(*game.camera, 1000);
			draw();
			ok = check(!OriginalMovementRuntimeTestAccess::isMoving(*game.camera)
				&& near(cameraCenter(), center) && game.worldViewportSize() == viewport,
				"MoveScreenEx uses the same crop and edge limit") && ok;
			game.scriptAPI.setPlayerScn();
			draw();
			ok = check(game.camera->followPlayer && near(cameraCenter(), center)
				&& game.worldViewportSize() == viewport,
				"resuming follow at the edge keeps the same viewport and center") && ok;

			game.player->setPosition(rightEdgeTile, false);
			game.scriptAPI.setPlayerScn();
			draw();
			const Point rightTileCenter = Map::getTileCenter(
				rightEdgeTile, game.camera->position, { 550, 250 }, game.camera->offset);
			const PointEx edgePointer = game.worldCanvasToScreen(
				{ static_cast<float>(rightTileCenter.x - TILE_WIDTH / 4), static_cast<float>(rightTileCenter.y) });
			ok = check(edgePointer.x >= 0.0f && edgePointer.x < 1100.0f &&
				game.getMousePoint(static_cast<int>(edgePointer.x), static_cast<int>(edgePointer.y)) == rightEdgeTile,
				"the last column has selectable ground at the right edge of the viewport") && ok;
		}
	}
	Config::worldZoomPercent = previousZoom;
	SpatialCoverageTestAccess::exchangeLogicalSize(previousSize);
	SpatialCoverageTestAccess::exchangeRenderer(previousRenderer);
	SDL_DestroyRenderer(renderer);
	return ok;
}

bool checkScreenStraightFlightTextureDirections(Point origin)
{
	struct DirectionCase
	{
		Point destinationOffset;
		int expectedDirection;
	};
	const DirectionCase cases[] = {
		{{-4, 2}, 4}, {{-3, 2}, 3}, {{-2, 2}, 4}, {{-2, 1}, 3},
		{{-3, 1}, 4}, {{1, -1}, 11}, {{4, 2}, 12}, {{4, -2}, 12},
		{{-4, -2}, 4}, {{0, 4}, 0}, {{-4, 0}, 4}, {{0, -4}, 8}, {{4, 0}, 12}
	};
	bool ok = true;
	for (const int kind : {mmkFly, mmkFlyContinuous})
	{
		auto magic = std::make_shared<Magic>();
		magic->flyImage = std::make_shared<IMPImage>();
		magic->flyImage->directions = 16;
		magic->flyImage->interval = 60;
		magic->flyImage->frame.resize(48);
		for (std::size_t index = 0; index < magic->flyImage->frame.size(); ++index)
		{
			magic->flyImage->frame[index].xOffset = static_cast<int>(index);
		}
		magic->level[1].moveKind = kind;
		magic->level[1].speed = 8;
		magic->level[1].lifeFrame = 50;
		for (const auto& item : cases)
		{
			const int rowOffset = std::abs(item.destinationOffset.y % 2) * std::abs(origin.y % 2);
			const Point destination{origin.x + item.destinationOffset.x + rowOffset, origin.y + item.destinationOffset.y};
			const auto effects = kind == mmkFly
				? Magic::addFlyEffect(magic, nullptr, origin, destination, 1, 0, 0, 0)
				: Magic::addContinuousFlyEffect(magic, nullptr, origin, destination, 1, 0, 0, 0);
			int frameIndex = -1;
			if (effects.size() == 1)
			{
				effects.front()->loadImage(&frameIndex, nullptr);
			}
			ok = check(frameIndex >= 0 && frameIndex / 3 == item.expectedDirection,
				"straight flight selects its texture from the actual screen movement after the spawn offset") && ok;
			if (item.destinationOffset == Point{1, -1} && !effects.empty())
			{
				ok = check(effects.front()->position == Point{origin.x + 1, origin.y}
					&& effects.front()->flyingDirection == Point{32, -32}
					&& effects.front()->speed == 8,
					"texture selection preserves the existing projectile position, movement vector and speed") && ok;
			}
		}
		for (const auto item : {std::pair<int, int>{1, 0}, {8, 5}, {32, 22}})
		{
			magic->flyImage->directions = item.first;
			magic->flyImage->frame.resize(static_cast<std::size_t>(item.first) * 3);
			for (std::size_t index = 0; index < magic->flyImage->frame.size(); ++index)
			{
				magic->flyImage->frame[index].xOffset = static_cast<int>(index);
			}
			const Point destination{origin.x + 1 + std::abs(origin.y % 2), origin.y - 1};
			const auto effects = kind == mmkFly
				? Magic::addFlyEffect(magic, nullptr, origin, destination, 1, 0, 0, 0)
				: Magic::addContinuousFlyEffect(magic, nullptr, origin, destination, 1, 0, 0, 0);
			int frameIndex = -1;
			if (effects.size() == 1)
			{
				effects.front()->loadImage(&frameIndex, nullptr);
			}
			ok = check(frameIndex >= 0 && frameIndex / 3 == item.second,
				"straight flight uses the actual screen movement for every texture direction count") && ok;
		}
	}
	return ok;
}
}

bool runOriginalMovementRuntimeTests()
{
	bool ok = checkWorldZoomRendering();
	GameManager manager;
	manager.map->data = std::make_shared<MapData>();
	manager.map->data->head.width = 256;
	manager.map->data->head.height = 512;
	manager.map->data->tile.assign(256, std::vector<MapTile>(512));
	const Point origin = { 100, 200 };
	const float savedSpeed = Config::getGameSpeed();
	ok = checkScreenStraightFlightTextureDirections(origin) && ok;
	const Point previousViewport = SpatialCoverageTestAccess::exchangeLogicalSize({640, 480});
	for (const Point viewport : {Point{640, 480}, Point{1280, 720}})
	{
		SpatialCoverageTestAccess::exchangeLogicalSize(viewport);
		for (const auto& placement : {std::pair<Point, PointEx>{{20, 40}, {1568.0f, 864.0f}},
			std::pair<Point, PointEx>{{20, 41}, {1600.0f, 880.0f}}})
		{
			manager.scriptAPI.setMapPos(placement.first.x, placement.first.y);
			const PointEx center = Map::getTilePositionEx(manager.camera->position, {}, {}, {})
				+ manager.camera->offset;
			ok = check(near(center, placement.second),
				"SetMapPos preserves the native 640 reference center for both row parities and viewports") && ok;
		}
	}
	SpatialCoverageTestAccess::exchangeLogicalSize(previousViewport);
	const bool previousInput = manager.global.data.canInput;
	for (const bool inputEnabled : {false, true})
	{
		manager.global.data.canInput = inputEnabled;
		manager.camera->position = origin;
		manager.camera->offset = {};
		manager.scriptAPI.moveScreenEx(origin.x, origin.y, 1);
		ok = check(!OriginalMovementRuntimeTestAccess::isMoving(*manager.camera)
			&& manager.global.data.canInput == inputEnabled,
			"same-position MoveScreenEx completes without a nested wait and preserves prior input permission") && ok;
	}
	manager.global.data.canInput = previousInput;
	{
		class CameraFrame final : public Element
		{
			void onRun() override
			{
				// Drive the blocking Lua command with one game update in this headless test.
				SpatialCoverageTestAccess::advance(*gm->camera, 1000);
				gm->camera->setRunning(false);
			}
		};
		auto frame = std::make_shared<CameraFrame>();
		manager.camera->addChild(frame);
		manager.camera->position = origin;
		manager.camera->offset = {};
		const auto previousProfile = std::exchange(manager.global.moveScreenProfile, ScriptMoveScreenProfile::Native);
		const std::string command = "movescreen(-1,0,2)";
		const auto result = manager.script.runExactResourceBytes({command.begin(), command.end()}, "camera.txt");
		ok = check(result.succeeded() && near(displacement(*manager.camera, origin), {4.0f, 2.0f})
			&& !OriginalMovementRuntimeTestAccess::isMoving(*manager.camera) && manager.global.data.canInput == previousInput,
			"the native Lua command accepts a negative direction and completes its final step") && ok;
		manager.global.moveScreenProfile = previousProfile;
		manager.camera->removeChild(frame);
	}
	ok = checkScreenStraightFlightTextureDirections({origin.x, origin.y + 1}) && ok;
	manager.global.magicTimingMode = MagicTimingMode::LogicFrames;
	for (const float gameSpeed : { (float)SPEED_TIME_DEFAULT, (float)SPEED_TIME_MAX })
	{
		Config::setGameSpeed(gameSpeed);
		for (const int chunk : { 8, 16, 40 })
		{
			for (const int kind : { mmkFly, mmkFlyContinuous, mmkMoveLine })
			{
				for (const int waitingFrames : { 0, 10 })
				{
					auto magic = std::make_shared<Magic>();
					magic->level[1].moveKind = kind;
					magic->level[1].lifeFrame = 40;
					magic->level[1].waitFrame = waitingFrames;
					magic->level[1].speed = 8;
					magic->noExplodeWhenLifeFrameEnd = 1;
					Effect effect;
					effect.level = 1;
					effect.initFromMagic(magic);
					effect.position = origin;
					effect.flyingDirection = { 1, 0 };
					if (waitingFrames > 0) effect.doing = ekHiding;
					else effect.beginFly();
					OriginalMovementRuntimeTestAccess::advance(effect, 0);
					ok = check(near(displacement(effect, origin), {})
						&& OriginalMovementRuntimeTestAccess::remaining(effect) == 40.0,
						"paused effects consume neither lifetime nor displacement") && ok;
					int elapsed = 0;
					while (!(effect.result & erLifeExhaust) && elapsed < 2000)
					{
						OriginalMovementRuntimeTestAccess::advance(effect, chunk);
						elapsed += chunk;
					}
					const float duration = (40.0f + waitingFrames) /
						getLegacyMovementFrameCount(1.0f, gameSpeed);
					const float expectedDistance = kind == mmkMoveLine ? 640.0f : 320.0f;
					ok = check((effect.result & erLifeExhaust) && near(displacement(effect, origin), {expectedDistance, 0.0f})
						&& elapsed + 0.02f >= duration && elapsed <= duration + chunk + 0.02f,
						"Sword2 default/max share forty travel steps, including delayed activation and the last partial update") && ok;
				}
			}
		}
	}
	for (const float gameSpeed : { (float)SPEED_TIME_DEFAULT, (float)SPEED_TIME_MAX })
	{
		Config::setGameSpeed(gameSpeed);
		manager.global.magicTimingMode = MagicTimingMode::NativeAnimationFrames;
		for (const int interval : { 5, 25 })
		{
			for (const int chunk : { 8, 16, 40 })
			{
				auto magic = std::make_shared<Magic>();
				magic->level[1].moveKind = mmkFly;
				magic->level[1].lifeFrame = 40;
				magic->level[1].speed = 8;
				magic->noExplodeWhenLifeFrameEnd = 1;
				magic->flyImage = std::make_shared<IMPImage>();
				magic->flyImage->interval = interval;
				magic->flyImage->frame.resize(8);
				Effect effect;
				effect.level = 1;
				effect.initFromMagic(magic);
				effect.position = origin;
				effect.flyingDirection = {1, 0};
				effect.beginFly();
				for (int elapsed = 0; !(effect.result & erLifeExhaust) && elapsed < 2500; elapsed += chunk)
					OriginalMovementRuntimeTestAccess::advance(effect, chunk);
				const float stepsPerFrame = std::floor(interval * getLegacyMovementFrameCount(1.0f, gameSpeed)) + 1.0f;
				ok = check((effect.result & erLifeExhaust)
					&& near(displacement(effect, origin), {8.0f * (40.0f * stepsPerFrame - 1.0f), 0.0f}),
					"native animation lifetime samples interval at logical steps and is independent of render chunking") && ok;
			}
		}
		manager.global.magicTimingMode = MagicTimingMode::CSharpAnimationFrames;
		for (const int chunk : { 16, 40 })
		{
			auto magic = std::make_shared<Magic>();
			magic->level[1].moveKind = mmkFly;
			magic->level[1].lifeFrame = 3;
			magic->level[1].speed = 8;
			magic->noExplodeWhenLifeFrameEnd = 1;
			magic->flyImage = std::make_shared<IMPImage>();
			magic->flyImage->interval = 25;
			magic->flyImage->frame.resize(8);
			Effect effect;
			effect.level = 1;
			effect.initFromMagic(magic);
			effect.position = origin;
			effect.flyingDirection = {1, 0};
			effect.beginFly();
			int elapsed = 0;
			while (!(effect.result & erLifeExhaust) && elapsed < 1000)
			{
				OriginalMovementRuntimeTestAccess::advance(effect, chunk);
				elapsed += chunk;
			}
			const int expectedElapsed = chunk == 16 ? 96 : 160;
			ok = check((effect.result & erLifeExhaust) && elapsed == expectedElapsed
				&& near(displacement(effect, origin), {8.0f * getLegacyMovementFrameCount(static_cast<float>(expectedElapsed), gameSpeed), 0.0f}),
				"real C# effects use animation count rather than a fixed millisecond duration at default and maximum speed") && ok;
		}
	}
	MagicFlightClock csharp;
	csharp.mode = MagicTimingMode::CSharpAnimationFrames;
	csharp.framesRemaining = 3;
	csharp.advance(40, 0.064, 25);
	csharp.advance(40, 0.064, 25);
	ok = check(csharp.framesRemaining == 1 && csharp.animationElapsedMilliseconds == 30,
		"C# consumes at most one animation frame per update and retains excess milliseconds") && ok;
	csharp.advance(0, 0.064, 25);
	ok = check(csharp.framesRemaining == 1, "paused C# effects do not drain accumulated remainder") && ok;
	const auto finalAnimation = csharp.advance(1, 0.064, 25);
	const auto terminalUpdate = csharp.advance(1, 0.064, 25);
	ok = check(!finalAnimation.expired && terminalUpdate.expired
		&& std::abs(terminalUpdate.movementFrames - 0.064) < 0.000001,
		"C# performs movement before finishing on the update following the final animation frame") && ok;
	MagicFlightClock changingSpeed;
	changingSpeed.mode = MagicTimingMode::LogicFrames;
	changingSpeed.framesRemaining = 40;
	double traveled = changingSpeed.advance(160, 0.064, 5).movementFrames;
	traveled += changingSpeed.advance(1000, 0.096, 5).movementFrames;
	ok = check(std::abs(traveled - 40.0) < 0.000001 && changingSpeed.framesRemaining == 0,
		"changing speed in flight preserves the remaining logical travel budget") && ok;
	manager.global.magicTimingMode = MagicTimingMode::FixedMilliseconds;
	for (const float gameSpeed : { (float)SPEED_TIME_DEFAULT, (float)SPEED_TIME_MAX })
	{
		Config::setGameSpeed(gameSpeed);
		const float stepsPerSecond = gameSpeed == (float)SPEED_TIME_DEFAULT ? 64.0f : 96.0f;
		for (const int chunk : { 8, 16, 40 })
		{
			for (const int kind : { mmkFly, mmkFlyContinuous, mmkMoveLine })
			{
				for (const Point direction : { Point{ 1, 0 }, Point{ 0, 1 }, Point{ 1, 1 } })
				{
					Effect effect;
					effect.position = origin;
					effect.flyingDirection = direction;
					effect.magic.level[0].moveKind = kind;
					for (int elapsed = 0; elapsed < 1000; elapsed += chunk)
					{
						effect.updateEffectPosition(std::min(chunk, 1000 - elapsed), 8.0f);
					}
					const float originalStepX = 2.0f * direction.x;
					const float originalStepY = (float)direction.y;
					const float divisor = kind == mmkMoveLine
						? std::hypot((float)direction.x, (float)direction.y)
						: std::hypot(originalStepX, originalStepY);
					const PointEx expected = { originalStepX / divisor * 8.0f * stepsPerSecond,
						originalStepY / divisor * 8.0f * stepsPerSecond };
					ok = check(near(displacement(effect, origin), expected),
						"real effect movement preserves original straight/wall direction rules at both speeds and render intervals") && ok;
					const PointEx stopped = displacement(effect, origin);
					effect.updateEffectPosition(0, 8.0f);
					effect.updateEffectPosition(40, 0.0f);
					ok = check(near(displacement(effect, origin), stopped),
						"zero elapsed time and zero projectile speed do not advance") && ok;
				}
			}

			const std::pair<int, Point> cameraDirections[] = {
				{0, {0, 1}}, {1, {-2, 1}}, {2, {-2, 0}}, {3, {-2, -1}},
				{4, {0, -1}}, {5, {2, -1}}, {6, {2, 0}}, {7, {2, 1}},
				{8, {0, 1}}, {9, {-2, 1}}, {-1, {2, 1}}, {99, {-2, -1}},
				{std::numeric_limits<int>::min(), {0, 1}}, {std::numeric_limits<int>::max(), {2, 1}}
			};
			for (const auto& [direction, step] : cameraDirections)
			{
				auto& camera = *manager.camera;
				camera.position = origin;
				camera.offset = {};
				camera.setFlyTo(direction, 64, 1);
				OriginalMovementRuntimeTestAccess::advance(camera, 0);
				ok = check(near(displacement(camera, origin), {}),
					"a zero-time camera update consumes no script steps") && ok;
				int elapsed = 0;
				while (OriginalMovementRuntimeTestAccess::isMoving(camera) && elapsed < 2000)
				{
					OriginalMovementRuntimeTestAccess::advance(camera, chunk);
					elapsed += chunk;
				}
				const PointEx expected = { step.x * 65.0f, step.y * 65.0f };
				const float duration = 65000.0f / stepsPerSecond;
				ok = check(!OriginalMovementRuntimeTestAccess::isMoving(camera)
					&& near(displacement(camera, origin), expected)
					&& elapsed + 0.02f >= duration && elapsed <= duration + chunk + 0.02f,
					"directional camera movement finishes at the original endpoint independently of refresh rate") && ok;

				camera.position = origin;
				camera.offset = {};
				OriginalMovementRuntimeTestAccess::setCSharpMove(camera, direction, 100, 2);
				elapsed = 0;
				while (OriginalMovementRuntimeTestAccess::isMoving(camera) && elapsed < 2500)
				{
					OriginalMovementRuntimeTestAccess::advance(camera, chunk);
					elapsed += chunk;
				}
				const double unitX = step.x / 2.0;
				const double unitY = step.y;
				const double length = std::hypot(unitX, unitY);
				const PointEx csharpExpected = { static_cast<float>(std::trunc(unitX / length * 400.0)),
					static_cast<float>(std::trunc(unitY / length * 400.0)) };
				ok = check(!OriginalMovementRuntimeTestAccess::isMoving(camera)
					&& near(displacement(camera, origin), csharpExpected)
					&& elapsed + 0.02f >= 100000.0f / stepsPerSecond
					&& elapsed <= 100000.0f / stepsPerSecond + chunk + 0.02f,
					"C# camera uses a unit circle, exactly N steps and integer pixels at both speeds and all render intervals") && ok;
			}

			auto& camera = *manager.camera;
			camera.position = origin;
			camera.offset = {};
			camera.flyToPosition(origin.x + 1, origin.y, 1);
			int elapsed = 0;
			while (OriginalMovementRuntimeTestAccess::isMoving(camera) && elapsed < 2000)
			{
				OriginalMovementRuntimeTestAccess::advance(camera, chunk);
				elapsed += chunk;
			}
			const float duration = 64000.0f / stepsPerSecond;
			ok = check(near(displacement(camera, origin), {64.0f, 0.0f})
				&& elapsed + 0.02f >= duration && elapsed <= duration + chunk + 0.02f,
				"position camera movement uses the same legacy step duration and clamps to its target") && ok;

			for (const int nativeCount : {0, 100, 260})
			{
				for (const int nativeSpeed : {0, 1, 3})
				{
					camera.position = origin;
					camera.offset = {};
					camera.flyToEx(6, nativeCount, nativeSpeed);
					for (int elapsed = 0; OriginalMovementRuntimeTestAccess::isMoving(camera) && elapsed < 5000; elapsed += chunk)
						OriginalMovementRuntimeTestAccess::advance(camera, chunk);
					ok = check(!OriginalMovementRuntimeTestAccess::isMoving(camera)
						&& near(displacement(camera, origin), {2.0f * (nativeCount + 1) * nativeSpeed, 0.0f}),
						"native counts retain the final pre-decrement step and consume the supplied third-argument speed, including zero") && ok;
				}
			}
			for (const int signedSpeed : {0, -2})
			{
				camera.position = origin;
				camera.offset = {};
				OriginalMovementRuntimeTestAccess::setCSharpMove(camera, 4, 100, signedSpeed);
				for (int elapsed = 0; OriginalMovementRuntimeTestAccess::isMoving(camera) && elapsed < 2500; elapsed += chunk)
					OriginalMovementRuntimeTestAccess::advance(camera, chunk);
				ok = check(!OriginalMovementRuntimeTestAccess::isMoving(camera)
					&& near(displacement(camera, origin), {0.0f, -200.0f * signedSpeed}),
					"C# zero and signed speeds consume their frame count without adopting positional-speed normalization") && ok;
			}
			camera.setFlyTo(0, std::numeric_limits<int>::max(), 1);
			const double largeCount = OriginalMovementRuntimeTestAccess::remaining(camera);
			OriginalMovementRuntimeTestAccess::advance(camera, chunk);
			ok = check(largeCount == static_cast<double>(std::numeric_limits<int>::max()) + 1.0
				&& OriginalMovementRuntimeTestAccess::remaining(camera) < largeCount,
				"native N+1 neither overflows nor loses small updates for a large script count") && ok;
		}
	}
	Config::setGameSpeed(savedSpeed);
	return ok;
}

bool runNpcAttackRangeRuntimeTests()
{
	GameManager manager;
	manager.map->data = std::make_shared<MapData>();
	manager.map->data->head.width = manager.map->data->head.height = 256;
	manager.map->data->tile.assign(256, std::vector<MapTile>(256));
	const Point origin{100, 100};
	auto caster = std::make_shared<NPC>();
	caster->kind = nkBattle;
	caster->relation = nrHostile;
	caster->attackRadius = 100;
	caster->visionRadius = 120;
	caster->attackLevel = 1;
	caster->life = caster->lifeMax = 100;
	caster->setPosition(origin, false);
	manager.npcManager->addNPC(caster);
	manager.player->life = manager.player->info.lifeMax = 100;
	manager.map->createDataMap();
	const auto targetAt = [&](int distance)
	{
		Point target = origin;
		for (int step = 0; step < distance; ++step) target = Map::getSubPoint(target, 0);
		return target;
	};
	const auto makeMagic = [](int lifeFrames, int moveKind, int interval, const char* name)
	{
		auto magic = std::make_shared<Magic>();
		magic->loadSucceeded = true;
		magic->iniName = name;
		magic->level[1].moveKind = moveKind;
		magic->level[1].lifeFrame = lifeFrames;
		magic->level[1].speed = 8;
		magic->noExplodeWhenLifeFrameEnd = 1;
		magic->flyImage = std::make_shared<IMPImage>();
		magic->flyImage->directions = 8;
		magic->flyImage->interval = interval;
		magic->flyImage->frame.resize(48);
		return magic;
	};
	const float savedSpeed = Config::getGameSpeed();
	bool ok = true;
	// Safe tiles for a 40-frame moving wall with LifeFrame and Interval both zero at default speed.
	for (const auto& [mode, zeroIntervalWallReach] : {
		std::pair{MagicTimingMode::FixedMilliseconds, 9}, std::pair{MagicTimingMode::LogicFrames, 9},
		std::pair{MagicTimingMode::NativeAnimationFrames, 8}, std::pair{MagicTimingMode::CSharpAnimationFrames, 1}})
	{
		manager.global.magicTimingMode = mode;
		for (const float gameSpeed : {static_cast<float>(SPEED_TIME_DEFAULT), static_cast<float>(SPEED_TIME_MAX)})
		{
			Config::setGameSpeed(gameSpeed);
			for (const int kind : {mmkFly, mmkFlyContinuous, mmkMoveLine})
			for (const int interval : {0, 25})
			for (const int lifeFrames : {40, 0})
			{
				auto magic = makeMagic(lifeFrames, kind, interval, "range-flight.ini");
				magic->flyImage->frame.resize(40 * magic->flyImage->directions);
				NPCAttackOption option;
				option.magic = magic;
				option.moveKind = kind;
				caster->npcMagic = magic;
				caster->attackOptions = {option};
				const int reach = caster->estimatePhysicalReach(*magic, 1);
				ok = check(reach > 0 && reach < caster->attackRadius, "range fixture is shorter than the NPC radius") && ok;
				if (lifeFrames == 0 && interval == 0 && kind == mmkMoveLine && gameSpeed == static_cast<float>(SPEED_TIME_DEFAULT))
				{
					ok = check(reach == zeroIntervalWallReach, "zero-LifeFrame wall uses the current mode's animation cycle") && ok;
				}
				for (const bool nativeProtocol : {false, true})
				{
					manager.global.feature.nativeNpcAttackAtAnimationEnd = nativeProtocol;
					ok = check(caster->calcEffectiveUseDistance(option) == reach
						&& caster->getAttackApproachDistance() == reach
						&& caster->canAnyAttackOptionHitTarget(targetAt(reach))
						&& !caster->canAnyAttackOptionHitTarget(targetAt(reach + 1)),
						"ordinary and native AI share the current lifetime's attack and approach boundary") && ok;
					ok = check(caster->isTooCloseForAttackOption(option, origin, targetAt(reach / 2))
						&& !caster->isTooCloseForAttackOption(option, origin, targetAt(reach / 2 + 1))
						&& !caster->isTooCloseForAttackOption(option, origin, targetAt(reach)),
						"retreat uses the inclusive half-reach boundary even when NPC AttackRadius is much larger") && ok;
				}
				for (const int chunk : {8, 40})
				{
					Effect effect;
					effect.level = 1;
					effect.initFromMagic(magic);
					effect.position = origin;
					effect.flyingDirection = {1, 0};
					effect.beginFly();
					for (int elapsed = 0; !(effect.result & erLifeExhaust) && elapsed < 10000; elapsed += chunk)
						OriginalMovementRuntimeTestAccess::advance(effect, chunk);
					ok = check((effect.result & erLifeExhaust)
						&& displacement(effect, origin).x >= reach * TILE_WIDTH,
						"AI reach remains inside actual horizontal effect travel at small and large update chunks") && ok;
				}
			}
		}
	}
	Config::setGameSpeed(SPEED_TIME_DEFAULT);
	manager.global.magicTimingMode = MagicTimingMode::LogicFrames;
	manager.global.feature.nativeNpcAttackAtAnimationEnd = true;
	NPCAttackOption square;
	square.moveKind = mmkRegion;
	square.magic = makeMagic(0, mmkRegion, 0, "range-square.ini");
	square.region = square.magic->level[1].region = mrSquare;
	square.shapeRange = caster->getAttackOptionShapeRange(mmkRegion, mrSquare, 1);
	const Point squareTarget = targetAt(MAGIC_MAX_CAST_DISTANCE);
	const auto squareRangeMatchesCast = [&](bool centredOnTarget)
	{
		const auto effects = Magic::addEffect(square.magic, caster, origin, squareTarget, 1, 1, 0, lkEnemy, nullptr);
		const bool coversTarget = std::any_of(effects.begin(), effects.end(), [&](const auto& effect)
		{
			return effect != nullptr && effect->position == squareTarget;
		});
		return !effects.empty() && coversTarget == centredOnTarget
			&& caster->calcEffectiveUseDistance(square) == (centredOnTarget ? MAGIC_MAX_CAST_DISTANCE : square.shapeRange);
	};
	ok = check(squareRangeMatchesCast(true),
		"a target-centred square with a large NPC radius reaches the position-cast limit") && ok;
	for (int* originFlag : {&square.magic->beginAtUser, &square.magic->beginAtUserAddDirectionOffset,
		&square.magic->beginAtUserAddUserDirectionOffset})
	{
		*originFlag = 1;
		ok = check(squareRangeMatchesCast(false), "caster and adjacent square origins keep their local reach") && ok;
		square.magic->beginAtMouse = 1;
		ok = check(squareRangeMatchesCast(true), "the mouse origin takes priority and places the square at the target") && ok;
		square.magic->beginAtMouse = 0;
		*originFlag = 0;
	}
	for (int* orbitFlag : {&square.magic->roundMoveColockwise, &square.magic->roundMoveAnticlockwise})
	{
		*orbitFlag = 1;
		ok = check(squareRangeMatchesCast(false), "an orbit replaces the square and stays around the caster") && ok;
		*orbitFlag = 0;
	}
	manager.effectManager->freeResource();
	square.hasExplicitUseDistance = true;
	square.configuredUseDistance = 4;
	ok = check(caster->calcEffectiveUseDistance(square) == 4, "a square keeps its shorter explicit cast distance") && ok;
	NPCAttackOption primary, secondary;
	primary.magic = caster->npcMagic = makeMagic(80, mmkFly, 25, "range-primary.ini");
	secondary.magic = caster->npcMagic2 = makeMagic(24, mmkFly, 25, "range-secondary.ini");
	primary.moveKind = secondary.moveKind = mmkFly;
	secondary.sourceIndex = 1;
	caster->attackOptions = {primary, secondary};
	const int shortReach = caster->calcEffectiveUseDistance(secondary);
	ok = check(shortReach == 2 && caster->calcEffectiveUseDistance(primary) > shortReach
		&& caster->getAttackApproachDistance() == shortReach
		&& !caster->canMagicHitTarget(primary, origin, targetAt(shortReach + 1), 1)
		&& !caster->findReadyAttackOption(targetAt(shortReach + 1)).has_value(),
		"release-time native selection approaches far enough for either differently ranged slot") && ok;
	manager.global.feature.nativeNpcAttackAtAnimationEnd = false;
	ok = check(caster->getAttackApproachDistance() == caster->calcEffectiveUseDistance(primary)
		&& caster->findReadyAttackOption(targetAt(shortReach + 1)).has_value(),
		"ordinary preselection can still use the longer of two attacks") && ok;
	manager.global.feature.nativeNpcAttackAtAnimationEnd = true;
	int secondaryCount = 0;
	std::set<int> observedRolls;
	bool correctDraws = true;
	OriginalMovementRuntimeTestAccess::takeRandomDraw();
	for (int sample = 0; sample < 4096; ++sample)
	{
		const auto selected = caster->selectNativeAttackMagicAtRelease();
		const auto [minimum, maximum, roll] = OriginalMovementRuntimeTestAccess::takeRandomDraw();
		observedRolls.insert(roll);
		correctDraws = correctDraws && minimum == 0 && maximum == 7
			&& selected == (roll == 0 ? secondary.magic : primary.magic);
		secondaryCount += selected == secondary.magic;
	}
	ok = check(correctDraws && observedRolls == std::set<int>{0, 1, 2, 3, 4, 5, 6, 7},
		"native release requests inclusive rolls 0 through 7 and selects the secondary slot only on zero") && ok;
	std::cout << "Native attack range: secondary=" << secondaryCount << "/4096, sharedReach=" << shortReach << '\n';
	NPCAttackOption selfOption;
	selfOption.magic = makeMagic(24, mmkSelf, 25, "range-self.ini");
	selfOption.moveKind = mmkSelf;
	selfOption.configuredUseDistance = 3;
	caster->npcMagic = selfOption.magic;
	caster->attackOptions = {selfOption, secondary};
	manager.global.magicTimingMode = MagicTimingMode::FixedMilliseconds;
	Config::setGameSpeed(SPEED_TIME_MAX);
	const auto cachedOption = caster->buildAttackCandidates(targetAt(1)).front().option;
	ok = check(cachedOption.magic == selfOption.magic,
		"the mixed native pair initially has a shorter self-effect stand-off distance") && ok;
	Config::setGameSpeed(SPEED_TIME_DEFAULT);
	ok = check(caster->getAttackApproachDistance() == 2
		&& caster->isTooCloseForAttackOption(cachedOption, origin, targetAt(1))
		&& !caster->isTooCloseForAttackOption(cachedOption, origin, targetAt(2)),
		"native retreat recalculates the pair after a speed change without retaining a stale self-effect exemption") && ok;
	caster->npcMagic = primary.magic;
	caster->attackOptions = {primary, secondary};
	manager.global.magicTimingMode = MagicTimingMode::LogicFrames;
	auto actionImage = std::make_shared<IMPImage>();
	actionImage->directions = 8;
	actionImage->interval = 20;
	actionImage->frame.resize(48);
	caster->res.stand.imagePackage = caster->res.walk.imagePackage = caster->res.attack.imagePackage = actionImage;
	caster->attackRadius = shortReach;
	caster->idle = 6;
	for (const int pathFinder : {pfBest, pfSingle})
	for (const bool nativeProtocol : {false, true})
	for (const bool blocked : {false, true})
	{
		caster->pathFinder = pathFinder;
		manager.global.feature.nativeNpcAttackAtAnimationEnd = nativeProtocol;
		caster->actionManager->restartActionIgnoringTransitions(acStand);
		caster->setPosition(origin, false);
		caster->clearCombatTargetMemory();
		caster->idledFrame = 0;
		manager.player->setPosition(targetAt(1), false);
		if (blocked)
		{
			for (int direction = 0; direction < 8; ++direction)
			{
				const Point neighbor = Map::getSubPoint(origin, direction);
				manager.map->data->tile[neighbor.y][neighbor.x].obstacle = 0x40;
			}
		}
		manager.map->createDataMap();
		const auto act = [&]() { return caster->evaluateAndPlan(manager.player) && caster->executeActionPlan(manager.player); };
		ok = check(act() && (blocked ? caster->isStanding() : caster->isWalking()),
			"a target at half reach retreats in the open and waits for Idle when blocked") && ok;
		if (blocked)
		{
			for (int frame = 1; frame < caster->idle; ++frame) caster->updateIdleFrame();
			ok = check(act() && caster->isStanding(), "blocked retreat waits through the last incomplete Idle frame") && ok;
			caster->updateIdleFrame();
			ok = check(act() && caster->isAttacking() && caster->idledFrame == 0,
				"blocked retreat starts one attack and consumes the completed Idle delay") && ok;
		}
		for (int direction = 0; direction < 8; ++direction)
		{
			const Point neighbor = Map::getSubPoint(origin, direction);
			manager.map->data->tile[neighbor.y][neighbor.x].obstacle = 0;
		}
	}
	caster->attackRadius = 100;
	caster->idle = 0;
	caster->actionManager->restartActionIgnoringTransitions(acStand);
	caster->setPosition(origin, false);
	caster->clearCombatTargetMemory();
	manager.player->setPosition(targetAt(shortReach + 1), false);
	manager.map->createDataMap();
	ok = check(caster->evaluateAndPlan(manager.player) && caster->executeActionPlan(manager.player)
		&& caster->isWalking(), "a short-ranged native attack approaches instead of retreating at the old NPC half-radius") && ok;
	caster->actionManager->restartActionIgnoringTransitions(acStand);
	primary.magic->level[1].lifeFrame = 8;
	secondary.magic->level[1].lifeFrame = 80;
	ok = check(caster->getAttackApproachDistance() == 1 && caster->executeActionPlan(manager.player)
		&& caster->isWalking(), "an active native plan recalculates the shared range when the limiting slot changes") && ok;
	primary.magic->level[1].lifeFrame = 80;
	secondary.magic->level[1].lifeFrame = 24;
	caster->actionManager->restartActionIgnoringTransitions(acStand);
	caster->setPosition(origin, false);
	caster->clearCombatTargetMemory();
	manager.player->setPosition(targetAt(shortReach), false);
	manager.map->createDataMap();
	ok = check(caster->evaluateAndPlan(manager.player) && caster->executeActionPlan(manager.player)
		&& caster->isAttacking() && manager.effectManager->effectList.empty(),
		"reaching the shared physical boundary starts one animation without an early effect") && ok;
	const UTime duration = caster->actionLastTime;
	const UTime release = calculateActionReleaseTime(duration, 6, manager.global.attackReleaseFrameRatio);
	if (release > 0 && release <= duration)
	{
		OriginalMovementRuntimeTestAccess::advance(*caster, release - 1);
		ok = check(manager.effectManager->effectList.empty(), "range changes keep the configured release gate") && ok;
		caster->npcMagic = caster->npcMagic2 = secondary.magic;
		OriginalMovementRuntimeTestAccess::advance(*caster, 1);
		ok = check(manager.effectManager->effectList.size() == 1
			&& manager.effectManager->effectList.front()->magic.iniName == secondary.magic->iniName,
			"native release still reads current slots at the release frame") && ok;
		OriginalMovementRuntimeTestAccess::advance(*caster, duration - release);
		ok = check(caster->isStanding() && manager.effectManager->effectList.size() == 1,
			"recovery finishes without releasing a second attack") && ok;
	}
	else
	{
		ok = check(false, "the range fixture has a positive release gate") && ok;
	}
	Config::setGameSpeed(savedSpeed);
	return ok;
}
