#ifndef PLUGIN_H
#define PLUGIN_H

typedef struct {
    int view;       // 0 the game's cameras, 1 near, 2 far
    int height;     // 0 follows Snake's head, 1 smooth
    int speed;      // the right stick's, 1..4
    int invert_x, invert_y;
    int follow;     // 1 comes back behind Snake as he moves, 0 only the right stick turns it
    int distance;   // 0 the view's own, else in game units (a millimetre each)
    int double_tap; // a double tap in the middle of the screen: the next view
    int blade;      // 1 the right stick slashes only with Triangle held, 0 as in the game (it turns the camera too)
    int log;
    int swell;      // 1 rises and falls with the sea, as the game's cameras do
    int fps60;      // 1 every area may run at 60 frames a second, 0 only those the game lists
} SETTINGS;
extern SETTINGS settings;
void SettingsRead(void);
void SettingsKeepView(void);

// camera.c
void TpsBefore(void* cameras);        // before the game shows its cameras
void TpsAfter(void* cameras);         // and after
int  TpsStickR(void* work, int used); // whether the blade gets the right stick

// rate.c
void Rate(const void* cameras); // each step of the game

// os.c
int  DoubleTap(void);  // since the last call
void KeepView(void);   // the view has changed
void WriterStart(void);
void Log(const char* format, ...) __attribute__((format(printf, 1, 2)));
#endif
