// Manual reload (reload.c): the magazine is dropped, a new one taken at the waist and pushed into the gun, the slide let go.
#pragma once
#include "cod2_vr.h"
#include "arms.h"

typedef struct {
    const float *org;           // the view weapon entity: origin and axes (world)
    const float (*ax)[3];
    int   byDom;                // the free hand is the gun hand (the gun is held by the other one): hand is then for the model's right one
    int   offValid;             // the free hand's controller (world)
    float offPos[3], offAxis[3][3];   // as drawn (PalmReach in cod2_vr.c) ...
    float offReal[3];           // ... and where the controller really is
    float gunPos[3];            // the gun hand's controller (world)
    float gunAxis[3][3];        // the gun hand's controller axes (world)
    float worldScale;           // world units per metre
    float eye[3], headFwd[3];   // the player's eyes, and the way the head looks (world)
    float offHand[3];           // cm: the wrist from the free controller ([Hands] OffHandX / Y / Z)
    hand_pose_t hand;           // out: what the free hand does (arms.c)
    int   showRounds;           // out: the magazine is out to be looked at: the rounds of the gun (in it and in the chamber),
    int   inGun, onBelt;        // and the others the player carries
    float roundsSize;           // 0 = as beside a magazine
    float roundsAt[3];          // (world) above it
} reload_in_t;

void Reload_LoadConfig(int (*getInt)(const char *, const char *, int), float (*getFloat)(const char *, const char *, float));
int  Reload_Install(void);              // the engine's own reload start and rechamber are asked first (Reload_Blocks)
// once per controller frame, before the buttons. gunIn: GUN_* (controls.h). offHand: the hand that is free then: with the gun
// left in the other one (GUN_OFF) it is the gun hand
void Reload_Frame(int offHand, int controllersActive, const vr_pose_t *gun, int gunIn);
void Reload_GunDropped(void);           // both hands let go of the gun
int  Reload_HandBusy(void);             // the free hand has a part of the gun or a magazine
int  Reload_Button(int down);           // the reload button: 1 = taken (the game's +reload must not run)
int  Reload_Trigger(int down);          // the trigger: 1 = taken, it lets the slide go and does not fire
int  Reload_MagInReach(void);           // the free hand is at a magazine that can be held (instead of the handguard)
int  Reload_MagNear(void);              // this gun's magazine is close to its grip (MP44)
int  Reload_TakeHold(void);             // once: a magazine pushed home, the hand still closed on it: it holds the gun
int  Reload_WantsOffHand(void);         // the free hand belongs to the reload: no holsters, handguard or gestures with it
void Reload_OffGrip(int down, int atPouch);   // the free hand's grip this frame, while Reload_WantsOffHand
int Reload_BoneAt(BYTE *dobj, const char *name, float ax[3][3], float t[3]);   // a bone as the game has it now (model space). 0 = none
void Reload_PoseWeapon(BYTE *dobj, reload_in_t *in);     // the magazine and slide bones, before the weapon is drawn
int  Reload_Open(void);                 // a revolver broken open: no blows with it
enum { GAR_PING = 1, GAR_CRACK1 = 2, GAR_CRACK2 = 4, GAR_FALL = 8, GAR_LAID = 16, GAR_IN = 32, GAR_SHUT = 64, GAR_SOFT = 128, GAR_SLIDE1 = 256, GAR_SLIDE2 = 512 };
int  Reload_GarandSounds(void);         // once each: the bolt drawn by hand (two cracks), the clip thrown out, on the ground;
                                        // a new one laid on the gun, sliding down (twice), then in; the bolt slammed shut, or from a little open
enum { BLT_LIFT = 1, BLT_PULL = 2, BLT_STOP = 4, BLT_CASE = 8, BLT_PUSH = 16, BLT_FRONT = 32, BLT_LOCK = 64, BLT_LAID = 128, BLT_SLIDE = 256, BLT_IN = 512, BLT_STRIP = 1024, BLT_GROUND = 2048, BLT_NAGANT = 4096 };
int  Reload_BoltSounds(void);           // once each: a rifle's bolt turned up, drawn, at its stop, the case out, pushed forward, home,
                                        // turned down; a clip laid on the gun, its rounds going down, in, the empty clip thrown off
enum { MAGS_OUT = 1, MAGS_TOUCH = 2, MAGS_IN = 4, MAGS_DRAW = 8, MAGS_SHUT = 16, MAGS_GROUND = 32, MAGS_CASES = 64 };
int  Reload_MagSounds(const char **gun);   // once each, of a pistol or submachine gun: the magazine out, at the well, home; the slide or bolt
                                        // drawn, slammed; the magazine on the ground. A revolver: opened, the rounds at the cylinder, in,
                                        // the cases out, closed; the speedloader, the cases on the ground
int  Reload_BoltNear(void);             // the gun hand is at the bolt, not at the grip: its press is not to take the gun again
int  Reload_Racking(void);              // the slide is the next thing to take
int  Reload_GripWrist(BYTE *dobj, float at[3]);  // the wrist of the hand round the grip (model space), as the animation has it
int  Reload_GripBase(BYTE *dobj, float at[3]);   // the bottom of a pistol's grip (model space), from the hand that holds it. 0 = not a pistol
int  Reload_SimAims(void);              // ... and the game's aim follows them, as in the headset
int  Reload_SimOn(void);                // [ManualReload] Simulate: scripted hands (FakeHeadset tests)
float Reload_SimTime(void);             // seconds into the scripted sequence, < 0 = not started
void Reload_SimInput(vr_input_t *in, int dom);

// cod2_vr.c
float VR_TraceItem(const float start[3], const float end[3], float half, float normal[3]);   // a small box against what grenades hit: the clear fraction
void VR_WorldToTracking(const float w[3], float out[3]);   // tests: a place of the world for a simulated hand
BYTE *VR_PlayerClient(void);            // the server's playerState of the player, NULL = no level
void Reload_SimDump(BYTE *dobj, int fin, const reload_in_t *in);
int  Reload_SimRun(void);               // which of the scenes ([ManualReload] Scene0..), 0 = the only one
#define SIM_SHOTS 15
extern float g_simShots[SIM_SHOTS];      // when the pictures of the simulation are taken
