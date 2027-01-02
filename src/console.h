#ifndef H_CONSOLE
#define H_CONSOLE

#include "level.h"

// Command console, opened with "/". The game is paused while it's open.
// The platform code feeds it with the typed characters.
namespace Console {

    #define CONSOLE_LENGTH 48

    bool  active;
    char  line[CONSOLE_LENGTH];
    char  last[CONSOLE_LENGTH];     // previous command, recalled with the up arrow
    char  message[128];
    float messageTime;

    enum Key { CONSOLE_ENTER, CONSOLE_BACKSPACE, CONSOLE_ESCAPE, CONSOLE_UP };

    void print(const char *text, const char *value = "") {
        snprintf(message, sizeof(message), "%s%s", text, value);
        messageTime = 4.0f;
        LOG("console: %s\n", message);
    }

    void open(Level *level) {
        if (active || !level || inventory->video) // not during videos
            return;
        active      = true;
        line[0]     = 0;
        messageTime = 0.0f;
        Input::reset(); // don't keep the held keys pressed
    }

    void close() {
        active = false;
        Input::reset();
    }

    // level <number | id | section name of the gameflow>
    bool cmdLevel(Level *level, const char *arg) {
        if (!*arg) {
            print("usage: level <number or id>");
            return false;
        }

        TR::Version version = level->level.version;
        TR::GameFlow &flow = TR::flow;
        flow.require(version);

        int index = -1;

        char *end;
        long number = strtol(arg, &end, 10);
        if (!*end) { // 0 is Lara's home, 1 the first level, cutscenes are not counted
            if (number == 0)
                index = flow.home;
            else if (number > 0) {
                index = flow.start;
                for (int i = 1; i < number && index != -1; i++)
                    index = flow.entries[index].next;
            }
        } else {
            index = flow.find(arg);
            for (int i = 0; i < flow.count && index == -1; i++)
                if (TR::GameFlow::equal(arg, TR::LEVEL_INFO[flow.entries[i].id].id))
                    index = i;
        }

        if (index == -1) {
            print("unknown level: ", arg);
            return false;
        }

        TR::LevelID id = flow.entries[index].id;

        char path[255];
        TR::getGameLevelFile(path, version, id);
        if (!Stream::existsContent(path)) { // a missing file would leave the game stuck
            print("file not found: ", path);
            return false;
        }

        print("loading ", flow.entries[index].section);

        level->loadLevel(id);
        level->waitTrack = false;   // leave a running cutscene

        // close the menu, the level is loaded only when it's not active
        inventory->active     = false;
        inventory->phaseRing  = 0.0f;
        inventory->titleTimer = 0.0f;
        return true;
    }

    // returns false if the console has to stay open
    bool execute(Level *level, const char *text) {
        char command[CONSOLE_LENGTH];
        strcpy(command, text);

        char *name = TR::GameFlow::trim(command);
        if (*name == '/') name++;
        if (!*name) return true;

        char *arg = strchr(name, ' ');
        if (arg) {
            *arg++ = 0;
            arg = TR::GameFlow::trim(arg);
        } else
            arg = name + strlen(name);

        if (TR::GameFlow::equal(name, "level"))
            return cmdLevel(level, arg);

        print("unknown command: ", name);
        return false;
    }

    void onChar(char c) {
        int length = int(strlen(line));
        bool valid = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '_' || c == '-' || c == '.';
        if (active && valid && length < CONSOLE_LENGTH - 1) {
            line[length]     = c;
            line[length + 1] = 0;
        }
    }

    void onKey(Level *level, Key key) {
        if (!active) return;

        int length = int(strlen(line));
        switch (key) {
            case CONSOLE_BACKSPACE : if (length) line[length - 1] = 0; break;
            case CONSOLE_ESCAPE    : close(); break;
            case CONSOLE_UP        : strcpy(line, last); break;
            case CONSOLE_ENTER     :
                if (*line) strcpy(last, line);
                if (execute(level, line))
                    close();
                else
                    line[0] = 0;
                break;
        }
    }

    // the game font has no underscore (it leaves a blank), draw it as a small bar
    void drawText(MeshBuilder *mesh, const vec2 &pos, const char *text) {
        UI::textOut(pos, text);

        char prefix[sizeof(message)];
        for (int i = 0; text[i] && i < int(sizeof(prefix)) - 1; i++) {
            if (text[i] != '_') continue;
            memcpy(prefix, text, i);
            prefix[i] = 0;
            mesh->addDynBar(whiteSprite, vec2(pos.x + UI::getTextSize(prefix).x, pos.y), vec2(6, 2), 0xFF40A0E0);
        }
    }

    void render(Level *level) {
        if (messageTime > 0.0f && !active)
            messageTime -= Core::deltaTime;

        if (!active && messageTime <= 0.0f)
            return;

        Core::pushLights();
        UI::begin(float(Core::width) / float(Core::height));
        level->atlasGlyphs->bind(sDiffuse);
        Core::resetLights();

        MeshBuilder *mesh = level->mesh;
        float y = 480.0f - 40.0f;

        if (active) {
            char text[CONSOLE_LENGTH + 4];
            sprintf(text, "/%s_", line);
            mesh->addDynBar(whiteSprite, vec2(16, y - 20), vec2(UI::width - 32, 28), 0xC0000000);
            drawText(mesh, vec2(24, y), text);
        }

        if (messageTime > 0.0f)
            drawText(mesh, vec2(24, y - 32), message);

        UI::end();
        Core::popLights();
    }
}

#endif
