// The third-person camera. The game picks one of its cameras each frame, by rank, and shows it (F_CAMERAS_ACT). When the
// one due is a camera of the stage (CAM_AREA, CAM_DEFAULT), it is lent this view for the time of that call: the game's
// own camera is left as it was, and every other view (first person, corners, scenes) stays the game's, blended by it
// from what was on screen. The right stick turns the view, the left one moves the player relative to it.
#include <math.h>
#include <string.h>
#include "game.h"
#include "plugin.h"

#define DT          (1.0f / 60.0f) // the game steps 60 times a second
#define TURN        4096.0f
#define RADIANS(a)  ((a) * (6.28318531f / TURN))

#define TRACK_NEAR  2400.0f // from the point looked at
#define TRACK_FAR   3300.0f
#define TRACK_MIN   350.0f  // the closest a wall may bring the camera
#define WALL_GAP    120.0f
#define WALL_SIDE   110.0f  // walls are also looked for this far on each side of the camera
#define LOOK_ABOVE  250.0f  // the point looked at, above the eyes
#define ZOOM        2.0f    // with the default framing: 67 degrees across, 43 high
#define TIGHT_FROM  1800.0f // closer than that, and fully from TIGHT_FULL: see Tight
#define TIGHT_FULL  500.0f
#define PITCH_REST  120.0f  // about 10 degrees down
#define PITCH_MIN   ( -350.0f )
#define PITCH_MAX   750.0f
#define STICK_DEAD  26
#define NOT_WRITTEN 0x7FFF  // V_INHERITED: no angle of the game's
#define JUMP        3000.0f // farther in one frame: another place

#define BLEND_VIEW  40      // frames: from a camera of the game's
#define BLEND_EYES  18      // out of the player's eyes, as the game's own
#define BLEND_BACK  32      // to the stage's camera, when it was already due

SETTINGS settings = { .view = 2, .height = 1, .speed = 2, .follow = 1, .double_tap = 1, .blade = 1, .log = 1 };

static struct {
    int   on;          // the view is the one shown
    int   known;       // its angles are worth coming back to
    int   from;        // the mode of the camera shown while it is off
    float yaw, pitch;  // where it looks, the tilt asked for by the player
    float track;
    VEC   at;          // the point looked at
    void* player;      // whose eyes last_eye are
    VEC   last_eye;
    short aim, tilt;   // the tilt a first-person view would start with, the one really shown
    int   stick_blade; // the right stick is the blade's
    CAM*  lent;        // the camera of the stage lent this frame
    CAM   kept;        // ...as it was
    CAM*  framed;      // the last one whose framing was changed
} tps;

static struct {
    int   left, frames;
    VEC   eye, at;
    float zoom, framing[4];
} blend;

static const float framing_default[4] = { 0.0f, 0.0f, 0.75000006f, 1.121f }; // what V_FRAME_DEFAULT gives

static float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float Turned(float a) { return a - TURN * floorf(a / TURN); }                          // 0..4096
static float Apart(float a) { return a - TURN * floorf((a + TURN / 2.0f) / TURN); }           // -2048..2048
static float Length(float x, float y, float z) { return sqrtf(x * x + y * y + z * z); }
static float Mix(float from, float to, float s) { return from + (to - from) * s; }
static short Angle(float a) { return (short)lrintf(Apart(a)); }

// the direction the angles look in
static void Direction(float yaw, float pitch, float* x, float* y, float* z)
{
    float c = cosf(RADIANS(pitch));
    *x = c * sinf(RADIANS(yaw));
    *y = -sinf(RADIANS(pitch));
    *z = c * cosf(RADIANS(yaw));
}

// Brought close by walls, the camera would show little more than the wall over his head: it looks lower, from higher, and
// wider. 0 at a distance, 1 right behind him.
#define TIGHT_LOWER 0.70f  // of LOOK_ABOVE
#define TIGHT_TILT  120.0f
#define TIGHT_WIDER 0.40f  // of ZOOM

static float Tight(void) { return Clamp((TIGHT_FROM - tps.track) / (TIGHT_FROM - TIGHT_FULL), 0.0f, 1.0f); }

// ---- the follow ---------------------------------------------------------------------------------------------------
// The chase camera of the MGS Integral port (Fluid): the point it looks at is the player's, smoothed; it turns along his
// path, from a point on its own axis 4 m behind him; it is drawn behind his facing in proportion to his speed, at most
// 57 degrees a second and not past 170 degrees, so that a half-turn walks towards it instead of flipping it; its turning
// is a speed, eased, to which the right stick adds.
#define FOLLOW_TAU_POS    0.039f
#define FOLLOW_TAU_VEL    0.090f
#define FOLLOW_TAU_TURN   0.090f
#define FOLLOW_PULL_GAIN  15.0f
#define FOLLOW_PULL_CAP   648.0f
#define FOLLOW_PULL_CUT   1934.0f
#define FOLLOW_TURN_CAP   3254.0f
#define FOLLOW_TURN_FLOOR 3.0f
#define FOLLOW_RUN        1500.0f // units a second: drawn fully behind him from there
#define FOLLOW_BEHIND     4000.0f
#ifndef FOLLOW_TIGHT
#define FOLLOW_TIGHT      1.0f     // faster by that much in a tight place
#endif

static struct {
    float turn;    // units a second
    float vel[3];  // the speed of the point looked at
    float axis[2]; // x, z of the point behind him, on the camera's axis
} follow;

static void FollowAxis(void)
{
    float behind = tps.track > FOLLOW_BEHIND ? tps.track : FOLLOW_BEHIND;
    follow.axis[0] = tps.at.x - behind * sinf(RADIANS(tps.yaw));
    follow.axis[1] = tps.at.z - behind * cosf(RADIANS(tps.yaw));
}

static void FollowStart(const VEC* eye)
{
    tps.at = *eye;
    follow.turn = 0.0f;
    follow.vel[0] = follow.vel[1] = follow.vel[2] = 0.0f;
    FollowAxis();
}

// one frame: the point looked at and the yaw. manual: the right stick's turning, units a second. held: only that turns it
static void Follow(const VEC* eye, float facing, float speed, float manual, int held)
{
    float  want, gap, pull, cap, turn = 0.0f, a = expf(-DT / FOLLOW_TAU_POS), b = expf(-DT / FOLLOW_TAU_VEL);
    float* at = &tps.at.x;
    int    i;

    for (i = 0; i < 3; i++) {
        float next = (1.0f - a) * (&eye->x)[i] + a * (at[i] + follow.vel[i] * DT);
        follow.vel[i] = b * follow.vel[i] + (1.0f - b) * (next - at[i]) / DT;
        at[i] = next;
    }
    if (!held) {
        want = atan2f(tps.at.x - follow.axis[0], tps.at.z - follow.axis[1]) * (TURN / 6.28318531f);
        gap = Apart(facing - want);
        if (gap > -FOLLOW_PULL_CUT && gap < FOLLOW_PULL_CUT) {
            pull = gap * FOLLOW_PULL_GAIN * (speed < FOLLOW_RUN ? speed / FOLLOW_RUN : 1.0f);
            cap = FOLLOW_PULL_CAP * (1.0f + FOLLOW_TIGHT * Tight());
            want += Clamp(pull, -cap, cap) * DT;
        }
        turn = Clamp(Apart(want - tps.yaw) / 0.02f, -FOLLOW_TURN_CAP, FOLLOW_TURN_CAP);
    }
    a = expf(-DT / FOLLOW_TAU_TURN);
    follow.turn = a * follow.turn + (1.0f - a) * (turn + manual);
    if (follow.turn > -FOLLOW_TURN_FLOOR && follow.turn < FOLLOW_TURN_FLOOR) {
        follow.turn = 0.0f;
    }
    tps.yaw = Turned(tps.yaw + follow.turn * DT);
}

// The height of his eyes is his head's bone, which bobs as he runs: smooth takes it through two lags of a tenth of a
// second each, which cut the bob and follow everything else a little late.
#define HEIGHT_LAG 0.10f
static float height_a, height_b;

static float Height(float y, int restart)
{
    float k = 1.0f - expf(-DT / HEIGHT_LAG);
    if (restart) {
        height_a = height_b = y;
    }
    height_a += (y - height_a) * k;
    height_b += (height_a - height_b) * k;
    return settings.height == 1 ? height_b : y;
}

// ---- first person: at rest the camera is tilted down a little to show him, the eyes then look level; both have the
// same tilt from twice that down, and all the way up -----------------------------------------------------------------
static float AimOfPitch(float p)
{
    if (p <= PITCH_REST) {
        return (p - PITCH_REST) * PITCH_MIN / (PITCH_MIN - PITCH_REST);
    }
    return p < 2.0f * PITCH_REST ? (p - PITCH_REST) * 2.0f : p;
}

static float PitchOfAim(float a)
{
    float p = a <= 0.0f ? PITCH_REST + a * (PITCH_MIN - PITCH_REST) / PITCH_MIN : a < 2.0f * PITCH_REST ? PITCH_REST + a / 2.0f : a;
    return Clamp(p, PITCH_MIN, PITCH_MAX);
}

// ---- walls --------------------------------------------------------------------------------------------------------
static float Tilt(void);

// How far the camera may be from a point it looks at: in front of what the game's own cameras stop at. side: the line
// looked along ends this far on the side of the camera.
static float WallTrack(const VEC* at, float yaw, float track, float side)
{
    int (*check)(int, const VEC*, const VEC*, int, int, int) = (void*)(GT(F_LINE_CHECK) | 1);
    void (*hit)(VEC*) = (void*)(GT(F_LINE_HIT) | 1);
    float x, y, z, best = track;
    VEC   far, way;

    Direction(yaw, Tilt(), &x, &y, &z);
    far.x = at->x - x * track + side * cosf(RADIANS(yaw));
    far.y = at->y - y * track;
    far.z = at->z - z * track - side * sinf(RADIANS(yaw));
    far.w = 1.0f;
    if (check(VAR(int, V_LINE_GROUP), at, &far, LINE_WHAT, 4, 4)) {
        hit(&way);
        best = Length(way.x, way.y, way.z) - WALL_GAP;
    }
    return Clamp(best, TRACK_MIN, track);
}

// the line to the camera, and one of the two on its sides, in turn
static float side_track[2];
static int   side_turn;

static float WallNow(float distance, int both)
{
    float now = WallTrack(&tps.at, tps.yaw, distance, 0.0f);
    int   i;
    for (i = 0; i < 2; i++) {
        if (both || i == side_turn) {
            side_track[i] = WallTrack(&tps.at, tps.yaw, distance, i ? WALL_SIDE : -WALL_SIDE);
        }
        now = side_track[i] < now ? side_track[i] : now;
    }
    side_turn ^= 1;
    return now;
}

// The camera's distance this frame. It comes closer ahead of the walls, by where he and the view will be a little later,
// so that turning a corner does not make it jump; what still stands between them brings it in within a few
// frames (the game's walls are not drawn from behind); the way back is slower.
#ifndef WALL_SOON
#define WALL_SOON 0.15f // s
#endif
#define TAU_NOW   0.040f
#define TAU_SOON  0.090f
#define TAU_BACK  0.160f

static void Distance(float distance)
{
    int (*check)(int, const VEC*, const VEC*, int, int, int) = (void*)(GT(F_LINE_CHECK) | 1);
    float now = WallNow(distance, 0), soon = now, goal, tau;
    VEC   at = tps.at;

    at.x += follow.vel[0] * WALL_SOON;
    at.z += follow.vel[2] * WALL_SOON;
    at.w = 1.0f;
    if (!check(VAR(int, V_LINE_GROUP), &tps.at, &at, LINE_WHAT, 4, 4)) {
        soon = WallTrack(&at, tps.yaw + follow.turn * WALL_SOON, distance, 0.0f);
    }
    goal = soon < now ? soon : now;
    tau = tps.track > now ? TAU_NOW : tps.track > goal ? TAU_SOON : TAU_BACK;
    tps.track = Mix(tps.track, tps.track > now ? now : goal, 1.0f - expf(-DT / tau));
}

// the tilt shown: the player's, and what a tight place adds to it, less and less as he tilts it down himself
static float Tilt(void) { return tps.pitch + TIGHT_TILT * Tight() * Clamp((PITCH_MAX - tps.pitch) / (PITCH_MAX - PITCH_REST), 0.0f, 1.0f); }

// ---- blends ------------------------------------------------------------------------------------------------------
// From what was shown when the view came to the live view, eased in and out, reached exactly on the last frame.
static void BlendStart(const CHAN* c, int frames)
{
    const char* framing = VAR(const char*, V_FRAMING);
    blend.left = blend.frames = frames;
    blend.eye = c->shown.eye;
    blend.at = c->shown.at;
    blend.zoom = c->shown.zoom;
    memcpy(blend.framing, framing ? (const float*)(framing + 8) : framing_default, sizeof(blend.framing));
}

static void BlendStep(CAM* v)
{
    float s = (float)(blend.frames - blend.left + 1) / (float)blend.frames;
    int   i;
    if (blend.left <= 0) {
        return;
    }
    blend.left--;
    s = s * s * (3.0f - 2.0f * s);
    for (i = 0; i < 3; i++) {
        (&v->eye.x)[i] = Mix((&blend.eye.x)[i], (&v->eye.x)[i], s);
        (&v->at.x)[i] = Mix((&blend.at.x)[i], (&v->at.x)[i], s);
    }
    v->zoom = Mix(blend.zoom, v->zoom, s);
    for (i = 0; i < 4; i++) {
        v->framing[i] = Mix(blend.framing[i], v->framing[i], s);
    }
}

// ---- the game's side ----------------------------------------------------------------------------------------------
// the camera the game is about to show (F_CAMERAS_ACT picks it the same way)
static CAM* Due(CHAN* c)
{
    char* tmp = VAR(char*, V_TMP_CAM);
    int   time = VAR(int, V_TMP_TIME), i;
    CAM * ending = tmp && (time > 0 ? time - 1 : time) == 0 ? (CAM*)(tmp + 0x20) : NULL, *n;

    if (!(c->flag & CHAN_CHANGED) && !ending) {
        return c->due;
    }
    for (i = 0; i < CAM_MODES; i++) {
        for (n = c->list[i].next; n; n = n->next) {
            if (n->on && n != ending) {
                return n;
            }
        }
    }
    return NULL;
}

static int Listed(CHAN* c, const CAM* v)
{
    CAM* n;
    int  i;
    for (i = 0; i < CAM_MODES; i++) {
        for (n = c->list[i].next; n; n = n->next) {
            if (n == v) {
                return 1;
            }
        }
    }
    return 0;
}

static int Applies(const CHAN* c, const CAM* due, const char* work)
{
    return settings.view != 0 && due && due != &c->cur && (due->mode == CAM_AREA || due->mode == CAM_DEFAULT) && work &&
           AT(void*, work, W_BODY) && !(VAR(unsigned, V_GAME_STATUS) & STATE_SCENES);
}

// Another camera of the stage may be due while the view is on: nothing to blend, only what the next blend looks at.
static void Hand(CHAN* c, CAM* due)
{
    c->flag &= ~CHAN_CHANGED;
    c->due = due;
    c->cur.mode = due->mode;
    c->cur.prio = due->prio;
    c->cur.in = due->in;
    c->cur.time_in = due->time_in;
    c->cur.out = due->out;
    c->cur.time_out = due->time_out;
}

// The framing of a camera of the stage, changed while it was lent, is the game's to work out again.
static void Unframe(CHAN* c, const CAM* but)
{
    if (tps.framed && tps.framed != but) {
        if (Listed(c, tps.framed)) {
            tps.framed->frame = NULL;
        }
        tps.framed = NULL;
    }
}

static void Enter(CHAN* c, const char* work, const VEC* look, float distance, int cut)
{
    const SVEC* seen = &VAR(SVEC, V_INHERITED);
    const char* how = "behind him";
    float       x;

    if (tps.from == CAM_AREA || tps.from == CAM_DEFAULT) {
        tps.known = 0; // the player had chosen the game's cameras
    }
    if (!cut && tps.from == CAM_SUBJECT && seen->vx != NOT_WRITTEN) {
        // where he looked: the tilt as the player had it, unless he looked higher or lower meanwhile
        tps.yaw = Turned((float)seen->vy);
        if (!tps.known || seen->vx - tps.aim > 8 || seen->vx - tps.aim < -8) {
            tps.pitch = PitchOfAim((float)seen->vx);
        }
        how = "where he looked";
    } else if (tps.known && !cut) {
        how = "where it was";
    } else {
        tps.yaw = Turned((float)AT(SVEC, work, W_ROT).vy);
        tps.pitch = PITCH_REST;
    }
    blend.left = 0;
    if (!cut) {
        BlendStart(c, tps.from == CAM_SUBJECT ? BLEND_EYES : BLEND_VIEW);
    }
    FollowStart(look);
    x = WallNow(distance, 1);
    tps.track = tps.known && tps.track < x ? tps.track : x;
    tps.on = tps.known = 1;
    Log("view on: %s, after a camera of mode %d%s\n", how, tps.from, cut ? " (cut)" : "");
}

static void Leave(CHAN* c, CAM* due)
{
    tps.on = 0;
    tps.from = due ? due->mode : -1;
    VAR(SVEC, V_INHERITED).vx = NOT_WRITTEN;
    c->cur.rot.vx = tps.tilt; // the game's blend starts from the view shown
    Unframe(c, NULL);
    if (due && due == c->due && !(c->flag & (CHAN_CHANGED | CHAN_CUT | CHAN_BLENDS))) {
        // the stage's camera itself, already due: eased back to, as the game does between two of them
        c->blend = (void*)(GT(F_BLEND_EASE) | 1);
        c->time = BLEND_BACK;
        c->flag |= CHAN_BLENDS;
    }
    Log("view off: camera %06x, mode %d (game %08x, player %08x)\n", due ? (unsigned)due->id : 0, tps.from,
        VAR(unsigned, V_GAME_STATUS), VAR(unsigned, V_PL_STATUS));
}

// the right stick, -128..127 on each axis, 0 at rest
static void RightStick(const char* work, int* x, int* y)
{
    const unsigned char* pad = AT(const unsigned char*, work, W_PAD);
    *x = *y = 0;
    tps.stick_blade = 0;
    if (!pad) {
        return;
    }
    tps.stick_blade = settings.blade && AT(int, work, W_WEAPON) == WEAPON_BLADE && (AT(unsigned short, pad, PAD_HELD) & PAD_TRIANGLE);
    if (tps.stick_blade || !(AT(unsigned short, pad, PAD_ANALOG) & 2)) {
        return;
    }
    *x = pad[PAD_RX] - 128;
    *y = pad[PAD_RY] - 128;
    *x = *x > STICK_DEAD || *x < -STICK_DEAD ? (settings.invert_x ? -*x : *x) : 0;
    *y = *y > STICK_DEAD || *y < -STICK_DEAD ? (settings.invert_y ? -*y : *y) : 0;
}

int TpsStickR(void* work, int used)
{
    if (!used || !tps.on || !settings.blade || AT(int, work, W_WEAPON) != WEAPON_BLADE) {
        return used;
    }
    return tps.stick_blade ? used : 0;
}

void TpsBefore(void* cameras)
{
    CHAN* c = &((CAMERAS*)cameras)->chan[0];
    char* work = VAR(char*, V_PLAYER);
    float speed = settings.speed <= 1 ? 0.6f : settings.speed == 3 ? 1.5f : settings.speed >= 4 ? 2.0f : 1.0f;
    float distance, walked = 0.0f, x, y, z;
    int   sx, sy, held, cut, jumped = 1;
    VEC   look = { 0 };
    CAM * due, *v;

    tps.lent = NULL;
    if ((VAR(unsigned, V_PAUSE) & ~PAUSE_STEP) || (c->flag & CHAN_STOPPED) || !VAR(int, V_CHAN_DRAWN)) {
        return; // the picture stays as it is
    }
    if (settings.double_tap && DoubleTap()) {
        settings.view = (settings.view + 1) % 3;
        KeepView();
        Log("view %d\n", settings.view);
    }

    // where he is, how fast he goes; a new stage, a warp, a scene: what the view was means nothing any more
    if (work) {
        look = AT(VEC, work, W_EYE);
        x = look.x - tps.last_eye.x;
        z = look.z - tps.last_eye.z;
        jumped = tps.player != work || Length(x, look.y - tps.last_eye.y, z) > JUMP;
        walked = jumped ? 0.0f : sqrtf(x * x + z * z) / DT;
        tps.last_eye = look;
    }
    tps.player = work;
    if (jumped || (VAR(unsigned, V_GAME_STATUS) & STATE_SCENES)) {
        tps.known = 0;
    }

    due = Due(c);
    if (!Applies(c, due, work)) {
        if (tps.on) {
            Leave(c, due);
        }
        tps.from = due ? due->mode : -1;
        VAR(int, V_INHERIT_ROT) = tps.known && tps.from == CAM_SUBJECT; // his eyes, entered from the view
        return;
    }

    cut = jumped || (c->flag & (CHAN_CUT | CHAN_CHANGED)) == (CHAN_CUT | CHAN_CHANGED);
    if (tps.on && cut) {
        tps.on = tps.known = 0;
        tps.from = -1;
    }
    distance = settings.distance > 0 ? (float)settings.distance : settings.view == 1 ? TRACK_NEAR : TRACK_FAR;
    look.y = Height(look.y, !tps.on) + LOOK_ABOVE * (1.0f - TIGHT_LOWER * (tps.on ? Tight() : 0.0f));
    if (!tps.on) {
        Enter(c, work, &look, distance, cut);
    }

    // the player's own turning and the follow, which waits while his back is against a wall: he then faces the camera
    RightStick(work, &sx, &sy);
    held = !settings.follow || (VAR(unsigned, V_PL_STATUS) & PLAYER_CAUTION) != 0;
    tps.pitch = Clamp(tps.pitch + (float)sy * speed / 16.0f, PITCH_MIN, PITCH_MAX);
    Follow(&look, (float)AT(SVEC, work, W_ROT).vy, walked, (float)-sx * speed * 10.0f, held);

    Distance(distance);
    FollowAxis();

    // the stage's camera is lent the view for this frame
    v = tps.lent = due;
    tps.kept = *due;
    Direction(tps.yaw, Tilt(), &x, &y, &z);
    v->at = tps.at;
    v->eye.x = tps.at.x - x * tps.track;
    v->eye.y = tps.at.y - y * tps.track;
    v->eye.z = tps.at.z - z * tps.track;
    v->at.w = v->eye.w = 0.0f;
    v->zoom = ZOOM - TIGHT_WIDER * Tight();
    v->rot.vx = Angle(Tilt());
    v->rot.vy = Angle(tps.yaw);
    v->rot.vz = 0;
    v->track = (int)tps.track;
    v->flag = (due->flag & ~(CAM_BOUNDS | CAM_PAD_FLAGS)) | CAM_PAD_TURNS;
    v->id = 0; // no entry in the framing table: the default, wide one
    v->frame = (void*)GD(V_FRAME_DEFAULT);
    memcpy(v->framing, framing_default, sizeof(v->framing));
    BlendStep(v);
    Unframe(c, v);
    tps.framed = v;
    if (!(c->flag & CHAN_CUT)) {
        Hand(c, due);
        c->flag = (c->flag & ~CHAN_BLENDS) | CHAN_COPY;
    }
}

void TpsAfter(void* cameras)
{
    CHAN* c = &((CAMERAS*)cameras)->chan[0];
    CAM*  v = tps.lent;

    if (!v) {
        return;
    }
    tps.lent = NULL;
    // as it was, but for its framing, which is read later in the frame
    v->eye = tps.kept.eye;
    v->at = tps.kept.at;
    v->zoom = tps.kept.zoom;
    v->rot = tps.kept.rot;
    v->track = tps.kept.track;
    v->flag = tps.kept.flag;
    v->id = tps.kept.id;
    VAR(int, V_PAD_KEPT) = Angle(tps.yaw) + 0x800; // the corner view keeps the stick's frame
    // a first-person view starts where this one looks, level when it is at rest
    tps.tilt = c->cur.rot.vx;
    tps.aim = Angle(AimOfPitch(tps.pitch));
    c->cur.rot.vx = tps.aim;
    c->cur.rot.vy = Angle(tps.yaw);
    VAR(int, V_INHERIT_ROT) = 1;
}
