#ifndef H_GAME
#define H_GAME

#include "core.h"
#include "format.h"
#include "cache.h"
#include "inventory.h"
#include "level.h"
#include "ui.h"
#include "console.h"
#include "savegame.h"

#define MAX_CHEAT_SEQUENCE 8

namespace Game {
    Level      *level;
    Stream     *nextLevel;
    ControlKey cheatSeq[MAX_PLAYERS][MAX_CHEAT_SEQUENCE];

    void cheatControl(int32 playerIndex) {
        ControlKey key = Input::lastState[playerIndex];

        if (key == cMAX || !level || level->level.isTitle() || level->level.isCutsceneLevel()) return;
        const ControlKey CHEAT_ALL_WEAPONS_1[] = { cLook, cWeapon, cDash, cDuck, cDuck, cDash, cRoll, cLook };
        const ControlKey CHEAT_ALL_WEAPONS_2[] = { cWeapon, cLook, cWeapon, cLook, cWeapon, cLook, cWeapon, cLook };
        
        const ControlKey CHEAT_SKIP_LEVEL_1[]  = { cDuck, cDash, cLook, cRoll, cWeapon, cLook, cDash, cDuck };
        const ControlKey CHEAT_SKIP_LEVEL_2[]  = { cJump, cLook, cJump, cLook, cJump, cLook, cJump, cLook };

        const ControlKey CHEAT_DOZY_MODE[]     = { cWalk, cLook, cWalk, cLook, cWalk, cLook, cWalk, cLook };

        for (int i = 0; i < MAX_CHEAT_SEQUENCE - 1; i++)
            cheatSeq[playerIndex][i] = cheatSeq[playerIndex][i + 1];
        cheatSeq[playerIndex][MAX_CHEAT_SEQUENCE - 1] = key;

        #define CHECK_CHEAT(seq) (!memcmp(&cheatSeq[playerIndex][MAX_CHEAT_SEQUENCE - COUNT(seq)], seq, sizeof(seq)))

    // add all weapons
        if (CHECK_CHEAT(CHEAT_ALL_WEAPONS_1) || CHECK_CHEAT(CHEAT_ALL_WEAPONS_2))
        {
            inventory->addWeapons();
            level->playSound(TR::SND_SCREAM);
        }

    // skip level
        if (CHECK_CHEAT(CHEAT_SKIP_LEVEL_1) || CHECK_CHEAT(CHEAT_SKIP_LEVEL_2))
        {
            level->loadNextLevel();
        }

    // dozy mode
        if (CHECK_CHEAT(CHEAT_DOZY_MODE))
        {
            Lara *lara = (Lara*)level->getLara(playerIndex);
            if (lara) {
                lara->setDozy(true);
            }
        }
    }

    void startLevel(Stream *lvl) {
        TR::LevelID id = TR::LVL_MAX;
        if (level)
            id = level->level.id;

        Input::stopJoyVibration();

        bool playVideo = true;
        if (loadSlot != -1)
            playVideo = !saveSlots[loadSlot].isCheckpoint();

        delete level;
        level = new Level(*lvl);

        bool playLogo = level->level.isTitle() && id == TR::LVL_MAX;
        playVideo = playVideo && (id != level->level.id);

        if (id == TR::LVL_MAX && !level->level.isTitle())
            playVideo = false;

        if (level->level.isTitle() && id != TR::LVL_MAX && !TR::isGameEnded)
            playVideo = false;

        level->init(playLogo, playVideo);

        UI::game = level;
        #if !defined(INV_GAMEPAD_ONLY)
            UI::helpTipTime = 5.0f;
        #endif
        delete lvl;
    }
}

void loadLevelAsync(Stream *stream, void *userData) {
    if (!stream) {
        if (Game::level) Game::level->isEnded = false;
        return;
    }
    Game::nextLevel = stream;
}

void loadSettings(Stream *stream, void *userData) {
    if (stream) {
        uint8 version;
        stream->read(version);
        if (version == SETTINGS_VERSION && stream->size == sizeof(Core::Settings)) {
            stream->raw((char*)&Core::settings + 1, stream->size - 1); // read settings data right after version number
        } else if (version == 7 && stream->size == sizeof(Core::Settings) - 1) {
            // version 7 has no detail.barMode, read the data around it and keep its default value
            char *data   = (char*)&Core::settings;
            int   offset = int((char*)&Core::settings.detail.barMode - data);
            stream->raw(data + 1, offset - 1);
            stream->raw(data + offset + 1, stream->size - offset);
        }
        delete stream;
    }

    if (Core::settings.detail.stereo == Core::Settings::STEREO_VR) {
        osToggleVR(true);
    }

    Core::settings.version = SETTINGS_VERSION;
    Core::setVSync(Core::settings.detail.vsync != 0);

    #if defined(_GAPI_SW) || defined(_GAPI_GU)
        Core::settings.detail.filter   = Core::Settings::LOW;
        Core::settings.detail.lighting = Core::Settings::LOW;
        Core::settings.detail.shadows  = Core::Settings::LOW;
        Core::settings.detail.water    = Core::Settings::LOW;
    #endif

    shaderCache = new ShaderCache();
    Game::startLevel((Stream*)userData);
}

static void readSlotAsync(Stream *stream, void *userData) {
    if (!stream) {
        saveResult = SAVE_RESULT_ERROR;
        return;
    }

    readSaveSlots(stream);
    delete stream;

    saveResult = SAVE_RESULT_SUCCESS;
}

void readSlots() {
    ASSERT(saveResult != SAVE_RESULT_WAIT);

    if (saveResult == SAVE_RESULT_WAIT)
        return;

    LOG("Read Slots...\n");
    saveResult = SAVE_RESULT_WAIT;

    osReadSlot(new Stream(SAVE_FILENAME, NULL, 0, readSlotAsync, NULL));
}

namespace Game {

    void stopChannel(Sound::Sample *channel) {
        if (level) level->stopChannel(channel);
    }

    void init(Stream *lvl) {
        loadSlot    = -1;
        nextLevel   = NULL;
        shaderCache = NULL;
        level       = NULL;

        memset(cheatSeq, 0, sizeof(cheatSeq));

        Core::init();
        Sound::callback = stopChannel;

        if (lvl->size == -1) {
            delete lvl;
            Core::quit();
            return;
        }

        Core::settings.version = SETTINGS_READING;
        Stream::cacheRead("settings", loadSettings, lvl);
        readSlots();
    }

    // Finds a level file given by the user: the path as is first, then, for a bare
    // file name, its uppercase variants inside the known data directories
    bool findLevelFile(const char *name, char *dst) {
        static const char *dirs[] = { "", "DATA/", "data/", "PSXDATA/", "level/1/", "level/2/", "level/3/" };

        size_t len = strlen(name);
        if (!len || len > 200)
            return false;

        bool hasPath = strchr(name, '/') || strchr(name, '\\');

        char names[3][255];
        for (int i = 0; i < 3; i++)
            strcpy(names[i], name);

        // names[1] = "LEVEL1.PHD", names[2] = "LEVEL1.phd"
        char *ext = strrchr(names[2], '.');
        int extPos = ext ? int(ext - names[2]) : int(len);
        for (int i = 0; i < int(len); i++) {
            char c = name[i];
            if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
            names[1][i] = c;
            if (i < extPos) names[2][i] = c;
        }

        int dirsCount = hasPath ? 1 : int(sizeof(dirs) / sizeof(dirs[0]));

        // the data folders of the games come first
        TR::flow.readGameType();
        for (int type = 1; type <= 4 && !hasPath; type++) {
            char flowName[8];
            sprintf(flowName, "tr%d", type);
            if (*TR::flow.game ? type != TR::flow.gameType : !TR::GameFlow::exists(flowName))
                continue;
            TR::flow.require(type);
            if (*TR::flow.dataFolder)
                for (int i = 0; i < 3; i++) {
                    sprintf(dst, "data/%s/%s", TR::flow.dataFolder, names[i]);
                    if (Stream::existsContent(dst))
                        return true;
                }
        }

        for (int d = 0; d < dirsCount; d++)
            for (int i = 0; i < (hasPath ? 1 : 3); i++) {
                sprintf(dst, "%s%s", dirs[d], names[i]);
                if (Stream::existsContent(dst))
                    return true;
            }

        strcpy(dst, name);
        return false;
    }

    void init(const char *lvlName = NULL) {
        #ifdef DEBUG_RENDER
            Debug::init();
        #endif
        char fileName[255];

        TR::isGameEnded = false;

        TR::Version version = TR::getGameVersion();
        if (!lvlName)
            TR::getGameLevelFile(fileName, version, TR::getTitleId(version));
        else if (!findLevelFile(lvlName, fileName))
            LOG("level file not found: \"%s\"\n", lvlName);

        inventory = new Inventory();

        init(new Stream(fileName));
    }

    void deinit() {
        freeSaveSlots();

        #ifdef DEBUG_RENDER
            Debug::deinit();
        #endif
        delete inventory;
        delete level;
        UI::deinit();
        delete shaderCache;
        Core::deinit();
    }

    void updateTick() {
        Input::update();
        Network::update();

        for (int32 i = 0; i < MAX_PLAYERS; i++)
        {
            if (level->players[i]) {
                cheatControl(i);
            }
        }

        // Only check for cStart if the inventory is not active.
        // Otherwise if cStart was binded to item selection key in inventory it would reset the player.
        if (!level->level.isTitle() && !inventory->isActive()) {
            if (Input::lastState[0] == cStart) level->addPlayer(0);
            if (Input::lastState[1] == cStart) level->addPlayer(1);
        }

        float dt = Core::deltaTime;
        if (Input::down[ikR]) // slow motion (for animation debugging)
            Core::deltaTime /= 10.0f;

        if (Input::down[ikT]) // fast motion
            for (int i = 0; i < 9; i++)
                level->update();

        level->update();

        Core::deltaTime = dt;
    }

    void quickSave() {
        if (!level || TR::isTitleLevel(level->level.id) || TR::isCutsceneLevel(level->level.id)) {
            return;
        }
        level->saveGame(level->level.id, true, false);
    }

    void quickLoad(bool forced = false) {
        if (!level) return;

        int slot = getSaveSlot(level->level.id, true);

        if (slot == -1) {
            slot = getSaveSlot(level->level.id, false);
        }

        if (slot > -1) {
            level->loadGame(slot);
            if (forced) {
                level->loadGame(slot);
                level->loadLevel(saveSlots[slot].getLevelID());
                level->loadNextLevelData();
                if (nextLevel) {
                    startLevel(nextLevel);
                    nextLevel = NULL;
                    inventory->titleTimer = 0.0f;
                }
            }
        }
    }

    bool update() {
    // async load for settings
        if (Core::settings.version == SETTINGS_READING)
            return true;

        PROFILE_MARKER("UPDATE");

        if (!Core::update())
            return false;

        float delta = Core::deltaTime;

        if (nextLevel) {
            startLevel(nextLevel);
            nextLevel = NULL;
        }

        if (level->isEnded)
            return true;

        if (Console::active) // the game is paused
            return true;

    #ifdef _DEBUG
        if (Input::down[ikF]) {
            level->flipMap();
            Input::down[ikF] = false;
        }
    #endif

    #ifdef _DEBUG_SHADERS
        if (Input::down[ikCtrl] && Input::down[ik1]) {
            delete shaderCache;
            shaderCache = new ShaderCache();
            Input::down[ik1] = false;
        }
    #endif

        if (Input::down[ik5] && !inventory->isActive()) {
            if (level->players[0]->canSaveGame())
                quickSave();
            Input::down[ik5] = false;
        }

        if (Input::down[ik9] && !inventory->isActive()) {
            quickLoad();
            Input::down[ik9] = false;
        }

        if (!level->level.isCutsceneLevel())
            delta = min(0.2f, delta);

        while (delta > EPS) {
            Core::deltaTime = min(delta, 1.0f / 30.0f);
            Game::updateTick();
            delta -= Core::deltaTime;
            if (Core::resetState) // resetTime was called
                break;
        }

        return true;
    }

    bool frameBegin() {
        if (Core::settings.version == SETTINGS_READING) return false;
        Core::reset();
        if (Core::beginFrame()) {
            level->renderPrepare();
            return true;
        }
        return false;
    }

    void frameRender() {
        if (Core::settings.version == SETTINGS_READING) return;

        PROFILE_MARKER("RENDER");
        PROFILE_TIMING(Core::stats.tFrame);

        level->render();
        #ifdef DEBUG_RENDER
            level->renderDebug();
        #endif    

        Console::render(level);
    }

    void frameEnd() {
        if (Core::settings.version == SETTINGS_READING) return;

        UI::renderTouch();
        Core::endFrame();
    }

    bool render() {
        if (frameBegin()) {
            frameRender();
            frameEnd();
            return true;
        }
        return false;
    }
}

#endif
