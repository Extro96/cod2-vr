// Manual reload ([ManualReload] Enabled, on by default; the weapons of g_specs, any other one keeps the game's reload).
// The bolt action rifles have a switch of their own, BoltAction: either one can be on without the other (ByHand).
//
//   reload button           the magazine falls out (a round in the chamber stays; the rest goes back to the reserve)
//   free grip at the waist  takes a new magazine; letting go drops it
//   up into the gun's well  a quarter of the way in, the hand opens and turns under the magazine; the player's hand then
//                           pushes it home, a grip no longer needed. A round is still in the chamber: ready
//   the same button with    the magazine comes out in that hand, to see what is in it. Letting go puts it back, the hand can
//   the free hand on the    also push it in: either way with the rounds it had, no reload
//   magazine
//   chamber empty           the slide is held back: pull it with the free hand and let go, press the reload button or
//                           the trigger (that press chambers the round, the next one fires)
//
// The submachine guns (spec_t.smg): their magazine is long and before the grip, so the hand that holds it takes it all the way
// in. Their bolt is forward on an empty gun: pulled back to its stop with the free hand, or the reload button.
//
// The M1 Garand (spec_t.enbloc, garand.h): the reload button does nothing. Its bolt is drawn with the free hand at any time.
//
// The bolt action rifles (spec_t.bolt, bolt.h): the bolt is worked with the free hand after each shot, and holds open.
//
// The game's own reload never starts for these weapons: both places that start it (PM_CheckForReload's tail jump and the
// empty-gun path of the fire code) go through Reload_Blocks. Rounds move between ammo[] and ammoclip[] of the server's
// playerState, as PM_ReloadClip (0x4dd5b0) does; the cgame gets them with the next snapshot. While the magazine is out or
// the slide is back the rounds are in the reserve, so a save, a death or a weapon switch never loses any.
//
// The picture: the magazine and the slide are bones of the gun's own model (j_clip, j_bolt), moved in the view weapon's
// skeleton after the game built it for the frame and before it is drawn, as arms.c does with the arms.
#define _CRT_SECURE_NO_WARNINGS
#include "reload.h"
#include "controls.h"
#include "cod2_addresses.h"
#include <math.h>
#include <string.h>
#include <stdio.h>

#define MEM(type, addr) (*(type *)(addr))
#define MAX_WEAPONS 129

typedef struct { float q[4], t[3], tw; } animMat_t;

// Lengths in model units (inches), in the bone's own frame: x forward, y left, z up.
typedef struct {
    const char *name;       // the weapon file's name
    float magCentre[3];     // the middle of the magazine
    float magAxis[3];       // along the magazine, to its top: the way in and out of the well (as raked as the grip)
    float magLen;           // its length
    float slideTravel;      // how far the slide goes back
    float slideGrip[3];     // where the slide is taken (its rear)
    // the free hand on them: the wrist bone's place, the way to the fingers and out of the palm (tools/dev/handpose.py)
    float magHand[3][3], palmHand[3][3], slideHand[3][3];   // round the magazine, open under it, over the slide
    int   verts[8];         // the vertices of each surface of its view model (weapon_model.py): drawn from both sides
    tintpart_t magPart[9], slidePart[10];   // what blinks (skel.py: the triangles of the bone in its surface)
    int   pistol;           // held in both hands, the free one is at the end of the grip: on the magazine
    float boltAt[3];        // the closed slide's bone, from the gun's (j_gun, its idle animation)
    int   toggle;           // a Luger's: j_bolt and j_bolt2 fold upwards; slideGrip and slideHand are then from its knee, along the gun
    int   thin;             // the axis of the magazine's bone across its flat sides: 0 or 1
    int   revolver;         // revolver.h; magHand is then on the speedloader
    // a submachine gun: slideTravel = the bolt from the empty gun's place (boltAt, forward) back to its stop
    int   smg;              // 1 = the free hand holds the gun by its magazine, 2 = by its handguard: the magazine is a second grip;
                            // 3 = the same, that magazine right before the gun hand (MP44)
    float well;             // how deep the magazine goes in
    float half;             // half the magazine's thickness
    int   rifle;            // a magazine rifle (with smg 3): the hand is under its magazine; 2 = the last shot leaves its bolt back, as a slide;
    int   push;             // drawn, its bolt is then pushed forward by the hand too; let go behind, it stays there, and the trigger closes it (BAR, Bren)
    int   top;              // the magazine goes in from above (Bren)
    int   handle;           // its bolt is a cocking handle the model lacks (Proxy_SetHandle): the vertices of the gun's surface; boltAt = it, forward
    int   side;             // the magazine goes in from the left (Sten): the hand is then rolled, its thumb to the gun
    int   bolt;             // bolt.h (of g_forms, from 1), with enbloc; slideTravel: its bolt's way back, slideHand from the ball of its handle
    int   tube;             // tube.h: slideTravel and slideHand are its cocking handle's, boltAt the middle of it
    magmouth_t mouth;       // the rounds seen at the mouth of its magazine (magmesh.h)
    int   enbloc;           // garand.h; magAxis is then down into the receiver, boltAt and slideTravel the closed bolt and its way back
} spec_t;

// What else a bolt action rifle has (bolt.h), from the gun's bone unless said.
typedef struct {
    float turn, knob[3];    // degrees from down to up; the ball of its handle, from j_bolt
    const char *rear;       // the part of the bolt that does not turn with it
    int   single;           // loaded round by round
    const char *clip, *strip, *round, *other;   // its bones: the clip or the round it is loaded with, the empty clip, a loose round, the rounds of a second clip
    int   verts, own;       // guncopies_t: the surface its loose rounds are drawn from; 0 = round, or none
    float seat[3];          // the seated clip, or the top round
    float top[2];           // x and z of the top round, from the clip
    float showAt[3];        // the numbers, before the opening
} form_t;
static const form_t g_forms[] = {
    { 78.5f, { 2.14f, -1.67f, -1.39f }, NULL, 0, "j_clip", "j_stripper", "j_round", NULL, 0, 0, { -2.26f, -0.06f, 0.30f }, { -0.17f, 0.78f }, { 3.5f, -0.1f, 2.6f } },
    { 63.0f, { -1.11f, -1.88f, 0.01f }, "j_bolt1", 0, "j_clip", NULL, NULL, NULL, 104, 1, { -1.20f, 0.0f, 0.14f }, { 0, 0.66f }, { 4.0f, 0, 2.6f } },
    { 87.0f, { -1.75f, -1.58f, -0.75f }, NULL, 0, "j_clip", "j_stripper", "j_round", "joint1", 0, 0, { -0.60f, 0.0f, 0.28f }, { -0.10f, 0.78f }, { 4.5f, 0, 3.0f } },
    { 34.0f, { 2.45f, -2.42f, -1.20f }, NULL, 1, "j_round", NULL, NULL, NULL, 35, 0, { -0.60f, -0.10f, 1.45f }, { 0 }, { 3.0f, -3.1f, 2.2f } },
    { 87.0f, { 2.14f, -1.75f, -1.35f }, NULL, 1, "j_round", NULL, NULL, NULL, 35, 0, { -2.43f, -0.04f, 1.08f }, { 0 }, { 3.0f, -3.1f, 2.2f } },
    { 46.0f, { -1.24f, -1.64f, -0.88f }, "j_bolt1", 1, "j_clip", NULL, NULL, NULL, 104, 1, { -1.6f, 0.0f, 1.32f }, { 0 }, { 3.0f, -3.1f, 2.2f } },
};

static const spec_t g_specs[] = {
    { "TT30", { 0.26f, 0.0f, 0.27f }, { 0.224f, 0.0f, 0.975f }, 3.7f, 1.7f, { 0.2f, 0.0f, -0.35f },
      { { -3.35f, 0.25f, -1.35f }, { 0.96f, 0.28f, 0.0f }, { 0.27f, -0.94f, -0.19f } },
      { { -2.75f, 0.35f, -2.12f }, { 0.95f, -0.20f, -0.22f }, { 0.224f, 0.0f, 0.975f } },
      { { -1.55f, 3.75f, 0.8f }, { 0.40f, -0.90f, -0.12f }, { -0.05f, -0.10f, -1.0f } }, { 148, 669, 152, 412, 0 },
      { { 148, 0, 70 } }, { { 669, 0, 508 } }, 1, { -1.952f, 0.068f, 1.572f }, 0, 1,
      .mouth = { 412, CAL_762TT, 1.0f, 0.28f, { 0.69f, -0.01f, 2.125f }, { 1, 0, 0 }, { 0, 0, 1 } } },
    { "colt", { -0.06f, -0.02f, -0.51f }, { 0.280f, 0.0f, 0.960f }, 4.35f, 1.66f, { 0.75f, 0.0f, -0.35f },
      { { -3.919f, 0.230f, -2.221f }, { 0.958f, 0.280f, -0.056f }, { 0.259f, -0.940f, -0.205f } },
      { { -3.365f, 0.330f, -3.024f }, { 0.936f, -0.200f, -0.275f }, { 0.280f, 0.000f, 0.960f } },
      { { -1.0f, 3.75f, 0.8f }, { 0.40f, -0.90f, -0.12f }, { -0.05f, -0.10f, -1.0f } }, { 500, 589, 194, 0 },
      { { 194, 0, 64 }, { 194, 66, 5 }, { 194, 75, 1 } }, { { 589, 0, 412 } }, 1, { -1.952f, 0.068f, 1.572f }, 0, 1,
      .mouth = { 500, CAL_45, 1.0f, 0.28f, { 0.55f, -0.02f, 1.575f }, { 0.993f, 0, -0.12f }, { 0, 0, 1 } } },
    // its bones are turned a quarter to the left of the gun; the slide is a toggle, taken at its knee
    { "luger", { -0.020f, 0.090f, -0.040f }, { 0.000f, -0.536f, 0.844f }, 4.9f, 0.0f, { 0.0f, 0.0f, 0.0f },
      { { 0.230f, 4.423f, -0.840f }, { 0.280f, -0.905f, -0.320f }, { -0.940f, -0.191f, -0.269f } },
      { { 0.330f, 4.114f, -1.766f }, { -0.200f, -0.822f, -0.524f }, { 0.000f, -0.536f, 0.844f } },
      { { -1.75f, 3.75f, 1.15f }, { 0.40f, -0.90f, -0.12f }, { -0.05f, -0.10f, -1.0f } }, { 208, 690, 244, 0 },
      { { 208, 72, 10 }, { 208, 86, 2 }, { 208, 92, 4 }, { 208, 100, 2 }, { 208, 104, 2 }, { 208, 108, 2 }, { 208, 112, 2 }, { 208, 120, 48 } },
      { { 244, 0, 212 }, { 208, 0, 72 }, { 208, 82, 4 }, { 208, 88, 4 }, { 208, 96, 4 }, { 208, 102, 2 }, { 208, 106, 2 }, { 208, 110, 2 }, { 208, 114, 6 } },
      1, { -3.476f, -0.035f, 1.477f }, 1, 0,
      .mouth = { 690, CAL_9, 0.9f, 0.19f, { -0.01f, -1.22f, 2.03f }, { 0, -0.976f, -0.21f }, { 0, 0, 1 } } },
    { .name = "webley", .magHand = { { -2.77f, 4.33f, 0.24f }, { 0.42f, -0.69f, 0.59f }, { 0.74f, -0.13f, -0.67f } },
      .verts = { 555, 872, 650, 402, 492, 163, 158, 0 }, .pistol = 1, .revolver = 1 },
    // magHand: the wrist of their idle animation, for 2 of their reload; slideHand: of reload_empty, as it takes the bolt
    { .name = "mp40", .magCentre = { 0.2f, 0.1f, -4.3f }, .magAxis = { 0, 0, 1 }, .magLen = 9.1f, .slideTravel = 3.74f, .slideGrip = { 0, 0.8f, 0 },
      .magHand = { { -3.09f, 1.92f, -2.93f }, { 0.99f, -0.16f, -0.01f }, { -0.16f, -0.98f, -0.12f } },
      .slideHand = { { -1.55f, 2.39f, -2.82f }, { 0.69f, -0.08f, 0.72f }, { -0.72f, -0.22f, 0.66f } },
      .verts = { 36, 136, 1470, 0 }, .magPart = { { 36, 0, 18 } }, .slidePart = { { 136, 0, 120 } },
      .boltAt = { 1.70f, 1.25f, 0.84f }, .thin = 1, .smg = 1, .well = 2.6f, .half = 0.36f,
      .mouth = { 1470, CAL_9, 1.1f, 0.355f, { 0.295f, 0.105f, 0.29f }, { 1, 0, 0 }, { 0, 0, 1 } } },
    { .name = "mp44", .magCentre = { -0.6f, 0, -4.8f }, .magAxis = { -0.08f, 0, 0.997f }, .magLen = 9.9f, .slideTravel = 7.16f, .slideGrip = { 0, 0.9f, -0.1f },
      .magHand = { { -3.61f, 0.78f, -8.07f }, { 0.83f, 0.14f, 0.54f }, { 0.16f, -0.99f, 0.01f } },
      .slideHand = { { -0.86f, 2.61f, -3.09f }, { 0.49f, -0.07f, 0.87f }, { -0.87f, -0.11f, 0.48f } },
      .verts = { 142, 172, 1808, 0 }, .magPart = { { 172, 0, 124 } }, .slidePart = { { 142, 0, 121 } },
      .boltAt = { 4.63f, 0.13f, 3.06f }, .thin = 1, .smg = 3, .well = 2.6f, .half = 0.55f,
      .mouth = { 1808, CAL_792K, 1.4f, 0.645f, { -1.32f, -0.035f, 0.19f }, { 1, 0, 0 }, { 0, 0, 1 } } },
    { .name = "sten", .magCentre = { 0, 3.4f, -0.05f }, .magAxis = { 0, -1, 0 }, .magLen = 9.7f, .slideTravel = 5.59f, .slideGrip = { 0, -0.6f, 0.4f },
      .magHand = { { -3.38f, 2.55f, 0.69f }, { 0.95f, -0.30f, 0.10f }, { 0.08f, -0.07f, -0.99f } },
      .slideHand = { { -2.16f, 1.63f, 2.87f }, { 0.52f, -0.81f, -0.28f }, { -0.65f, -0.16f, -0.74f } },
      .verts = { 62, 129, 1403, 0 }, .magPart = { { 62, 0, 36 } }, .slidePart = { { 129, 0, 164 } },
      .boltAt = { -1.46f, -0.62f, 1.75f }, .thin = 2, .smg = 1, .well = 2.3f, .half = 0.35f, .side = 1,
      .mouth = { 1403, CAL_9, 0.95f, 0.29f, { 0.04f, -1.455f, -0.06f }, { 1, 0, 0 }, { 0, -1, 0 } } },
    { .name = "thompson", .magCentre = { -0.2f, -0.08f, -2.1f }, .magAxis = { 0, 0, 1 }, .magLen = 7.6f, .slideTravel = 7.36f, .slideGrip = { 0, -0.15f, 0.1f },
      .magHand = { { -4.21f, 0.60f, -4.04f }, { 0.96f, 0.20f, 0.21f }, { 0.20f, -0.98f, -0.01f } },
      .slideHand = { { -2.76f, -0.78f, 1.77f }, { 0.94f, -0.25f, -0.24f }, { -0.23f, 0.09f, -0.97f } },
      .verts = { 100, 1716, 0 }, .magPart = { { 100, 9, 1 }, { 100, 17, 1 }, { 100, 22, 22 }, { 100, 59, 6 } },
      .slidePart = { { 100, 0, 9 }, { 100, 10, 7 }, { 100, 18, 4 }, { 100, 44, 15 } },
      .boltAt = { 2.93f, -0.91f, 2.15f }, .thin = 1, .smg = 2, .well = 2.6f, .half = 0.48f,
      .mouth = { 1716, CAL_45, 1.2f, 0.485f, { -0.04f, -0.07f, 1.7f }, { 1, 0, 0 }, { 0, 0, 1 } } },
    { .name = "ppsh", .magCentre = { 1.1f, 0, -2.9f }, .magAxis = { -0.08f, 0, 0.997f }, .magLen = 6.0f, .slideTravel = 3.70f, .slideGrip = { 0.1f, -0.6f, 0.1f },
      .magHand = { { -0.91f, 5.49f, -3.82f }, { 0.79f, -0.60f, 0.12f }, { -0.61f, -0.79f, 0.0f } },
      .slideHand = { { -1.79f, 0.47f, 3.33f }, { 0.46f, -0.58f, -0.67f }, { -0.49f, 0.46f, -0.74f } },
      .verts = { 63, 177, 1622, 0 }, .magPart = { { 177, 0, 141 } }, .slidePart = { { 63, 0, 51 } },
      .boltAt = { 1.31f, -0.88f, 1.81f }, .thin = 0, .smg = 1, .well = 1.8f, .half = 1.0f,
      .mouth = { 1622, CAL_762TT, 1.25f, 0.55f, { 0.92f, -0.05f, 0.145f }, { 1, 0, 0.07f }, { 0, 0, 1 } } },
    { .name = "pps42", .magCentre = { 0.9f, 0.1f, -3.2f }, .magAxis = { -0.16f, 0, 0.987f }, .magLen = 9.4f, .slideTravel = 5.40f, .slideGrip = { 0, -1.3f, 0 },
      .magHand = { { -2.49f, 2.09f, -4.10f }, { 0.96f, -0.18f, 0.23f }, { -0.18f, -0.98f, -0.03f } },
      .slideHand = { { -3.48f, -0.84f, 2.10f }, { 0.91f, -0.34f, -0.22f }, { -0.25f, -0.03f, -0.97f } },
      .verts = { 122, 1826, 0 }, .magPart = { { 122, 0, 20 }, { 122, 21, 2 }, { 122, 24, 14 }, { 122, 40, 6 }, { 122, 51, 20 } },
      .slidePart = { { 122, 20, 1 }, { 122, 23, 1 }, { 122, 38, 2 }, { 122, 46, 5 }, { 122, 71, 17 } },
      .boltAt = { 1.82f, -0.31f, 0.54f }, .thin = 1, .smg = 1, .well = 2.6f, .half = 0.45f,
      .mouth = { 1826, CAL_762TT, 1.05f, 0.3f, { 0.01f, 0.11f, 1.44f }, { 1, 0, -0.026f }, { 0, 0, 1 } } },
    { .name = "m1garand", .magCentre = { 0.55f, -0.05f, 0.15f }, .magAxis = { 0, 0, -1 }, .magLen = 2.1f, .slideTravel = 2.98f, .slideGrip = { 0, 0, 0 },
      .magHand = { { -3.90f, 1.39f, 1.73f }, { 0.70f, 0.14f, -0.70f }, { -0.09f, -0.95f, -0.29f } },   // of its reload, that right hand mirrored
      .palmHand = { { -3.85f, 1.79f, 2.13f }, { 0.72f, 0.12f, -0.69f }, { -0.08f, -0.97f, -0.25f } },
      .slideHand = { { -0.25f, 2.05f, 2.54f }, { -0.15f, -0.90f, -0.40f }, { -0.43f, 0.42f, -0.79f } },
      .verts = { 256, 1639, 249, 0 }, .boltAt = { -0.27f, -1.81f, 1.10f }, .thin = 1, .well = 2.74f, .half = 0.4f, .enbloc = 1 },
    { .name = "kar98k", .magCentre = { 0.35f, -0.03f, 0 }, .magAxis = { 0, 0, -1 }, .magLen = 1.93f, .slideTravel = 2.37f,
      .magHand = { { -2.64f, 1.87f, 3.28f }, { 0.80f, 0.05f, -0.59f }, { -0.29f, -0.83f, -0.47f } },   // of its reload, that right hand mirrored
      .palmHand = { { -2.47f, 3.06f, 2.20f }, { 0.76f, -0.20f, -0.61f }, { -0.30f, -0.95f, -0.07f } },
      .slideHand = { { -0.25f, 2.05f, 2.54f }, { -0.15f, -0.90f, -0.40f }, { -0.43f, 0.42f, -0.79f } },
      .verts = { 170, 700, 1216, 35, 0 }, .boltAt = { -7.74f, -0.06f, 1.10f }, .thin = 1, .well = 1.9f, .half = 0.25f, .enbloc = 1, .bolt = 1 },
    { .name = "mosin_nagant", .magAxis = { 0, 0, -1 }, .magHand = { { -2.64f, 1.87f, 3.28f }, { 0.80f, 0.05f, -0.59f }, { -0.29f, -0.83f, -0.47f } },
      .palmHand = { { -2.47f, 3.06f, 2.20f }, { 0.76f, -0.20f, -0.61f }, { -0.30f, -0.95f, -0.07f } },
      .slideHand = { { -0.25f, 2.05f, 2.54f }, { -0.15f, -0.90f, -0.40f }, { -0.43f, 0.42f, -0.79f } },
      .magLen = 1.74f, .well = 1.74f, .slideTravel = 3.39f, .verts = { 104, 241, 292, 970, 0 }, .boltAt = { -1.15f, 0.07f, 1.12f }, .thin = 1, .half = 0.25f, .enbloc = 1, .bolt = 2 },
    { .name = "enfield", .magCentre = { 0.35f, 0, 0 }, .magAxis = { 0, 0, -1 }, .magHand = { { -2.64f, 1.87f, 3.28f }, { 0.80f, 0.05f, -0.59f }, { -0.29f, -0.83f, -0.47f } },
      .palmHand = { { -2.47f, 3.06f, 2.20f }, { 0.76f, -0.20f, -0.61f }, { -0.30f, -0.95f, -0.07f } },
      .slideHand = { { -0.25f, 2.05f, 2.54f }, { -0.15f, -0.90f, -0.40f }, { -0.43f, 0.42f, -0.79f } },
      .magLen = 1.93f, .well = 1.9f, .slideTravel = 3.38f, .verts = { 170, 1455, 312, 35, 0 }, .boltAt = { -4.05f, 0, 1.28f }, .thin = 1, .half = 0.25f, .enbloc = 1, .bolt = 3 },
    { .name = "enfield_scope", .magCentre = { 0.35f, 0, 0 }, .magAxis = { 0, 0, -1 }, .magHand = { { -2.64f, 1.87f, 3.28f }, { 0.80f, 0.05f, -0.59f }, { -0.29f, -0.83f, -0.47f } },
      .palmHand = { { -2.47f, 3.06f, 2.20f }, { 0.76f, -0.20f, -0.61f }, { -0.30f, -0.95f, -0.07f } },
      .slideHand = { { -0.25f, 2.05f, 2.54f }, { -0.15f, -0.90f, -0.40f }, { -0.43f, 0.42f, -0.79f } },
      .magLen = 1.93f, .well = 1.9f, .slideTravel = 3.38f, .verts = { 170, 1459, 312, 0 }, .boltAt = { -4.05f, 0, 1.28f }, .thin = 1, .half = 0.25f, .enbloc = 1, .bolt = 3 },
    { .name = "springfield", .magCentre = { 0.23f, 0, 0 }, .magAxis = { 0, 0.6f, -0.8f }, .magLen = 1.9f, .well = 1.9f, // from the right, under the scope
      .magHand = { { -3.25f, 3.9f, 1.60f }, { 0.83f, -0.19f, -0.52f }, { -0.28f, -0.95f, -0.11f } }, // of their reload, that right hand mirrored
      .slideHand = { { -0.25f, 2.05f, 2.54f }, { -0.15f, -0.90f, -0.40f }, { -0.43f, 0.42f, -0.79f } },
      .slideTravel = 4.59f, .verts = { 529, 1214, 0 }, .boltAt = { -7.52f, -0.11f, 1.44f }, .enbloc = 1, .bolt = 4 },
    { .name = "kar98k_sniper", .magCentre = { 0.38f, 0, 0 }, .magAxis = { 0, 0.6f, -0.8f }, .magLen = 1.9f, .well = 1.9f, // from the right, under the scope
      .magHand = { { -3.10f, 3.9f, 1.60f }, { 0.83f, -0.19f, -0.52f }, { -0.28f, -0.95f, -0.11f } }, // of their reload, that right hand mirrored
      .slideHand = { { -0.25f, 2.05f, 2.54f }, { -0.15f, -0.90f, -0.40f }, { -0.43f, 0.42f, -0.79f } },
      .slideTravel = 3.05f, .verts = { 700, 1216, 0 }, .boltAt = { -7.74f, -0.06f, 1.10f }, .enbloc = 1, .bolt = 5 },
    { .name = "mosin_nagant_sniper", .magAxis = { 0, 0.6f, -0.8f }, .magLen = 1.9f, .well = 1.9f, // from the right, under the scope
      .magHand = { { -3.48f, 3.9f, 1.60f }, { 0.83f, -0.19f, -0.52f }, { -0.28f, -0.95f, -0.11f } }, // of their reload, that right hand mirrored
      .slideHand = { { -0.25f, 2.05f, 2.54f }, { -0.15f, -0.90f, -0.40f }, { -0.43f, 0.42f, -0.79f } },
      .slideTravel = 3.30f, .verts = { 203, 289, 844, 0 }, .boltAt = { -1.15f, 0.08f, 1.34f }, .enbloc = 1, .bolt = 6 },
    // the magazine rifles. magHand: the G43's and the SVT's reload, the palm that pushes it home
    { .name = "m1carbine", .magCentre = { 0.08f, 0, -1.87f }, .magAxis = { 0, 0, 1 }, .magLen = 3.7f, .slideTravel = 2.88f, .slideGrip = { 0, 0.1f, 0.2f },
      .magHand = { { -2.10f, 0.70f, -4.65f }, { 0.93f, -0.31f, 0.20f }, { -0.23f, -0.08f, 0.97f } },
      .slideHand = { { -0.25f, 2.15f, 2.70f }, { -0.15f, -0.90f, -0.40f }, { -0.43f, 0.42f, -0.79f } },
      .verts = { 24, 135, 1234, 0 }, .magPart = { { 24, 0, 12 } }, .slidePart = { { 135, 0, 111 } },
      .boltAt = { -1.95f, -1.78f, 0.92f }, .thin = 1, .smg = 3, .well = 1.0f, .half = 0.46f, .rifle = 1,
      .mouth = { 1234, CAL_30C, 1.3f, 0.46f, { 0.085f, -0.015f, 0 }, { 1, 0, 0 }, { 0, 0, 1 } } },
    { .name = "g43", .magCentre = { 0.42f, -0.02f, -1.57f }, .magAxis = { -0.297f, 0, 0.955f }, .magLen = 3.4f, .slideTravel = 2.71f, .slideGrip = { -0.15f, 0.1f, 0 },
      .magHand = { { -1.74f, 0.77f, -4.47f }, { 0.92f, -0.34f, 0.19f }, { -0.23f, -0.09f, 0.97f } },
      .slideHand = { { -1.70f, 1.70f, -2.82f }, { 0.69f, -0.08f, 0.72f }, { -0.72f, -0.22f, 0.66f } },
      .verts = { 20, 264, 1398, 0 }, .magPart = { { 20, 0, 10 } }, .slidePart = { { 264, 0, 196 } },
      .boltAt = { -2.41f, 0.79f, 1.98f }, .thin = 1, .smg = 3, .well = 1.2f, .half = 0.53f, .rifle = 2,
      .mouth = { 1398, CAL_792, 1.0f, 0.53f, { 0.02f, -0.025f, 0.04f }, { 0.974f, 0, 0.225f }, { 0, 0, 1 } } },
    { .name = "g43_sniper", .magCentre = { 0.52f, -0.02f, -1.59f }, .magAxis = { -0.297f, 0, 0.955f }, .magLen = 3.4f, .slideTravel = 2.71f, .slideGrip = { -0.15f, 0.1f, 0 },
      .magHand = { { -1.64f, 0.77f, -4.50f }, { 0.92f, -0.34f, 0.19f }, { -0.23f, -0.09f, 0.97f } },
      .slideHand = { { -1.70f, 1.70f, -2.82f }, { 0.69f, -0.08f, 0.72f }, { -0.72f, -0.22f, 0.66f } },
      .verts = { 66, 1923, 161, 0 }, .magPart = { { 66, 10, 2 }, { 66, 26, 8 } }, .slidePart = { { 161, 0, 148 } },
      .boltAt = { -2.41f, 0.79f, 1.98f }, .thin = 1, .smg = 3, .well = 1.2f, .half = 0.53f, .rifle = 2,
      .mouth = { 1923, CAL_792, 1.0f, 0.53f, { 0.135f, -0.025f, 0.06f }, { 0.974f, 0, 0.225f }, { 0, 0, 1 } } },
    { .name = "svt40", .magCentre = { 0.03f, -0.08f, -1.6f }, .magAxis = { -0.06f, 0, 0.998f }, .magLen = 3.4f, .slideTravel = 2.44f, .slideGrip = { 0.8f, -1.95f, -0.5f },
      .magHand = { { -1.73f, 0.63f, -4.51f }, { 0.94f, -0.29f, 0.20f }, { -0.23f, -0.07f, 0.97f } },
      .slideHand = { { 0.55f, 0.10f, 2.30f }, { -0.15f, -0.90f, -0.40f }, { -0.43f, 0.42f, -0.79f } },
      .verts = { 50, 182, 1546, 0 }, .magPart = { { 50, 0, 36 } }, .slidePart = { { 182, 0, 184 } },
      .boltAt = { -2.29f, 0.04f, 1.28f }, .thin = 1, .smg = 3, .well = 1.2f, .half = 0.48f, .rifle = 2,
      .mouth = { 1546, CAL_762R, 1.0f, 0.47f, { 0.01f, -0.085f, 0.06f }, { 1, 0, -0.024f }, { 0, 0, 1 } } },
    // the machine guns. The BAR's hands: the SVT's under a magazine, its own reload_empty at the bolt. The Bren's: its reload, that right hand
    // mirrored and higher up; the other one over the receiver, behind the magazine, to the handle on the right
    { .name = "bar", .magCentre = { -0.1f, 0.24f, -2.1f }, .magAxis = { 0, 0, 1 }, .magLen = 4.4f, .slideTravel = 3.18f, .slideGrip = { -0.2f, 0, -0.2f },
      .magHand = { { -1.86f, 0.95f, -5.50f }, { 0.94f, -0.29f, 0.20f }, { -0.23f, -0.07f, 0.97f } },
      .slideHand = { { -1.86f, 1.50f, -2.36f }, { 0.79f, -0.03f, 0.61f }, { -0.60f, -0.25f, 0.76f } },
      .verts = { 177, 1874, 0 }, .magPart = { { 177, 62, 15 }, { 177, 89, 2 }, { 177, 108, 19 }, { 177, 131, 6 } },
      .slidePart = { { 177, 0, 62 }, { 177, 77, 12 }, { 177, 91, 17 }, { 177, 127, 4 } },
      .boltAt = { -2.24f, 1.70f, 0.23f }, .thin = 1, .smg = 3, .well = 1.2f, .half = 0.6f, .rifle = 1, .push = 1,
      .mouth = { 1874, CAL_3006, 1.0f, 0.61f, { -0.035f, 0.24f, 0.07f }, { 1, 0, 0 }, { 0, 0, 1 } } },
    { .name = "bren", .magCentre = { 0.6f, -0.01f, 3.6f }, .magAxis = { 0, 0, -1 }, .magLen = 7.9f, .slideTravel = 4.2f, .slideGrip = { 0, -1.0f, 0 },
      .magHand = { { -2.2f, 4.34f, 2.9f }, { 0.83f, -0.53f, 0.20f }, { -0.41f, -0.81f, -0.43f } },
      .slideHand = { { -2.6f, 0.9f, 2.4f }, { 0.60f, -0.60f, -0.53f }, { -0.45f, 0.30f, -0.84f } },
      .verts = { 186, 144, 212, 1837, 0 }, .magPart = { { 144, 0, 126 } },
      .boltAt = { 0.4f, -0.685f, -0.45f }, .thin = 1, .smg = 3, .well = 0.8f, .half = 0.47f, .rifle = 1, .push = 1, .top = 1, .handle = 1837,
      .mouth = { 1837, CAL_303, 1.0f, 0.465f, { -0.08f, -0.01f, -0.19f }, { 1, 0, 0 }, { 0, 0, -1 } } },
    // its "magazine" is the rocket, its bone's x to the tail
    { .name = "panzerschreck", .magAxis = { -1, 0, 0 }, .magLen = 25.9f, .slideTravel = 2.2f,
      .magHand = { { 3.2f, -3.2f, 1.35f }, { 0, 1, 0 }, { 0, 0, -1 } },
      .slideHand = { { 0.14f, 3.45f, 0.2f }, { 0.35f, -0.94f, 0 }, { -0.94f, -0.35f, 0 } },
      .verts = { 2889, 652, 388, 0 }, .magPart = { { 2889, 999, 208 } },   // what blinks: the ring at the rear of the tube
      .boltAt = { 5.0f, 0, -3.8f }, .thin = 2, .well = 27.3f, .half = 1.6f, .tube = 1 },
};

enum { MAG_IN, MAG_OUT, MAG_HELD, MAG_PUSH };   // MAG_PUSH: in the well, the palm under it
#define PIVOT_SECS 0.15f    // the hand turns under it
#define PUSH_SLACK 1.5f     // cm the hand comes back before it pushes again (a hand that trembles does not push)
typedef struct { int mag, needRack, kept, rounds, drawn; float pull; } wstate_t;   // kept: the magazine is the gun's own, with so many rounds; drawn, pull: spec_t.push, its bolt has been at its stop, how far back it is

static struct { int enabled, bolt, simulate, simWeapon, simFree, blink; float insertCm, slideCm, pushCm, flick, boltZone; } rcfg;
static wstate_t g_w[MAX_WEAPONS];
static const spec_t *g_spec;         // the weapon in the hand, NULL = not one of ours
static int    g_index, g_off, g_active, g_pressTaken, g_trigTaken;
static int    g_byDom;               // GUN_OFF: the free hand is the gun hand, the other one holds the gun
static int    g_drawn;               // the bolt in the hand has been at its stop: it chambers as that hand opens
static int    g_hands;               // the controllers have the gun
static int    g_away;                // GUN_AWAY: the gun is on the back
static int    g_gripWas, g_slideHeld, g_slidePress;
static float  g_slideStart, g_slidePull;
static float  g_handlePull;          // spec_t.handle: how far back it is drawn
// MAG_PUSH. Two controllers meet before two hands would: the free one moves the magazine more than it moves itself
// (PushTravel cm for the whole way), and only its way up counts, from wherever it starts again. So the magazine goes home with
// the controllers apart, and never without the player's hand.
static struct {
    DWORD at;               // since
    float from, depth, shown;   // along the well, 0 = home: at the start, as pushed, as drawn (once the hand is under it)
    float start[3];         // the free controller then (model space)
    float touch;            // how high along the well the controller is when the palm meets the magazine
    int   away;             // the hand has left: the magazine waits in the well
    DWORD last;
} g_push;
static int    g_magReach;            // spec_t.smg 2, 3: the free hand is at the magazine, nearer than to the handguard
static int    g_reachGrip;           // the log: the grip then
static int    g_takeHold;            // the magazine went home with the hand still closed on it: that hand holds the gun now
static int    g_near;                // the held magazine is at the well (one tick of vibration)
// The loose magazine: its middle, speed and axes (world; rot[j] = axis j). from: 1 = out of the gun, 2 = out of the hand.
// thin: the axis that points up as it lies; half: how high its middle is then. down: it has touched the ground.
typedef struct { int on, from, rest, thin, down; float half, pos[3], vel[3], rot[3][3], n[3]; DWORD since, last; } loose_t;
static int    g_inMag;               // the rounds in the magazine that is out: in the hand, on the ground
static loose_t g_fall;
static struct { DWORD at; float pos[3], vel[3], rot[3][3]; } g_carry;   // the one in the hand (world), for the drop
// The gun's own magazine taken out (kept): down along the well first, wherever the hand pulls, then into the hand.
static struct {
    int   start, clear, gone;   // 1st frame; out of the well; far enough to go in again
    float off[3], turn;         // from where the hand has it to where it is drawn; 0 = turned as in the gun .. 1 = as in the hand
    DWORD last, since;
} g_out;
static struct { int on, direct; DWORD at; float pos[3], rot[3][3]; } g_back;   // let go: on its way back (model space from its first frame)
static const float g_palm[3] = { 3.2f, -0.2f, 0.9f };   // the middle of the hand from the wrist bone, in its frame
static float  g_simSlide[3];         // the same to the slide's grip, held back
#define ELBOW_DOM 0.35f   // the gun hand works on its own side: its arm raised as much as the other would hide the gun
static float  g_simPalm[3], g_simMag[3], g_simAxis[3];   // from the free controller to the palm and to the magazine held
static float  g_simWell[3];          // metres from the gun hand to the seated magazine, in its axes (Simulate)
static int    g_simWellOk;
static float  g_simLast[3];          // where the gun hand was (Simulate=9)

static float g_simT = -1;
float g_simShots[SIM_SHOTS];   // Simulate: the pictures
float Reload_SimTime(void) { return g_simT; }
int Reload_SimOn(void) { return rcfg.simulate; }
static int g_simRun, g_simScenes, g_simLeft, g_simScene[64];   // Scene0..: which one, how many
int Reload_SimRun(void) { return g_simRun; }

static void SimShots(void)
{
    static const float first[SIM_SHOTS] = { 0.7f, 3.15f, 3.35f, 3.9f, 5.2f, 6.9f, 7.02f, 7.15f, 14.0f, 17.75f, 18.05f, 18.9f, 19.2f, 21.2f, 24.2f };
    memcpy(g_simShots, first, sizeof(first));
    if (rcfg.simulate == 4) {
        static const float at[SIM_SHOTS] = { 0.7f, 2.9f, 3.5f, 4.0f, 5.5f, 6.5f, 7.12f, 10.6f, 12.7f, 13.4f, 14.6f, 18.3f, 18.65f, 19.0f, 20.8f };
        memcpy(g_simShots, at, sizeof(at));
    }
    if (rcfg.simulate == 5) {
        static const float at[SIM_SHOTS] = { 2.2f, 3.5f, 6.9f, 7.15f, 7.4f, 9.6f, 10.4f, 11.25f, 12.3f, 13.25f, 14.6f, 18.2f, 19.0f, 20.3f, 21.6f };
        memcpy(g_simShots, at, sizeof(at));
    }
    if (rcfg.simulate == 6) {
        static const float at[SIM_SHOTS] = { 0.8f, 1.9f, 2.3f, 2.7f, 3.5f, 4.5f, 5.2f, 6.25f, 8.2f, 9.3f, 15.7f, 17.5f, 19.2f, 19.8f, 20.6f };
        memcpy(g_simShots, at, sizeof(at));
    }
    if (rcfg.simulate == 9) {
        static const float at[SIM_SHOTS] = { 1.4f, 2.3f, 2.8f, 3.5f, 4.75f, 6.6f, 7.3f, 7.75f, 8.4f, 9.6f, 11.7f, 13.0f, 15.2f, 16.4f, 18.0f };
        memcpy(g_simShots, at, sizeof(at));
    }
    if (rcfg.simulate == 10) {
        static const float at[SIM_SHOTS] = { 1.4f, 2.6f, 3.0f, 3.5f, 4.2f, 5.2f, 7.4f, 8.9f, 9.9f, 10.35f, 11.2f, 11.9f, 12.6f, 13.6f, 15.6f };
        memcpy(g_simShots, at, sizeof(at));
    }
    if (rcfg.simulate == 8) {
        static const float at[SIM_SHOTS] = { 0.9f, 1.75f, 2.7f, 3.7f, 5.42f, 5.55f, 5.8f, 6.3f, 8.25f, 8.55f, 9.0f, 9.35f, 9.6f, 9.9f, 13.88f };
        memcpy(g_simShots, at, sizeof(at));
    }
    if (rcfg.simulate == 12) {
        static const float at[SIM_SHOTS] = { 2.2f, 2.9f, 3.6f, 4.3f, 5.6f, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99 };
        memcpy(g_simShots, at, sizeof(at));
    }
    if (rcfg.simulate == 13) {
        static const float at[SIM_SHOTS] = { 0.32f, 1.9f, 3.6f, 4.3f, 4.7f, 5.3f, 5.9f, 6.35f, 7.0f, 7.9f, 8.7f, 9.05f, 9.5f, 10.4f, 11.6f };
        memcpy(g_simShots, at, sizeof(at));
    }
    if (rcfg.simulate == 11) {
        static const float at[SIM_SHOTS] = { 0.9f, 2.1f, 3.3f, 4.5f, 5.3f, 5.5f, 5.55f, 5.6f, 99, 99, 99, 99, 99, 99, 99 };
        memcpy(g_simShots, at, sizeof(at));
        if (rcfg.simFree & 1) for (int k = 0; k < 14; k++) g_simShots[k] = 0.6f + 0.4f * k;
    }
}

static void SimScene(void)
{
    if (g_simScenes) {
        int c = g_simScene[g_simRun];
        rcfg.simWeapon = c / 100000;
        rcfg.simulate = c / 1000 % 100;
        rcfg.simFree = c / 10 % 100;
        g_simLeft = c % 10;
    }
    SimShots();
}

void Reload_LoadConfig(int (*getInt)(const char *, const char *, int), float (*getFloat)(const char *, const char *, float))
{
    static int logged = -1;
    rcfg.enabled  = getInt("ManualReload", "Enabled", 1) != 0;
    rcfg.bolt     = getInt("ManualReload", "BoltAction", rcfg.enabled) != 0;   // (not set, as in an older ini: one switch for all)
    rcfg.simulate = getInt("ManualReload", "Simulate", 0);
    rcfg.simWeapon = getInt("ManualReload", "SimWeapon", 0);   // of g_specs
    rcfg.simFree = getInt("ManualReload", "SimFree", 0);
    if (rcfg.simWeapon < 0 || rcfg.simWeapon >= (int)(sizeof(g_specs) / sizeof(g_specs[0]))) rcfg.simWeapon = 0;
    for (g_simScenes = 0; g_simScenes < 64; g_simScenes++) {
        char key[16];
        _snprintf(key, sizeof(key), "Scene%d", g_simScenes);
        g_simScene[g_simScenes] = getInt("ManualReload", key, 0);
        if (g_simScene[g_simScenes] <= 0) break;
    }
    SimScene();
    rcfg.insertCm = getFloat("ManualReload", "InsertRadius", 5.0f);
    rcfg.slideCm  = getFloat("ManualReload", "SlideRadius", 10.0f);
    rcfg.pushCm   = getFloat("ManualReload", "PushTravel", 2.5f);
    rcfg.blink    = getInt("ManualReload", "Blink", 1);
    rcfg.boltZone = getFloat("ManualReload", "BoltLockZone", 50.0f) / 100.0f;
    if (rcfg.boltZone > 0.75f) rcfg.boltZone = 0.75f;   // (more would not leave it open)
    rcfg.flick    = getFloat("ManualReload", "FlickSpeed", 450.0f);
    if (rcfg.pushCm < 0.5f) rcfg.pushCm = 0.5f;
    if ((rcfg.enabled | rcfg.bolt << 1) != logged) {
        logged = rcfg.enabled | rcfg.bolt << 1;
        Log("manual reload: %s, bolt action rifles %s", rcfg.enabled ? "on" : "off", rcfg.bolt ? "on" : "off");
    }
}

// ---- the weapon's definition and its rounds -------------------------------------------------------------------------
static const BYTE *Def(int w)
{
    return w > 0 && w < MAX_WEAPONS && w <= MEM(int, ADDR_bg_numWeapons) ? MEM(const BYTE *, ADDR_bg_weaponDefs + w * 4) : NULL;
}

static const spec_t *SpecOf(int w)
{
    const spec_t *s = NULL;
    __try {
        const BYTE *d = Def(w);
        const char *n = d ? MEM(const char *, d) : NULL;
        int i;
        if (n)
            for (i = 0; i < (int)(sizeof(g_specs) / sizeof(g_specs[0])); i++)
                if (!_stricmp(n, g_specs[i].name)) { s = &g_specs[i]; break; }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        s = NULL;
    }
    return s;
}

static int ByHand(const spec_t *s) { return s && (s->bolt ? rcfg.bolt : rcfg.enabled); }

static int *Clip(BYTE *ps, int w)    { return (int *)(ps + PS_OFS_ammoclip) + MEM(int, Def(w) + WEAPDEF_OFS_clipIndex); }
static int *Reserve(BYTE *ps, int w) { return (int *)(ps + PS_OFS_ammo) + MEM(int, Def(w) + WEAPDEF_OFS_ammoIndex); }

static int Rounds(int *clip, int *reserve)
{
    BYTE *ps = VR_PlayerClient();
    if (!ps || !g_spec) return 0;
    *clip = *Clip(ps, g_index);
    *reserve = *Reserve(ps, g_index);
    return 1;
}

// The reserve fills the clip (PM_ReloadClip); the gun's own magazine put back: with what it had.
static void FillClip(void)
{
    BYTE *ps = VR_PlayerClient();
    int *c, *r, n;
    if (!ps || !g_spec) return;
    c = Clip(ps, g_index); r = Reserve(ps, g_index);
    n = MEM(int, Def(g_index) + WEAPDEF_OFS_clipSize) - *c;
    if (g_w[g_index].kept && n > g_w[g_index].rounds) n = g_w[g_index].rounds;
    if (g_spec->bolt && n > 5) n = 5;   // a clip
    g_w[g_index].kept = 0;
    if (n > *r) n = *r;
    if (n > 0) { *c += n; *r -= n; }
    Log("manual reload: %s ready, %d in the gun, %d in reserve", g_spec->name, *c, *r);
}

static int DomHand(void) { return 1 - g_off; }   // the hand that holds the gun
// The free hand is on the gun. (GUN_OFF: Controls_TwoHanded and Controls_Support tell how the other one holds it)
static int OnGun(void) { return !g_byDom && (Controls_TwoHanded() || Controls_Support()); }
// Only the Garand is reloaded by the gun hand too.
static int DomReloads(void) { return g_spec && g_spec->enbloc; }

// How far below its place the magazine starts to be in the gun: a pistol's is as long as the grip.
static int Straight(void) { return g_spec->smg || g_spec->enbloc || g_spec->tube; }   // the hand that has the magazine takes it all the way in
static int Forward(void) { return (g_spec->smg && g_spec->rifle != 2) || g_spec->tube; }   // its bolt is forward on an empty chamber: drawn all the way
static float Well(void) { return Straight() ? g_spec->well : g_spec->magLen; }

static void RevReset(void), RevPutAway(void), RevButton(void);   // revolver.h
static void RevGrip(int press, int down, int atPouch, int reserve), RevFrame(const vr_pose_t *gun, int clip, int reserve);
static const tintpart_t *RevTint(int clip, int reserve);
static const tintpart_t g_tubeLever[35];   // tube.h
static int RevBusy(void), RevOpen(void);
static float RevTintShare(void);
static void GarReset(void), GarFrame(int clip), GarIn(void), GarDropped(void);   // garand.h
static int GarWants(int reserve);
static void BoltReset(void), BoltFrame(int clip), BoltIn(void);   // bolt.h
enum { CH_LIVE, CH_CASE, CH_EMPTY };
typedef struct { int known, chamber; float turn, pull; } boltgun_t;   // turn, pull: 0 = shut .. 1 = up, at its stop
static boltgun_t g_bolts[MAX_WEAPONS];
static int BoltWants(int reserve), BoltHolds(void), BoltRoom(int reserve);
static const form_t *Form(void) { return &g_forms[g_spec->bolt - 1]; }
static int Gone(void) { return g_spec && g_spec->bolt ? MAG_IN : MAG_OUT; }   // a magazine lost: a bolt action rifle has its own, always

// The sounds of a magazine gun's reload, each as the hand does it (cod2_vr.c, MagSounds). late: a bolt drawn by the button slams then.
static struct { int want, heard, touched, home; DWORD late; } g_snd;
int Reload_MagSounds(const char **gun)
{
    int p = g_snd.want;
    g_snd.want = 0;
    if (g_snd.late && (int)(GetTickCount() - g_snd.late) >= 0) { g_snd.late = 0; p |= MAGS_SHUT; }
    *gun = g_spec ? g_spec->name : NULL;
    return g_spec && !g_spec->enbloc ? p : 0;
}

static void Chamber(void)
{
    g_w[g_index].needRack = g_w[g_index].drawn = 0;
    g_w[g_index].pull = 0;
    g_snd.want |= MAGS_SHUT;
    g_snd.heard = 0;
    g_slideHeld = 0;
    g_slidePull = 0;
    FillClip();
    XR_Haptic(DomHand(), 0.8f, 40);
    XR_Haptic(g_off, 0.5f, 30);
}

// The magazine is home.
static void Seat(void)
{
    int clip, reserve;
    wstate_t *s = &g_w[g_index];
    s->mag = MAG_IN;
    g_near = 0;
    if (s->kept) Log("manual reload: its own magazine back, %d in it", s->rounds);
    if (!Rounds(&clip, &reserve)) return;
    XR_Haptic(g_off, 0.9f, 45);
    XR_Haptic(DomHand(), 0.7f, 45);
    if (g_spec->bolt) { FillClip(); BoltIn(); return; }
    if (g_spec->enbloc) { FillClip(); GarIn(); return; }   // the bolt goes forward by itself
    if (g_back.on) g_snd.home = 1;   // let go: heard as it gets there
    else if (!s->kept || g_out.clear) g_snd.want |= MAGS_IN;
    if (clip > 0) {
        Log("manual reload: magazine in");
        FillClip();
        if (g_spec->smg && g_gripWas) g_takeHold = 1;
    }
    else if (s->kept && !s->rounds) s->kept = 0;   // an empty one: nothing to chamber
    else { s->needRack = 1; Log("manual reload: magazine in, chamber empty: the slide next"); }
}

// ---- once per controller frame --------------------------------------------------------------------------------------
int Reload_HandBusy(void)
{
    const wstate_t *s = &g_w[g_index > 0 && g_index < MAX_WEAPONS ? g_index : 0];
    return g_active && g_byDom && (g_slideHeld || s->mag == MAG_HELD || (s->mag == MAG_PUSH && !g_push.away));
}

void Reload_GunDropped(void)
{
    if (g_index > 0 && g_index < MAX_WEAPONS && (g_w[g_index].mag == MAG_HELD || g_w[g_index].mag == MAG_PUSH)) {
        Log("manual reload: the gun dropped, the magazine with it");
        g_w[g_index].mag = Gone();
    }
    GarReset();
    BoltReset();
    g_slideHeld = 0; g_slidePull = 0; g_near = 0; g_fall.on = 0; g_back.on = 0; g_magReach = g_takeHold = 0;
}

void Reload_Frame(int offHand, int controllersActive, const vr_pose_t *gun, int gunIn)
{
    BYTE *ps = VR_PlayerClient();
    int w, clip, reserve;
    wstate_t *s;
    if (offHand != g_off) g_gripWas = 1;   // the other hand is the free one now: a grip already closed is no press
    g_off = offHand;
    g_byDom = gunIn == GUN_OFF;
    g_away = gunIn == GUN_AWAY;
    g_hands = controllersActive;
    if (!ps) {   // no level: every gun is whole again
        memset(g_w, 0, sizeof(g_w));
        memset(g_bolts, 0, sizeof(g_bolts));
        RevReset();
        Proxy_SetTwoSidedGun(NULL);
        Proxy_SetCopies(NULL);
        Proxy_SetMagTop(NULL);
        Proxy_SetHandle(0, NULL, 0, 0, 0);
        Proxy_SetLever(NULL, 0);
        g_spec = NULL; g_active = 0; g_fall.on = 0; g_simWellOk = 0;
        return;
    }
    w = MEM(int, ps + PS_OFS_weapon);
    if (w != g_index || !g_spec) {
        if (g_index > 0 && g_index < MAX_WEAPONS && (g_w[g_index].mag == MAG_HELD || g_w[g_index].mag == MAG_PUSH)) {
            if (g_w[g_index].kept && g_spec) Seat();
            else g_w[g_index].mag = Gone();
        }
        g_index = w;
        g_spec = SpecOf(w);
        RevPutAway();
        GarReset();
        BoltReset();
        g_slideHeld = 0; g_slidePull = 0; g_near = 0; g_fall.on = 0; g_back.on = 0; g_magReach = g_takeHold = 0;
    }
    g_active = ByHand(g_spec) && controllersActive && !g_away && !(MEM(int, ps + PS_OFS_pmFlags) & (PMF_BINOCULARS | 0x10));
    if (!rcfg.simulate || fmodf(g_simT, 24.5f) < 19.05f || fmodf(g_simT, 24.5f) > 19.3f) Proxy_SetTwoSidedGun(g_active ? g_spec->verts : NULL);
    Proxy_SetTint(NULL, 0, 0);
    if (g_spec && g_spec->bolt && !rcfg.bolt) {   // switched off while playing, its bolt open: the game has it shut, its own bit says if it was fired
        memset(&g_bolts[g_index], 0, sizeof(g_bolts[0]));
        BoltReset();
        g_w[g_index].mag = MAG_IN;
        g_slideHeld = g_near = g_fall.on = 0;
    }
    if (!g_active || !g_spec->bolt) Proxy_SetCopies(NULL);
    Proxy_SetMagTop(NULL);
    if (g_spec && g_spec->handle) Proxy_SetHandle(g_spec->handle, g_spec->boltAt, g_spec->slideTravel, 0, 0);   // (Pose has it with the hand)
    else Proxy_SetHandle(0, NULL, 0, 0, 0);
    Proxy_SetLever(NULL, 0);
    if (!g_spec || !Rounds(&clip, &reserve)) return;
    if (g_spec->revolver) {
        RevFrame(gun, clip, reserve);
        if (g_active && rcfg.blink) Proxy_SetTint(RevTint(clip, reserve), (rcfg.simulate == 5 ? 0.6f : 0.3f - 0.3f * cosf((GetTickCount() % 800) * 6.2831853f / 800)) * RevTintShare(), 0);
        return;
    }
    s = &g_w[g_index];
    if (g_spec->bolt) { if (g_active) BoltFrame(clip); return; }
    if (g_spec->enbloc) { GarFrame(clip); return; }
    if (g_spec->tube && s->mag == MAG_IN && clip <= 0 && !s->needRack) s->mag = MAG_OUT;   // the rocket is gone
    // the game filled the gun itself (a checkpoint loaded, a script): it has its magazine
    if ((s->mag != MAG_IN && clip > (g_spec->tube ? 0 : 1)) || (s->needRack && clip > 0)) {
        Log("manual reload: the gun was filled by the game (%d)", clip);
        s->mag = MAG_IN;
        s->needRack = s->kept = s->drawn = 0;
        s->pull = 0;
    }
    if (g_active && rcfg.blink) {   // what the hand has to take next, or to push home
        const tintpart_t *p = s->needRack ? (g_slideHeld ? NULL : g_spec->tube ? g_tubeLever : g_spec->slidePart)
                            : g_spec->tube ? (s->mag == MAG_IN || g_near || reserve <= 0 ? NULL : g_spec->magPart)
                            : s->mag == MAG_PUSH || (s->mag == MAG_IN && clip <= 0 && reserve > 0) ? g_spec->magPart : NULL;
        // the magazine of a pistol is inside the hand that holds it: seen through it
        Proxy_SetTint(p, rcfg.simulate == 4 || rcfg.simulate == 6 ? 0.6f : 0.3f - 0.3f * cosf((GetTickCount() % 800) * 6.2831853f / 800), g_spec->pistol && p == g_spec->magPart);
    }
}

// The free hand is on the gun's magazine.
static int HandOnMag(void)
{
    if (g_spec->smg) return Controls_TwoHanded() && (g_spec->smg == 1 || Controls_MagHold());
    return g_spec->pistol && (Controls_Support() || Controls_TwoHanded());
}

static int Whole(void) { return g_active && g_spec->smg && g_w[g_index].mag == MAG_IN && !g_w[g_index].needRack; }
int Reload_MagInReach(void) { return Whole() && g_spec->smg >= 2 && g_magReach; }
int Reload_MagNear(void) { return g_active && g_spec->smg == 3; }
int Reload_TakeHold(void) { int t = g_takeHold && Whole(); g_takeHold = 0; return t; }

int Reload_Button(int down)
{
    int clip, reserve, keep;
    wstate_t *s;
    BYTE *ps;
    if (!down) { int t = g_pressTaken; g_pressTaken = 0; return t; }
    if (!g_active || !Rounds(&clip, &reserve)) return 0;
    g_pressTaken = 1;
    if (g_spec->revolver) { RevButton(); return 1; }
    if (g_spec->enbloc || g_spec->tube) return 1;
    s = &g_w[g_index];
    if (s->needRack) {
        int drawn = s->drawn;   // only to be closed
        Log("manual reload: slide let go (button)");
        Chamber();
        g_handlePull = g_spec->slideTravel;
        if (Forward() && !(g_spec->push && drawn)) { g_snd.want = (g_snd.want & ~MAGS_SHUT) | MAGS_DRAW; g_snd.late = GetTickCount() + 130; }
        return 1;
    }
    if (s->mag != MAG_IN) return 1;
    keep = clip > 0 ? 1 : 0;
    if (HandOnMag()) {   // out in that hand, to be looked at. Its rounds wait in the reserve too
        ps = VR_PlayerClient();
        *Reserve(ps, g_index) += clip - keep;
        *Clip(ps, g_index) = keep;
        s->kept = 1;
        s->rounds = g_inMag = clip - keep;
        s->mag = MAG_HELD;
        memset(&g_out, 0, sizeof(g_out));
        g_out.start = 1;
        g_snd.touched = 0;
        g_near = 0; g_fall.on = 0; g_back.on = 0; g_carry.at = 0;
        XR_Haptic(g_off, 0.6f, 40);
        Log("manual reload: its magazine in the hand, %d in it, %d in the chamber", s->rounds, keep);
        return 1;
    }
    if (reserve + clip - keep <= 0) { XR_Haptic(DomHand(), 0.2f, 20); return 1; }   // no other round: the magazine stays
    ps = VR_PlayerClient();
    *Reserve(ps, g_index) += clip - keep;
    *Clip(ps, g_index) = keep;
    s->mag = MAG_OUT;
    s->kept = 0;
    g_inMag = clip - keep;
    memset(&g_fall, 0, sizeof(g_fall));
    g_fall.on = g_fall.from = 1;
    g_snd.want |= MAGS_OUT;
    XR_Haptic(DomHand(), 0.6f, 35);
    Log("manual reload: magazine out, %d in the chamber, %d in reserve", keep, reserve + clip - keep);
    return 1;
}

// The slide back on a new magazine: the trigger lets it go. The press is taken whole, so it never fires as well.
int Reload_Trigger(int down)
{
    int clip, reserve;
    if (!down) { int t = g_trigTaken; g_trigTaken = 0; return t; }
    if (g_active && g_spec->revolver && RevOpen()) { g_trigTaken = 1; return 1; }
    if (g_active && g_spec->bolt) { if (BoltHolds()) g_trigTaken = 1; return g_trigTaken; }
    if (g_active && g_spec->enbloc && g_slideHeld) { g_trigTaken = 1; return 1; }   // its bolt is open
    if (g_active && g_spec->push && g_w[g_index].needRack && g_w[g_index].drawn) {   // this press closes it, the next one fires
        g_trigTaken = 1;
        if (!g_slideHeld) { Log("manual reload: bolt let go forward (trigger)"); Chamber(); }
        return 1;
    }
    if (!g_active || !g_w[g_index].needRack || Forward() || !Rounds(&clip, &reserve)) return 0;   // (a bolt that is forward stays there)
    g_trigTaken = 1;
    if (g_slideHeld) return 1;   // the free hand holds it back: it goes when that hand opens
    Log("manual reload: slide let go (trigger)");
    Chamber();
    return 1;
}

int Reload_WantsOffHand(void)
{
    int clip, reserve;
    const wstate_t *s = &g_w[g_index > 0 && g_index < MAX_WEAPONS ? g_index : 0];
    if (!g_active || (g_byDom && !DomReloads()) || !Rounds(&clip, &reserve)) return 0;
    if (g_spec->revolver) return RevBusy();
    if (g_spec->bolt) return BoltWants(reserve);
    if (g_spec->enbloc) return GarWants(reserve);
    return s->mag == MAG_HELD || s->mag == MAG_PUSH || (s->mag == MAG_OUT && reserve > 0) || s->needRack || g_slideHeld;
}

void Reload_OffGrip(int down, int atPouch)
{
    int press = down && !g_gripWas, clip, reserve;
    wstate_t *s;
    g_gripWas = down;
    if (!g_active || (g_byDom && !DomReloads())) return;
    if (g_spec->revolver) {
        int clip, reserve;
        if (Rounds(&clip, &reserve)) RevGrip(press, down, atPouch, reserve + clip);
        return;
    }
    if (press) g_slidePress = 1;   // Pose sees whether the slide is there
    s = &g_w[g_index];
    if (press && atPouch && (g_spec->bolt ? Rounds(&clip, &reserve) && BoltRoom(reserve) : s->mag == MAG_OUT && (!g_spec->tube || (Rounds(&clip, &reserve) && reserve > 0)))) {
        s->mag = MAG_HELD;
        g_near = g_snd.touched = 0;
        g_fall.on = 0;
        g_carry.at = 0;
        if (!g_spec->enbloc && Rounds(&clip, &reserve)) {
            g_inMag = MEM(int, Def(g_index) + WEAPDEF_OFS_clipSize);
            if (g_inMag > reserve) g_inMag = reserve;
        }
        XR_Haptic(g_off, 0.6f, 40);
        Log("manual reload: magazine taken");
    } else if (!down && s->kept && (s->mag == MAG_HELD || s->mag == MAG_PUSH)) {
        if (s->mag == MAG_HELD && g_carry.at) {
            g_back.on = 1;
            g_back.direct = !g_out.clear;
            g_back.at = 0;
        }
        Seat();
    } else if (!down && s->mag == MAG_HELD) {
        s->mag = Gone();
        if (g_spec->bolt && Form()->single) {
            g_near = 0;
            Log("manual reload: the hand opens, the rounds left in it back to the belt");
            return;
        }
        memset(&g_fall, 0, sizeof(g_fall));
        g_fall.on = 1;
        g_fall.from = 2;
        if (g_spec->enbloc && !g_spec->bolt) GarDropped();
        Log("manual reload: magazine dropped");
    }
    if (!down && g_slideHeld) {
        g_slideHeld = 0;
        if (g_spec->bolt) Log("manual reload: bolt let go, turned %.0f%%, %.0f%% back", 100 * g_bolts[g_index].turn, 100 * g_bolts[g_index].pull);
        else if (g_spec->enbloc) Log("manual reload: bolt let go, it %s", s->mag == MAG_IN ? "closes" : "stays open");
        else if (g_spec->push) { if (!s->drawn) s->pull = 0; else if (s->needRack) Log("manual reload: bolt let go, %.0f%% back", 100 * s->pull / g_spec->slideTravel); }
        else if (Forward() && !(g_drawn && s->needRack)) g_slidePull = 0;   // short of its stop: it goes forward again
        else if (s->needRack) {
            Log("manual reload: slide let go (hand)");
            Chamber();
        }
    }
}

// ---- the engine's reload starts -------------------------------------------------------------------------------------
// By the weapon alone, not g_active: the game reloads an empty gun by itself on the very frame it is back from a grenade, before
// Reload_Frame has seen it back.
int __cdecl Reload_Blocks(const BYTE *ps)
{
    return g_hands && ByHand(SpecOf(MEM(int, ps + PS_OFS_weapon)));
}

static const DWORD g_startReload = ADDR_PM_StartReload;
// PM_StartReload(EAX = playerState): in place of it at its two callers
static __declspec(naked) void hk_StartReload(void)
{
    __asm {
        pushad
        push eax
        call Reload_Blocks
        add esp, 4
        test eax, eax
        popad
        jnz blocked
        jmp dword ptr [g_startReload]
    blocked:
        ret
    }
}

// The game works the bolt itself after a shot: not when the hand does. (What it had begun it finishes.)
int __cdecl Reload_BoltBlocks(const BYTE *ps)
{
    return Reload_Blocks(ps) && SpecOf(MEM(int, ps + PS_OFS_weapon))->bolt && MEM(int, ps + PS_OFS_weaponstate) != 4;
}

static const DWORD g_rechamber = ADDR_PM_Rechamber;
static __declspec(naked) void hk_Rechamber(void)   // ESI = playerState
{
    __asm {
        pushad
        push esi
        call Reload_BoltBlocks
        add esp, 4
        test eax, eax
        popad
        jnz blocked
        jmp dword ptr [g_rechamber]
    blocked:
        xor eax, eax
        ret
    }
}

int Reload_Install(void)
{
    static const struct { DWORD site; BYTE op; DWORD was, now; } at[3] = {
        { ADDR_PM_StartReload_jmp, 0xE9, ADDR_PM_StartReload, (DWORD)hk_StartReload }, { ADDR_PM_StartReload_call, 0xE8, ADDR_PM_StartReload, (DWORD)hk_StartReload },
        { ADDR_PM_Rechamber_call, 0xE8, ADDR_PM_Rechamber, (DWORD)hk_Rechamber } };
    int i;
    for (i = 0; i < 3; i++) {
        DWORD to = at[i].site + 5 + MEM(DWORD, at[i].site + 1);
        if (MEM(BYTE, at[i].site) == at[i].op && to == at[i].now) return 1;   // done (vid_restart)
        if (MEM(BYTE, at[i].site) != at[i].op || to != at[i].was) {
            Log("manual reload: unexpected code at %08x, off", at[i].site);
            rcfg.enabled = rcfg.bolt = 0;
            return 0;
        }
    }
    for (i = 0; i < 3; i++) {
        DWORD old;
        VirtualProtect((void *)at[i].site, 5, PAGE_EXECUTE_READWRITE, &old);
        MEM(DWORD, at[i].site + 1) = at[i].now - (at[i].site + 5);
        VirtualProtect((void *)at[i].site, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), (void *)at[i].site, 5);
    }
    Log("manual reload: the game's reload start is hooked");
    return 1;
}

// ---- the picture ----------------------------------------------------------------------------------------------------
static float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// r[j] = axis j of the bone. The convention of arms.c's QuatToRot (the game's ConvertQuatToMat).
static void QuatToAxes(const animMat_t *m, float r[3][3])
{
    float tw = m->tw, x = m->q[0], y = m->q[1], z = m->q[2], w = m->q[3];
    float xx = x * x * tw, yy = y * y * tw, zz = z * z * tw, xy = x * y * tw, xz = x * z * tw, yz = y * z * tw;
    float xw = x * w * tw, yw = y * w * tw, zw = z * w * tw;
    r[0][0] = 1 - (yy + zz); r[0][1] = xy + zw; r[0][2] = xz - yw;
    r[1][0] = xy - zw; r[1][1] = 1 - (xx + zz); r[1][2] = yz + xw;
    r[2][0] = xz + yw; r[2][1] = yz - xw; r[2][2] = 1 - (xx + yy);
}

static void AxesToQuat(const float r[3][3], animMat_t *m)
{
    float t = r[0][0] + r[1][1] + r[2][2], s, *q = m->q;
    if (t > 0) {
        s = 0.5f / sqrtf(t + 1.0f);
        q[3] = 0.25f / s;
        q[0] = (r[1][2] - r[2][1]) * s; q[1] = (r[2][0] - r[0][2]) * s; q[2] = (r[0][1] - r[1][0]) * s;
    } else {
        int i = r[1][1] > r[0][0] ? 1 : 0, j, k;
        if (r[2][2] > r[i][i]) i = 2;
        j = (i + 1) % 3; k = (i + 2) % 3;
        s = 2.0f * sqrtf(1.0f + r[i][i] - r[j][j] - r[k][k]);
        if (s < 1e-4f) s = 1e-4f;
        q[i] = 0.25f * s;
        q[j] = (r[i][j] + r[j][i]) / s;
        q[k] = (r[i][k] + r[k][i]) / s;
        q[3] = (r[j][k] - r[k][j]) / s;
    }
    s = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
    m->tw = s > 1e-6f ? 2.0f / s : 2.0f;
}

// v in the frame r to the outside: r[0] v0 + r[1] v1 + r[2] v2
static void Out(const float r[3][3], const float v[3], float o[3])
{
    int i;
    for (i = 0; i < 3; i++) o[i] = r[0][i] * v[0] + r[1][i] * v[1] + r[2][i] * v[2];
}

static animMat_t *FindBone(BYTE *dobj, animMat_t *mats, const char *name)
{
    int models = MEM(BYTE, dobj + DOBJ_OFS_numModels), m, base = 0, b;
    BYTE *mt = MEM(BYTE *, ADDR_scrMemTreeBuf);
    if (models < 1 || models > 4 || !mt) return NULL;
    for (m = 0; m < models; m++) {
        BYTE *model = MEM(BYTE *, dobj + DOBJ_OFS_models + m * 4), *parts = model ? MEM(BYTE *, model) : NULL;
        WORD *names;
        int n;
        if (!parts) return NULL;
        n = MEM(short, parts);
        names = MEM(WORD *, MEM(BYTE *, parts + 4));
        if (n <= 0 || base + n > 128 || !names) return NULL;
        for (b = 0; b < n; b++)
            if (names[b] && !strcmp((const char *)(mt + names[b] * 8 + 4), name)) return &mats[base + b];
        base += n;
    }
    return NULL;
}

int Reload_Racking(void) { return g_active && g_w[g_index].needRack; }

int Reload_GripWrist(BYTE *dobj, float at[3])
{
    __try {
        BYTE *skel = MEM(BYTE *, dobj + DOBJ_OFS_skel);
        const animMat_t *b = skel ? FindBone(dobj, (animMat_t *)(skel + SKEL_OFS_mats), "j_wrist_ri") : NULL;
        if (!b) return 0;
        memcpy(at, b->t, sizeof(b->t));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
    return 1;
}

int Reload_GripBase(BYTE *dobj, float at[3])
{
    static const char *pistols[] = { "tt30", "luger", "colt", "webley" };
    BYTE *ps = VR_PlayerClient(), *skel;
    const animMat_t *b;
    int i, w, ok = 0;
    if (!ps || !dobj) return 0;
    __try {
        w = MEM(int, ps + PS_OFS_weapon);
        const BYTE *d = Def(w);
        const char *n = d ? MEM(const char *, d) : NULL;
        for (i = 0; n && i < 4; i++) if (!_stricmp(n, pistols[i])) ok = 1;
        if (!ok || !(skel = MEM(BYTE *, dobj + DOBJ_OFS_skel))) return 0;
        // the little finger is round its end, whatever the pistol
        if (!(b = FindBone(dobj, (animMat_t *)(skel + SKEL_OFS_mats), "j_pinky_ri_1"))) return 0;
        at[0] = b->t[0] - 0.9f; at[1] = b->t[1] + 0.4f; at[2] = b->t[2] + 0.4f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
    return 1;
}

static void Turn(float r[3][3], const float axis[3], float angle)   // the axes r turned round a unit axis
{
    float c = cosf(angle), s = sinf(angle);
    int j, k;
    for (j = 0; j < 3; j++) {
        float d = Dot3(axis, r[j]), x[3];
        x[0] = axis[1] * r[j][2] - axis[2] * r[j][1];
        x[1] = axis[2] * r[j][0] - axis[0] * r[j][2];
        x[2] = axis[0] * r[j][1] - axis[1] * r[j][0];
        for (k = 0; k < 3; k++) r[j][k] = c * r[j][k] + s * x[k] + (1.0f - c) * d * axis[k];
    }
}

// The loose magazine: falls, bounces a little, lies down on its side and stays until the next one is taken (30 s at most).
static float g_eyeZ;
static void FallMove(loose_t *l, float scale, float dt)
{
    const float half = l->half;
    float end[3], n[3] = { 0, 0, 0 }, f, vn;
    int i;
    if (l->rest) {
        // turned flat, and still something under it?
        float a[3], x[3], s, c;
        for (i = 0; i < 3; i++) a[i] = Dot3(l->rot[l->thin], l->n) < 0 ? -l->rot[l->thin][i] : l->rot[l->thin][i];
        x[0] = a[1] * l->n[2] - a[2] * l->n[1];
        x[1] = a[2] * l->n[0] - a[0] * l->n[2];
        x[2] = a[0] * l->n[1] - a[1] * l->n[0];
        s = sqrtf(Dot3(x, x));
        c = Dot3(a, l->n);
        if (s > 0.001f) {
            for (i = 0; i < 3; i++) x[i] /= s;
            Turn(l->rot, x, atan2f(s, c) * (1.0f - expf(-dt / 0.05f)));
        }
        memcpy(end, l->pos, sizeof(end));
        end[2] -= 1.0f;
        if (VR_TraceItem(l->pos, end, half, n) < 1.0f) return;
        l->rest = 0;
        l->vel[0] = l->vel[1] = l->vel[2] = 0;
    }
    l->vel[2] -= 9.81f * scale * dt;
    for (i = 0; i < 3; i++) end[i] = l->pos[i] + l->vel[i] * dt;
    f = VR_TraceItem(l->pos, end, half, n);
    if (f >= 1.0f || Dot3(n, n) < 0.5f) {   // clear (or it started inside something: let through)
        memcpy(l->pos, end, sizeof(end));
        memcpy(n, l->rot[l->thin], sizeof(n));
        Turn(l->rot, n, 2.5f * dt);
        return;
    }
    for (i = 0; i < 3; i++) l->pos[i] += (end[i] - l->pos[i]) * f + n[i] * 0.03f;
    if (n[2] > 0.5f && !l->down) l->down = 1;
    vn = Dot3(l->vel, n);
    if (n[2] > 0.7f && -vn < 1.2f * scale) {
        l->rest = 1;
        memcpy(l->n, n, sizeof(n));
        if (l == &g_fall) Log("manual reload: magazine on the ground after %lu ms, %.2f m under the eyes", l->last - l->since, (g_eyeZ - l->pos[2]) / scale);
        return;
    }
    for (i = 0; i < 3; i++) l->vel[i] = (l->vel[i] - n[i] * vn) * 0.6f - n[i] * vn * 0.3f;
}

// A loose thing's place this frame, in the model's space. centre: its middle from its bone. 0 = not to be seen.
static int Loose(const reload_in_t *in, loose_t *l, const float centre[3], animMat_t *b)
{
    DWORD now = GetTickCount();
    float d[3], c[3], ax[3][3], dt;
    int i, j;
    if (now - l->since > 30000) { l->on = 0; return 0; }
    dt = (now - l->last) / 1000.0f;
    if (dt > 0.05f) dt = 0.05f;
    l->last = now;
    g_eyeZ = in->eye[2];
    if (dt > 0) FallMove(l, in->worldScale, dt);
    // the view weapon is drawn over the world: hidden here when a wall is before it
    if (VR_TraceItem(in->eye, l->pos, 0.0f, d) < 0.98f) return 0;
    for (i = 0; i < 3; i++) d[i] = l->pos[i] - in->org[i];
    for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) ax[j][i] = Dot3(l->rot[j], in->ax[i]);
    Out((const float (*)[3])ax, centre, c);
    for (i = 0; i < 3; i++) b->t[i] = Dot3(d, in->ax[i]) - c[i];
    AxesToQuat((const float (*)[3])ax, b);
    return 1;
}

// The same for the magazine.
static int Fall(const reload_in_t *in, const animMat_t *seated, const float seatR[3][3], const float axis[3], animMat_t *clip)
{
    DWORD now = GetTickCount();
    float d[3], c[3];
    int i, j;
    if (g_fall.from) {
        if (g_fall.from == 2 && g_carry.at) {
            memcpy(g_fall.pos, g_carry.pos, sizeof(g_fall.pos));
            memcpy(g_fall.rot, g_carry.rot, sizeof(g_fall.rot));
            memcpy(g_fall.vel, g_carry.vel, sizeof(g_fall.vel));
        } else {
            Out(seatR, g_spec->magCentre, c);
            for (i = 0; i < 3; i++) c[i] += seated->t[i];
            Out(in->ax, c, d);
            for (i = 0; i < 3; i++) g_fall.pos[i] = in->org[i] + d[i];
            for (j = 0; j < 3; j++) Out(in->ax, seatR[j], g_fall.rot[j]);
            Out(in->ax, axis, d);
            for (i = 0; i < 3; i++) g_fall.vel[i] = -d[i] * 1.0f * in->worldScale;   // pushed out along the well
            if (g_spec->top) for (i = 0; i < 3; i++) g_fall.vel[i] = (-d[i] * 1.6f - in->ax[1][i] * 0.9f) * in->worldScale;   // off the top, to the right
            if (g_spec->enbloc) for (i = 0; i < 3; i++) g_fall.vel[i] = (-d[i] * 2.3f - in->ax[1][i] * 0.5f) * in->worldScale;   // thrown up, to the right
        }
        g_fall.since = g_fall.last = now;
        g_fall.from = 0;
        g_fall.thin = g_spec->thin;
        g_fall.half = g_spec->half > 0 ? g_spec->half : 0.28f;
    }
    return Loose(in, &g_fall, g_spec->magCentre, clip);
}

// The magazine in the hand, in the world, and how fast it goes (for the moment it is let go).
static void Carry(const reload_in_t *in, const float centre[3], const float r[3][3])
{
    DWORD now = GetTickCount();
    float w[3], dt = (now - g_carry.at) / 1000.0f;
    int i, j;
    if (g_carry.at && now == g_carry.at) return;
    Out(in->ax, centre, w);
    for (i = 0; i < 3; i++) w[i] += in->org[i];
    for (i = 0; i < 3; i++) {
        float v = g_carry.at && dt < 0.2f ? (w[i] - g_carry.pos[i]) / dt : 0, top = 4.0f * in->worldScale;
        v = v > top ? top : v < -top ? -top : v;
        g_carry.vel[i] += (v - g_carry.vel[i]) * (g_carry.at ? 0.4f : 1.0f);
        g_carry.pos[i] = w[i];
    }
    for (j = 0; j < 3; j++) Out(in->ax, r[j], g_carry.rot[j]);
    g_carry.at = now;
}

// The wrist on a part of the gun: h = its place, x and z in the part's frame (spec_t); r, t = the part. The numbers are the
// model's left hand's; its right one (g_byDom) is that hand mirrored across the part. In the skeleton its wrist's axes are then the
// mirrored ones turned round (its fingers go along -x), so that the same finger angles serve both.
static void HandOn(const float hLeft[3][3], const float r[3][3], const float t[3], float wr[3][3], float wt[3])
{
    float x[3], y[3], z[3], l, d, h[3][3];
    int i;
    memcpy(h, hLeft, sizeof(h));
    if (g_byDom) for (i = 0; i < 3; i++) h[i][1] = -h[i][1];
    l = sqrtf(Dot3(h[1], h[1]));
    for (i = 0; i < 3; i++) x[i] = h[1][i] / l;
    d = Dot3(h[2], x);
    for (i = 0; i < 3; i++) z[i] = h[2][i] - x[i] * d;
    l = sqrtf(Dot3(z, z));
    for (i = 0; i < 3; i++) z[i] /= l;
    y[0] = z[1] * x[2] - z[2] * x[1]; y[1] = z[2] * x[0] - z[0] * x[2]; y[2] = z[0] * x[1] - z[1] * x[0];
    if (g_byDom) for (i = 0; i < 3; i++) { x[i] = -x[i]; z[i] = -z[i]; }
    Out(r, x, wr[0]); Out(r, y, wr[1]); Out(r, z, wr[2]);
    Out(r, h[0], wt);
    for (i = 0; i < 3; i++) wt[i] += t[i];
}

// r turned from a (k = 0) to b (k = 1), by way of the axes between them
static void Mix(const float a[3][3], const float b[3][3], float k, float r[3][3])
{
    float m[3][3], l, d;
    int i, j;
    for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) m[j][i] = a[j][i] + (b[j][i] - a[j][i]) * k;
    if ((l = sqrtf(Dot3(m[0], m[0]))) < 0.05f) { memcpy(r, b, sizeof(m)); return; }
    for (i = 0; i < 3; i++) m[0][i] /= l;
    d = Dot3(m[2], m[0]);
    for (i = 0; i < 3; i++) m[2][i] -= m[0][i] * d;
    if ((l = sqrtf(Dot3(m[2], m[2]))) < 0.05f) { memcpy(r, b, sizeof(m)); return; }
    for (i = 0; i < 3; i++) m[2][i] /= l;
    m[1][0] = m[2][1] * m[0][2] - m[2][2] * m[0][1]; m[1][1] = m[2][2] * m[0][0] - m[2][0] * m[0][2]; m[1][2] = m[2][0] * m[0][1] - m[2][1] * m[0][0];
    memcpy(r, m, sizeof(m));
}

// The slide back: 0 = closed, 1 = as the last shot leaves it, and pull (units) further by the hand. Placed from the gun, whatever
// the animation does with it. gr, gt: the frame of spec_t.slideGrip and slideHand. apply 0 = only these.
static void Bolt(BYTE *dobj, animMat_t *mats, animMat_t *b, float back, float pull, int apply, float gr[3][3], float gt[3])
{
    static const float knee[3] = { 0.021f, -1.394f, 0.144f };   // j_bolt2 from j_bolt
    const animMat_t *gun = FindBone(dobj, mats, "j_gun");
    animMat_t *b2;
    float g[3][3], r[3][3], left[3], d[3], more = pull / 0.3f;
    int i;
    if (!gun) { QuatToAxes(b, gr); memcpy(gt, b->t, sizeof(d)); return; }
    QuatToAxes(gun, g);
    Out((const float (*)[3])g, g_spec->boltAt, d);
    for (i = 0; i < 3; i++) d[i] += gun->t[i];
    if (!g_spec->toggle) {
        QuatToAxes(b, gr);
        for (i = 0; i < 3; i++) gt[i] = d[i] - gr[0][i] * (g_spec->slideTravel * back + pull);
        if (apply) memcpy(b->t, gt, sizeof(d));
        return;
    }
    // the angles of viewmodel_luger_lastfire (held back) and _reload_empty (pulled)
    memcpy(left, g[1], sizeof(left));
    for (i = 0; i < 3; i++) { r[0][i] = g[1][i]; r[1][i] = -g[0][i]; r[2][i] = g[2][i]; }
    Turn(r, left, -(64.0f * back + 16.6f * more) * 0.0174533f);
    memcpy(gr, g, sizeof(g));
    Out((const float (*)[3])r, knee, gt);
    for (i = 0; i < 3; i++) gt[i] += d[i];
    if (!apply || !(b2 = FindBone(dobj, mats, "j_bolt2"))) return;
    memcpy(b->t, d, sizeof(d));
    AxesToQuat((const float (*)[3])r, b);
    Turn(r, left, (106.7f * back + 12.3f * more) * 0.0174533f);
    memcpy(b2->t, gt, sizeof(d));
    AxesToQuat((const float (*)[3])r, b2);
}

#include "revolver.h"
static int RevBusy(void) { return g_rev.open || g_rev.hold != LOADER_NONE; }
static int RevOpen(void) { return g_rev.open; }

// How far p is from a part of the line through c along the unit axis d: from lo to hi on it.
static float FromLine(const float p[3], const float c[3], const float d[3], float lo, float hi)
{
    float v[3], k;
    int i;
    for (i = 0; i < 3; i++) v[i] = p[i] - c[i];
    k = Dot3(v, d);
    k = k < lo ? lo : k > hi ? hi : k;
    for (i = 0; i < 3; i++) v[i] -= d[i] * k;
    return sqrtf(Dot3(v, v));
}

#include "garand.h"
#include "bolt.h"
#include "tube.h"
int Reload_BoltNear(void) { return g_active && g_byDom && g_spec->bolt && g_blt.reach; }

static void Pose(BYTE *dobj, reload_in_t *in)
{
    BYTE *skel = MEM(BYTE *, dobj + DOBJ_OFS_skel);
    animMat_t *mats, *clipB, *slideB;
    float seatR[3][3], slideR[3][3], slideT[3], cm = in->worldScale / 100.0f, c[3], seat[3], axis[3];
    float ctrl[3], wrist[3], magR[3][3], handR[3][3], magT[3], palm[3];   // the free hand: its wrist, a magazine held in it, its middle
    static const float zero[3];
    int i, j, clip, reserve, haveOff = in->offValid;
    wstate_t *s = &g_w[g_index];
    if (!skel || !Rounds(&clip, &reserve)) return;
    mats = (animMat_t *)(skel + SKEL_OFS_mats);
    clipB = FindBone(dobj, mats, g_spec->bolt ? Form()->clip : "j_clip");
    slideB = FindBone(dobj, mats, g_spec->tube ? "j_gun" : "j_bolt");
    if (!clipB || !slideB) return;   // another weapon's model for a moment (a switch)
    if (g_spec->tube && !TubeSeat(dobj, mats, clipB)) return;
    if (g_spec->enbloc && !(g_spec->bolt ? BoltSeat(dobj, mats, clipB) : GarSeat(dobj, mats, clipB))) return;
    QuatToAxes(clipB, seatR);
    if (g_spec->push && !s->needRack) s->pull = 0;
    Bolt(dobj, mats, slideB, g_spec->enbloc || Forward() ? 0.0f : 1.0f, s->pull, 0, slideR, slideT);
    Out(seatR, g_spec->magCentre, c);
    Out(seatR, g_spec->magAxis, axis);
    for (i = 0; i < 3; i++) seat[i] = clipB->t[i] + c[i];   // the seated magazine's middle (model space)

    if (haveOff) {
        float w[3], offR[3][3], gunR[3][3], rel[3];
        for (i = 0; i < 3; i++)
            w[i] = in->offPos[i] - in->org[i] + (in->offAxis[0][i] * in->offHand[0] + in->offAxis[1][i] * (g_byDom ? -in->offHand[1] : in->offHand[1]) + in->offAxis[2][i] * in->offHand[2]) * cm;
        for (i = 0; i < 3; i++) wrist[i] = Dot3(w, in->ax[i]);
        for (i = 0; i < 3; i++) w[i] = in->offReal[i] - in->org[i];
        for (i = 0; i < 3; i++) ctrl[i] = Dot3(w, in->ax[i]);
        for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) {
            offR[j][i] = Dot3(in->offAxis[j], in->ax[i]);
            gunR[j][i] = Dot3(in->gunAxis[j], in->ax[i]);
        }
        if (g_spec->side) {   // seated, the free controller is rolled: its up (the thumb) to the gun
            float s, x[3], left[3];
            for (i = 0; i < 3; i++) x[i] = gunR[0][(i + 1) % 3] * gunR[1][(i + 2) % 3] - gunR[0][(i + 2) % 3] * gunR[1][(i + 1) % 3];
            s = Dot3(x, gunR[2]) < 0 ? -1.0f : 1.0f;   // a gun drawn mirrored
            memcpy(left, gunR[1], sizeof(left));
            for (i = 0; i < 3; i++) { gunR[1][i] = s * gunR[2][i]; gunR[2][i] = -s * left[i]; }
        }
        // a magazine in the hand is turned with the free controller as the seated one is with the gun's (offR * gunR^T *
        // seatR), and the hand is closed round it: that gives the hand's own turn, then the magazine's place in the palm
        for (j = 0; j < 3; j++) {
            float v[3];
            for (i = 0; i < 3; i++) v[i] = Dot3(gunR[i], seatR[j]);
            Out((const float (*)[3])offR, v, magR[j]);
        }
        if (g_spec->enbloc || g_spec->tube) {   // the other way round: the hand as its controller has it (arms.c, FreeHand), the clip in it
            static const float one[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
            float h[3][3], hl[3][3], unused[3];
            for (i = 0; i < 3; i++) { h[0][i] = g_byDom ? -offR[0][i] : offR[0][i]; h[1][i] = g_byDom ? -offR[2][i] : offR[2][i]; }
            for (i = 0; i < 3; i++) h[2][i] = h[0][(i + 1) % 3] * h[1][(i + 2) % 3] - h[0][(i + 2) % 3] * h[1][(i + 1) % 3];
            HandOn(g_spec->magHand, one, zero, hl, unused);
            for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) magR[j][i] = h[0][i] * hl[0][j] + h[1][i] * hl[1][j] + h[2][i] * hl[2][j];
        }
        HandOn(g_spec->magHand, (const float (*)[3])magR, zero, handR, rel);
        for (i = 0; i < 3; i++) magT[i] = wrist[i] - rel[i];
        Out((const float (*)[3])handR, g_palm, palm);
        for (i = 0; i < 3; i++) palm[i] += wrist[i];
    }

    if (g_spec->enbloc) {
        if (haveOff) {
            // the palm as it is drawn when the hand is free (arms.c, FreeHand)
            float f[3], u[3], l[3];
            for (i = 0; i < 3; i++) { f[i] = Dot3(in->offAxis[0], in->ax[i]); u[i] = Dot3(in->offAxis[2], in->ax[i]); }
            for (i = 0; i < 3; i++) l[i] = f[(i + 1) % 3] * u[(i + 2) % 3] - f[(i + 2) % 3] * u[(i + 1) % 3];
            for (i = 0; i < 3; i++) palm[i] = wrist[i] + f[i] * g_palm[0] + u[i] * g_palm[1] + l[i] * (g_byDom ? -g_palm[2] : g_palm[2]);
        }
        if (g_spec->bolt) BoltWork(dobj, mats, in, haveOff ? palm : NULL, &clip, &reserve);
        else GarBolt(dobj, mats, in, haveOff ? palm : NULL, &clip, &reserve);
    }

    g_magReach = 0;
    if (g_spec->smg >= 2 && s->mag == MAG_IN && haveOff) {
        // the hand on the magazine or, as the animation has it, on the handguard: whichever the palm is nearer to
        const animMat_t *wr = FindBone(dobj, mats, "j_wrist_le"), *gun = FindBone(dobj, mats, "j_gun");
        float r[3][3], t[3], p[3], a = 0, b = 1e9f;
        HandOn(g_spec->magHand, (const float (*)[3])seatR, clipB->t, r, t);
        if (Controls_MagHold()) {
            in->hand.fingers = g_spec->top ? HAND_TOP : g_spec->rifle ? HAND_UNDER : HAND_FIST;
            in->hand.placed = 1;
            memcpy(in->hand.r, r, sizeof(r));
            memcpy(in->hand.t, t, sizeof(t));
        }
        if (g_spec->smg == 3) {
            // the palm as it is drawn then (arms.c, FreeHand): that of a hand already round the magazine is turned upwards, and
            // took the handguard's side. Against all of the magazine below the gun, and the handguard along the barrel.
            float f[3], u[3], real[3];
            for (i = 0; i < 3; i++) { f[i] = Dot3(in->offAxis[0], in->ax[i]); u[i] = Dot3(in->offAxis[2], in->ax[i]); }
            for (i = 0; i < 3; i++) p[i] = f[(i + 1) % 3] * u[(i + 2) % 3] - f[(i + 2) % 3] * u[(i + 1) % 3];
            for (i = 0; i < 3; i++) real[i] = wrist[i] + f[i] * g_palm[0] + u[i] * g_palm[1] + p[i] * g_palm[2];
            a = FromLine(real, seat, axis, -0.5f * g_spec->magLen, 0.5f * g_spec->magLen - g_spec->well);
            if (wr && gun) {
                QuatToAxes(wr, r);
                Out((const float (*)[3])r, g_palm, p);
                for (i = 0; i < 3; i++) p[i] += wr->t[i];
                QuatToAxes(gun, r);
                b = FromLine(real, p, r[0], 0, 10.0f);
            }
            g_magReach = a < b && a < 14.0f * cm;
        } else if (wr) {
            float d[3];
            Out((const float (*)[3])r, g_palm, p);
            for (i = 0; i < 3; i++) d[i] = p[i] + t[i] - palm[i];
            a = sqrtf(Dot3(d, d));
            QuatToAxes(wr, r);
            Out((const float (*)[3])r, g_palm, p);
            for (i = 0; i < 3; i++) d[i] = p[i] + wr->t[i] - palm[i];
            b = sqrtf(Dot3(d, d));
            g_magReach = a < b && a < 12.0f * cm;
        }
        if (g_gripWas != g_reachGrip) {
            g_reachGrip = g_gripWas;
            if (g_gripWas) Log("manual reload: grip, the palm %.0f cm from the magazine, %.0f from the handguard: %s", a / cm, b / cm,
                               Controls_MagHold() ? "magazine" : Controls_TwoHanded() ? "handguard" : "neither");
        }
    }

    if (rcfg.simulate && haveOff) {
        // Simulate: where the well and the slide are from the gun hand, the palm and the magazine from the free controller (metres)
        float w[3], e[3], sl[3], m[3];
        const float *from = g_byDom ? in->offReal : in->offPos;   // (GripShift, cod2_vr.c)
        Out((const float (*)[3])slideR, g_spec->slideGrip, sl);
        for (i = 0; i < 3; i++) sl[i] = g_spec->bolt ? g_blt.shut[i] : sl[i] + slideT[i] + slideR[0][i] * s->pull;   // (from its place forward)
        Out((const float (*)[3])magR, g_spec->magCentre, m);
        for (i = 0; i < 3; i++) m[i] += magT[i];
#define FROM(p, base, axes, out) do { Out(in->ax, p, w); for (i = 0; i < 3; i++) e[i] = w[i] + in->org[i] - base[i]; \
        for (i = 0; i < 3; i++) out[i] = Dot3(e, axes[i]) / in->worldScale; } while (0)
        FROM(seat, in->gunPos, in->gunAxis, g_simWell);
        FROM(sl, in->gunPos, in->gunAxis, g_simSlide);
        FROM(palm, from, in->offAxis, g_simPalm);
        FROM(m, from, in->offAxis, g_simMag);
#undef FROM
        Out(in->ax, axis, w);
        for (i = 0; i < 3; i++) g_simAxis[i] = Dot3(w, in->gunAxis[i]);
        g_simWellOk = 1;
    }

    if (s->mag == MAG_HELD && haveOff && g_spec->tube)
        TubeHeld(in, clipB, (const float (*)[3])seatR, seat, axis, palm, magR, magT, cm, reserve);
    else if (s->mag == MAG_HELD && haveOff) {
        float pos[3], d[3], along, side = 0, up;
        Out((const float (*)[3])magR, g_spec->magCentre, c);
        for (i = 0; i < 3; i++) pos[i] = magT[i] + c[i];
        if (s->kept) {
            float dt = (GetTickCount() - g_out.last) / 1000.0f, want;
            if (g_out.start) {   // a gun aimed with both hands turns as the other one takes the magazine: not yet the hand's pull
                if (!g_out.since) g_out.since = GetTickCount();
                for (i = 0; i < 3; i++) g_out.off[i] = seat[i] - pos[i];
                if (!g_spec->smg || GetTickCount() - g_out.since > 150) g_out.start = 0;
                dt = 0;
            }
            g_out.last = GetTickCount();
            if (g_out.clear) for (i = 0; i < 3; i++) g_out.off[i] *= expf(-dt / 0.12f);
            for (i = 0; i < 3; i++) { pos[i] += g_out.off[i]; d[i] = pos[i] - seat[i]; }
            along = Dot3(d, axis);
            for (i = 0; i < 3; i++) { float v = d[i] - axis[i] * along; side += v * v; }
            side = sqrtf(side);
            if (!g_out.clear) {
                float in1 = along < 0 ? along : 0;
                if (along < -0.95f * Well() || side > 8.0f * cm) {   // out: from here on into the hand
                    g_out.clear = 1;
                    g_snd.want |= MAGS_OUT;
                    XR_Haptic(g_off, 0.3f, 20);
                }
                for (i = 0; i < 3; i++) {
                    float v = seat[i] + axis[i] * in1;
                    if (g_out.clear) g_out.off[i] += v - pos[i];
                    pos[i] = v;
                }
            }
            if (along < -1.4f * Well() || side > 1.5f * rcfg.insertCm * cm) g_out.gone = 1;
            want = g_out.clear ? 1.0f : 0.0f;
            g_out.turn += (want - g_out.turn) * (1.0f - expf(-dt / 0.10f));
            Mix((const float (*)[3])seatR, (const float (*)[3])magR, g_out.turn, magR);
            side = 0;
        }
        for (i = 0; i < 3; i++) d[i] = pos[i] - seat[i];
        along = Dot3(d, axis);
        for (i = 0; i < 3; i++) { float v = d[i] - axis[i] * along; side += v * v; }
        side = sqrtf(side);
        if (s->mag == MAG_HELD && g_spec->enbloc) side *= 0.8f;   // on top of the gun nothing is in the way
        up = g_spec->side ? Dot3(magR[1], seatR[1]) : Dot3(magR[2], seatR[2]);
        if (g_spec->bolt && Form()->single) BoltSingle(seat, axis, along, side / cm, Dot3(magR[2], seatR[2]), (const float (*)[3])seatR, pos, magR, &clip, &reserve);
        else if ((!s->kept || g_out.gone) && side < rcfg.insertCm * cm && up > (g_spec->enbloc ? 0.3f : 0.6f) && along > -1.3f * Well() && along < (g_spec->bolt ? 0.1f : g_spec->enbloc ? 1.5f : 0.4f) * g_spec->magLen) {
            if (!g_near) {
                g_near = 1;
                XR_Haptic(g_off, 0.3f, 20);
            }
            if (!g_snd.touched && along > -Well()) { g_snd.touched = 1; g_snd.want |= MAGS_TOUCH; }
            if (g_spec->smg && along > 0) along = 0;
            if (!Straight() && along > -0.75f * g_spec->magLen) {
                s->mag = MAG_PUSH;
                memset(&g_push, 0, sizeof(g_push));
                g_push.at = g_push.last = GetTickCount();
                g_push.from = g_push.depth = g_push.shown = along < 0 ? along : 0;
                memcpy(g_push.start, ctrl, sizeof(ctrl));
                g_push.touch = Dot3(ctrl, axis);
                XR_Haptic(g_off, 0.4f, 25);
                Log("manual reload: magazine a quarter in, the palm under it");
            }
            // at the well: led along it, the hand with it
            if (!g_spec->enbloc) {
                for (i = 0; i < 3; i++) pos[i] = seat[i] + axis[i] * along;
                memcpy(magR, seatR, sizeof(magR));
            }
        } else { g_near = 0; if (side > 1.5f * rcfg.insertCm * cm || along < -1.6f * Well()) g_snd.touched = 0; }
        if (g_spec->enbloc && !(g_spec->bolt && Form()->single)) GarMouth(seat, axis, along, ctrl, (const float (*)[3])seatR, pos, magR);
        if (s->mag == MAG_HELD) {
            Out((const float (*)[3])magR, g_spec->magCentre, c);
            for (i = 0; i < 3; i++) clipB->t[i] = pos[i] - c[i];
            AxesToQuat((const float (*)[3])magR, clipB);
            Carry(in, pos, (const float (*)[3])magR);
            in->hand.fingers = g_spec->top ? HAND_TOP : g_spec->rifle ? HAND_UNDER : g_spec->smg == 1 ? HAND_ANIM : g_spec->bolt ? Form()->single ? HAND_ROUND : HAND_STRIP : g_spec->enbloc ? HAND_CLIP : HAND_FIST;
            in->hand.elbow = g_spec->enbloc ? g_gar.turn * (g_byDom ? ELBOW_DOM : 1.0f) : 0;
            in->hand.placed = 1;
            HandOn(g_spec->magHand, (const float (*)[3])magR, clipB->t, in->hand.r, in->hand.t);
            if (s->kept && g_out.clear) {
                float top[3];
                in->showRounds = 1;
                in->inGun = s->rounds + clip;
                in->onBelt = reserve > s->rounds ? reserve - s->rounds : 0;   // the magazine's wait in the reserve
                Out((const float (*)[3])magR, g_spec->magAxis, top);
                for (i = 0; i < 3; i++) top[i] = pos[i] + top[i] * 0.5f * g_spec->magLen;
                Out(in->ax, top, in->roundsAt);
                for (i = 0; i < 3; i++) in->roundsAt[i] += in->org[i];
                in->roundsAt[2] += 2.5f * cm;
            }
            if (g_spec->smg && g_near && along > -0.3f) Seat();   // all the way in with the hand that has it
        }
    } else if ((s->mag != MAG_IN && s->mag != MAG_PUSH) || (g_spec->bolt && s->mag == MAG_IN && g_fall.on)) {
        animMat_t seated = *clipB;
        if (!g_fall.on || !Fall(in, &seated, (const float (*)[3])seatR, axis, clipB))
            for (i = 0; i < 3; i++) clipB->t[i] -= seatR[2][i] * 5000.0f;   // no magazine: out of sight
    }

    if (g_fall.on && g_fall.down == 1) { g_fall.down = 2; g_snd.want |= MAGS_GROUND; }
    if (s->mag == MAG_IN && g_back.on) {   // let go: under the well, then up into it
        float t, k, from[3], r[3][3];
        if (!g_back.at) {
            g_back.at = GetTickCount();
            for (i = 0; i < 3; i++) from[i] = g_carry.pos[i] - in->org[i];
            for (i = 0; i < 3; i++) g_back.pos[i] = Dot3(from, in->ax[i]);
            for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) g_back.rot[j][i] = Dot3(g_carry.rot[j], in->ax[i]);
        }
        t = (GetTickCount() - g_back.at) / 300.0f;
        if (t >= 1) { g_back.on = 0; if (g_snd.home && !g_back.direct) g_snd.want |= MAGS_IN; g_snd.home = 0; }
        else {
            k = t * t * (3 - 2 * t);
            if (!g_back.direct) k *= 2;
            for (i = 0; i < 3; i++) {
                float below = seat[i] - axis[i] * g_spec->magLen;
                c[i] = g_back.direct ? g_back.pos[i] + (seat[i] - g_back.pos[i]) * k
                     : k < 1 ? g_back.pos[i] + (below - g_back.pos[i]) * k : below + (seat[i] - below) * (k - 1);
            }
            Mix((const float (*)[3])g_back.rot, (const float (*)[3])seatR, k > 1 ? 1 : k, r);
            Out((const float (*)[3])r, g_spec->magCentre, from);
            for (i = 0; i < 3; i++) clipB->t[i] = c[i] - from[i];
            AxesToQuat((const float (*)[3])r, clipB);
        }
    }

    if (s->mag == MAG_PUSH) {
        float t = (GetTickCount() - g_push.at) / 1000.0f, k = t / PIVOT_SECS, h[3][3], gap = 0;
        float dt = (GetTickCount() - g_push.last) / 1000.0f;
        g_push.last = GetTickCount();
        if (haveOff) {
            // the controller from where it was as the palm came under: along the well and across it
            float d[3], up, side = 0, reach, a = Dot3(ctrl, axis);
            for (i = 0; i < 3; i++) d[i] = ctrl[i] - g_push.start[i];
            up = Dot3(d, axis);
            for (i = 0; i < 3; i++) { float v = d[i] - axis[i] * up; side += v * v; }
            side = sqrtf(side);
            reach = (g_push.away ? 8.0f : 12.0f) * cm;
            if ((side > reach || up < -reach) != g_push.away) {
                g_push.away = !g_push.away;
                Log("manual reload: the palm %s the magazine, %.0f%% in", g_push.away ? "leaves" : "is back under", 100 + 100 * g_push.depth / Well());
            }
            if (g_push.away) g_push.touch = a + PUSH_SLACK * cm;
            else {
                if (a > g_push.touch) {
                    g_push.depth += (a - g_push.touch) * (g_spec->enbloc ? 1.0f : -g_push.from / (rcfg.pushCm * cm));   // (from above nothing is in the way)
                    if (g_push.depth > 0) g_push.depth = 0;
                    g_push.touch = a;
                } else if (a < g_push.touch - PUSH_SLACK * cm) g_push.touch = a + PUSH_SLACK * cm;
                gap = g_push.touch - a;
            }
        }
        if (k >= 1) g_push.shown += (g_push.depth - g_push.shown) * (1.0f - expf(-dt / 0.03f));
        if (g_spec->bolt) BoltSlides();
        else if (g_spec->enbloc) GarSlides();
        for (i = 0; i < 3; i++) clipB->t[i] += axis[i] * g_push.shown;
        if (haveOff && !g_push.away) {
            // the hand opens and turns from the magazine's side to under it, a little away from it on the way
            k = k > 1 ? 1 : k; k = k * k * (3 - 2 * k);
            for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) h[j][i] = g_spec->magHand[j][i] + (g_spec->palmHand[j][i] - g_spec->magHand[j][i]) * k;
            for (i = 0; i < 3; i++) h[0][i] -= g_spec->magAxis[i] * ((g_spec->enbloc ? 0 : sinf(k * 3.14159f)) + gap * k);
            in->hand.fingers = g_spec->bolt ? HAND_STRIP_IN : g_spec->enbloc ? HAND_THUMB : HAND_OPEN;
            in->hand.elbow = g_spec->enbloc ? (g_byDom ? ELBOW_DOM : 1.0f) : 0;
            in->hand.placed = 1;
            HandOn((const float (*)[3])h, (const float (*)[3])seatR, clipB->t, in->hand.r, in->hand.t);
        }
        if (g_push.shown > (g_spec->bolt ? -BLT_CATCH : g_spec->enbloc ? -GAR_CATCH : -0.04f * g_spec->magLen)) Seat();
    }

    // the slide: held back on an empty chamber, drawn further by the hand that has it
    if (s->needRack && haveOff) {
        float g[3], d[3], back, dist;
        Out((const float (*)[3])slideR, g_spec->slideGrip, g);
        for (i = 0; i < 3; i++) d[i] = palm[i] - slideT[i] - g[i];
        dist = sqrtf(Dot3(d, d));
        back = s->pull - Dot3(d, slideR[0]);
        if (!g_slideHeld && g_gripWas && g_slidePress && dist < rcfg.slideCm * cm) {
            g_slideHeld = 1;
            g_drawn = s->drawn;
            g_slideStart = back - s->pull;
            XR_Haptic(g_off, 0.5f, 30);
        }
        if (g_slideHeld) {
            g_slidePull = back - g_slideStart;
            if (g_slidePull < 0) g_slidePull = 0;
            if (g_spec->push) ;   // heard at each end
            else if (g_slidePull > (Forward() ? 0.15f * g_spec->slideTravel : 0.1f)) { if (!g_snd.heard) g_snd.want |= MAGS_DRAW; g_snd.heard = 1; }
            else if (g_slidePull <= 0) g_snd.heard = 0;
            if (g_spec->push) {
                if (g_slidePull > g_spec->slideTravel) g_slidePull = g_spec->slideTravel;
                s->pull = g_slidePull;
                if (!s->drawn && s->pull > 0.9f * g_spec->slideTravel) {
                    s->drawn = 1;
                    g_snd.want |= MAGS_DRAW;
                    XR_Haptic(g_off, 0.7f, 35);
                    Log("manual reload: bolt at its stop, to be pushed forward");
                } else if (s->drawn && s->pull < 0.12f * g_spec->slideTravel) {
                    Log("manual reload: bolt pushed forward (hand)");
                    Chamber();
                    g_slideHeld = 1;   // that hand has it until it opens
                }
            } else if (Forward()) {
                if (g_spec->rifle) {   // it stays in the hand, at its stop
                    if (g_slidePull > g_spec->slideTravel) g_slidePull = g_spec->slideTravel;
                    if (!g_drawn && g_slidePull > 0.9f * g_spec->slideTravel) { g_drawn = 1; XR_Haptic(g_off, 0.7f, 35); Log("manual reload: bolt at its stop, in the hand"); }
                } else if (g_slidePull > 0.9f * g_spec->slideTravel) { Log("manual reload: bolt back (hand)"); Chamber(); clip = 1; }
            } else if (g_slidePull > 0.3f) g_slidePull = 0.3f;   // it is at its stop: a little give
        }
    }
    g_slidePress = 0;
    if (g_spec->bolt) BoltDone(in, dobj, mats, clipB, *Clip(VR_PlayerClient(), g_index));
    if (g_spec->enbloc) return;   // (GarBolt)
    if (g_spec->mouth.verts && (s->mag != MAG_IN || g_back.on)) {
        const animMat_t *gun = FindBone(dobj, mats, "j_gun");
        float gr[3][3], cr[3][3], d[3];
        magtop_t top;
        if (gun) {
            QuatToAxes(gun, gr);
            QuatToAxes(clipB, cr);
            for (i = 0; i < 3; i++) d[i] = clipB->t[i] - gun->t[i];
            for (i = 0; i < 3; i++) {
                for (j = 0; j < 3; j++) top.m[i][j] = Dot3(gr[i], cr[j]);
                top.m[i][3] = Dot3(gr[i], d);
            }
            top.mouth = &g_spec->mouth;
            top.axis = g_spec->magAxis;
            top.rounds = g_inMag;
            Proxy_SetMagTop(&top);
        }
    }
    if (g_spec->handle) {
        static DWORD last;
        DWORD now = GetTickCount();
        if (g_spec->push && s->needRack) g_handlePull = s->pull;
        else if (g_slideHeld) g_handlePull = g_slidePull;
        else g_handlePull *= expf(-(float)(now - last) / 50.0f);   // it is pushed forward again, whatever the bolt does
        last = now;
        Proxy_SetHandle(g_spec->handle, g_spec->boltAt, g_spec->slideTravel, g_handlePull,
                        s->needRack && !g_slideHeld && rcfg.blink ? rcfg.simulate == 6 ? 0.6f : 0.3f - 0.3f * cosf((now % 800) * 6.2831853f / 800) : 0);
    }
    if (g_spec->tube) TubeLever();
    else if (g_spec->push) Bolt(dobj, mats, slideB, 0, s->pull, 1, slideR, slideT);   // (its handle stays forward as it fires)
    else if (clip <= 0) Bolt(dobj, mats, slideB, Forward() ? 0.0f : 1.0f, g_slideHeld ? g_slidePull : 0, 1, slideR, slideT);
    if (g_slideHeld && haveOff) {
        in->hand.fingers = g_spec->smg || g_spec->tube ? HAND_BOLT : HAND_SLIDE;
        in->hand.placed = 1;
        HandOn(g_spec->slideHand, (const float (*)[3])slideR, slideT, in->hand.r, in->hand.t);
    }
}

int Reload_SimAims(void) { return rcfg.simulate == 13 && (rcfg.simFree & 16); }   // the simulated hand aims, as in the headset

int Reload_BoneAt(BYTE *dobj, const char *name, float ax[3][3], float t[3])
{
    __try {
        BYTE *skel = dobj ? MEM(BYTE *, dobj + DOBJ_OFS_skel) : NULL;
        const animMat_t *b = skel ? FindBone(dobj, (animMat_t *)(skel + SKEL_OFS_mats), name) : NULL;
        if (!b) return 0;
        QuatToAxes(b, ax);
        memcpy(t, b->t, 12);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void Reload_PoseWeapon(BYTE *dobj, reload_in_t *in)
{
    if (!g_active || !dobj) return;
    if (g_byDom && !DomReloads()) in->offValid = 0;   // that hand does nothing with this gun
    __try {
        if (g_spec->revolver) RevPose(dobj, in);
        else Pose(dobj, in);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int logged;
        if (!logged) { logged = 1; Log("manual reload: fault on the view weapon's skeleton"); }
    }
}

// Simulate: the whole skeleton in the log at the pictures' moments (raw = as the game built it, fin = as it is drawn), for
// tools/dev/skel.py.
void Reload_SimDump(BYTE *dobj, int fin, const reload_in_t *in)
{
    static int n[2], run;
    int models, m, base = 0, b, i, k;
    animMat_t *mats;
    BYTE *mt = MEM(BYTE *, ADDR_scrMemTreeBuf);
    if (run != g_simRun) { run = g_simRun; n[0] = n[1] = 0; }
    k = n[fin];
    if (!rcfg.simulate || !dobj || (!g_active && rcfg.simulate != 11) || k >= SIM_SHOTS || g_simT < g_simShots[k]) return;
    n[fin]++;
    __try {
        mats = (animMat_t *)(MEM(BYTE *, dobj + DOBJ_OFS_skel) + SKEL_OFS_mats);
        models = MEM(BYTE, dobj + DOBJ_OFS_numModels);
        for (m = 0; m < models; m++) {
            BYTE *parts = MEM(BYTE *, MEM(BYTE *, dobj + DOBJ_OFS_models + m * 4));
            WORD *names = MEM(WORD *, MEM(BYTE *, parts + 4));
            int c = MEM(short, parts);
            for (b = 0; b < c; b++) {
                const animMat_t *a = &mats[base + b];
                Log("skel %s%d %s %.5f %.5f %.5f %.5f %.4f %.4f %.4f", fin ? "fin" : "raw", g_simRun * 100 + k, (const char *)(mt + names[b] * 8 + 4),
                    a->q[0], a->q[1], a->q[2], a->q[3], a->t[0], a->t[1], a->t[2]);
            }
            base += c;
        }
        if (fin) {   // the controllers in the model's space, as bones
            for (m = 0; m < 2; m++) {
                const float (*ax)[3] = m ? in->offAxis : in->gunAxis, *p = m ? in->offPos : in->gunPos;
                float r[3][3], d[3];
                animMat_t a;
                for (b = 0; b < 3; b++) for (i = 0; i < 3; i++) r[b][i] = Dot3(ax[b], in->ax[i]);
                for (i = 0; i < 3; i++) d[i] = p[i] - in->org[i];
                AxesToQuat((const float (*)[3])r, &a);
                Log("skel fin%d %s %.5f %.5f %.5f %.5f %.4f %.4f %.4f", g_simRun * 100 + k, m ? "ctrl_off" : "ctrl_gun", a.q[0], a.q[1], a.q[2], a.q[3],
                    Dot3(d, in->ax[0]), Dot3(d, in->ax[1]), Dot3(d, in->ax[2]));
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("simulate: fault in the dump");
    }
}

// ---- Simulate: a whole reload with made-up hands, for tests without a headset ---------------------------------------
// [ManualReload] Scene0, Scene1, ...: several of them in one start of the game, each with its own weapon. WWMMFFL: SimWeapon,
// Simulate, SimFree, 1 = left-handed. The pictures of scene k are numbered from 100 k.
static int g_simNew;
#define SPECS ((int)(sizeof(g_specs) / sizeof(g_specs[0])))

static int SimIs(int w)
{
    const BYTE *d = Def(w);
    const char *n = d ? MEM(const char *, d) : NULL, *want = rcfg.simWeapon < SPECS ? g_specs[rcfg.simWeapon].name : NULL;
    return n && want && !_stricmp(n, want);
}

static int SimHas(void)
{
    BYTE *ps = VR_PlayerClient();
    if (!ps || !SimIs(MEM(int, ps + PS_OFS_weapon))) return 0;
    return rcfg.simulate == 11 || g_active || g_away;
}

static void SimNext(void)
{
    static int done;
    if (done) return;
    Log("simulate: %s", g_simRun + 1 < g_simScenes ? "scene done" : "done");
    if (g_simRun + 1 >= g_simScenes) { done = 1; Controls_Command("quit\n"); return; }
    g_simRun++;
    SimScene();
    // every gun whole again, in the gun hand
    memset(g_w, 0, sizeof(g_w));
    memset(g_bolts, 0, sizeof(g_bolts));
    RevReset();
    GarReset();
    BoltReset();
    g_index = 0; g_spec = NULL; g_active = 0; g_slideHeld = 0; g_slidePull = 0; g_near = 0; g_fall.on = 0; g_back.on = 0; g_magReach = g_takeHold = 0; g_simWellOk = 0;
    g_simT = -1;
    g_simNew = 1;
    Controls_SimHand(!g_simLeft);
}

void Reload_SimInput(vr_input_t *in, int dom)
{
    static DWORD start;
    static int round;
    static const vr_pose_t zero;
    vr_pose_t *g = &in->hand[dom], *o = &in->hand[1 - dom];
    float t;
    int off = 1 - dom, i;
    memset(in, 0, sizeof(*in));
    in->active = 1;
    in->handValid[0] = in->handValid[1] = 1;
    *g = zero; *o = zero;
    for (i = 0; i < 3; i++) g->axis[i][i] = o->axis[i][i] = 1;
    g->pos[0] = 0.40f; g->pos[1] = dom ? -0.08f : 0.08f; g->pos[2] = -0.15f;
    o->pos[0] = 0.15f; o->pos[1] = dom ? 0.25f : -0.25f; o->pos[2] = -0.70f;
    if (g_simScenes) Controls_SimHand(!g_simLeft);
    if (g_simNew || !SimHas()) {   // the weapon first
        static DWORD next;
        start = 0;
        if (GetTickCount() >= next) {
            next = GetTickCount() + 2500;
            g_simNew = 0;
            BYTE *ps = VR_PlayerClient();
            int w, n = MEM(int, ADDR_bg_numWeapons);
            for (w = 1; ps && w <= n && w < MAX_WEAPONS; w++) {
                if (!SimIs(w)) continue;
                MEM(int, ps + PS_OFS_weapons + (w >> 5) * 4) |= 1 << (w & 31);
                MEM(BYTE, ps + PS_OFS_weaponslots + 1) = (BYTE)w;   // the primary slot
                *Clip(ps, w) = rcfg.simFree & 2 ? 1 : MEM(int, Def(w) + WEAPDEF_OFS_clipSize) == 10 && rcfg.simWeapon < SPECS && g_specs[rcfg.simWeapon].bolt ? 6 : MEM(int, Def(w) + WEAPDEF_OFS_clipSize);
                *Reserve(ps, w) = 24;
                Log("simulate: scene %d: weapon %d (%s) put in the first slot", g_simRun, w, MEM(const char *, Def(w)));
                break;
            }
            Controls_Command("weaponslot primary\n");
        }
        return;
    }
    if (!start) { start = GetTickCount(); Log("simulate: start"); }
    t = (GetTickCount() - start) / 1000.0f - 1.5f;
    g_simT = t;
    if (t < 0) return;
    round = (int)(t / 24.5f);
    t = fmodf(t, 24.5f);
    if (round == 2 || (round == 1 && rcfg.simulate >= 2) || (rcfg.simulate >= 11 && t > (rcfg.simulate == 13 ? (rcfg.simFree & 16 ? 16.5f : 12.5f) : 6.4f))) { SimNext(); return; }
#define TAP(a) (t >= (a) && t < (a) + 0.15f)
    if (rcfg.simulate == 12) {   // a new magazine near the eyes, its mouth to them; then the gun's right side
        static const float ax[4][3][3] = { { { 0, -1, 0 }, { 0.7f, 0, 0.7f }, { -0.7f, 0, 0.7f } }, { { 0.7f, 0, 0.7f }, { 0, 1, 0 }, { -0.7f, 0, 0.7f } },
                                           { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } }, { { 0, -1, 0 }, { -0.7f, 0, 0.7f }, { -0.7f, 0, -0.7f } } };
        int v = t < 2.5f ? 0 : t < 3.2f ? 1 : t < 3.9f ? 2 : 3, m;
        if (TAP(0.2f)) in->buttons |= VRB_B;
        g->pos[0] = 0.10f; g->pos[1] = dom ? -0.30f : 0.30f; g->pos[2] = -0.55f;
        if (t > 0.8f && t < 4.8f) in->grip[off] = 1;
        if (t > 1.6f && t < 4.8f) {
            memcpy(o->axis, ax[v], sizeof(o->axis));
            o->pos[0] = 0.26f; o->pos[1] = 0; o->pos[2] = -0.05f;
            for (i = 0; i < 3; i++) for (m = 0; m < 3; m++) o->pos[i] -= o->axis[m][i] * g_simMag[m];
            for (i = 0; i < 3; i++) o->pos[i] -= o->axis[2][i] * 0.0127f * fabsf(g_specs[rcfg.simWeapon].magLen) * (g_specs[rcfg.simWeapon].top ? -1 : 1);   // its mouth in the middle
        }
        if (t > 5.0f) {
            static const float right[3][3] = { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } };
            memcpy(g->axis, right, sizeof(right));
            g->pos[0] = 0.30f; g->pos[1] = 0.02f; g->pos[2] = -0.12f;
        }
        return;
    }
    if (rcfg.simulate == 13) {   // the Panzerschreck: fired, the muzzle down, a rocket in (+1: dropped before it is home, another one), the handle, fired
        // +4: the last shot with both hands on it, the trigger held for 0.5 s; +8: aimed (+speed) from a second before that shot
        // +16: instead of that shot, the gun hand takes the Panzerschreck of the test map's ring (ammunition only: it has one) and
        // its grip stays closed; fired 4 s later, once another one has come there
        static const struct { float t, d; } way[] = { { 3.2f, 22.0f }, { 4.2f, 16.0f }, { 4.6f, 14.0f }, { 6.2f, -1.0f }, { 30.0f, -1.0f } };   // the hand outside the mouth, inches
        static const float at[] = { 0.0f, 1.0f, 2.8f, 4.5f, 6.4f, 7.3f, 8.4f, 9.3f, 10.8f, 12.0f };
        static int n, run;
        int clip, reserve, k = 0, m, drop = rcfg.simFree & 1 && t < 6.6f;
        float a = (t < 1.4f ? 0 : t < 2.2f ? (t - 1.4f) / 0.8f : t < 6.8f ? 1 : t < 7.6f ? (7.6f - t) / 0.8f : 0) * 1.22f, u = t, d, p[3];
        if (run != g_simRun) { run = g_simRun; n = 0; }
        if (drop && t > 4.9f) u = 4.9f;
        g->axis[0][0] = cosf(a); g->axis[0][2] = -sinf(a); g->axis[2][0] = sinf(a); g->axis[2][2] = cosf(a);
        g->pos[0] = 0.45f + 0.35f * a; g->pos[1] = dom ? -0.10f : 0.10f; g->pos[2] = a > 0.1f ? -0.95f : -0.20f;
        if (u > way[0].t && t < 6.6f && g_simWellOk) {
            while (u > way[k + 1].t) k++;
            d = way[k].d + (way[k + 1].d - way[k].d) * (u - way[k].t) / (way[k + 1].t - way[k].t);
            for (i = 0; i < 3; i++) {   // the thumb away from the muzzle
                o->axis[2][i] = -g->axis[0][i];
                o->axis[0][i] = g->axis[2][i];
            }
            for (i = 0; i < 3; i++) p[i] = g_simWell[i] - g_simAxis[i] * (14.78f + d) * 0.0254f;
            for (i = 0; i < 3; i++) { o->pos[i] = g->pos[i]; for (m = 0; m < 3; m++) o->pos[i] += g->axis[m][i] * p[m] - o->axis[m][i] * g_simPalm[m]; }
        }
        if (t > 8.5f && t < 10.0f && g_simWellOk) {   // the handle
            float v = t < 8.9f ? 0 : t < 9.4f ? (t - 8.9f) / 0.5f : 1.0f;
            for (i = 0; i < 3; i++) o->pos[i] = g->pos[i] + g_simSlide[i] - g_simPalm[i];
            o->pos[0] -= v * 1.05f * 0.0254f * 2.2f;
        }
        if ((t > 2.5f && t < (drop ? 5.1f : 6.5f)) || (t > 8.7f && t < 9.8f)) in->grip[off] = 1;
        if (TAP(0.3f) || TAP(8.0f) || TAP(rcfg.simFree & 16 ? 14.6f : 11.0f)) in->trigger[dom] = 1;   // the second one before the handle: nothing
        if (rcfg.simFree & 4 && t > 10.0f && t < 11.8f) {
            o->pos[0] = g->pos[0] + 0.35f; o->pos[1] = g->pos[1]; o->pos[2] = g->pos[2] - 0.04f;
            if (t > 10.3f) in->grip[off] = 1;
            if (t > 11.0f && t < 11.5f) in->trigger[dom] = 1;
        }
        if (rcfg.simFree & 16 && t > 10.0f) {
            static const float ring[3] = { 1497.8f, 326.4f, 24.0f };
            if (t < 10.8f) VR_WorldToTracking(ring, g->pos);
            if (t > 10.3f) in->grip[dom] = 1;
        }
        if (rcfg.simFree & 8) {
            static int aimed;
            int want = t > 10.0f && t < 11.6f;
            if (want != aimed) { aimed = want; Controls_Command(want ? "+speed\n" : "-speed\n"); }
        }
        {
            static float was[6];
            float now[6], off6 = 0;
            for (i = 0; i < 3; i++) { now[i] = g_simAxis[i]; now[i + 3] = g_simWell[i] * 5; }
            for (i = 0; i < 6; i++) off6 += fabsf(now[i] - was[i]);
            if (off6 > 0.1f) {
                memcpy(was, now, sizeof(was));
                Log("simulate: %.2f s: the tube in the hand: axis %.2f %.2f %.2f, seat %.2f %.2f %.2f", t, was[0], was[1], was[2], was[3] / 5, was[4] / 5, was[5] / 5);
            }
        }
        if (n < (int)(sizeof(at) / sizeof(at[0])) && t >= at[n] && Rounds(&clip, &reserve)) {
            Log("simulate: %.1f s: %d in the tube, %d in reserve, rocket %d%s, handle %.1f back", at[n], clip, reserve, g_w[g_index].mag, g_w[g_index].needRack ? ", to be cocked" : "", g_handlePull);
            n++;
        }
        return;
    }
    if (rcfg.simulate == 11) {   // the gun hand on the gun, near the eyes: as it is held, from the left, the right and below; a shot
        static const float ax[4][3][3] = { { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, { { 0, 1, 0 }, { -1, 0, 0 }, { 0, 0, 1 } },
                                           { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } }, { { 0, 0, 1 }, { 0, -1, 0 }, { 1, 0, 0 } } };
        int v = rcfg.simFree & 1 ? 1 : t < 1.2f ? 0 : t < 2.4f ? 1 : t < 3.6f ? 2 : t < 4.8f ? 3 : 0;
        memcpy(g->axis, ax[v], sizeof(g->axis));
        g->pos[0] = 0.30f; g->pos[1] = v == 1 ? 0.12f : v == 2 ? -0.12f : v ? 0 : dom ? -0.06f : 0.06f; g->pos[2] = v == 3 ? 0.08f : v ? -0.02f : -0.14f;   // (the stock in the middle)
        if (TAP(rcfg.simFree & 1 ? 0.1f : 5.4f)) in->trigger[dom] = 1;
        if (rcfg.simFree & 1 && TAP(0.7f)) in->buttons |= VRB_B;   // +1: the game's own reload, seen from the left
        {
            static int was = -1;
            BYTE *ps = VR_PlayerClient();
            int clip, reserve, now;
            if (Rounds(&clip, &reserve)) {
                int fired = MEM(int, ps + PS_OFS_weaponrechamber + (g_index >> 5) * 4) >> (g_index & 31) & 1;
                now = g_index << 16 | clip << 8 | reserve << 1 | fired;
                if (now != was) { was = now; Log("simulate: %.2f s: %s, %d in the gun, %d in reserve%s", t, g_spec->name, clip, reserve, fired ? ", the bolt not worked" : ""); }
            }
        }
        return;
    }
    if (rcfg.simulate == 4) {   // the magazine looked at: let go; pushed back in after the chamber was fired; an empty one
        static const struct { float t, x, y, z; } way[] = {   // the free hand from the gun's
            { 1.5f, -0.25f, 0.30f, -0.5f }, { 2.2f, 0.02f, 0.02f, -0.10f }, { 3.2f, 0.02f, 0.02f, -0.10f }, { 4.2f, 0.02f, 0.03f, -0.28f },
            { 5.0f, -0.08f, 0.16f, -0.02f }, { 7.2f, -0.08f, 0.16f, -0.02f }, { 8.6f, -0.25f, 0.30f, -0.5f }, { 9.3f, 0.02f, 0.02f, -0.10f },
            { 10.2f, 0.02f, 0.02f, -0.10f }, { 11.0f, 0.03f, 0.02f, -0.30f }, { 12.0f, 0.048f, 0.02f, -0.30f }, { 13.8f, 0.048f, 0.02f, -0.09f },
            { 14.3f, 0.048f, 0.02f, -0.09f }, { 14.8f, -0.25f, 0.30f, -0.5f }, { 19.0f, -0.25f, 0.30f, -0.5f }, { 19.4f, 0.02f, 0.02f, -0.10f },
            { 19.9f, 0.02f, 0.02f, -0.10f }, { 20.4f, -0.04f, 0.10f, -0.22f }, { 22.0f, -0.04f, 0.10f, -0.22f }, { 30.0f, -0.04f, 0.10f, -0.22f } };
        static const float at[] = { 2.8f, 5.5f, 8.0f, 9.8f, 11.8f, 14.6f, 15.6f, 18.2f, 20.8f, 22.5f };
        static int n, run;
        if (run != g_simRun) { run = g_simRun; n = 0; }
        int clip, reserve, k = 0;
        float f, s1 = dom ? 1.0f : -1.0f;
        if (round) return;
        while (k < (int)(sizeof(way) / sizeof(way[0])) - 2 && t > way[k + 1].t) k++;
        f = (t - way[k].t) / (way[k + 1].t - way[k].t);
        f = f < 0 ? 0 : f > 1 ? 1 : f;
        o->pos[0] = g->pos[0] + way[k].x + (way[k + 1].x - way[k].x) * f;
        o->pos[1] = g->pos[1] + s1 * (way[k].y + (way[k + 1].y - way[k].y) * f);
        o->pos[2] = g->pos[2] + way[k].z + (way[k + 1].z - way[k].z) * f;
        if ((t > 2.5f && t < 7.0f) || (t > 9.5f && t < 14.3f) || (t > 19.5f && t < 21.5f)) in->grip[off] = 1;
        if (TAP(0.0f) || TAP(1.0f) || TAP(8.5f) || TAP(11.4f) || TAP(15.0f) || TAP(16.0f) || TAP(16.5f) || TAP(17.0f) || TAP(17.5f)) in->trigger[dom] = 1;
        if (TAP(3.0f) || TAP(10.0f) || TAP(19.8f)) in->buttons |= VRB_B;
        if (n < (int)(sizeof(at) / sizeof(at[0])) && t >= at[n] && Rounds(&clip, &reserve)) {
            Log("simulate: %.1f s: %d in the gun, %d in reserve, state %d%s", at[n], clip, reserve, g_w[g_index].mag, g_w[g_index].needRack ? ", slide back" : "");
            n++;
        }
        return;
    }
    if (rcfg.simulate == 5) {   // the revolver: looked at and closed; emptied, loaded, closed with a flick; fired cases in the way of a loader
        static const struct { float t, pitch; } tip[] = { { 0, 0 }, { 6.0f, 0 }, { 6.8f, 85 }, { 7.6f, 85 }, { 8.2f, 0 }, { 13.6f, 0 }, { 13.9f, -30 }, { 14.0f, -30 },
            { 14.08f, 30 }, { 14.3f, 30 }, { 14.7f, 0 }, { 30.0f, 0 } };
        static const struct { float t, d; } way[] = { { 9.0f, 0.12f }, { 10.0f, 0.06f }, { 10.4f, 0.045f }, { 11.0f, 0 }, { 11.4f, 0 }, { 12.2f, 0.12f } };   // metres out from the seat
        static const float at[] = { 2.2f, 3.9f, 4.6f, 5.3f, 7.4f, 11.4f, 13.4f, 14.6f, 18.1f, 19.0f, 21.0f };
        static int n, run;
        if (run != g_simRun) { run = g_simRun; n = 0; }
        int clip, reserve, k = 0;
        float f, a, d = -1;
        if (round) return;
        while (t > tip[k + 1].t) k++;
        a = (tip[k].pitch + (tip[k + 1].pitch - tip[k].pitch) * (t - tip[k].t) / (tip[k + 1].t - tip[k].t)) * 0.0174533f;
        g->pos[2] = -0.30f;
        g->axis[0][0] = cosf(a); g->axis[0][2] = sinf(a); g->axis[2][0] = -sinf(a); g->axis[2][2] = cosf(a);
        if ((t > 8.3f && t < 13.0f) || (t > 19.2f && t < 21.2f)) in->grip[off] = 1;
        if (t >= 9.0f && t < 13.0f) {
            for (k = 0; k < 4 && t > way[k + 1].t; k++) ;
            f = (t - way[k].t) / (way[k + 1].t - way[k].t);
            d = way[k].d + (way[k + 1].d - way[k].d) * (f > 1 ? 1 : f);
        } else if (t >= 19.6f && t < 21.0f) d = t < 20.3f ? 0.12f - 0.12f * (t - 19.6f) / 0.7f : 0;
        if (d >= 0 && g_simWellOk) for (i = 0; i < 3; i++) o->pos[i] = g->pos[i] + g_simWell[i] - g_simMag[i] - g_simAxis[i] * d;
        if (TAP(0.0f) || TAP(1.0f) || TAP(3.7f) || TAP(4.9f)) in->trigger[dom] = 1;
        for (i = 0; i < 7; i++) if (TAP(15.0f + i * 0.4f)) in->trigger[dom] = 1;
        if (TAP(2.5f) || TAP(4.2f) || TAP(5.5f) || TAP(18.5f)) in->buttons |= VRB_B;
        if (n < (int)(sizeof(at) / sizeof(at[0])) && t >= at[n] && Rounds(&clip, &reserve)) {
            Log("simulate: %.1f s: %d in the gun, %d in reserve, %s, %d cases, top %.0f deg/s", at[n], clip, reserve, g_rev.open ? "open" : "closed", g_rev.held, g_rev.top);
            n++;
        }
        return;
    }
    if (rcfg.simulate == 9) {   // the gun left in the free hand: the bolt and a new clip with the gun hand; the gun on the back
        // both hands on it from 0.8 s; the gun hand leaves at 1.8, at the bolt until 5.2, to the waist, over the gun until 8.6, back at 9.2;
        // leaves again at 11.0, the other hand opens at 12.0 (on the back); a grip at the shoulder at 14.0; one tap of the trigger near the grip after a last leave
        static const float at[] = { 1.4f, 2.4f, 3.6f, 4.2f, 5.1f, 5.9f, 7.2f, 7.9f, 8.7f, 9.8f, 10.4f, 11.7f, 12.6f, 13.5f, 14.6f, 15.3f, 17.0f, 17.6f, 18.4f };
        static int n, run;
        if (run != g_simRun) { run = g_simRun; n = 0; }
        int clip, reserve, mode = 0;   // 1: on the bolt, 2: with the clip, 3: beside the gun, 4: at the waist, 5: at the shoulder
        float s1 = dom ? 1.0f : -1.0f, h[3], to[3], pull = 0, dn = 0, k = 1, an = 0.6f, c = cosf(an), sn = s1 * sinf(an), q, ax[3][3];
        static float from[3];
        static int was;
        static float since;
        static int run9;
        if (run9 != g_simRun) { run9 = g_simRun; was = 0; since = 0; }
        if (round) return;
        g->pos[0] = 0.24f; g->pos[1] = -s1 * 0.02f; g->pos[2] = -0.20f;
        memcpy(h, g->pos, sizeof(h));
        for (i = 0; i < 3; i++) { q = g->axis[i][0] * c - g->axis[i][1] * sn; g->axis[i][1] = g->axis[i][0] * sn + g->axis[i][1] * c; g->axis[i][0] = q; }
        memcpy(ax, g->axis, sizeof(ax));
#define AT(v, f, l, u) for (i = 0; i < 3; i++) v[i] = h[i] + ax[0][i] * (f) + ax[1][i] * (l) + ax[2][i] * (u)
        AT(o->pos, 0.34f, s1 * 0.01f, -0.04f);
        memcpy(o->axis, ax, sizeof(ax));
        if (t > 0.8f && t < 12.0f) in->grip[off] = 1;
        if (t > 15.8f) in->grip[off] = 1;
        if (t > 12.0f && t < 15.5f) { o->pos[2] -= 0.12f; o->pos[1] += s1 * 0.12f; }
        if (g_byDom) { vr_pose_t gp; if (Controls_GunHand(&gp)) { memcpy(h, gp.pos, sizeof(h)); memcpy(ax, gp.axis, sizeof(ax)); } }
        mode = t < 1.8f ? 0 : t < 5.2f ? 1 : t < 6.1f ? 4 : t < 8.6f ? 2 : t < 11.0f ? 0 : t < 13.6f ? 3 : t < 14.4f ? 5 : t < 16.6f ? 0 : t < 17.3f ? 3 : 0;
        if (mode == 1 && g_specs[rcfg.simWeapon].enbloc && g_simWellOk) {
            pull = t < 3.0f ? 0 : t < 3.4f ? (t - 3.0f) / 0.4f * 0.5f : t < 3.8f ? 0.5f : t < 4.3f ? 0 : t < 4.7f ? (t - 4.3f) / 0.4f * 1.05f : 1.05f;
            if ((t > 2.7f && t < 3.8f) || (t > 4.1f && t < 5.0f)) in->grip[dom] = 1;
            if (g_byDom) { float p[3]; for (i = 0; i < 3; i++) p[i] = g_simSlide[i] - g_simPalm[i]; p[0] -= pull * 0.0254f * g_specs[rcfg.simWeapon].slideTravel; AT(to, p[0], p[1], p[2]); }
            else AT(to, 0.18f, -s1 * 0.10f, 0.06f);
        } else if (mode == 2) {
            dn = t < 6.9f ? 0.16f - 0.095f * (t - 6.1f) / 0.8f : t < 7.6f ? 0.065f : t < 8.2f ? 0.065f * (8.2f - t) / 0.6f : 0;
            {
                float f2 = cosf(0.6f), u2 = sinf(0.6f), v[3][3];
                for (i = 0; i < 3; i++) { v[0][i] = ax[0][i] * f2 - ax[2][i] * u2; v[1][i] = ax[1][i]; v[2][i] = ax[2][i] * f2 + ax[0][i] * u2; }
                memcpy(g->axis, v, sizeof(v));
            }
            if (g_byDom) {
                float p[3];
                for (i = 0; i < 3; i++) p[i] = g_simWell[i] - g_simAxis[i] * dn;
                AT(to, p[0], p[1], p[2]);
                for (i = 0; i < 3; i++) to[i] -= g->axis[0][i] * g_simMag[0] + g->axis[1][i] * g_simMag[1] + g->axis[2][i] * g_simMag[2];
            } else AT(to, 0.1f, 0, 0.1f);
        } else if (mode == 3 || mode == 1) AT(to, 0.10f, -s1 * 0.20f, 0.05f);   // (1: no bolt for the gun hand)
        else if (mode == 4) { to[0] = 0.12f; to[1] = -s1 * 0.22f; to[2] = -0.72f; }
        else if (mode == 5) { to[0] = -0.15f; to[1] = -s1 * 0.2f; to[2] = -0.10f; }
        else { memcpy(to, h, sizeof(to)); if (t > 8.6f && t < 11.0f) to[2] += 0.06f; }
        if (mode != was) { was = mode; since = t; memcpy(from, g_simLast, sizeof(from)); }
        k = (t - since) / 0.4f;
        k = k > 1 ? 1 : k * k * (3 - 2 * k);
        for (i = 0; i < 3; i++) g->pos[i] = t < 1.0f ? h[i] : from[i] + (to[i] - from[i]) * k;
        memcpy(g_simLast, g->pos, sizeof(g_simLast));
#undef AT
        if ((t > 5.7f && t < 7.3f) || (t > 14.0f && t < 16.6f)) in->grip[dom] = 1;
        if ((t > 1.0f && t < 1.8f) || (t > 9.6f && t < 11.0f)) in->grip[dom] = 1;   // it has the gun; back 6 cm beside the grip at 9.0, closed at 9.6
        {   // how far the gun jumps from one frame to the next
            static float last[3];
            static int have;
            vr_pose_t gp;
            if (t < 0.5f) have = 0;
            if (Controls_GunHand(&gp)) {
                q = 0;
                for (i = 0; i < 3; i++) q += (gp.pos[i] - last[i]) * (gp.pos[i] - last[i]);
                q = sqrtf(q);
                if (t > 1.0f && have && Controls_GunIn() != GUN_AWAY && q > 0.004f) Log("simulate: %.2f s: the gun moved %.1f cm in a frame", t, q * 100);
                memcpy(last, gp.pos, sizeof(last));
                have = Controls_GunIn() != GUN_AWAY;
            }
        }
        if (TAP(0.3f) || TAP(1.1f) || TAP(2.6f) || TAP(10.0f) || TAP(11.5f) || TAP(13.0f) || TAP(15.0f) || TAP(17.9f)) in->trigger[dom] = 1;
        if (TAP(2.5f) || TAP(11.7f)) in->buttons |= VRB_B;
        if (n < (int)(sizeof(at) / sizeof(at[0])) && t >= at[n] && Rounds(&clip, &reserve)) {
            Log("simulate: %.1f s: gun %s, %d in the gun, %d in reserve, state %d, bolt %.0f%% open%s, two hands %d", at[n],
                Controls_GunIn() == GUN_DOM ? "in the gun hand" : Controls_GunIn() == GUN_OFF ? "in the other hand" : "on the back", clip, reserve, g_w[g_index].mag,
                100 * g_gar.k, g_slideHeld ? " in the hand" : "", Controls_TwoHanded());
            n++;
        }
        return;
    }
    if (rcfg.simulate == 10) {   // a bolt action rifle. SimFree=1: the gun hand does it, the other one holds the gun; +2: its last round, a clip left half way; +4: a clip dropped; +8: the gun rolled; +16, +32: the bolt let go short
        // 0.9 fired, 1.1 the trigger again (nothing); the bolt open 1.9 .. 3.4, let go, shut 4.4 .. 5.4; 5.7 fired; open again 6.2 .. 7.0;
        // (round by round: held from 7.8 to 10.95, down over the opening five times from 8.8; +4: let go after two)
        // a clip taken 7.8, on the gun 9.4, pushed down 10.0 .. 10.8; shut 11.4 .. 12.4; opened and shut unfired 13 .. 15.4; fired 16.5
        static const struct { float t, turn, pull; int grip, at; } way[] = {   // at: 1 = the bolt, 2 = the clip, 0 = away, 3 = the waist
            { 0, 0, 0, 0, 0 }, { 1.5f, 0, 0, 0, 1 }, { 1.9f, 0, 0, 1, 1 }, { 2.3f, 1, 0, 1, 1 }, { 2.5f, 1, 0, 1, 1 }, { 2.9f, 1, 1.05f, 1, 1 }, { 3.2f, 1, 1.0f, 0, 1 }, { 3.6f, 1, 1.0f, 0, 0 },
            { 4.0f, 1, 1, 0, 1 }, { 4.3f, 1, 1, 1, 1 }, { 4.7f, 1, -0.20f, 1, 1 }, { 4.8f, 1, -0.20f, 1, 1 }, { 5.1f, -0.05f, -0.20f, 1, 1 }, { 5.4f, 0, 0, 0, 1 }, { 5.6f, 0, 0, 0, 0 },
            { 6.0f, 0, 0, 0, 1 }, { 6.2f, 0, 0, 1, 1 }, { 6.5f, 1, 0, 1, 1 }, { 6.6f, 1, 0, 1, 1 }, { 6.9f, 1, 1.05f, 1, 1 }, { 7.1f, 1, 1, 0, 1 }, { 7.6f, 0, 0, 0, 3 }, { 7.8f, 0, 0, 1, 3 }, { 8.2f, 0, 0, 1, 3 },
            { 8.8f, 0.13f, 0, 1, 2 }, { 9.4f, 0.044f, 0, 1, 2 }, { 9.8f, 0.044f, 0, 0, 2 }, { 10.0f, 0.044f, 0, 0, 2 }, { 10.7f, -0.01f, 0, 0, 2 }, { 10.9f, 0, 0, 0, 0 },
            { 11.2f, 1, 1, 0, 1 }, { 11.4f, 1, 1, 1, 1 }, { 11.8f, 1, -0.20f, 1, 1 }, { 11.9f, 1, -0.20f, 1, 1 }, { 12.2f, -0.05f, -0.20f, 1, 1 }, { 12.4f, 0, 0, 0, 1 }, { 13.0f, 0, 0, 1, 1 }, { 13.3f, 1, 0, 1, 1 }, { 13.4f, 1, 0, 1, 1 },
            { 13.7f, 1, 1.05f, 1, 1 }, { 14.6f, 1, 1, 1, 1 }, { 15.0f, 1, -0.20f, 1, 1 }, { 15.1f, 1, -0.20f, 1, 1 }, { 15.4f, -0.05f, -0.20f, 1, 1 }, { 15.7f, 0, 0, 0, 1 }, { 16.0f, 0, 0, 0, 0 }, { 40.0f, 0, 0, 0, 0 } };
        static const float at[] = { 0.8f, 1.3f, 2.4f, 3.1f, 3.8f, 5.5f, 5.95f, 7.3f, 8.4f, 9.7f, 10.9f, 12.6f, 14.0f, 15.8f, 17.0f, 17.6f };
        static int n, run;
        if (run != g_simRun) { run = g_simRun; n = 0; }
        int clip, reserve, k = 0, m;
        float s1 = dom ? 1.0f : -1.0f, f, h[3], ax[3][3], an = rcfg.simFree & 1 ? 0.5f : 0.35f, c = cosf(an), sn = s1 * sinf(an), q;
        vr_pose_t *w = rcfg.simFree & 1 ? g : o, *hold = rcfg.simFree & 1 ? o : g, gp;   // the hand that works, the one that holds the gun
        if (round) return;
        g->pos[0] = rcfg.simFree & 1 ? 0.34f : 0.20f; g->pos[1] = -s1 * (rcfg.simFree & 1 ? 0.0f : 0.04f); g->pos[2] = -0.36f;
        memcpy(h, g->pos, sizeof(h));
        if (rcfg.simFree & 8) {   // rolled, its right side up: under a scope
            const float c3 = cosf(1.0f), s3 = sinf(1.0f);
            g->axis[1][1] = c3; g->axis[1][2] = -s3; g->axis[2][1] = s3; g->axis[2][2] = c3;
        }
        for (i = 0; i < 3; i++) { q = g->axis[i][0] * c - g->axis[i][1] * sn; g->axis[i][1] = g->axis[i][0] * sn + g->axis[i][1] * c; g->axis[i][0] = q; }
        memcpy(ax, g->axis, sizeof(ax));
#define AT(v, f, l, u) for (i = 0; i < 3; i++) v[i] = h[i] + ax[0][i] * (f) + ax[1][i] * (l) + ax[2][i] * (u)
        if (rcfg.simFree & 1) {
            AT(hold->pos, 0.34f, s1 * 0.01f, -0.04f);
            memcpy(hold->axis, ax, sizeof(ax));
            if (t > 0.4f) in->grip[off] = 1;
            if (t > 0.5f && t < 1.35f) in->grip[dom] = 1;
            if (t < 1.35f) goto shots;
        }
        if (Controls_GunHand(&gp)) { memcpy(h, gp.pos, sizeof(h)); memcpy(ax, gp.axis, sizeof(ax)); }
        while (t > way[k + 1].t) k++;
        f = (t - way[k].t) / (way[k + 1].t - way[k].t);
        memcpy(w->axis, ax, sizeof(ax));
        if (way[k + 1].at == 2 || way[k].at == 2) {   // the hand tipped forward over the gun
            const float c2 = cosf(0.6f), u2 = sinf(0.6f);
            for (i = 0; i < 3; i++) { w->axis[0][i] = ax[0][i] * c2 - ax[2][i] * u2; w->axis[2][i] = ax[2][i] * c2 + ax[0][i] * u2; }
        }
        {
            float p[2][3];
            for (m = 0; m < 2; m++) {
                float up = way[k + m].turn;
                float a = (rcfg.simFree & 2) && way[k + m].at == 2 && way[k + m].turn < 0.01f ? 0.033f : way[k + m].turn, b = way[k + m].pull;
                if (way[k + m].at == 2 && g_forms[g_specs[rcfg.simWeapon].bolt - 1].single) a = t < 8.8f ? 0.07f : 0.03f + 0.037f * cosf((t - 8.8f) * 6.2831853f / 0.42f);
                if (rcfg.simFree & 16) {   // shut too short: 40% up in the hand; let go at 70%, taken again, turned down to 40%
                    if (up < 0.01f && way[k + m].t > 5.0f && way[k + m].t < 5.5f) a = 0.40f;
                    if (up < 0.01f && way[k + m].t > 12.1f && way[k + m].t < 13.1f) a = 0.70f;
                    if (way[k + m].t > 13.2f && way[k + m].t < 16.0f) { a = 0.40f; b = 0; }
                }
                if ((rcfg.simFree & 32) && way[k + m].t > 13.2f && way[k + m].t < 16.0f) { a = 0.40f; b = 0; }   // the shut bolt a little up, let go
                if (way[k + m].at == 1 && g_simWellOk) {
                    float e[3], z[3], v[3];
                    BoltKnob(0, 0, z); BoltKnob(a, b, e);
                    for (i = 0; i < 3; i++) v[i] = g_simSlide[i] - g_simPalm[i] + (e[i] - z[i]) * 0.0254f * (i == 1 ? s1 : 1);
                    AT(p[m], v[0], v[1], v[2]);
                } else if (way[k + m].at == 2) {
                    float v[3];
                    for (i = 0; i < 3; i++) v[i] = g_simWell[i] - g_simAxis[i] * a;
                    AT(p[m], v[0], v[1], v[2]);
                    for (i = 0; i < 3; i++) p[m][i] -= w->axis[0][i] * g_simMag[0] + w->axis[1][i] * g_simMag[1] + w->axis[2][i] * g_simMag[2];
                } else if (way[k + m].at == 3) { p[m][0] = 0.12f; p[m][1] = (rcfg.simFree & 1 ? -s1 : s1) * 0.22f; p[m][2] = -0.72f; }
                else AT(p[m], 0.05f, (rcfg.simFree & 1 ? -s1 : s1) * 0.22f, rcfg.simFree & 2 ? 0.25f : 0.0f);
            }
            for (i = 0; i < 3; i++) w->pos[i] = p[0][i] + (p[1][i] - p[0][i]) * f;
        }
        if (g_forms[g_specs[rcfg.simWeapon].bolt - 1].single && t > 7.8f && t < 10.95f) { if (!(rcfg.simFree & 4) || t < 9.7f) in->grip[rcfg.simFree & 1 ? dom : off] = 1; }
        else if (way[k].grip && !((rcfg.simFree & 4) && t > 8.1f && t < 9.5f)) in->grip[rcfg.simFree & 1 ? dom : off] = 1;
    shots:
#undef AT
        if (TAP(0.9f) || TAP(1.1f)) in->trigger[dom] = 1;
        if (!(rcfg.simFree & 1) && (TAP(3.7f) || TAP(5.7f) || TAP(16.5f))) in->trigger[dom] = 1;
        if (n < (int)(sizeof(at) / sizeof(at[0])) && t >= at[n] && Rounds(&clip, &reserve)) {
            Log("simulate: %.1f s: gun %s, %d in the gun, %d in reserve, state %d, bolt %.0f%% up %.0f%% back%s, chamber %s", at[n],
                Controls_GunIn() == GUN_DOM ? "in the gun hand" : Controls_GunIn() == GUN_OFF ? "in the other hand" : "on the back", clip, reserve, g_w[g_index].mag,
                100 * g_bolts[g_index].turn, 100 * g_bolts[g_index].pull, g_slideHeld ? " in the hand" : "",
                g_bolts[g_index].chamber == CH_LIVE ? "ready" : g_bolts[g_index].chamber == CH_CASE ? "fired" : "empty");
            n++;
        }
        return;
    }
    if (rcfg.simulate == 8) {   // the Garand: looked at, its clip thrown out, a new one, emptied held in both hands, another one
        static const float at[] = { 0.9f, 2.7f, 3.7f, 4.3f, 5.6f, 6.3f, 7.0f, 7.4f, 9.4f, 10.0f, 10.4f, 14.1f, 14.4f, 14.9f, 17.2f, 18.3f, 19.0f };
        static int n, run;
        if (run != g_simRun) { run = g_simRun; n = 0; }
        int clip, reserve;
        float d = -1, pull = -1, s1 = dom ? 1.0f : -1.0f;
        if (round) return;
        g->pos[0] = 0.33f; g->pos[2] = -0.24f; g->pos[1] = -s1 * 0.10f;
        if (t > 1.3f && t < 3.5f) pull = t < 1.9f ? 0 : t < 2.3f ? (t - 1.9f) / 0.4f * 0.5f : 0.5f;
        if (t > 4.4f && t < 6.2f) pull = t < 5.0f ? 0 : t < 5.4f ? (t - 5.0f) / 0.4f * 1.05f : 1.05f;
        {   // laid on the open gun, its grip let go, pushed down; the second time the hand leaves in between
            float u = t > 15.0f ? t - 15.6f : t - 8.1f, wait = t > 15.0f ? 0.9f : 0;
            if (u > 0 && u < 1.8f + wait) {
                d = u < 0.6f ? 0.16f - 0.09f * u / 0.6f : u < 1.0f + wait ? 0.07f : u < 1.6f + wait ? 0.07f * (1.6f + wait - u) / 0.6f : 0;
                if (wait > 0 && u > 1.0f && u < 1.6f) d = 0.30f;
                o->axis[0][0] = o->axis[2][2] = cosf(0.6f); o->axis[0][2] = -sinf(0.6f); o->axis[2][0] = sinf(0.6f);
            }
        }
        if (pull >= 0 && g_simWellOk) {
            for (i = 0; i < 3; i++) o->pos[i] = g->pos[i] + g_simSlide[i] - g_simPalm[i];
            o->pos[0] -= pull * 0.0254f * g_specs[rcfg.simWeapon].slideTravel;
        }
        if (d >= 0 && g_simWellOk) for (i = 0; i < 3; i++) o->pos[i] = g->pos[i] + g_simWell[i] - g_simAxis[i] * d - g_simMag[i];
        if ((t > 6.5f && t < 7.3f) || (t > 10.1f && t < 14.8f)) { o->pos[0] = g->pos[0] + 0.40f; o->pos[1] = g->pos[1] + s1 * 0.03f; o->pos[2] = g->pos[2] - 0.03f; }
        {   // all of it turned, to see the bolt's side
            float an = t < 6.2f ? -0.9f : t < 10.05f ? -0.9f : 0, c = cosf(an), sn = s1 * sinf(an), p[3], q;
            for (i = 0; i < 3; i++) p[i] = o->pos[i] - g->pos[i];
            if (an != 0) { g->pos[0] = 0.24f; g->pos[1] = -s1 * 0.02f; g->pos[2] = -0.17f; }
#define SPIN(v) (q = v[0] * c - v[1] * sn, v[1] = v[0] * sn + v[1] * c, v[0] = q)
            for (i = 0; i < 3; i++) SPIN(g->axis[i]);
            if (o->pos[2] > -0.69f) {
                for (i = 0; i < 3; i++) SPIN(o->axis[i]);
                SPIN(p);
                for (i = 0; i < 3; i++) o->pos[i] = g->pos[i] + p[i];
            }
#undef SPIN
        }
        if ((t > 1.6f && t < 3.3f) || (t > 4.7f && t < 5.9f) || (t > 6.8f && t < 7.2f) || (t > 7.7f && t < 8.9f) || (t > 10.3f && t < 14.6f) || (t > 15.2f && t < 16.4f)) in->grip[off] = 1;
        if (TAP(0.0f) || TAP(0.6f) || TAP(2.5f) || TAP(6.0f) || TAP(18.5f)) in->trigger[dom] = 1;
        for (i = 0; i < 8; i++) if (TAP(10.6f + i * 0.45f)) in->trigger[dom] = 1;
        if (TAP(3.9f) || TAP(7.45f)) in->buttons |= VRB_B;
        if (n < (int)(sizeof(at) / sizeof(at[0])) && t >= at[n] && Rounds(&clip, &reserve)) {
            Log("simulate: %.1f s: %d in the gun, %d in reserve, state %d, bolt %.0f%% open%s, two hands %d", at[n], clip, reserve, g_w[g_index].mag,
                100 * g_gar.k, g_slideHeld ? " in the hand" : "", Controls_TwoHanded());
            n++;
        }
        return;
    }
    if (rcfg.simulate == 7) {   // where the free hand takes a gun held by its handguard or by its magazine
        // the palm: inches from the magazine's middle (forward, to the free hand's side, up), the controller's pitch; want: the magazine
        static const struct { float x, y, z, pitch; int want; } at[] = {
            { 0, 0.5f, -3, 0, 1 }, { 0, 0.5f, 0, 0, 1 }, { 0, 0.5f, 1.5f, 0, 1 }, { 0, 2, 0, 0, 1 }, { 0, 2, 1.5f, 0, 1 }, { 0, 0.5f, -3, 40, 1 }, { 0, 0.5f, 0, 40, 1 },
            { 0, 0.5f, 1.5f, 40, 1 }, { 0, 2, 0, 40, 1 }, { -1, 1, 1, 60, 1 }, { 1, 1, 1, 20, 1 },
            { 4.7f, 1, 4.0f, 0, 0 }, { 4.7f, 0, 3.0f, 0, 0 }, { 5, 1, 3.5f, 40, 0 }, { 8, 0, 4, 0, 0 }, { 8, 0, 3, 40, 0 } };
        int k = (int)(t / 1.2f);
        float v = t - k * 1.2f, a, s1 = dom ? 1.0f : -1.0f;
        static int told = -1, run7;
        if (run7 != g_simRun) { run7 = g_simRun; told = -1; }
        if (round || k >= (int)(sizeof(at) / sizeof(at[0])) || !g_simWellOk) { if (t > 20.0f && told < 99) { told = 99; SimNext(); } return; }
        a = at[k].pitch * 0.0174533f;
        g->pos[2] = -0.20f;
        o->axis[0][0] = cosf(a); o->axis[0][2] = sinf(a); o->axis[2][0] = -sinf(a); o->axis[2][2] = cosf(a);
        o->pos[0] = g->pos[0] + g_simWell[0] + at[k].x * 0.0254f;
        o->pos[1] = g->pos[1] + g_simWell[1] + s1 * at[k].y * 0.0254f + s1 * 0.023f;
        o->pos[2] = g->pos[2] + g_simWell[2] + at[k].z * 0.0254f;
        for (i = 0; i < 3; i++) o->pos[i] += o->axis[0][i] * 0.019f + o->axis[2][i] * 0.025f;   // the palm from the controller, as drawn
        if (v > 0.6f && v < 1.0f) in->grip[off] = 1;
        if (v > 0.8f && told < k) {
            told = k;
            Log("simulate: palm %.1f %.1f %.1f, pitch %.0f: %s%s", at[k].x, at[k].y, at[k].z, at[k].pitch,
                Controls_MagHold() ? "magazine" : Controls_TwoHanded() ? "handguard" : Controls_Support() ? "against the hand" : "nothing", Controls_MagHold() == at[k].want ? "" : "  WRONG");
        }
        return;
    }
    if (rcfg.simulate == 6) {   // a submachine gun: its magazine looked at and put back, a change, emptied, a change and the bolt
        static const struct { float t, d; } way[] = {   // the free hand from the magazine's seat, metres out along the well; < 0: at the waist
            { 1.0f, 0.12f }, { 1.4f, 0 }, { 2.4f, 0 }, { 3.2f, 0.22f }, { 4.0f, 0.22f }, { 5.0f, 0 }, { 5.6f, 0 }, { 5.8f, -1 }, { 7.4f, 0.24f }, { 8.8f, 0 }, { 9.8f, 0 }, { 10.0f, -1 },
            { 17.0f, 0.24f }, { 18.2f, 0 }, { 18.5f, 0 }, { 18.7f, -1 }, { 30.0f, -1 } };
        static const float at[] = { 1.9f, 3.6f, 5.4f, 6.4f, 9.6f, 15.8f, 18.4f, 20.0f, 20.8f, 22.0f };
        static int n, run;
        if (run != g_simRun) { run = g_simRun; n = 0; }
        int clip, reserve, k = 0, m;
        float d, s1 = dom ? 1.0f : -1.0f;
        if (round) return;
        g->pos[2] = -0.20f;
        if (g_specs[rcfg.simWeapon].side && (t < 6.0f || (t > 7.0f && t < 10.0f) || (t > 16.8f && t < 18.6f))) {
            o->axis[1][1] = 0; o->axis[1][2] = s1;
            o->axis[2][2] = 0; o->axis[2][1] = -s1;
        }
        while (t > way[k + 1].t) k++;
        d = way[k].d < 0 || way[k + 1].d < 0 || t < way[0].t ? -1 : way[k].d + (way[k + 1].d - way[k].d) * (t - way[k].t) / (way[k + 1].t - way[k].t);
        if (d >= 0 && g_simWellOk)
            for (i = 0; i < 3; i++) { o->pos[i] = g->pos[i] + g_simWell[i] - g_simAxis[i] * d; for (m = 0; m < 3; m++) o->pos[i] -= o->axis[m][i] * g_simMag[m]; }
        if (t > 18.8f && t < 21.0f && g_simWellOk) {   // the bolt
            float v = t < 19.4f ? 0 : t < 20.4f ? t - 19.4f : 1.0f;
            if (g_specs[rcfg.simWeapon].push) v = t < 19.4f ? 0 : t < 19.8f ? (t - 19.4f) / 0.4f : t < 20.3f || rcfg.simFree & 4 ? 1.0f : t < 20.7f ? (20.7f - t) / 0.4f : 0;   // and forward, taken again half way
            for (i = 0; i < 3; i++) o->pos[i] = g->pos[i] + g_simSlide[i] - g_simPalm[i];
            o->pos[0] -= v * 1.05f * 0.0254f * g_specs[rcfg.simWeapon].slideTravel;
        }
        {   // all of it turned, to see the side of the gun the free hand is on
            float c = cosf(t > 18.8f ? 0.1f : 0.75f), sn = -s1 * sinf(t > 18.8f ? 0.1f : 0.75f), p[3], q;
            g->pos[0] = 0.42f; g->pos[1] += s1 * 0.10f; g->pos[2] = t > 18.8f ? -0.24f : -0.16f;
            for (i = 0; i < 3; i++) p[i] = o->pos[i] - (i == 0 ? 0.40f : i == 1 ? -s1 * 0.08f : -0.20f);
#define SPIN(v) (q = v[0] * c - v[1] * sn, v[1] = v[0] * sn + v[1] * c, v[0] = q)
            for (k = 0; k < 3; k++) SPIN(g->axis[k]);
            if (o->pos[2] > -0.69f) {
                for (k = 0; k < 3; k++) SPIN(o->axis[k]);
                SPIN(p);
                for (i = 0; i < 3; i++) o->pos[i] = g->pos[i] + p[i];
            }
#undef SPIN
        }
        if ((t > 1.7f && t < 5.6f) || (t > 6.8f && t < 9.7f) || (t > 16.5f && t < 18.4f) || (t > 19.0f && t < (g_specs[rcfg.simWeapon].push ? 20.95f : 20.7f) && !(g_specs[rcfg.simWeapon].push && t > 19.9f && (t < 20.05f || rcfg.simFree & 4)))) in->grip[off] = 1;
        if (TAP(0.0f) || (t > 10.0f && t < 15.5f && (!g_specs[rcfg.simWeapon].rifle || fmodf(t, 0.3f) < 0.15f)) || TAP(21.3f)) in->trigger[dom] = 1;
        if (rcfg.simFree & 4 && TAP(20.3f)) in->trigger[dom] = 1;   // a bolt left behind, closed by the trigger
        if (TAP(2.2f) || TAP(6.0f) || TAP(16.0f)) in->buttons |= VRB_B;
        if (n < (int)(sizeof(at) / sizeof(at[0])) && t >= at[n] && Rounds(&clip, &reserve)) {
            Log("simulate: %.1f s: %d in the gun, %d in reserve, state %d%s, two hands %d, on the magazine %d", at[n], clip, reserve, g_w[g_index].mag,
                g_w[g_index].needRack ? ", bolt forward" : "", Controls_TwoHanded(), Controls_MagHold());
            n++;
        }
        return;
    }
    // 1: two shots, a magazine change with a round in the chamber
    if (TAP(0.0f) || TAP(1.0f)) in->trigger[dom] = 1;
    if (TAP(3.0f)) in->buttons |= VRB_B;
    // 2: the gun emptied, a change with the slide by hand (every other round: with the button)
    for (i = 0; i < 10; i++) if (TAP(9.0f + i * 0.4f)) in->trigger[dom] = 1;
    if (TAP(13.5f) || (round & 1 && TAP(20.5f))) in->buttons |= VRB_B;
    if (rcfg.simulate == 3) {   // with the trigger: held a second (no shot), then pressed again (one shot)
        static const float at[3] = { 20.4f, 21.6f, 22.8f };
        static int n, run;
        if (run != g_simRun) { run = g_simRun; n = 0; }
        int clip, reserve;
        if ((t >= 20.5f && t < 21.5f) || TAP(22.0f)) in->trigger[dom] = 1;
        if (n < 3 && round == 0 && t >= at[n] && Rounds(&clip, &reserve)) { n++; Log("simulate: %d in the gun at %.1f s", clip, t); }
    }
    {
        float base = t < 8.8f ? 4.0f : 14.5f, u = t - base;   // from the grab
        if (u >= 0 && u < (t < 8.8f ? 4.0f : 3.4f) && !(t > 8.8f && u > 0.3f && u < 1.3f)) in->grip[off] = 1;   // the second time one is dropped first
        // Where a real hand can go: the two controllers' cases touch at about 9 cm between their aim points. The first
        // magazine a little before the gun's controller, the second one right under it, as fists on top of each other.
        if (u >= (t < 8.8f ? 1.0f : 1.4f) && u < 4.5f) {
            float k = u < 2.0f ? 0.0f : u < 3.5f ? (u - 2.0f) / 1.5f : 1.0f, d = 0.26f - 0.17f * k;
            // the second one: a stop, the hand back 4 cm (every other round 14: it leaves; its grip let go), up again
            if (t > 8.8f && d < 0.105f) d = 0.105f;
            if (t > 8.8f && u > 3.55f) d = u < 3.7f ? 0.105f + (round & 1 ? 0.14f : 0.04f) * (u - 3.55f) / 0.15f : u < 3.9f ? 0.09f + (round & 1 ? 0.155f : 0.055f) * (3.9f - u) / 0.2f : 0.09f;
            o->pos[0] = g->pos[0] + (t < 8.8f ? 0.048f : -0.04f);
            o->pos[1] = g->pos[1] + (dom ? 0.02f : -0.02f);
            o->pos[2] = g->pos[2] - d;
        }
        if (t >= 23.7f) {   // the open palm laid under the grip
            o->axis[2][2] = 0; o->axis[2][1] = dom ? 1.0f : -1.0f;
            o->axis[1][1] = 0; o->axis[1][2] = dom ? -1.0f : 1.0f;
            o->pos[0] = g->pos[0] - 0.042f; o->pos[1] = g->pos[1] + (dom ? 0.02f : -0.02f); o->pos[2] = g->pos[2] - 0.093f;
        }
        if (!(round & 1) && rcfg.simulate != 3 && t >= 19.5f && t < 23.5f && g_simWellOk) {   // the slide: taken, pulled 4 cm, let go
            float v = t - 19.5f;
            for (i = 0; i < 3; i++) o->pos[i] = g->pos[i] + g_simSlide[i] - g_simPalm[i];
            if (v > 1.0f && v < 3.0f) in->grip[off] = 1;
            if (v > 1.5f) o->pos[0] -= 0.04f * (v < 2.5f ? v - 1.5f : 1.0f);
        }
    }
    if (t > 18.6f && t < 19.3f) {   // the gun turned to show its ejection port, at the end as the game alone draws it
        if (t > 19.05f) Proxy_SetTwoSidedGun(NULL);
        static const float ax[3][3] = { { 0.342f, -0.940f, 0 }, { 0.940f, 0.342f, 0 }, { 0, 0, 1 } };
        memcpy(g->axis, ax, sizeof(ax));
        g->pos[0] = 0.28f; g->pos[1] = 0.05f; g->pos[2] = -0.12f;
        o->pos[0] = 0.15f; o->pos[1] = dom ? 0.25f : -0.25f; o->pos[2] = -0.70f;
    }
#undef TAP
}
