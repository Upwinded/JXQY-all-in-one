#pragma once
#include "SpatialTestQueries.h"
#include "MapV3ContractFixture.h"
#include "../Engine/Engine.h"
#include "../Game/GameManager/GameManager.h"
#include "../Game/GameManager/SaveFileManager.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>

class SpatialCoverageTestAccess
{
  public:
    static void advance(Element &element, UTime elapsed)
    {
        element.setTime(element.getTime() + elapsed);
        element.frameTime = elapsed;
        element.onUpdate();
    }

    static void draw(Element &element)
    {
        element.onDraw();
    }

    static std::vector<LightSource> lights(Weather &weather, Point center, int radius)
    {
        std::vector<LightSource> result;
        weather.collectLightSources(result, center, {}, {}, radius, radius, 0);
        return result;
    }

    static SDL_Renderer *exchangeRenderer(SDL_Renderer *renderer)
    {
        return Engine::renderer.exchange(renderer);
    }

    static Point exchangeLogicalSize(Point size)
    {
        auto *engine = Engine::getInstance();
        Point previous{engine->EngineBase::width, engine->EngineBase::height};
        engine->EngineBase::width = size.x;
        engine->EngineBase::height = size.y;
        return previous;
    }

    static bool exchangeFrameReady(bool ready)
    {
        return Engine::getInstance()->currentFrameReady.exchange(ready);
    }

    static void keyboard(GameController &controller, bool running)
    {
        controller.handleLegacyKeyboardMovement(false, false, false, true, running);
    }

    static void physical(GameController &controller, bool running)
    {
        controller.handlePhysicalMovement(1.0f, 0.0f, 1.0f, running);
    }
};

namespace SpatialRuntimeFixture
{
inline bool check(bool condition, const std::string &message)
{
    if (!condition)
        std::cerr << "FAILED: " << message << '\n';
    return condition;
}

inline bool writeResourceFixture(const std::string &name, const void *data, std::size_t size)
{
    const auto path = std::filesystem::u8path(File::getActiveResourceRoot()) /
                      std::filesystem::u8path(name);
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error)
        return false;
    std::ofstream output(path, std::ios::binary);
    output.write(static_cast<const char *>(data), static_cast<std::streamsize>(size));
    output.close();
    return !output.fail();
}

inline bool writeEmptyMap(const std::string &name = "spatial-coverage.map")
{
    constexpr int width = 40;
    constexpr int height = 41;
    auto bytes = MapV3ContractFixture::build();
    std::fill(bytes.begin() + MapV3ContractFixture::BaseHeaderLength,
              bytes.begin() + MapV3ContractFixture::HeaderLength + MapV3ContractFixture::NameLength, uint8_t{0});
    const std::size_t tilesOffset =
        MapV3ContractFixture::HeaderLength + MapV3ContractFixture::MpcCount * MapV3ContractFixture::InfoLength;
    bytes.resize(tilesOffset + width * height * MapV3ContractFixture::TileLength, 0);
    std::fill(bytes.begin() + tilesOffset, bytes.end(), uint8_t{0});
    MapV3ContractFixture::writeInt32(bytes, 64, width * height * MapV3ContractFixture::TileLength);
    MapV3ContractFixture::writeInt32(bytes, 68, width);
    MapV3ContractFixture::writeInt32(bytes, 72, height);
    return writeResourceFixture("map/" + name, bytes.data(), bytes.size());
}

class ResourceScope
{
  public:
    ResourceScope()
        : previousRoot(File::getActiveResourceRoot()), previousNamespace(File::getActiveSaveNamespace()),
          previousStateRoot(File::getUserDataRoot())
    {
        root = std::filesystem::temp_directory_path() /
               ("jxqy-spatial-coverage-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(root);
        if (!File::configureUserDataRoot((root / "state").u8string(), File::getAssetsCollectionRoot()))
            throw std::runtime_error("cannot isolate spatial regression state");
        File::setActiveResourceRoot(root.u8string());
        File::setActiveSaveNamespace("");
    }

    ~ResourceScope()
    {
        File::setActiveResourceRoot(previousRoot);
        File::setActiveSaveNamespace(previousNamespace);
        File::configureUserDataRoot(previousStateRoot, File::getAssetsCollectionRoot());
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }

    std::filesystem::path root;

  private:
    std::string previousRoot;
    std::string previousNamespace;
    std::string previousStateRoot;
};

enum class Role
{
    Player,
    NPC,
    Partner,
    Controlled,
    Summoned
};

inline const char *roleName(Role role)
{
    switch (role)
    {
    case Role::Player:
        return "player";
    case Role::NPC:
        return "npc";
    case Role::Partner:
        return "partner";
    case Role::Controlled:
        return "controlled";
    case Role::Summoned:
        return "summoned";
    }
    return "unknown";
}

inline void initializeActor(const std::shared_ptr<NPC> &actor, Point position)
{
    actor->npcName = "CoverageActor";
    actor->life = actor->lifeMax = actor->thew = actor->mana = 10000;
    actor->thewMax = actor->manaMax = 10000;
    actor->walkSpeed = 1;
    actor->pathFinder = pfBest;
    actor->isAIDisabled = true;
    actor->setTime(10000);
    NPCActionRes animation;
    animation.imagePackage = std::make_shared<IMPImage>();
    animation.imagePackage->directions = 8;
    animation.imagePackage->interval = 60;
    animation.imagePackage->frame.resize(48);
    actor->res.stand = actor->res.walk = actor->res.run = actor->res.jump = actor->res.hurt = animation;
    actor->res.astand = actor->res.awalk = actor->res.arun = actor->res.ajump = animation;
    actor->res.attack = actor->res.magic = actor->res.death = actor->res.sit = actor->res.special = animation;
    actor->setPosition(position, false);
    actor->actionManager->restartActionIgnoringTransitions(acStand);
    if (const auto player = std::dynamic_pointer_cast<Player>(actor))
        player->info.lifeMax = player->info.thewMax = player->info.manaMax = 10000;
}

class Scene
{
  public:
    explicit Scene(Role role = Role::NPC, Point origin = {10, 12}) : role(role)
    {
        game.global.data.NPCAI = false;
        game.varList.ensureInitialized();
        game.map->data = std::make_shared<MapData>();
        game.map->data->head.width = 40;
        game.map->data->head.height = 41;
        game.map->data->tile.assign(41, std::vector<MapTile>(40));
        initializeActor(game.player, {34, 34});
        game.player->npcName = "CoveragePlayer";
        game.map->createDataMap();
        if (role == Role::Player)
        {
            actor = game.player;
            actor->setPosition(origin);
        }
        else
        {
            actor = std::make_shared<NPC>();
            initializeActor(actor, origin);
            actor->kind = role == Role::Partner ? nkPartner : nkNormal;
            actor->relation = role == Role::Partner ? nrFriendly : nrNone;
            game.npcManager->addNPC(actor);
        }
        if (role == Role::Controlled)
        {
            roleEffect = std::make_shared<Effect>();
            game.player->beginControlCharacter(actor, roleEffect);
        }
        else if (role == Role::Summoned)
        {
            roleEffect = std::make_shared<Effect>();
            actor->transientSummonedNPC = true;
            actor->summonedByMagicEffect = roleEffect;
            actor->summonExperienceOwner = game.player;
        }
    }

    void advance(UTime elapsed)
    {
        game.setTime(game.getTime() + elapsed);
        SpatialCoverageTestAccess::advance(*actor, elapsed);
    }

    bool expect(std::optional<Point> occupied, std::optional<Point> reserved, const std::string &context,
                const std::vector<SpatialTestQueries::ExpectedActor> &others = {},
                const std::vector<SpatialTestQueries::ExpectedObject> &objects = {}) const
    {
        auto actors = others;
        if (actor != game.player)
            actors.push_back({game.player.get(), game.player->getPosition(), std::nullopt});
        actors.push_back({actor.get(), occupied, reserved});
        return SpatialTestQueries::checkCompleteState(game.map->spatialIndex, actors, objects,
                                                      std::string(roleName(role)) + "/" + context);
    }

    GameManager game;
    Role role;
    std::shared_ptr<NPC> actor;
    std::shared_ptr<Effect> roleEffect;
};
} // namespace SpatialRuntimeFixture
