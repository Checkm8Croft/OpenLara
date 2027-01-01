// Gameflow read from editable files: order of the levels, their data and the
// sequence of steps of each one. Every game has its own file, the engine only
// knows the level ids (they select level specific behaviour and localized names).
// Included by gameflow.h, inside the TR namespace.

#define GAMEFLOW_MAX_LEVELS  64
#define GAMEFLOW_MAX_FMV     4

struct GameFlow {

    struct Entry {
        char    section[32];
        LevelID id;
        bool    cutscene;
        char    file[64];
        char    name[64];
        char    screen[320];    // comma separated candidates
        int     music;          // -1 if none
        bool    removeWeapons;
        bool    play;
        bool    stats;
        char    fmv[GAMEFLOW_MAX_FMV][32];
        int     fmvCount;
        char    cutName[32];
        char    nextName[32];
        int     cut;            // index of the cutscene that follows the level, -1 if none
        int     next;           // index of the next level, -1 if the game ends
        int     line;
    };

    Entry entries[GAMEFLOW_MAX_LEVELS];
    int   count;
    int   title, home, start, last;
    char  startName[32], homeName[32];
    char  ending[32];
    char  dataFolder[32];   // data/<folder>/ contains the level files
    char  musicFolder[32];  // audio/<folder>/ contains the tracks
    char  pixFolder[32];    // pix/<folder>/ contains the pictures
    char  fmvFolder[32];    // fmv/<folder>/ contains the videos
    char  video[32];        // video being played
    int   type;             // 1..4, Tomb Raider of the loaded file, 0 if none
    int   line;
    char  path[64];         // loaded file
    char  game[32];         // file chosen by the user
    int   gameType;         // its type, 0 until it's read

    // picks the game to play, to be called before the engine starts
    bool select(const char *name) {
        if (!*name || strlen(name) >= sizeof(game) || strpbrk(name, "/\\."))
            return false;
        strcpy(game, name);
        return true;
    }

    // each game keeps its own saves, the default ones share the same file
    const char* getSaveName() const {
        static char name[64];
        if (!*game || (strlen(game) == 3 && (game[0] | 32) == 't' && (game[1] | 32) == 'r' && game[2] >= '1' && game[2] <= '4'))
            return "savegame.dat";
        sprintf(name, "savegame_%s.dat", game);
        return name;
    }

    static int typeOf(Version version) {
        if (version & VER_TR2) return 2;
        if (version & VER_TR3) return 3;
        if (version & VER_TR4) return 4;
        return 1;
    }

    static Version versionOf(int type) {
        static const Version versions[] = { VER_TR1, VER_TR1, VER_TR2, VER_TR3, VER_TR4 };
        return versions[type];
    }

    static bool equal(const char *a, const char *b) { // case insensitive
        for (; *a && *b; a++, b++)
            if (((*a >= 'a' && *a <= 'z') ? *a - 32 : *a) != ((*b >= 'a' && *b <= 'z') ? *b - 32 : *b))
                return false;
        return *a == *b;
    }

    static char* trim(char *s) {
        while (*s == ' ' || *s == '\t') s++;
        char *end = s + strlen(s);
        while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) *--end = 0;
        return s;
    }

    void fail(const char *message, const char *value = "") const {
        LOG("gameflow error: %s:%d: %s %s\n", path, line, message, value);
        exit(1);
    }

    void copy(char *dst, int size, const char *src) const {
        if (int(strlen(src)) >= size)
            fail("value too long:", src);
        strcpy(dst, src);
    }

    int number(const char *value) const {
        char *end;
        long n = strtol(value, &end, 10);
        if (!*value || *end || n < 0 || n > 255)
            fail("invalid number:", value);
        return int(n);
    }

    int find(const char *section) const {
        for (int i = 0; i < count; i++)
            if (equal(entries[i].section, section))
                return i;
        return -1;
    }

    int find(LevelID id) const {
        for (int i = 0; i < count; i++)
            if (entries[i].id == id)
                return i;
        return -1;
    }

    Entry* addEntry(const char *section, bool cutscene) {
        if (count == GAMEFLOW_MAX_LEVELS)
            fail("too many sections");
        if (find(section) != -1)
            fail("duplicated section:", section);
        Entry &e = entries[count++];
        memset(&e, 0, sizeof(e));
        copy(e.section, sizeof(e.section), section);
        e.id       = LVL_MAX;
        e.cutscene = cutscene;
        e.music    = -1;
        e.cut      = e.next = -1;
        e.line     = line;
        return &e;
    }

    void parseSequence(Entry &e, char *value) {
        for (char *step = strtok(value, ","); step; step = strtok(NULL, ",")) {
            step = trim(step);
            if (!*step) continue;

            char *arg = strchr(step, ':');
            if (arg) {
                *arg++ = 0;
                arg  = trim(arg);
                step = trim(step);
            }

            if (equal(step, "fmv") && arg) {
                if (e.play)
                    fail("fmv must come before play");
                if (e.fmvCount == GAMEFLOW_MAX_FMV)
                    fail("too many fmv steps");
                copy(e.fmv[e.fmvCount++], sizeof(e.fmv[0]), arg);
            } else if (equal(step, "play") && !arg) {
                e.play = true;
            } else if (equal(step, "cutscene") && arg && !e.cutscene && !*e.cutName) {
                if (!e.play)
                    fail("cutscene must come after play");
                copy(e.cutName, sizeof(e.cutName), arg);
            } else if (equal(step, "stats") && !arg && !e.cutscene) {
                e.stats = true;
            } else
                fail("unknown step:", step);
        }
    }

    void parseKey(Entry *e, const char *key, char *value) {
        if (!e) { // [game]
            if (equal(key, "version")) { // Tomb Raider 1, 2, 3 or 4
                if (count) fail("version must come before the levels");
                type = number(value);
                if (type < 1 || type > 4) fail("unsupported version:", value);
            }
            else if (equal(key, "start"))        copy(startName,   sizeof(startName),   value);
            else if (equal(key, "home"))         copy(homeName,    sizeof(homeName),    value);
            else if (equal(key, "ending"))       copy(ending,      sizeof(ending),      value);
            else if (equal(key, "data_folder"))  copy(dataFolder,  sizeof(dataFolder),  value);
            else if (equal(key, "music_folder")) copy(musicFolder, sizeof(musicFolder), value);
            else if (equal(key, "pix_folder"))   copy(pixFolder,   sizeof(pixFolder),   value);
            else if (equal(key, "fmv_folder"))   copy(fmvFolder,   sizeof(fmvFolder),   value);
            else fail("unknown key:", key);
            return;
        }

        if (equal(key, "id")) {
            for (int i = 1; i < LVL_MAX; i++)
                if (getGameVersionByLevel(LevelID(i)) == versionOf(type) && equal(value, LEVEL_INFO[i].id)) {
                    if (find(LevelID(i)) != -1)
                        fail("id already used:", value);
                    e->id = LevelID(i);
                    break;
                }
            if (e->id == LVL_MAX)
                fail("unknown level id:", value);
            if (isCutsceneLevel(e->id) != e->cutscene)
                fail("CUT ids belong to cutscene sections:", value);
        }
        else if (equal(key, "file"))     copy(e->file,   sizeof(e->file),   value);
        else if (equal(key, "name"))     copy(e->name,   sizeof(e->name),   value);
        else if (equal(key, "screen"))   copy(e->screen, sizeof(e->screen), value);
        else if (equal(key, "music"))    e->music = number(value);
        else if (equal(key, "weapons") && (equal(value, "keep") || equal(value, "remove")))
            e->removeWeapons = equal(value, "remove");
        else if (equal(key, "next"))     copy(e->nextName, sizeof(e->nextName), value);
        else if (equal(key, "sequence")) parseSequence(*e, value);
        else fail("unknown key or value:", key);
    }

    void parse(char *text) {
        Entry *entry = NULL;
        bool  isGame = false;

        for (char *p = text; p; ) {
            char *eol = strchr(p, '\n');
            if (eol) *eol = 0;
            line++;

            char *comment = strpbrk(p, ";#");
            if (comment) *comment = 0;

            char *s = trim(p);
            p = eol ? eol + 1 : NULL;
            if (!*s) continue;

            if (*s == '[') {
                char *end = strchr(s, ']');
                if (!end || end[1])
                    fail("invalid section:", s);
                *end = 0;
                s = trim(s + 1);
                entry  = NULL;
                isGame = false;

                if (equal(s, "game"))
                    isGame = true;
                else if (!type)
                    fail("missing version in [game]");
                else if (equal(s, "title")) {
                    title = count;
                    entry = addEntry("title", false);
                    static const LevelID titles[] = { LVL_TR1_TITLE, LVL_TR1_TITLE, LVL_TR2_TITLE, LVL_TR3_TITLE, LVL_TR4_TITLE };
                    entry->id = titles[type];
                } else if (!strncmp(s, "level ", 6))
                    entry = addEntry(trim(s + 6), false);
                else if (!strncmp(s, "cutscene ", 9))
                    entry = addEntry(trim(s + 9), true);
                else
                    fail("unknown section:", s);
                continue;
            }

            char *value = strchr(s, '=');
            if (!value || (!isGame && !entry))
                fail("expected key = value:", s);
            *value++ = 0;
            parseKey(entry, trim(s), trim(value));
        }
    }

    // index of a level section referenced by name
    int level(const char *section, bool cutscene) const {
        int i = find(section);
        if (i == -1 || i == title || entries[i].cutscene != cutscene)
            fail(cutscene ? "unknown cutscene:" : "unknown level:", section);
        return i;
    }

    void link() {
        if (title == -1) fail("missing [title] section");
        if (!*startName) fail("missing start in [game]");

        start = level(startName, false);
        home  = *homeName ? level(homeName, false) : -1; // not every game has one

        for (int i = 0; i < count; i++) {
            Entry &e = entries[i];
            line = e.line;

            if (!*e.file) fail("missing file in section:", e.section);
            if (i == title) continue;

            if (e.id == LVL_MAX) fail("missing id in section:", e.section);
            if (!e.play)         fail("missing play step in section:", e.section);

            if (e.cutscene) continue;

            if (*e.cutName)
                e.cut = level(e.cutName, true);

            if (equal(e.nextName, "title"))
                e.next = -1;
            else if (*e.nextName)
                e.next = level(e.nextName, false);
            else if (i != home)
                for (int j = i + 1; j < count && e.next == -1; j++)
                    if (!entries[j].cutscene)
                        e.next = j;
        }

        // the game ends with the last level reachable from the start one
        last = start;
        for (int steps = 0; entries[last].next != -1; steps++) {
            if (steps > count) fail("the levels form a loop");
            last = entries[last].next;
        }
    }

    static bool exists(const char *name) {
        char file[64];
        sprintf(file, "gameflow/%s.ini", name);
        return Stream::existsContent(file);
    }

    // the game can't run without its file
    void load(const char *name) {
        sprintf(path, "gameflow/%s.ini", name);

        count = line = 0;
        type  = 0;
        title = home = start = last = -1;
        startName[0] = homeName[0] = ending[0] = dataFolder[0] = musicFolder[0] = pixFolder[0] = fmvFolder[0] = video[0] = 0;

        if (!Stream::existsContent(path))
            fail("file not found");

        Stream stream(path);
        if (stream.size <= 0 || stream.size > 64 * 1024)
            fail("invalid file size");

        char *text = new char[stream.size + 1];
        stream.raw(text, stream.size);
        text[stream.size] = 0;
        parse(text);
        delete[] text;
        link();

        for (int i = 1; i < LVL_MAX; i++)
            if (getGameVersionByLevel(LevelID(i)) == versionOf(type))
                LEVEL_INFO[i].track = NO_TRACK;

        for (int i = 0; i < count; i++)
            if (entries[i].music != -1)
                LEVEL_INFO[entries[i].id].track = uint8(entries[i].music);
    }

    void readGameType() {
        if (*game && !gameType) {
            load(game);
            gameType = type;
        }
    }

    // loads the file of a game: the one chosen by the user, or gameflow/tr<type>.ini
    void require(int wanted) {
        readGameType();

        char name[32];
        if (*game && gameType == wanted)
            strcpy(name, game);
        else
            sprintf(name, "tr%d", wanted);

        char file[64];
        sprintf(file, "gameflow/%s.ini", name);
        if (type && !strcmp(file, path))
            return;

        load(name);
        if (type != wanted)
            fail("unexpected game type, check the version key of [game]");
    }

    void require(Version version) {
        require(typeOf(version));
    }

    const Entry* get(Version version, LevelID id) {
        require(version);
        int i = find(id);
        return i == -1 ? NULL : entries + i;
    }

    LevelID idOf(int index) const {
        return entries[index == -1 ? title : index].id;
    }

    // level that owns a cutscene, or the level itself
    int owner(int index) const {
        if (index != -1 && entries[index].cutscene)
            for (int i = 0; i < count; i++)
                if (entries[i].cut == index)
                    return i;
        return index;
    }

    LevelID getNext(Version version, LevelID id, bool &ended) {
        require(version);
        int i = find(id);
        ended = false;

        if (i != -1 && !entries[i].cutscene && entries[i].cut != -1) {
            char file[255]; // skip the scene if its file is not installed
            if (findFile(file, entries[entries[i].cut], version))
                return idOf(entries[i].cut);
        }

        i = owner(i);
        if (i == -1 || i == home)
            return idOf(title);

        ended = i == last;
        return idOf(entries[i].next);
    }

    // statistics screen of the level which has just been completed
    bool hasStats(Version version, LevelID id) {
        require(version);
        int i = owner(find(id));
        return i != -1 && entries[i].stats;
    }

    // the level whose file has this name gets its id, even if it's unknown or renamed
    LevelID findByFile(Version version, const char *filePath, LevelID fallback) {
        char name[32];
        sprintf(name, "tr%d", typeOf(version));
        readGameType();
        if (!(*game && gameType == typeOf(version)) && !exists(name))
            return fallback;
        require(version);

        const char *fileName = filePath;
        for (const char *p = filePath; *p; p++)
            if (*p == '/' || *p == '\\')
                fileName = p + 1;

        for (int i = 0; i < count; i++) {
            const char *slash = strrchr(entries[i].file, '/');
            const char *file  = slash ? slash + 1 : entries[i].file;

            char base[64];
            strncpy(base, fileName, sizeof(base) - 1);
            base[sizeof(base) - 1] = 0;
            if (!strchr(file, '.')) {
                char *ext = strrchr(base, '.');
                if (ext) *ext = 0;
            }
            if (equal(file, base))
                return entries[i].id;
        }
        return fallback;
    }

    // searches the file of a level, "preferred" selects the platform tried first
    bool findFile(char *dst, const Entry &e, Version preferred) {
        static const char *extensions[4][3] = {
            { "PHD", "PSX", "SAT" },
            { "TR2", "PSX", NULL  },
            { "TR2", "PSX", NULL  },
            { "tr4", NULL,  NULL  },
        };

        const char *exts[4] = { NULL, NULL, NULL, NULL };
        int extCount = 0;
        if (type != 4 && (preferred & VER_PSX)) exts[extCount++] = "PSX";
        if (type == 1 && (preferred & VER_SAT)) exts[extCount++] = "SAT";
        for (int i = 0; i < 3 && extensions[type - 1][i]; i++)
            if (!extCount || strcmp(exts[0], extensions[type - 1][i]))
                exts[extCount++] = extensions[type - 1][i];

        bool hasExt = strchr(e.file, '.') != NULL;
        if (hasExt)
            extCount = 1;

        char lower[64];
        strcpy(lower, e.file);
        StrUtils::toLower(lower);
        const char *files[] = { e.file, lower };

        char folder[64], cuts[64], level[16];
        if (strchr(e.file, '/')) // relative to data/, to share it between games
            strcpy(folder, "data/");
        else
            sprintf(folder, "data/%s/", dataFolder);
        sprintf(cuts,  "data/%s/cuts/", dataFolder);
        sprintf(level, "level/%d/", type);

        const char *dirs[] = { "DATA/", "data/", "", "PSXDATA/", level, "cuts/", "CUTS/" };
        int dirsCount = COUNT(dirs);
        if (*dataFolder) {
            dirs[0]   = folder;
            dirs[1]   = cuts;
            dirs[2]   = "cuts/";
            dirsCount = e.cutscene ? 3 : 1;
        }

        for (int x = 0; x < extCount; x++)
            for (int d = 0; d < dirsCount; d++)
                for (int f = 0; f < 2; f++) {
                    sprintf(dst, "%s%s%s%s", dirs[d], files[f], hasExt ? "" : ".", hasExt ? "" : exts[x]);
                    if (Stream::existsContent(dst))
                        return true;
                }

        // not found, give the usual path
    #ifdef _OS_WEB
        sprintf(dst, "%s%s%s", *dataFolder ? folder : level, e.file, hasExt ? "" : ".PSX");
    #else
        sprintf(dst, "%s%s%s%s", dirs[0], e.file, hasExt ? "" : ".", hasExt ? "" : exts[0]);
    #endif
        return false;
    }

    // "screen" is a list of pictures, the first existing one is used. A bare name
    // is searched in pix/<pix_folder>/, otherwise it's a path
    const char* getScreen(Version version, LevelID id) {
        static char result[128];
        static const char *exts[] = {
        #ifdef USE_WEBP
            "webp",
        #endif
            "png", "pcx", "bmp", "raw", "bin"
        };

        const Entry *e = get(version, id);
        if (!e || !*e->screen)
            return NULL;

        for (const char *p = e->screen; p; ) {
            const char *comma = strchr(p, ',');
            int length = comma ? int(comma - p) : int(strlen(p));

            char buf[128];
            if (length >= int(sizeof(buf)))
                return NULL;
            memcpy(buf, p, length);
            buf[length] = 0;
            char *name = trim(buf);

            if (strpbrk(name, "/.")) { // a path, the last one is taken even if missing
                strcpy(result, name);
                if (!comma || Stream::existsContent(result))
                    return result;
            } else if (*pixFolder) {
                for (int i = 0; i < COUNT(exts); i++) {
                    sprintf(result, "pix/%s/%s.%s", pixFolder, name, exts[i]);
                    if (Stream::existsContent(result))
                        return result;
                }
            }
            p = comma ? comma + 1 : NULL;
        }
        return NULL;
    }

    const char* getVideoPath(const char *name) {
        static char result[128];
        static const char *exts[] = { "FMV", "RPL", "CPK" };

        char folders[2][48];
        int count = 2;
        if (*fmvFolder) {
            sprintf(folders[0], "fmv/%s/", fmvFolder);
            count = 1;
        } else {
            strcpy(folders[0], "FMV/");
            sprintf(folders[1], "video/%d/", type);
        }

        for (int d = 0; d < count; d++)
            for (int i = 0; i < 3; i++) {
                sprintf(result, "%s%s.%s", folders[d], name, exts[i]);
                if (Stream::existsContent(result)) {
                    copy(video, sizeof(video), name);
                    return result;
                }
            }
        return NULL;
    }

    // custom names replace the localized titles
    void applyNames(Version version) {
        require(version);
        for (int i = 0; i < count; i++) {
            StringID str = LEVEL_INFO[entries[i].id].title;
            if (*entries[i].name && str != STR_EMPTY && str != STR_UNKNOWN)
                STR[str] = entries[i].name;
        }
    }
} flow;
