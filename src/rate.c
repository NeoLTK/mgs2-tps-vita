// The frame rate. The game steps 60 times a second and draws every step, or one out of two. It draws them all only in the
// areas of a list of its own, most of them indoors, and while the times it takes of its threads stay under some limits; but
// it takes one of them from a thread that may not have finished, and then goes to 30 with time to spare.
// With fps60 this choice is made here, in every area he plays in: 60, and a steady 30 where the game would run slower than
// fps_min frames a second. There, the work each picture takes is followed: 60 comes back when it gets lighter, and is not
// tried for nothing while it does not. The scenes and the menus are left to the game.
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <string.h>
#include "game.h"
#include "plugin.h"

#define SETTLE     60         // steps in a new area before counting
#define WINDOW     120        // steps looked at together: two seconds
#define SECOND     60
#define QUICK      30         // steps, enough to see that a new try fails like the one before
#define REFRESH    16683      // microseconds, of the screen
#define STOP       50000      // a step counts for that long at most: one long stop, a file read, is not slowness
#define GAP        500000     // between two steps: the game was away
#define TRY_GOOD   (15 * 60)  // steps: a try at 60 that lasted that long has not failed
#define HOLD_MOST  (180 * 60) // steps at 30 before trying again whatever the work
#define ELSEWHERE  256        // an eighth of a half-turn
#define FAR_OFF    3000.0f
#define REPORT     (120 * 60) // steps between two lines of the log on how an area runs

static const short hold_for[] = { 4, 15, 60, 180 }; // seconds at 30 after the first failure, the second in a row...
#define HOLDS (int)(sizeof(hold_for) / sizeof(hold_for[0]))

static struct {
    char               area[12];
    int                settle;      // steps before counting
    int                holding;     // at 30
    int                held, hold;  // steps spent there, and to be
    int                fails;       // in a row
    int                tried;       // steps since this try began
    int                steps, lost; // of the window: steps, microseconds over what they should have taken; steps < 0: to start
    int                work;        // microseconds a picture, at 30
    int                busy;        // 60 failed because of the processor...
    int                heavy;       // ...with that much work a picture
    int                all, slow;   // since the last line of the log: steps, those of them at 30
    long long          all_lost;    // ...microseconds lost by the others
    int                most;        // ...the most work a picture took at 60 without failing
    unsigned long long last;
    VEC                eye;         // the view that failed
    short              yaw;
} rate;

static struct {
    char area[12];
    int  slow;
} past[8]; // the areas left: at 30 or not
static int past_next;

// the area he plays in, NULL in a scene or a menu
static const char* Area(void)
{
    const char* (*name)(void) = (void*)(GT(F_AREA_NAME) | 1);
    const char* area = name();
    return area && area[0] == 'w' && area[1] >= '0' && area[1] <= '9' ? area : NULL;
}

// after each picture, in place of the game's choice; 0 leaves it to the game
int RateChoose(void)
{
    if (!settings.fps60 || !VAR(int, V_RATE_MAY) || !VAR(char*, V_RENDERER) || !Area()) {
        return 0;
    }
    VAR(char, V_RATE_NOW) = !rate.holding;
    AT(int, VAR(char*, V_RENDERER), RENDERER_FAST) = !rate.holding;
    return 1;
}

// The work a picture takes: microseconds of processor time, of the busiest of the two threads that make it, since the last
// call. It is the same at 30 and at 60. 0: not known.
static int Work(void)
{
    static const unsigned     threads[2] = { V_MAKE_THREAD, V_DRAW_THREAD };
    static unsigned long long ran[2];
    static int                drawn;
    SceKernelThreadInfo       info;
    int                       i, each, most = 0, pictures = VAR(int, V_PICTURES) - drawn;

    drawn += pictures;
    for (i = 0; i < 2; i++) {
        info.size = sizeof(info);
        if (sceKernelGetThreadInfo(VAR(int, threads[i]), &info) < 0) {
            return 0;
        }
        each = pictures > 0 ? (int)(info.runClocks - ran[i]) / pictures : 0;
        ran[i] = info.runClocks;
        most = each > most ? each : most;
    }
    return most;
}

// frames a second, in tenths, when that many steps have lost that long
static int Pace(int steps, long long lost)
{
    long long took = (long long)steps * REFRESH + lost;
    return took > 0 ? (int)(steps * 10000000ll / took) : 0;
}

static void Report(void)
{
    int fast = rate.all - rate.slow, pace = Pace(fast, rate.all_lost);
    if (rate.all >= 600) {
        Log("%s: %d s at %d.%d frames a second (up to %d us of work each), %d s at 30\n", rate.area, fast / 60, pace / 10,
            pace % 10, rate.most, rate.slow / 60);
    }
    rate.all = rate.slow = rate.most = 0;
    rate.all_lost = 0;
}

static int Elsewhere(const CAM* shown)
{
    int   turned = (shown->rot.vy - rate.yaw) & 4095;
    float x = shown->eye.x - rate.eye.x, z = shown->eye.z - rate.eye.z;
    return (turned > ELSEWHERE && turned < 4096 - ELSEWHERE) || x * x + z * z > FAR_OFF * FAR_OFF;
}

// at 30: is it time to try 60 again?
static int Again(const CAM* shown)
{
    if (rate.busy && rate.work > rate.heavy - rate.heavy / 10) {
        return rate.held >= HOLD_MOST; // as much work as when it failed
    }
    return rate.held >= rate.hold || (rate.fails == 1 && (rate.busy || Elsewhere(shown)));
}

// 60 is too much here: steps of that many microseconds, and so much work in each
static void Failed(int step, int work)
{
    int busy = work > step / 3 * 2;
    rate.heavy = busy && rate.busy && rate.fails > 0 && rate.heavy < work ? rate.heavy : work;
    rate.busy = busy;
}

static void Hold(const CAM* shown, int fails)
{
    rate.fails = fails;
    rate.holding = 1;
    rate.held = 0;
    rate.hold = hold_for[fails < HOLDS ? fails - 1 : HOLDS - 1] * 60;
    rate.eye = shown->eye;
    rate.yaw = shown->rot.vy;
    rate.steps = -1;
}

// Another area: whether the one he leaves ran at 30 is kept for when he comes back to it.
static void Arrive(const char* area, const CAM* shown)
{
    int i;
    for (i = 0; i < 8 && sceClibStrncmp(past[i].area, rate.area, sizeof(rate.area)) != 0; i++) {
    }
    if (i == 8) {
        i = past_next;
        past_next = (past_next + 1) & 7;
    }
    memcpy(past[i].area, rate.area, sizeof(rate.area));
    past[i].slow = rate.holding;

    Report();
    sceClibStrncpy(rate.area, area, sizeof(rate.area) - 1);
    rate.settle = SETTLE;
    rate.fails = rate.holding = rate.tried = 0;
    for (i = 0; i < 8; i++) {
        if (past[i].slow && sceClibStrncmp(past[i].area, rate.area, sizeof(rate.area)) == 0) {
            Hold(shown, 1);
        }
    }
    Log("area %s%s\n", rate.area, rate.holding ? ", at 30 when he left it" : "");
}

// each step of the game
void Rate(const void* cameras)
{
    const CAM*         shown = &((const CAMERAS*)cameras)->chan[0].shown;
    const char*        area;
    unsigned long long now, took;
    int                lost, pace, work, fast = VAR(char, V_RATE_NOW) != 0;

    if (!settings.fps60 || (VAR(unsigned, V_GAME_STATUS) & STATE_OVER) || !(area = Area())) {
        return;
    }
    now = sceKernelGetProcessTimeWide();
    took = now - rate.last;
    rate.last = now;
    if (sceClibStrncmp(area, rate.area, sizeof(rate.area) - 1) != 0) {
        Arrive(area, shown);
    }
    if (rate.settle > 0) {
        rate.settle--;
        rate.steps = -1;
        return;
    }
    if (took > GAP || !VAR(int, V_RATE_MAY) || fast == rate.holding) {
        rate.steps = -1; // the game was away, or the picture is frozen behind a menu, or the last choice has yet to show
        return;
    }
    if (rate.steps < 0) {
        rate.steps = rate.lost = 0;
        Work();
    }
    lost = (took < STOP ? (int)took : STOP) - REFRESH; // less than nothing when it makes up for the one before
    rate.steps++;
    rate.all++;
    if (rate.all >= REPORT) {
        Report();
    }
    if (rate.holding) {
        rate.slow++;
        rate.held++;
        if (rate.steps >= SECOND) {
            rate.work = Work();
            rate.steps = 0;
            if (Again(shown)) {
                Log("%s: 60 again after %d s (%d us of work a picture)\n", rate.area, rate.held / 60, rate.work);
                rate.holding = rate.tried = 0;
                rate.steps = -1;
            }
        }
        return;
    }
    rate.all_lost += lost;
    rate.lost += lost;
    if (++rate.tried == TRY_GOOD) {
        rate.fails = 0;
    }
    pace = Pace(rate.steps, rate.lost);
    if (settings.fps_min > 0 && (rate.lost >= (WINDOW * 60 / settings.fps_min - WINDOW) * REFRESH ||
                                 (rate.fails > 0 && rate.tried == QUICK && rate.steps == QUICK && pace < settings.fps_min * 10))) {
        work = Work();
        Log("%s: %d.%d frames a second over %d steps (%d us of work a picture): at 30\n", rate.area, pace / 10, pace % 10,
            rate.steps, work);
        Failed(10000000 / pace, work);
        Hold(shown, rate.fails + 1);
    } else if (rate.steps >= WINDOW) {
        work = Work();
        rate.most = work > rate.most ? work : rate.most;
        rate.steps = rate.lost = 0;
    }
}
