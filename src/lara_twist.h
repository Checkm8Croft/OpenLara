#ifndef H_LARA_TWIST
#define H_LARA_TWIST

#include "format.h"

// TR1 has no jump twist animations, so they're generated at load time from the
// ones of the level itself: the standing roll (a somersault with a half turn) is
// played in the air and blended with the poses of the jumps. The backward twist
// is the same roll played in reverse. No external files are needed and the level
// files are not modified.
namespace LaraTwist {

    #define LARA_TWIST_STATE    68  // twist state of TR2+, used by the game code
    #define LARA_TWIST_JOINTS   15
    #define LARA_TWIST_WINDOW   6   // frames of the jump loop that accept the twist
    #define LARA_TWIST_BLEND    4   // frames used to blend with the jump poses

    enum {
        ANIM_RUN_JUMP_RIGHT    = 17,  // airborne part of the running jump
        ANIM_RUN_JUMP_LEFT     = 19,
        ANIM_JUMP_BACK_LOOP    = 75,
        ANIM_JUMP_FORWARD_LOOP = 77,
        ANIM_ROLL_BEGIN        = 146,
        ANIM_ROLL_END          = 147,
    };

    struct Pose {
        TR::MinMax box;
        vec3       pos;
        quat       rot[LARA_TWIST_JOINTS];
    };

    // YXZ euler angles <-> quaternion
    inline quat fromAngles(const vec3 &a) {
        quat x(sinf(a.x * 0.5f), 0, 0, cosf(a.x * 0.5f));
        quat y(0, sinf(a.y * 0.5f), 0, cosf(a.y * 0.5f));
        quat z(0, 0, sinf(a.z * 0.5f), cosf(a.z * 0.5f));
        return y * x * z;
    }

    inline vec3 toAngles(const quat &q) {
        float m12 = 2.0f * (q.y * q.z - q.w * q.x);
        vec3 a;
        a.x = asinf(clamp(-m12, -1.0f, 1.0f));
        if (fabsf(m12) < 0.9999f) {
            a.y = atan2f(2.0f * (q.x * q.z + q.w * q.y), 1.0f - 2.0f * (q.x * q.x + q.y * q.y));
            a.z = atan2f(2.0f * (q.x * q.y + q.w * q.z), 1.0f - 2.0f * (q.x * q.x + q.z * q.z));
        } else { // gimbal lock, keep all the rotation in y
            a.y = atan2f(-2.0f * (q.x * q.z - q.w * q.y), 1.0f - 2.0f * (q.y * q.y + q.z * q.z));
            a.z = 0.0f;
        }
        return a;
    }

    inline uint16 packAngle(float angle) {
        return uint16(int(floorf(angle / PI2 * 1024.0f + 0.5f)) & 0x3FF);
    }

    inline quat blend(const quat &a, const quat &b, float t) {
        return a.lerp(b, t).normal();
    }

    inline void blend(Pose &pose, const Pose &target, float t) {
        for (int i = 0; i < LARA_TWIST_JOINTS; i++)
            pose.rot[i] = blend(pose.rot[i], target.rot[i], t);
    }

    template <typename T>
    T* grow(T *&array, int32 &count, int extra) {
        T *result = new T[count + extra];
        memcpy(result, array, count * sizeof(T));
        delete[] array;
        array  = result;
        T *ptr = result + count;
        count += extra;
        return ptr;
    }

    struct Generator {
        TR::Level &level;
        int       base; // first Lara animation

        Generator(TR::Level &level, int base) : level(level), base(base) {}

        int length(int index) const {
            const TR::Animation &anim = level.anims[base + index];
            return anim.frameEnd - anim.frameStart + 1;
        }

        TR::AnimFrame* getFrame(const TR::Animation &anim, int key) const {
            int size = anim.frameSize ? anim.frameSize : 10 + LARA_TWIST_JOINTS * 2;
            return (TR::AnimFrame*)&level.frameData[anim.frameOffset / 2 + key * size];
        }

        // pose of an animation at the given game frame
        Pose sample(int index, int frame) const {
            const TR::Animation &anim = level.anims[base + index];
            int rate    = max(1, int(anim.frameRate));
            int lastKey = (anim.frameEnd - anim.frameStart) / rate;
            int key     = min(frame / rate, lastKey);
            float t     = float(frame % rate) / rate;

            TR::AnimFrame *a = getFrame(anim, key);
            TR::AnimFrame *b = getFrame(anim, min(key + 1, lastKey));

            Pose pose;
            pose.box = a->box;
            pose.pos = vec3(a->pos).lerp(vec3(b->pos), t);
            for (int i = 0; i < LARA_TWIST_JOINTS; i++)
                pose.rot[i] = blend(fromAngles(a->getAngle(level.version, i)), fromAngles(b->getAngle(level.version, i)), t);
            return pose;
        }

        void writeFrame(uint16 *dst, const Pose &pose) const {
            memcpy(dst, &pose.box, sizeof(pose.box));
            dst[6] = uint16(int16(pose.pos.x));
            dst[7] = uint16(int16(pose.pos.y));
            dst[8] = uint16(int16(pose.pos.z));
            dst[9] = LARA_TWIST_JOINTS;
            dst += 10;

            for (int i = 0; i < LARA_TWIST_JOINTS; i++) {
                vec3 angles = toAngles(pose.rot[i]);
                uint16 x = packAngle(angles.x), y = packAngle(angles.y), z = packAngle(angles.z);
                uint16 a = uint16((x << 4) | (y >> 6));
                uint16 b = uint16(((y & 0x3F) << 10) | z);
                if (level.version & TR::VER_SAT)
                    swap(a, b);
                *dst++ = b;
                *dst++ = a;
            }
        }

        // creates the twist of the "from" jump loop, which ends in the "to" jump loop
        // turned by 180 degrees. Returns the index of the first animation
        int create(int from, int to, bool reverse) {
            const int parts[] = { reverse ? ANIM_ROLL_END : ANIM_ROLL_BEGIN, reverse ? ANIM_ROLL_BEGIN : ANIM_ROLL_END };
            const int counts[] = { length(parts[0]), length(parts[1]) };
            const int total = counts[0] + counts[1];
            const int frameSize = 10 + LARA_TWIST_JOINTS * 2;

            Pose start = sample(from, 0);
            Pose end   = sample(to, 0);
            // the end position, as seen before the 180 degrees turn
            vec3 endPos(-end.pos.x, end.pos.y, -end.pos.z);

            int firstAnim = level.animsCount;
            int frame     = 0;

            for (int p = 0; p < 2; p++) {
                Pose *poses = new Pose[counts[p]];
                for (int i = 0; i < counts[p]; i++, frame++) {
                    Pose &pose = poses[i];
                    pose = sample(parts[p], reverse ? counts[p] - 1 - i : i);

                    if (p == 0 && i < LARA_TWIST_BLEND)
                        blend(pose, start, 1.0f - float(i + 1) / (LARA_TWIST_BLEND + 1));
                    if (p == 1 && i >= counts[p] - LARA_TWIST_BLEND)
                        blend(pose, end, 1.0f - float(counts[p] - i) / (LARA_TWIST_BLEND + 1));

                    // the roll goes down to the floor, keep Lara at the jump height instead
                    pose.pos = start.pos.lerp(endPos, float(frame) / (total - 1));
                    if (p == 1) {
                        pose.pos.x = -pose.pos.x;
                        pose.pos.z = -pose.pos.z;
                    }
                    pose.box = p == 0 ? start.box : end.box;
                }

                int offset = level.frameDataSize;
                uint16 *data = grow(level.frameData, level.frameDataSize, counts[p] * frameSize);
                for (int i = 0; i < counts[p]; i++)
                    writeFrame(data + i * frameSize, poses[i]);
                delete[] poses;

                TR::Animation *anim = grow(level.anims, level.animsCount, 1);
                memset(anim, 0, sizeof(*anim));
                anim->frameOffset = offset * 2;
                anim->frameRate   = 1;
                anim->frameSize   = frameSize;
                anim->state       = level.anims[base + (p == 0 ? from : to)].state;
                anim->frameStart  = frame - counts[p];
                anim->frameEnd    = frame - 1;

                if (p == 0) {
                    anim->nextAnimation = level.animsCount; // the second part
                    anim->nextFrame     = frame;
                } else {
                    anim->nextAnimation = base + to;
                    anim->nextFrame     = level.anims[base + to].frameStart;

                    // turn Lara around at the first frame, as the roll does
                    anim->acCount     = 1;
                    anim->animCommand = level.commandsCount;
                    int16 *cmd = grow(level.commands, level.commandsCount, 3);
                    cmd[0] = TR::ANIM_CMD_EFFECT;
                    cmd[1] = anim->frameStart;
                    cmd[2] = TR::Effect::ROTATE_180;
                }
            }

            return firstAnim;
        }

        // adds the change to the twist state to a jump animation, accepted for the given frames
        void link(int index, int target, int frames) {
            TR::AnimRange *range = grow(level.ranges, level.rangesCount, 1);
            TR::Animation &anim  = level.anims[base + index];

            range->low           = anim.frameStart;
            range->high          = anim.frameStart + frames;
            range->nextAnimation = target;
            range->nextFrame     = level.anims[target].frameStart;

            int first = level.statesCount;
            grow(level.states, level.statesCount, anim.scCount + 1);
            memcpy(level.states + first, level.states + anim.scOffset, anim.scCount * sizeof(TR::AnimState));

            TR::AnimState &state = level.states[first + anim.scCount];
            state.state        = LARA_TWIST_STATE;
            state.rangesCount  = 1;
            state.rangesOffset = level.rangesCount - 1;

            anim.scOffset = first;
            anim.scCount++;
        }
    };

    bool generate(TR::Level &level) {
        for (int i = 0; i < level.modelsCount; i++) {
            const TR::Model &model = level.models[i];
            if (model.type != TR::Entity::LARA)
                continue;
            if (model.mCount != LARA_TWIST_JOINTS || model.animation + ANIM_ROLL_END >= level.animsCount)
                return false;

            Generator gen(level, model.animation);
            int forward  = gen.create(ANIM_JUMP_FORWARD_LOOP, ANIM_JUMP_BACK_LOOP, false);
            int backward = gen.create(ANIM_JUMP_BACK_LOOP, ANIM_JUMP_FORWARD_LOOP, true);
            gen.link(ANIM_JUMP_FORWARD_LOOP, forward, LARA_TWIST_WINDOW);
            gen.link(ANIM_JUMP_BACK_LOOP, backward, LARA_TWIST_WINDOW);

            // the running jump starts with its own animations, one for each foot
            const int running[] = { ANIM_RUN_JUMP_RIGHT, ANIM_RUN_JUMP_LEFT };
            for (int j = 0; j < 2; j++) {
                int twist = gen.create(running[j], ANIM_JUMP_BACK_LOOP, false);
                gen.link(running[j], twist, gen.length(running[j]));
            }
            return true;
        }
        return false;
    }

    // TR2+ levels have the twist animations built in
    void init(TR::Level &level) {
        level.hasJumpTwist = (level.version & TR::VER_VERSION) > TR::VER_TR1 || generate(level);
    }
}

#endif
