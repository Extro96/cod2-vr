// The soldier's arms following the controllers, on the view weapon's skeleton (arms.c).
#pragma once
#include "cod2_vr.h"

enum { PIN_IN, PIN_PULLED, PIN_GONE };
enum { CUE_NONE, CUE_RING, CUE_CORD };   // a grenade whose model has no pin of its own: what is drawn for it
// The free hand's fingers and place, asked by the manual reload (HAND_FREE: its own, as without a reload).
enum { HAND_FREE, HAND_OPEN, HAND_FIST, HAND_SLIDE, HAND_LOADER, HAND_BOLT, HAND_CLIP, HAND_THUMB, HAND_ANIM, HAND_BOLT_DOM, HAND_KNOB_DOM, HAND_STRIP, HAND_STRIP_IN, HAND_ROUND, HAND_STOCK, HAND_UNDER, HAND_TOP };   // HAND_ANIM: the animation's, as they hold the gun
typedef struct {
    int   fingers;          // HAND_*
    int   placed;           // the wrist goes to t, r (model space; r[j] = axis j) instead of the controller's place
    float t[3], r[3][3];
    float elbow;            // 0 = down, as usual .. 1 = out and up, as when the hand works from above the gun
} hand_pose_t;

typedef struct {
    float eye[3];           // the player's eyes (world)
    float headFwd[3];       // where the head looks (world)
    float gunAxis[3][3];    // the gun controller's axes (world: forward, left, up)
    float offPos[3];        // the other controller (world)
    float offAxis[3][3];
    int   offValid;         // the other controller is tracked
    int   twoHanded;        // it holds the handguard (its hand stays as the animation has it)
    int   rightHanded;
    float worldScale;       // game units per metre
    float shoulderDown, shoulderSide, shoulderBack;   // cm from the eyes ([Hands])
    float armLength;        // the player's arm, metres, shoulder to wrist
    float offHand[3];       // cm: the wrist bone from the off controller (forward, left, up)
    int   support;          // it is held against the gun hand, grip closed (a pistol in both hands)
    int   grenade;          // the view weapon is a grenade: its hand goes to gunPos / gunAxis (that hand's controller), the grenade with it
    float gunPos[3];
    int   pin;              // PIN_*: the grenade's pin
    int   hook;             // the free hand holds the German cord's bead: its middle finger stays bent around it
    int   cue;              // CUE_*, and where it is fixed (the grenade's j_gun, units)
    float cueAt[3];
    int   follow;           // [Hands] OffHandFollow: the free hand turns with its controller, its fingers with grip and trigger
    float freeAngles[3];    // ... degrees around its controller's forward, left and up axes
    float offGrip, offTrigger;   // 0 .. 1
    const finger_bends_t *offFingers;   // each finger on its own, NULL = the grip and the trigger
    int   probe;            // tests: > 0 = log how the free hand sits
    float offHandAngles[3]; // degrees around the free controller's forward, left and up axes
    float dt;
    const hand_pose_t *hand;    // what the free hand does (reload.c), NULL = as the animation and the controller have it
    int   handIsGun;        // ... it is the gun hand's (the gun is held by the other one)
    float gunHandShift[3];  // model space: its hand moved by this from the animation's (the binoculars, drawn smaller)
    int   gunFree;          // the gun hand has let go: it goes to its own controller, as the free hand does
    int   gunAway;          // no gun: on the player's back, not drawn
    int   loose;            // the grenade is in the air (ITEM_AIR: where gunPos has it) or put away (ITEM_GONE), its hand at its own controller
    int   domValid;         // the gun hand's controller (world), its fingers
    float domPos[3], domAxis[3][3], domGrip, domTrigger;
    const finger_bends_t *domFingers;
    const char *gun;        // the weapon's name
} arms_in_t;

// dobj: the view weapon's; org / ax: its entity's final place (the model space's frame in the world)
// Where the last Arms_Pose had the cue (world): its end on the grenade, the way it hangs there, a side, the other hand's finger that takes it
int Arms_Cue(float at[3], float dir[3], float side[3], float finger[3]);
// The gun hand's wrist (model space) of the animation, to where it is drawn on the stock (stock.h)
void Arms_StockWrist(BYTE *dobj, const char *gun, float at[3]);
// Tests: the gun's bone (its axes, its place) and the two wrists as last posed, le then ri (model space). 0 = no such bones
int Arms_Bones(BYTE *dobj, float gunAxis[3][3], float gun[3], float wrist[2][3]);
// A forearm as last posed (world): its wrist, its elbow, the way out of the palm. side: 0 = the free hand's, 1 = the gun hand's. 0 = none
int Arms_Forearm(int side, float wrist[3], float elbow[3], float palm[3]);
void Arms_Pose(BYTE *dobj, const float org[3], const float ax[3][3], const arms_in_t *in);
