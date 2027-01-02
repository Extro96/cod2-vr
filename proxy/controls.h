// Controllers: game buttons, walking, turning and the menu pointer (controls.c).
#pragma once
#include "cod2_vr.h"

// BT_STICK*: the stick that does not move you, pushed up / down / left / right
enum { BT_PTRIGGER, BT_PGRIP, BT_STRIGGER, BT_SGRIP, BT_A, BT_B, BT_X, BT_Y, BT_LCLICK, BT_RCLICK,
       BT_MENU, BT_STICKUP, BT_STICKDOWN, BT_STICKLEFT, BT_STICKRIGHT, BT_COUNT };

void Controls_LoadConfig(int (*getInt)(const char *, const char *, int), float (*getFloat)(const char *, const char *, float),
                         void (*getStr)(const char *, const char *, const char *, char *, int));
void Controls_SetWindow(HWND w);
int  Controls_Install(void);   // stick movement into the usercmd
// Once per headset frame (main thread): reads the controllers and acts. menuScreen is where the
// menu screen is (tracking space, Quake axes), w x h metres.
void Controls_Frame(float dt, const vr_pose_t *menuScreen, float w, float h);
int  Controls_InMenu(void);
void Controls_TestCursor(int x, int y);   // diagnostics
int  Controls_DominantHand(void);          // the hand that fires now: 1 = right, 0 = left
// The gun goes to that hand (1 = right, 0 = left), which fires from the next frame on; the player's setting stays. why: for the log.
void Controls_SetGunHand(int right, const char *why);
int  Controls_GunHand(vr_pose_t *out);     // the gun's pose this frame (both hands: towards the off hand), 0 = not tracked
int  Controls_Support(void);               // it is closed against the gun hand (a pistol held in both hands): the aim stays the gun hand's
int  Controls_MagHold(void);             // ... by its magazine
void Controls_HandInput(int h, float *grip, float *trigger);   // 0 .. 1
const finger_bends_t *Controls_Fingers(int h);   // each finger of that hand, NULL = not known (trigger and grip then)
void Controls_FakeHands(int on);           // tests: scripted controllers instead of the headset's
int  Controls_FakeStep(int *settled);      // ... the step they are at, -1 = none
// Where the gun is ([Controllers] FreeGunHand): in the gun hand, in the free one alone (the gun hand has let go of it), or on the
// back (both have): not drawn, no shot; or in the air ([Controllers] ThrowGun), thrown and not caught yet: drawn, no shot.
// >= GUN_AWAY: in no hand.
enum { GUN_DOM, GUN_OFF, GUN_AWAY, GUN_AIR };
int  Controls_GunIn(void);
// At a fixed machine gun (turret.h): the hands hold it or nothing, the weapon is on the back.
void Controls_Turret(int on);
void VR_TurretHold(int hands);                         // the hands on it, a bit each
int  VR_TurretReach(const float hand[3]);              // is this hand on it?
int  VR_TurretIs(int ent);                              // is it a fixed machine gun nobody is at?
int  VR_TurretBy(void);                                // is the player beside one?
int  VR_TurretFake(int dom, float at[2][3]);            // tests: the nearest one's grip and feed
void Controls_SimHand(int right);       // tests: the hand that holds the gun, from one scene to the next
int  Controls_GunFell(void);               // a thrown gun has just touched the ground, once
void Controls_GunDrawn(void);              // the view weapon is being drawn this frame
int  Controls_TwoHanded(void);             // the off hand holds the handguard
float Controls_MoveAmount(void);           // how far the move stick is pushed, 0 .. 1
float Controls_TurnRate(void);             // smooth turning this frame, degrees per second
void Controls_SkipCinematic(void);        // the flat game's skip of a movie (the right mouse button)
void Controls_ScreenPress(void);          // a press on a loading screen / video: a click and Enter (it goes on)
void Controls_Command(const char *text);   // a console command line ("lowerstance\n")
int  Controls_StanceChanged(void);         // a button changed the stance since the last call
const char *Controls_HintText(const char *ref);   // the text of a reference made by the script's getKeyBinding(), NULL = not one
int  Controls_Active(void);   // the controllers answer this frame (the headset is on, the game has the focus)
void Controls_SetHead(const vr_pose_t *head);   // this frame's head, for the body zones and the watch gesture
// The objectives are up (+scores held): their screen on the back of the off hand. 0 = not up / hand busy.
int  Controls_ObjectivesPose(const vr_pose_t *head, vr_pose_t *out);
// A grenade was let go from the off hand in the last half second: the direction it was thrown (tracking space).
int  Controls_ThrowDir(float dir[3]);
// Grenades thrown by hand ([Grenade] ThrowByHand): needs the game's throw hooked (cod2_vr.c), which says so here.
void Controls_SetThrowHook(int ok);
int  Controls_ThrowByHand(void);
int  Controls_PinHeld(void);            // the other hand is closed on the pin, still in
int  Controls_PinInHand(void);          // ... and that hand has not opened since
int  Controls_PinPulled(void);          // the other hand has just pulled the pin, once
int  Controls_PinIn(void);              // the grenade in the hand still has its pin: its fuse does not burn yet
// The throw the hand has just made, once: 0 = none (a grenade from a button), 1 = where the hand let go and its velocity
// (tracking space, metres, m/s), 2 = let go with its pin still in: it is not thrown.
int  Controls_TakeThrow(float pos[3], float vel[3]);
// A grenade is in a hand (taken at the lower back, until its throw is done): that hand's pose.
int  Controls_GrenadePose(vr_pose_t *out);
// The free hand's trigger is using this entity (held at something usable): the aim goes to it. 0 = none.
int  Controls_UseTarget(void);
// A weapon is being picked up: the weapon slot (1, 2) of the shoulder on the side of the hand that takes it, 0 = no hand's
// doing, or that shoulder holds no weapon of its own ([Holsters]). *hand: 0 left, 1 right.
int  Controls_PickupSlot(int *hand);
void Controls_PickedUp(int weapon, int slot);   // the game gave it, in that slot (0 = not known): the hand that took it holds it ([Controllers] GripHolds)
int  Controls_ObjectivesHeld(void);
int  Controls_HoldsGrenade(void);       // a grenade from the body is in a hand that has not opened yet
int  Controls_GrenadeHand(void);       // the hand holding a grenade from the body (0 left, 1 right), -1 = none   // +scores is held (a button or the watch gesture)
// The move stick (x, y: -1 .. 1, y up = forward) and the hand it is on (0 left, 1 right); 0 = no controllers or a menu.
int  Controls_MoveStick(float *x, float *y, int *hand);
// The binoculars, or a grenade with its pin in, let go ([Controllers] GripHolds): in the air, or landed and not drawn until the game has
// put them away. Controls_ItemPose: the controller to draw them on, hand h's or the one that let go of them.
enum { ITEM_AIR = 1, ITEM_GONE };
int  Controls_ItemAir(void);
int  Controls_ItemPose(int h, vr_pose_t *out);
int  Controls_BinocHand(void);          // the hand that took the binoculars at a body zone; by a button: the gun hand
int  Controls_HandPose(int h, vr_pose_t *out);   // a hand's pose this frame (tracking space), 0 = not tracked
