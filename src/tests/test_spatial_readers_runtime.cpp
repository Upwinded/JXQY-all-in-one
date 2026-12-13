#include "SpatialRuntimeFixture.h"
#include "../Game/Config/Config.h"
#include "../Game/Data/CollisionDetector.h"
#include <array>
#include <cstdlib>
#include <SDL3_image/SDL_image.h>

namespace
{
using namespace SpatialRuntimeFixture;

std::shared_ptr<Object> addObject(Scene &scene, Point position, int kind)
{
    auto object = std::make_shared<Object>();
    object->objName = "SpatialReaderObject";
    object->kind = kind;
    scene.game.objectManager->objectList.push_back(object);
    scene.game.objectManager->addChild(object);
    scene.game.map->spatialIndex.registerObject(object);
    object->setPosition(position);
    return object;
}

bool testObstacleReaders()
{
    Scene scene;
    scene.actor->beginWalk({10, 14});
    bool ok = check(!scene.game.map->canWalk({10, 12}) && !scene.game.map->canWalk({10, 14}) &&
                        scene.game.map->canWalkForActor({10, 12}, scene.actor) &&
                        scene.game.map->canWalkForActor({10, 14}, scene.actor),
                    "walk queries see current/reserved actors and ignore only the specified actor");
    struct ObjectCase
    {
        int kind;
        bool walk;
        bool jump;
        bool fly;
        bool sight;
    };
    for (const auto item :
         {ObjectCase{okDoor, false, false, false, false}, ObjectCase{okOrnament, false, true, false, true},
          ObjectCase{okBox, false, true, true, true}, ObjectCase{okBody, true, true, true, true},
          ObjectCase{okTrap, true, true, true, true}})
    {
        auto object = addObject(scene, {20, 20}, item.kind);
        ok = check(scene.game.map->canWalk({20, 20}) == item.walk && scene.game.map->canJump({20, 20}) == item.jump &&
                       scene.game.map->canFly({20, 20}) == item.fly &&
                       scene.game.map->canSeeTile({20, 20}) == item.sight,
                   "all object kinds retain their distinct walk/jump/fly/sight rules") &&
             ok;
        object->setPosition({22, 22});
        ok = check(scene.game.map->canWalk({20, 20}) && scene.game.map->canJump({20, 20}) &&
                       scene.game.map->canFly({20, 20}) && scene.game.map->canSeeTile({20, 20}),
                   "moving an object immediately releases its old query tile") &&
             ok;
        scene.game.objectManager->deleteObject("SpatialReaderObject");
        ok = check(scene.game.map->canWalk({22, 22}) && scene.game.map->canFly({22, 22}),
                   "removing an object immediately releases its new query tile") &&
             ok;
    }
    scene.actor->relocateTo({10, 12}, NPCRelocationReason::ScriptNPCPosition);
    auto landingBlocker = std::make_shared<NPC>();
    initializeActor(landingBlocker, {10, 20});
    scene.game.npcManager->addNPC(landingBlocker);
    scene.actor->beginJump({10, 20}, true);
    ok = check(scene.actor->stepList.empty() || scene.actor->stepList.front() != Point{10, 20},
               "an occupied landing is excluded through the character query") &&
         ok;
    scene.actor->relocateTo({10, 12}, NPCRelocationReason::ScriptNPCPosition);
    landingBlocker->setPosition({12, 20});
    scene.game.map->spatialIndex.synchronizeNPC(*landingBlocker, {Point{12, 20}, Point{10, 20}});
    scene.actor->beginJump({10, 20}, true);
    ok = check(scene.actor->stepList.empty() || scene.actor->stepList.front() != Point{10, 20},
               "a reserved landing is excluded through the same character query") &&
         ok;
    scene.actor->relocateTo({10, 12}, NPCRelocationReason::ScriptNPCPosition);
    scene.game.npcManager->deleteNPC(scene.game.npcManager->findNPCIndex(landingBlocker) - 1);
    auto door = addObject(scene, {10, 20}, okDoor);
    scene.actor->beginJump({10, 20}, true);
    ok = check(scene.actor->stepList.empty() || scene.actor->stepList.front() != Point{10, 20},
               "door objects also exclude jump landings") &&
         ok;
    scene.actor->relocateTo({10, 12}, NPCRelocationReason::ScriptNPCPosition);
    scene.game.objectManager->deleteObject(door->objName);
    scene.game.map->data->tile[16][10].obstacle = 0x62;
    scene.actor->beginJump({10, 20}, true);
    scene.advance(scene.actor->actionLastTime * 2);
    ok = check(scene.actor->getPosition() == Point{10, 20},
               "jumpable but unwalkable intermediate terrain preserves the existing flight rule") &&
         ok;
    return ok;
}

bool testLightReaders()
{
    Scene scene;
    scene.game.global.data.mainLum = 0;
    bool ok = true;
    for (const bool brightness : {false, true})
    {
        scene.game.global.feature.lumAsBrightness = brightness;
        auto object = addObject(scene, {12, 12}, okOrnament);
        object->lum = brightness ? 31 : olRed;
        auto lights = SpatialCoverageTestAccess::lights(*scene.game.weather, {12, 12}, 3);
        ok = check(lights.size() == 1 && lights.front().position == Point{12, 12},
                   "weather reads one registered object light in either brightness mode") &&
             ok;
        object->setPosition({16, 16});
        lights = SpatialCoverageTestAccess::lights(*scene.game.weather, {12, 12}, 3);
        ok = check(lights.empty(), "moved object no longer illuminates its old region") && ok;
        lights = SpatialCoverageTestAccess::lights(*scene.game.weather, {16, 16}, 3);
        ok = check(lights.size() == 1 && lights.front().position == Point{16, 16},
                   "moved object illuminates its new region once") &&
             ok;
        scene.game.map->createDataMap();
        lights = SpatialCoverageTestAccess::lights(*scene.game.weather, {16, 16}, 3);
        ok = check(lights.size() == 1, "rebuilding the index does not duplicate light sources") && ok;
        scene.game.objectManager->deleteObject(object->objName);
        ok = check(SpatialCoverageTestAccess::lights(*scene.game.weather, {16, 16}, 3).empty(),
                   "deleted object releases its light source immediately") &&
             ok;
    }
    return ok;
}

class SoftwareFrame
{
  public:
    SoftwareFrame()
    {
        SDL_Init(0);
        surface = make_shared_surface(SDL_CreateSurface(640, 480, SDL_PIXELFORMAT_ARGB8888));
        renderer = surface ? SDL_CreateSoftwareRenderer(surface.get()) : nullptr;
        previousRenderer = SpatialCoverageTestAccess::exchangeRenderer(renderer);
        previousSize = SpatialCoverageTestAccess::exchangeLogicalSize({640, 480});
        previousReady = SpatialCoverageTestAccess::exchangeFrameReady(true);
        previousAlpha = Config::playerAlpha;
        Config::playerAlpha = false;
    }
    ~SoftwareFrame()
    {
        Config::playerAlpha = previousAlpha;
        SpatialCoverageTestAccess::exchangeFrameReady(previousReady);
        SpatialCoverageTestAccess::exchangeLogicalSize(previousSize);
        SpatialCoverageTestAccess::exchangeRenderer(previousRenderer);
        if (renderer)
            SDL_DestroyRenderer(renderer);
    }
    bool pixel(int x, int y, std::array<Uint8, 4> expected)
    {
        auto image = make_shared_surface(SDL_RenderReadPixels(renderer, nullptr));
        std::array<Uint8, 4> actual{};
        return image && SDL_ReadSurfacePixel(image.get(), x, y, &actual[0], &actual[1], &actual[2], &actual[3]) &&
               actual == expected;
    }
    _shared_surface surface;
    SDL_Renderer *renderer = nullptr;

  private:
    SDL_Renderer *previousRenderer = nullptr;
    Point previousSize{};
    bool previousReady = false;
    bool previousAlpha = false;
};

_shared_imp solidAnimation(std::array<uint8_t, 4> color)
{
    auto result = std::make_shared<IMPImage>();
    result->interval = 60;
    result->directions = 8;
    result->frame.resize(8);
    for (auto &frame : result->frame)
    {
        frame.pixelWidth = 16;
        frame.pixelHeight = 16;
        frame.pixelData.resize(16 * 16 * 4);
        // Runtime decoded pixels use ARGB8888, hence BGRA byte order here.
        const std::array<uint8_t, 4> pixel{color[2], color[1], color[0], color[3]};
        for (std::size_t i = 0; i < frame.pixelData.size(); i += 4)
            std::copy(pixel.begin(), pixel.end(), frame.pixelData.begin() + i);
    }
    return result;
}

bool testActualMapComposition()
{
    SoftwareFrame frame;
    if (!check(frame.renderer != nullptr, "create actual software composition renderer"))
        return false;
    Scene scene;
    scene.game.camera->position = {10, 12};
    scene.game.camera->offset = {};
    scene.game.global.data.waterEffect = false;
    scene.game.global.data.asfStyle = 0x00FFFFFF;
    scene.actor->res.stand.imagePackage = solidAnimation({0, 0, 255, 255});
    auto object = addObject(scene, {10, 12}, okBox);
    object->res.image = solidAnimation({255, 0, 0, 255});
    const auto render = [&]()
    {
        SDL_SetRenderDrawColor(frame.renderer, 0, 0, 0, 255);
        SDL_RenderClear(frame.renderer);
        scene.game.map->drawMap();
    };
    render();
    bool ok = check(frame.pixel(324, 244, {0, 0, 255, 255}),
                    "actual Map drawing composites its NPC after the object at the same tile");
    auto other = std::make_shared<NPC>();
    initializeActor(other, {10, 12});
    other->res.stand.imagePackage = solidAnimation({0, 255, 0, 255});
    scene.game.npcManager->addNPC(other);
    render();
    ok = check(frame.pixel(324, 244, {0, 255, 0, 255}),
               "actual map composition preserves same-tile actor insertion order") &&
         ok;
    scene.actor->setPosition({10, 12});
    render();
    ok = check(frame.pixel(324, 244, {0, 255, 0, 255}),
               "same-tile synchronization does not reorder the composited actors") &&
         ok;
    other->setScriptHidden(true);
    render();
    ok = check(frame.pixel(324, 244, {0, 0, 255, 255}), "script-hidden actor no longer covers the old tile") && ok;
    scene.actor->relocateTo({30, 30}, NPCRelocationReason::ScriptNPCPosition);
    render();
    ok = check(frame.pixel(324, 244, {255, 0, 0, 255}), "relocation leaves no old actor sprite over the object") && ok;
    object->setPosition({20, 20});
    render();
    ok = check(frame.pixel(324, 244, {0, 0, 0, 255}), "object relocation releases its old composited pixel") && ok;
    object->setPosition({10, 12});
    render();
    if (const char *directory = std::getenv("JXQY_TEST_ARTIFACT_DIR"))
    {
        std::filesystem::create_directories(std::filesystem::u8path(directory));
        const auto path = std::filesystem::u8path(directory) / "spatial-map-composition.png";
        auto image = make_shared_surface(SDL_RenderReadPixels(frame.renderer, nullptr));
        ok = check(image && IMG_SavePNG(image.get(), path.u8string().c_str()), "write composition evidence") && ok;
    }
    return ok;
}
} // namespace

bool runSpatialReadersRuntimeTests()
{
    ResourceScope resource;
    bool ok = testObstacleReaders();
    ok = testLightReaders() && ok;
    ok = testActualMapComposition() && ok;
    std::cout << "SPATIAL_READERS obstacles_lights_software_composition passed=" << ok << '\n';
    return ok;
}
