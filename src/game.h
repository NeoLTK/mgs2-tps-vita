// What the plugin uses of the game: MGS2.self of the Metal Gear Solid HD Collection, PCSE00020 version 1.00.
// Addresses are the ones of the game as it is loaded; game_text and game_data say where its two segments really are.
#ifndef GAME_H
#define GAME_H

#define GAME_TEXT      0x81000000u
#define GAME_DATA      0x81785000u
#define GAME_TEXT_SIZE 0x784D74u

extern unsigned game_text, game_data;
#define GT(a) ((a) - GAME_TEXT + game_text)
#define GD(a) ((a) - GAME_DATA + game_data)

typedef struct { float x, y, z, w; } __attribute__((aligned(16))) VEC;
typedef struct { short vx, vy, vz, pad; } SVEC; // angles, 4096 a turn; vx positive looks down

// a camera's mode, which is also its rank: the lowest one that is on is shown
enum { CAM_CUT_IN, CAM_PROG1, CAM_SUBJECT, CAM_PROG2, CAM_BEHIND, CAM_PROG3, CAM_AREA, CAM_PROG4, CAM_DEFAULT, CAM_MODES };

typedef struct CAM {
    VEC            eye, at;            // 00 10
    float          zoom;               // 20
    int            type;               // 24
    unsigned       prio;               // 28
    int            on;                 // 2c
    struct CAM*    next;               // 30
    void*          in;                 // 34  the blend towards it
    void*          out;                // 38  the blend from it
    unsigned short time_in, time_out;  // 3c
    VEC            bound[4];           // 40
    SVEC           rot;                // 80
    int            track;              // 88
    int            id;                 // 8c
    unsigned       flag;               // 90
    int            chan;               // 94
    int            mode;               // 98
    int            unk9c[13];          // 9c
    void*          frame;              // d0  its entry in the 16:9 framing table
    int            frame_sub;          // d4
    float          framing[4];         // d8  offset x, y, ratio x, y
    int            unke8[2];           // e8
} CAM;
_Static_assert(sizeof(CAM) == 0xF0, "CAM");
_Static_assert(__builtin_offsetof(CAM, rot) == 0x80 && __builtin_offsetof(CAM, frame) == 0xD0, "CAM fields");

typedef struct {
    CAM      list[CAM_MODES];  // 000  heads of the lists of cameras, by mode
    CAM      cur;              // 870  the blend's
    CAM      shown;            // 960  with the shakes
    CAM*     due;              // a50  the one shown or blended to
    void*    blend;            // a54
    int      time;             // a58
    unsigned flag;             // a5c
    void*    set;              // a60
    int      unka64[3];
} CHAN;
_Static_assert(__builtin_offsetof(CHAN, due) == 0xA50 && sizeof(CHAN) == 0xA70, "CHAN");

#define CHAN_CHANGED 0x0001u // another camera may be due
#define CHAN_STOPPED 0x0010u
#define CHAN_BLENDS  0x0100u
#define CHAN_CUT     0x1000u // the next camera comes at once (a new stage)
#define CHAN_COPY    0x2000u // no smoothing this frame

#define CAM_PAD_TURNS 0x0800u    // the stick is relative to the camera's rot
#define CAM_PAD_FLAGS 0x0E00u
#define CAM_BOUNDS    0x1000030u // kept inside its bounds

typedef struct {
    char actor[0x20];
    CHAN chan[2];
} CAMERAS; // the actor that shows the cameras, last of its frame

// functions
#define F_CAMERAS_ACT   0x8153AEDCu // void (CAMERAS*)
#define F_USE_STICK_R   0x814702C8u // int (work): the right stick is used (the blade)
#define F_INTO_EYES     0x81473B54u // void (work): the first-person view of a special action, his body already in its place
#define F_LINE_CHECK    0x81138BCEu // int (group, VEC* from, VEC* to, what, 4, 4)
#define F_LINE_HIT      0x811394DCu // void (VEC*): from its start to where it hit
#define F_BLEND_EASE    0x81537A62u // void (CHAN*, CAM*, CAM*): a quarter of the way each frame
#define F_RATE_CHOICE   0x815A31DAu // void (void): 60 or 30 pictures a second, chosen after each one
#define F_AREA_NAME     0x815367BEu // const char* (void): "w01e", "d00t", "n_title"...
#define LINE_WHAT       0x4F        // what the game's own camera checks stop at
#define LINE_ROOM       0x01        // walls, floors and ceilings only, for half the time

// variables
#define V_PLAYER        0x8281241Cu // the player's work
#define V_PL_STATUS     0x82720180u // 64 bits
#define V_GAME_STATUS   0x82247378u
#define V_PAUSE         0x82724D04u
#define V_LINE_GROUP    0x81B45F50u
#define V_PAD_KEPT      0x818152B8u // the stick's frame, for the cameras that keep it (the corner view)
#define V_TMP_CAM       0x828125F0u // a camera shown for a while (its actor)
#define V_TMP_TIME      0x82812590u
#define V_CHAN_DRAWN    0x8271A934u
#define V_FRAMING       0x81827E64u // the framing in use: CAM.frame's
#define V_FRAME_DEFAULT 0x823BEA20u
#define V_INHERIT_ROT   0x82247070u // the first-person view starts where the camera looks, his body turned that way
#define V_SWELL         0x82247080u // float: how high the sea lifts the cameras, 0 on land
#define V_SWELL_AT      0x818152C0u // float: where its long wave is; 8 further, its short one

#define V_PICTURES      0x8217AFB4u // int: drawn since the start
#define V_MAKE_THREAD   0x8180A774u // SceUID: "End Frame Thread", which makes the pictures ready
#define V_DRAW_THREAD   0x81826158u // SceUID: "BPE Render Thread", which hands them to the graphics chip
#define V_RATE_MAY      0x823C9E3Cu // 0 while the picture behind a menu or the Codec is frozen: 30
#define V_RATE_NOW      0x823C9E40u // char: 1 every step is drawn, 0 one out of two
#define V_RENDERER      0x81826110u // char*
#define RENDERER_FAST   0x770       // int: a picture is shown for one refresh of the screen, and not two

#define PAUSE_STEP      0x20        // V_PAUSE: a debug bit the cameras do not mind
#define STATE_SCENES    0xF8000000u // V_GAME_STATUS: demos of any kind, game over
#define STATE_OVER      0x80000000u // ...game over alone
#define PLAYER_WATCH    0x00000001u // V_PL_STATUS, low half
#define PLAYER_CAUTION  0x00000040u // back against a wall

// the player's work
#define W_POS    0x030 // VEC
#define W_ROT    0x050 // SVEC
#define W_TURN   0x058 // SVEC: what W_ROT turns to, by an eighth of the way each step
#define W_BODY   0x1C0
#define W_WEAPON 0x9B0
#define W_ACTION 0xA58 // the routine of what he is busy with: a locker, a ladder, a lift...
#define W_FORBID 0xA68 // what that forbids him
#define W_PAD    0xACC
#define W_EYE    0xAD0 // VEC, y from his head
#define W_LOOK   0xAE0 // SVEC: where his eyes look, in first person

#define PAD_HELD     0x02 // u16
#define PAD_ANALOG   0x0A // u16, 2: the right stick is used
#define PAD_RX       0x0C // u8, 128 at rest
#define PAD_RY       0x0D
#define PAD_TRIANGLE 0x10

#define WEAPON_BLADE 13
#define FORBID_WATCH 0x2 // W_FORBID: looking with R

#define AT(type, base, offset) (*(type*)((char*)(base) + (offset)))
#define VAR(type, a) (*(type*)GD(a))
#endif
