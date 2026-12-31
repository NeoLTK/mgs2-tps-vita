// The frame rate. The game steps 60 times a second and draws every step, or one out of two: in the areas that are not on a
// list of its own, most of them outdoors, and where the console does not keep up. With fps60 every area is as if it were
// listed, and the game chooses there as it does in its own. Its scenes and menus are left alone.
// A view so heavy that the game keeps going to and fro is held at 30 for a few seconds, or until he looks elsewhere.
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <string.h>
#include "game.h"
#include "plugin.h"

#define SETTLE     30        // steps in a new area before looking: the game has then worked out whether it is listed
#define WINDOW     120       // steps looked at together: two seconds
#define FALLS_MOST 3         // in a window: times the game went back to 30 by itself
#define LATE       25000     // microseconds: a step that missed its picture. One long stop is one of them
#define LATE_MOST  24        // in a window: the game runs at 50 steps a second
#define GAP        500000    // longer between two steps: the game was away
#define HOLD_FIRST (4 * 60)  // steps at 30 before another try, twice as many each time the same view fails again
#define HOLD_MOST  (16 * 60)
#define HOLD_LEAST 45        // even when he looks elsewhere
#define ELSEWHERE  256       // an eighth of a half-turn
#define FAR_OFF    3000.0f

static struct {
    char               area[12];
    int                known, ours; // ours: not on the game's list
    int                settle;      // steps before looking
    int                held, hold;  // steps spent at 30, and to be
    int                steps, late, falls, up;
    unsigned long long last;
    VEC                eye;         // the view that failed
    short              yaw;
} rate;

static int Elsewhere(const CAM* shown)
{
    int   turned = (shown->rot.vy - rate.yaw) & 4095;
    float x = shown->eye.x - rate.eye.x, z = shown->eye.z - rate.eye.z;
    return (turned > ELSEWHERE && turned < 4096 - ELSEWHERE) || x * x + z * z > FAR_OFF * FAR_OFF;
}

void Rate(const void* cameras)
{
    const CAM*         shown = &((const CAMERAS*)cameras)->chan[0].shown;
    const char*        area = &VAR(char, V_RATE_AREA);
    char*              listed = &VAR(char, V_RATE_LISTED);
    int                up = VAR(char, V_RATE_NOW) != 0, elsewhere;
    unsigned long long now, took;

    if (!settings.fps60) {
        return;
    }
    if (sceClibMemcmp(area, rate.area, sizeof(rate.area)) != 0) {
        memcpy(rate.area, area, sizeof(rate.area));
        rate.known = rate.hold = 0;
        rate.settle = SETTLE;
    }
    if (rate.settle > 0) {
        rate.settle--;
        return;
    }
    if (!rate.known) {
        rate.known = 1;
        rate.ours = area[0] == 'w' && area[1] >= '0' && area[1] <= '9' && !*listed;
        rate.held = 0;
    }
    if (!rate.ours) {
        return;
    }
    now = sceKernelGetProcessTimeWide();
    took = now - rate.last;
    rate.last = now;
    if (!*listed) {
        elsewhere = rate.hold && Elsewhere(shown);
        if (++rate.held < (elsewhere ? HOLD_LEAST : rate.hold)) {
            return;
        }
        if (elsewhere) {
            rate.hold = 0;
        }
        *listed = 1;
        rate.steps = rate.late = rate.falls = rate.up = 0;
        return;
    }
    if (took > GAP) {
        rate.steps = rate.late = rate.falls = 0;
    }
    rate.falls += rate.up && !up;
    rate.late += up && took > LATE;
    rate.up = up;
    if (rate.falls >= FALLS_MOST || rate.late >= LATE_MOST) {
        rate.hold = !rate.hold || Elsewhere(shown) ? HOLD_FIRST : rate.hold * 2 < HOLD_MOST ? rate.hold * 2 : HOLD_MOST;
        rate.held = 0;
        rate.eye = shown->eye;
        rate.yaw = shown->rot.vy;
        *listed = 0;
        Log("%s: %d falls and %d late in %d steps, at 30 for %d s\n", area, rate.falls, rate.late, rate.steps, rate.hold / 60);
    } else if (++rate.steps >= WINDOW) {
        rate.steps = rate.late = rate.falls = 0;
    }
}
