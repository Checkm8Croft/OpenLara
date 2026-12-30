#ifndef H_GYM
#define H_GYM

#include "format.h"
#include "ui.h"

// Flip effects of Lara's home (TR2 and TR3): the timer of the assault course,
// and in TR3 the spoken hints of the training
struct Gym {

    enum {
        FX_ASSAULT_RESET      = 28,
        FX_ASSAULT_STOP       = 29,
        FX_ASSAULT_START      = 30,
        FX_ASSAULT_FINISH     = 31,
    // TR3 only
        FX_ASSAULT_PENALTY_8  = 33,
        FX_ASSAULT_PENALTY_30 = 37,
        FX_HINT_FIRST         = 38,
        FX_HINT_SURFACE       = 55,  // 18th hint, only if Lara is on the water surface
        FX_HINT_LAST          = 56,
        FX_HINT_RESET         = 57,
    };

    int   hint;         // next hint of the sequence
    bool  timerActive;
    bool  timerVisible;
    float time;
    float hideTimer;
    float penaltyDelay; // the penalty pads fire every frame while Lara stands on them
    float bestTime;     // of this session

    Gym() : hint(0), timerActive(false), timerVisible(false), time(0.0f), hideTimer(0.0f), penaltyDelay(0.0f), bestTime(0.0f) {}

    void update() {
        float dt = Core::deltaTime;
        if (timerActive)
            time += dt;
        if (penaltyDelay > 0.0f)
            penaltyDelay -= dt;
        if (hideTimer > 0.0f) {
            hideTimer -= dt;
            if (hideTimer <= 0.0f)
                timerVisible = false;
        }
    }

    void penalty(float seconds) {
        if (!timerActive) return;
        if (penaltyDelay <= 0.0f)
            time += seconds;
        penaltyDelay = 0.5f; // one penalty for each visit of the pad
    }

    // returns the track with Lara's comment, 0 if none
    int finish(bool tr3) {
        if (!timerActive) return 0;
        timerActive = false;

        int track = 0;
        if (tr3) {
            hideTimer = 15.0f;
            if (time < 180.0f)
                track = 95;
        } else {
            if (bestTime <= 0.0f)
                track = time < 100.0f ? 19 : 21;    // best time yet / could've been faster
            else if (time < bestTime)
                track = 19;                         // best time yet
            else if (time < bestTime + 5.0f)
                track = 20;                         // almost
            else
                track = 18;                         // nowhere near the best one
        }

        if (bestTime <= 0.0f || time < bestTime)
            bestTime = time;

        return track;
    }

    int nextHint(int index, bool onWater) {
        static const uint8 tracks[] = { 108, 107, 115, 86, 118, 110, 82, 113, 114, 119, 98, 116, 117, 83, 109, 89, 96, 112, 90 };

        if (index != hint || (index == FX_HINT_SURFACE - FX_HINT_FIRST && !onWater))
            return 0;

        hint = (index == FX_HINT_LAST - FX_HINT_FIRST) ? 0 : hint + 1;
        return tracks[index];
    }

    // returns false if the effect doesn't belong to the gym
    bool trigger(int fx, TR::Version version, bool onWater, int &track) {
        track = 0;

        bool tr3 = (version & TR::VER_TR3) != 0;
        if (!tr3 && !(version & TR::VER_TR2))
            return false;

        switch (fx) {
            case FX_ASSAULT_RESET  : timerActive = timerVisible = false; hideTimer = 0.0f; return true;
            case FX_ASSAULT_STOP   : timerActive = false; hideTimer = 0.0f;                return true;
            case FX_ASSAULT_START  : timerActive = timerVisible = true; time = hideTimer = 0.0f; return true;
            case FX_ASSAULT_FINISH : track = finish(tr3);                                  return true;
        }

        if (!tr3)
            return false;

        if (fx == FX_ASSAULT_PENALTY_8)  { penalty(8.0f);  return true; }
        if (fx == FX_ASSAULT_PENALTY_30) { penalty(30.0f); return true; }
        if (fx == FX_HINT_RESET)         { hint = 0;       return true; }

        if (fx >= FX_HINT_FIRST && fx <= FX_HINT_LAST) {
            track = nextHint(fx - FX_HINT_FIRST, onWater);
            return true;
        }

        return false;
    }

    void render() {
        if (!timerVisible) return;
        char buf[16];
        int t = int(time * 100.0f);
        sprintf(buf, "%d:%02d.%02d", t / 6000, (t / 100) % 60, t % 100);
        UI::textOut(vec2(0, 32), buf, UI::aCenter, UI::width);
    }
};

#endif
