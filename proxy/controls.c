// controls: the controllers in the game and in its menus.
//  * Buttons run game commands through Cbuf_AddText ("+cmd" is held while pressed, "a|b" runs a
//    on press and b on release, "key:NAME" sends a key to the game window).
//  * The left stick walks (added to the usercmd in CL_FinishMove's place), the right one turns
//    (snap or smooth, into cl.viewangles) and changes stance (up / down).
//  * In menus (cls.keyCatchers & UI) the right hand points at the menu screen: the UI cursor is
//    moved there (CL_MouseEvent with the difference), the trigger clicks, B goes back, A confirms.
#define _CRT_SECURE_NO_WARNINGS
#include "cod2_vr.h"
#include "controls.h"
#include "reload.h"
#include "cod2_addresses.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

#define MEM(type, addr) (*(type *)(addr))
#define DEG(x)  ((x) * (180.0f / 3.14159265f))

static struct {
    int   rightHanded;   // [Controllers] RightHanded: the hand that points in the menus and has the gun as a level starts
    float snapTurn;      // degrees per flick, 0 = smooth
    float turnSpeed;     // smooth turn, degrees per second
    float deadzone;
    int   moveStick;     // 0 = the left stick moves, 1 = the right one, -1 = the off hand's (by RightHanded)
    char  bind[BT_COUNT][64];
    char  hold[BT_COUNT][64];   // <button>Hold: held this long (HOLD_MS) runs this instead, the bind runs on a short press
    int   freeGunHand;   // [Controllers] FreeGunHand
    int   gripHolds;     // [Controllers] GripHolds: a gun is in a hand only while that hand's grip is closed, the hands start empty
    int   throwGun;      // [Controllers] ThrowGun: thrown in the air, the gun goes to the hand that catches it
    float throwGravity;  // ... how fast it falls, 1 = as a real one
    int   twoHanded;     // 1 = the off hand's grip in front of the gun hand holds the gun with both hands
    float twoHandReach;  // metres between the hands within which that grip takes the gun
    float twoHandGripHeight;   // metres the off hand holds below the barrel line
    float twoHandStab;   // held with both hands: aim steadiness, 0 .. 1
    float backHeight, hipHeight, lowerBackHeight, chestNear, waistReach, chestWidth;   // body zones, metres from the eyes ([Holsters])
    int   zoneAct[7];    // what a grip does at each body zone (ZONE_* - 1): right / left shoulder, lower back, chest, waist left / right / front (ZA_*)
    int   throwByHand;   // [Grenade] ThrowByHand
    int   pinPull;       // [Grenade] PinPull: the other hand pulls the pin
    float pinReach;      // [Grenade] PinReach: metres between the controllers
    float hapHolsters;   // vibration on reaching a body zone and taking from it, 0 .. 1
    int   objGesture;    // 1 = the back of the off hand turned to the eyes shows the objectives
    float aimSmoothing;  // seconds: the one-handed gun direction filter, 0 = off
    int   autoAds;       // 1 = aim down the sights (+speed) while the gun is at the eye
    int   pickupByHand;  // a weapon picked up takes the place of the one at that hand's shoulder (0 = of the one in use, the game's way)
    int   takeByHand;    // [Holsters] TakeByHand: the hand that takes a weapon at a shoulder keeps it and fires
    int   holsterHum;    // 1 = two taps on reaching a body zone (at most once a second), a double click on taking; 0 = one tick
    char  shortcut[4][4][64];   // [A, B, X, Y held][A, B, X, Y pressed]: a wildcard's shortcut ([Buttons] ShortcutYA ...)
} ccfg = { 1, 45.0f, 150.0f, 0.15f, -1 };

enum { ZA_NONE, ZA_PRIMARY, ZA_PRIMARYB, ZA_GRENADE, ZA_SMOKE, ZA_SWITCH, ZA_BINOC };
static const char *const g_zoneActNames[] = { "none", "primary", "primaryb", "grenade", "smokegrenade", "switch", "binocular" };
static int ZoneAct(const char *v, int def)
{
    int i;
    for (i = 0; i < (int)(sizeof(g_zoneActNames) / sizeof(g_zoneActNames[0])); i++) if (!_stricmp(v, g_zoneActNames[i])) return i;
    return def;
}

#define HOLD_MS 500

static const struct { const char *key, *def, *holdDef; } g_buttons[BT_COUNT] = {
    { "PrimaryTrigger", "+attack", "" },
    { "PrimaryGrip", "+activate", "" }, // use / pick up (as the CoD 1 mod)
    { "SecondaryTrigger", "", "" },     // aiming down the sights is the flat game's; the free hand's trigger uses things
    { "SecondaryGrip", "", "" },        // off hand: holds the gun with both hands (TwoHanded); melee is a swing (SwingMelee)
    { "A", "+gostand", "" },
    { "B", "+reload", "" },
    { "X", "+frag", "" },
    { "Y", "weapnext", "" },
    { "LeftStickClick", "vr:recenter", "+scores" },   // press: recenter, hold: objectives
    { "RightStickClick", "toggleprone", "" },
    { "Menu", "key:ESCAPE", "" },
    { "TurnStickUp", "raisestance", "" },
    { "TurnStickDown", "lowerstance", "" },
    { "TurnStickLeft", "vr:turnleft", "" },
    { "TurnStickRight", "vr:turnright", "" },
};

static vr_input_t g_in;
static int    g_gunRight = 1;        // the hand that fires now: RightHanded's until the gun changes hands (Controls_SetGunHand)
static int    g_btnDown[BT_COUNT];
static DWORD  g_btnAt[BT_COUNT];     // when a button with a hold action went down
static int    g_btnHolding[BT_COUNT];   // ... and its hold action is running
static int    g_menuBtn[8];          // menu: previous state of trigger, A, B, menu, up, down
static int    g_snapReady = 1, g_dirReady[4] = { 1, 1, 1, 1 };
static float  g_moveF, g_moveR;      // -1..1, this frame's stick
static float  g_turnRate;           // smooth turning this frame, degrees per second
static int    g_stanceChanged;
static int    g_inMenu;
static int    g_useEnt, g_useTrigWas;   // the free hand's trigger is using this entity (+activate held); its last state
static int    g_gripUseEnt, g_gripUseHand = -1;   // a grip is using this entity (as the CoD 1 mod's armed mode); which hand
static HWND   g_wnd;
static int    g_grenadeHand = -1;       // the hand holding a grenade (until its throw is done)
static int    g_throwHook;              // the game's throw is hooked (Controls_SetThrowHook)

void Controls_LoadConfig(int (*getInt)(const char *, const char *, int), float (*getFloat)(const char *, const char *, float),
                         void (*getStr)(const char *, const char *, const char *, char *, int))
{
    int i;
    char key[64];
    ccfg.rightHanded = getInt("Controllers", "RightHanded", ccfg.rightHanded);
    g_gunRight = ccfg.rightHanded = ccfg.rightHanded != 0;
    ccfg.snapTurn = getFloat("Controllers", "SnapTurn", ccfg.snapTurn);
    ccfg.turnSpeed = getFloat("Controllers", "SmoothTurnSpeed", ccfg.turnSpeed);
    ccfg.deadzone = getFloat("Controllers", "Deadzone", ccfg.deadzone);
    ccfg.moveStick = getInt("Controllers", "MoveStick", ccfg.moveStick);
    ccfg.freeGunHand = getInt("Controllers", "FreeGunHand", 1);
    ccfg.gripHolds = getInt("Controllers", "GripHolds", 1);
    ccfg.throwGun = getInt("Controllers", "ThrowGun", 1);
    ccfg.throwGravity = getFloat("Controllers", "ThrowGunGravity", 0.7f);
    if (ccfg.throwGravity < 0.2f) ccfg.throwGravity = 0.2f;
    ccfg.twoHanded = getInt("Controllers", "TwoHanded", 1);
    ccfg.twoHandReach = getFloat("Controllers", "TwoHandReach", 0.7f);
    ccfg.twoHandGripHeight = getFloat("Controllers", "TwoHandGripHeight", 0.04f);
    ccfg.twoHandStab = getFloat("Controllers", "TwoHandStabilization", 0.75f);
    if (ccfg.twoHandStab < 0) ccfg.twoHandStab = 0;
    if (ccfg.twoHandStab > 1) ccfg.twoHandStab = 1;
    ccfg.backHeight = getFloat("Holsters", "BackHeight", -0.30f);
    ccfg.hipHeight = getFloat("Holsters", "HipHeight", -0.75f);
    ccfg.lowerBackHeight = getFloat("Holsters", "LowerBackHeight", -0.70f);
    ccfg.chestNear = getFloat("Holsters", "ChestNear", -0.12f);
    ccfg.waistReach = getFloat("Holsters", "WaistReach", 0.32f);
    ccfg.chestWidth = getFloat("Holsters", "ChestWidth", 0.30f);
    {
        char v[32];
        getStr("Holsters", "RightShoulder", "primary", v, sizeof(v)); ccfg.zoneAct[0] = ZoneAct(v, ZA_PRIMARY);
        getStr("Holsters", "LeftShoulder", "primaryb", v, sizeof(v)); ccfg.zoneAct[1] = ZoneAct(v, ZA_PRIMARYB);
        getStr("Holsters", "LowerBack", "grenade", v, sizeof(v));     ccfg.zoneAct[2] = ZoneAct(v, ZA_GRENADE);
        getStr("Holsters", "Chest", "none", v, sizeof(v));            ccfg.zoneAct[3] = ZoneAct(v, ZA_NONE);
        getStr("Holsters", "WaistLeft", "smokegrenade", v, sizeof(v)); ccfg.zoneAct[4] = ZoneAct(v, ZA_SMOKE);
        getStr("Holsters", "WaistRight", "binocular", v, sizeof(v));  ccfg.zoneAct[5] = ZoneAct(v, ZA_BINOC);
        getStr("Holsters", "WaistFront", "none", v, sizeof(v));       ccfg.zoneAct[6] = ZoneAct(v, ZA_NONE);
    }
    ccfg.throwByHand = getInt("Grenade", "ThrowByHand", 1);
    ccfg.pinPull = getInt("Grenade", "PinPull", 1);
    ccfg.pinReach = getFloat("Grenade", "PinReach", 0.18f);
    ccfg.hapHolsters = getFloat("Controllers", "HapticsHolsters", getFloat("Controllers", "Haptics", 0.6f));
    ccfg.objGesture = getInt("HUD", "ObjectivesGesture", 1);
    ccfg.aimSmoothing = getFloat("Controllers", "AimSmoothing", 0.0f);
    if (ccfg.aimSmoothing < 0) ccfg.aimSmoothing = 0;
    if (ccfg.aimSmoothing > 0.5f) ccfg.aimSmoothing = 0.5f;
    ccfg.autoAds = getInt("Controllers", "AutoADS", 0);
    ccfg.holsterHum = getInt("Controllers", "HolsterHum", 1);
    ccfg.pickupByHand = getInt("Holsters", "PickupByHand", 1);
    ccfg.takeByHand = getInt("Holsters", "TakeByHand", 1);
    for (i = 0; i < BT_COUNT; i++) {
        getStr("Buttons", g_buttons[i].key, g_buttons[i].def, ccfg.bind[i], sizeof(ccfg.bind[i]));
        _snprintf(key, sizeof(key), "%sHold", g_buttons[i].key);
        getStr("Buttons", key, g_buttons[i].holdDef, ccfg.hold[i], sizeof(ccfg.hold[i]));
    }
    {
        // Shortcut<held><pressed>; the default (as the CoD 1 mod): the weapon switch on Y + A right-handed, B + X left-handed
        static const char names[] = "ABXY";
        int m, f;
        for (m = 0; m < 4; m++)
            for (f = 0; f < 4; f++) {
                int def = ccfg.rightHanded ? m == 3 && f == 0 : m == 1 && f == 2;
                ccfg.shortcut[m][f][0] = 0;
                if (m == f) continue;
                _snprintf(key, sizeof(key), "Shortcut%c%c", names[m], names[f]);
                getStr("Buttons", key, def ? "vr:switchweapon" : "", ccfg.shortcut[m][f], sizeof(ccfg.shortcut[m][f]));
            }
    }
}

int Controls_DominantHand(void) { return g_gunRight; }

// ---------------------------------------------------------------------------
// Both hands on the gun (as in the CoD 1 mod): while the off hand's grip holds the handguard,
// the barrel points from the gun hand to the off hand; an adaptive filter damps the hands'
// tremor and still follows a deliberate swing.
// ---------------------------------------------------------------------------
static vr_pose_t g_gun;             // the gun's pose this frame (Controls_GunHand)
static int    g_gunValid, g_twoHand, g_offGripWas;
static int    g_support;            // the off hand's grip closed against the gun hand (Controls_Support)
static int    g_magHold;            // g_twoHand, by the magazine (Reload_MagInReach): where that hand is from the gun's, left and up
static float  g_magAt[2];
static int    g_magNear;            // ... too near for a line along the barrel (Reload_MagNear): the gun turns with g_magDir, the way to that hand
static float  g_magDir[3];          // in the gun hand's axes
#define SUPPORT_REACH 0.13f         // metres between the controllers
static float  g_fwdSmooth[3];
static int    g_smoothInit;
static int    g_aimInit;            // the one-handed AimSmoothing filter has a direction (restarted after both hands)

static float Norm(float v[3])
{
    float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (len > 1e-6f) { v[0] /= len; v[1] /= len; v[2] /= len; }
    return len;
}

static void Cross3(const float a[3], const float b[3], float o[3])
{
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}

// Would the off hand at o take the gun held at d by the handguard: in front of the gun hand,
// within TwoHandReach and close to the barrel's line (20 cm).
static int OffHandOnGun(const vr_pose_t *d, const vr_pose_t *o)
{
    float f[3], dist, dot;
    int i;
    for (i = 0; i < 3; i++) f[i] = o->pos[i] + d->axis[2][i] * ccfg.twoHandGripHeight - d->pos[i];
    dist = Norm(f);
    dot = f[0] * d->axis[0][0] + f[1] * d->axis[0][1] + f[2] * d->axis[0][2];
    if (dist > ccfg.twoHandReach || dot < 0.3f) return 0;
    return dist * sqrtf(1.0f - (dot > 1.0f ? 1.0f : dot * dot)) <= 0.2f;
}

static float HandsApart(const vr_pose_t *a, const vr_pose_t *b)
{
    float d[3];
    int i;
    for (i = 0; i < 3; i++) d[i] = a->pos[i] - b->pos[i];
    return sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// The free hand belongs to a manual reload. Not while a hand has a grenade: its throw and its pin come first.
static int ReloadHand(void) { return g_grenadeHand < 0 && !VR_Vehicle() && Reload_WantsOffHand(); }

// From the gun hand's controller to the point of the barrel's line the off hand holds.
static void HoldLine(const vr_pose_t *d, const vr_pose_t *o, float f[3])
{
    int i;
    if (g_magHold && g_magNear) {
        // the least turn that takes the way to the other hand from where it was to where it is, done to the barrel
        float v[3], w[3], x[3], y[3], c, k;
        for (i = 0; i < 3; i++) {
            v[i] = o->pos[i] - d->pos[i];
            w[i] = d->axis[0][i] * g_magDir[0] + d->axis[1][i] * g_magDir[1] + d->axis[2][i] * g_magDir[2];
        }
        memcpy(f, d->axis[0], sizeof(w));
        if (Norm(v) < 0.05f) return;
        c = v[0] * w[0] + v[1] * w[1] + v[2] * w[2];
        if (c < -0.9f) return;
        Cross3(w, v, x);
        Cross3(x, d->axis[0], y);
        k = (x[0] * f[0] + x[1] * f[1] + x[2] * f[2]) / (1.0f + c);
        for (i = 0; i < 3; i++) f[i] = f[i] * c + y[i] + x[i] * k;
        return;
    }
    for (i = 0; i < 3; i++) {
        f[i] = o->pos[i] - d->pos[i];
        f[i] -= g_magHold ? d->axis[1][i] * g_magAt[0] + d->axis[2][i] * g_magAt[1] : -d->axis[2][i] * ccfg.twoHandGripHeight;
    }
}

// The off hand on the magazine: the gun stays as it is at that moment, and turns with both hands from there.
static int HoldMag(const vr_pose_t *d, const vr_pose_t *o)
{
    float v[3];
    int i;
    for (i = 0; i < 3; i++) v[i] = o->pos[i] - d->pos[i];
    g_magNear = Reload_MagNear();
    if (g_magNear) {
        for (i = 0; i < 3; i++) g_magDir[i] = v[0] * d->axis[i][0] + v[1] * d->axis[i][1] + v[2] * d->axis[i][2];
        if (Norm(g_magDir) < 0.08f) return 0;
    } else if (v[0] * d->axis[0][0] + v[1] * d->axis[0][1] + v[2] * d->axis[0][2] < 0.08f) return 0;
    for (i = 0; i < 2; i++) g_magAt[i] = v[0] * d->axis[i + 1][0] + v[1] * d->axis[i + 1][1] + v[2] * d->axis[i + 1][2];
    g_twoHand = g_magHold = 1;
    g_smoothInit = 0;
    return 1;
}

#define REGRIP_SECS 0.6f        // the gun taken a little beside its grip: how slowly that goes
static float  g_regripSecs = REGRIP_SECS;
static float  g_regrip[3];          // from the gun hand's controller to the grip it took, until it is gone
static void HoldGun(int dom, int off, float dt)
{
    vr_pose_t held = g_in.hand[dom];   // the gun hand, at the grip it took
    const vr_pose_t *d = &held, *o = &g_in.hand[off];
    int gripDown = g_in.grip[off] > (g_twoHand ? 0.35f : 0.65f), i, stay = Reload_TakeHold();
    float f[3], l[3], up[3];
    g_gunValid = g_in.handValid[dom];
    if (!g_gunValid) { g_twoHand = g_support = 0; g_offGripWas = gripDown; g_aimInit = 0; return; }
    for (i = 0; i < 3; i++) { g_regrip[i] *= expf(-dt / g_regripSecs); held.pos[i] += g_regrip[i]; }
    g_gun = *d;
    // a grenade in the gun hand: there is no gun to hold (the other hand's grip is on the pin)
    if (g_grenadeHand == dom) { g_twoHand = g_support = 0; g_offGripWas = gripDown; }
    // taken at the press only: a grip pressed away from the gun is the off hand's own button (melee)
    if (!ccfg.twoHanded || VR_Vehicle() || !g_in.handValid[off] || !gripDown || ReloadHand()) g_twoHand = g_support = 0;
    else if (stay && !g_twoHand && !g_support && HoldMag(d, o)) ;
    else if (!g_offGripWas && !g_twoHand && !g_support && Reload_MagInReach() && HoldMag(d, o)) XR_Haptic(off, 0.4f, 30);
    else if (!g_offGripWas && !g_twoHand && !g_support && HandsApart(d, o) < SUPPORT_REACH) {
        // beside the gun hand, as a pistol is held in both hands: too near for the line between the hands to aim
        g_support = 1;
        XR_Haptic(off, 0.4f, 30);
    } else if (!g_offGripWas && !g_twoHand && !g_support && OffHandOnGun(d, o)) {
        g_twoHand = 1;
        g_smoothInit = 0;
        XR_Haptic(off, 0.4f, 30);
    }
    if (g_twoHand) g_aimInit = 0;
    else g_magHold = 0;
    g_offGripWas = gripDown;
    if (!g_twoHand) {
        // one hand: AimSmoothing, a plain filter of the barrel's direction and its up (steadier aim, a little lag)
        static float fwd[3], upS[3];
        float a;
        if (ccfg.aimSmoothing <= 0 || dt <= 0) { g_aimInit = 0; return; }
        if (!g_aimInit) { memcpy(fwd, d->axis[0], sizeof(fwd)); memcpy(upS, d->axis[2], sizeof(upS)); g_aimInit = 1; }
        a = 1.0f - expf(-dt / ccfg.aimSmoothing);
        for (i = 0; i < 3; i++) { fwd[i] += (d->axis[0][i] - fwd[i]) * a; upS[i] += (d->axis[2][i] - upS[i]) * a; }
        memcpy(f, fwd, sizeof(f));
        if (Norm(f) < 1e-3f) return;
        Cross3(upS, f, l);
        if (Norm(l) < 1e-3f) return;
        Cross3(f, l, up);
        for (i = 0; i < 3; i++) { g_gun.axis[0][i] = f[i]; g_gun.axis[1][i] = l[i]; g_gun.axis[2][i] = up[i]; }
        return;
    }
    HoldLine(d, o, f);
    if (Norm(f) < 0.05f) return;
    if (ccfg.twoHandStab > 0) {
        // small motions (tremor) damped a lot; the further the gun turns from where it is steadied,
        // the quicker it follows
        float ang = 0, k, tau, a;
        if (g_smoothInit) {
            float c = f[0] * g_fwdSmooth[0] + f[1] * g_fwdSmooth[1] + f[2] * g_fwdSmooth[2];
            ang = c >= 1.0f ? 0.0f : DEG(acosf(c < -1.0f ? -1.0f : c));
        } else {
            memcpy(g_fwdSmooth, f, sizeof(f));
            g_smoothInit = 1;
        }
        k = ang / 6.0f;
        if (k > 1) k = 1;
        tau = ccfg.twoHandStab * 0.18f * (1.0f - k) + 0.01f * k;
        a = dt > 0 ? 1.0f - expf(-dt / tau) : 0.0f;
        for (i = 0; i < 3; i++) g_fwdSmooth[i] += (f[i] - g_fwdSmooth[i]) * a;
        memcpy(f, g_fwdSmooth, sizeof(f));
        Norm(f);
    }
    // the gun hand's roll is kept: up = its up made perpendicular to the barrel
    Cross3(d->axis[2], f, l);           // left = up x forward
    if (Norm(l) < 1e-3f) return;
    Cross3(f, l, up);                   // up = forward x left
    for (i = 0; i < 3; i++) { g_gun.axis[0][i] = f[i]; g_gun.axis[1][i] = l[i]; g_gun.axis[2][i] = up[i]; }
}

// ---------------------------------------------------------------------------
// The gun hand let go ([Controllers] FreeGunHand). While the other hand holds the gun too (handguard, magazine, or against the
// gun hand), the gun hand's grip button decides: closed it has the gun, opened it is free at once, before it has moved, so the
// gun is not dragged along; the gun then stays in the other hand as it was held. It is taken again by a grip closed (or the
// trigger pressed) at its grip, never by coming near, and it does not jump into the hand: the way between them goes slowly.
// A gun held without that button ever closed is let go by going away from it. When the other hand opens meanwhile, the gun goes
// to the player's back: a grip at a shoulder takes it, as it takes any weapon.
// ---------------------------------------------------------------------------
#define TAKE_REACH  0.14f       // metres from the grip: where a press takes it
#define DROP_SECS   0.25f       // the other hand open this long: dropped (a grip that slips is not)
#define EASE_SECS   0.12f
#define HELD_N      64
static void   Cbuf(const char *text);
static int    g_gunIn;
static int    g_gunWeapon;          // the weapon it was
static vr_pose_t g_offRel;          // GUN_OFF: the gun from the off hand's controller, in its axes
static struct { float t, apart; vr_pose_t rel; } g_held[HELD_N];   // how both hands held it, the last moments
static int    g_heldN;              // samples since both have it
static float  g_heldT, g_apart, g_apartV[3];   // seconds; the way between the hands, slowly followed
static float  g_easeT;              // from g_easeFrom to where the gun is now
static vr_pose_t g_easeFrom;
static float  g_openT;
// At a fixed machine gun (Controls_Turret, TurretControls)
static struct {
    int   on, hold, closed[2];   // the hands that hold it (bits), the hands closed
    int   fire, use, used;       // +attack, +activate held; the stick pushed since before the gun, or already told to leave
    int   own, pushed;           // a hand took it: with none left on it, it is left; the stick leaves it
    float push, t, idle;         // seconds the move stick is pushed; at the gun; with no hand on it
    float useT;
} g_tc;
static int    g_gripUseWas[2];      // GripUse: each hand's grip the frame before
static int    g_gripHad;            // while both have it, the gun hand closed: 1 = its grip button, 2 = its fingers only (sensors)
static int    g_domGripEaten;       // the gun hand's grip took the gun: nothing else until it opens
static int    g_domGripWas, g_domTrigWas;   // the gun hand's grip and trigger the frame before
static int    g_offGripEaten;       // the free hand's grip was closed as the gun left that hand: nothing until it opens
static int    g_trigEaten[2];       // likewise a trigger held as the gun changed hands: no shot, no use
static int    g_notDrawn;           // frames since the view weapon was drawn

int  Controls_GunIn(void) { return g_tc.on ? GUN_AWAY : g_gunIn; }
static DWORD  g_drawnAt;
static float  g_closedT[2];         // seconds each grip has been closed, 0 = open
static int    g_unseen = 1;         // GripHolds: GUN_DOM only because no view weapon is drawn (a turret, a vehicle): no hand had it
static void   GunTo(int where, const char *why);

// [Controllers] GripHolds: the hands are empty until one takes a gun, and it has it only while its grip is closed. (the scenes of
// the reload's simulation are written for a gun that stays in the hand)
static int Holds(void) { return ccfg.gripHolds && !Reload_SimOn() && !VR_Vehicle(); }   // (driving, the hand aims open or closed)

void Controls_GunDrawn(void)
{
    g_notDrawn = 0;
    g_drawnAt = GetTickCount();
    if (g_unseen && Holds() && g_gunIn == GUN_DOM) GunTo(GUN_AWAY, "drawn again, in no hand");   // (before it is seen in the hand)
}

// p in o's axes, from o
static void PoseFrom(const vr_pose_t *o, const vr_pose_t *p, vr_pose_t *r)
{
    float d[3];
    int i, j;
    for (i = 0; i < 3; i++) d[i] = p->pos[i] - o->pos[i];
    for (i = 0; i < 3; i++) {
        r->pos[i] = d[0] * o->axis[i][0] + d[1] * o->axis[i][1] + d[2] * o->axis[i][2];
        for (j = 0; j < 3; j++) r->axis[j][i] = p->axis[j][0] * o->axis[i][0] + p->axis[j][1] * o->axis[i][1] + p->axis[j][2] * o->axis[i][2];
    }
}

static void PoseOn(const vr_pose_t *o, const vr_pose_t *r, vr_pose_t *p)
{
    int i, j;
    for (i = 0; i < 3; i++) {
        p->pos[i] = o->pos[i] + o->axis[0][i] * r->pos[0] + o->axis[1][i] * r->pos[1] + o->axis[2][i] * r->pos[2];
        for (j = 0; j < 3; j++) p->axis[j][i] = o->axis[0][i] * r->axis[j][0] + o->axis[1][i] * r->axis[j][1] + o->axis[2][i] * r->axis[j][2];
    }
}

static int GunWeapon(void)
{
    BYTE *ps = VR_PlayerClient();
    return ps ? MEM(int, ps + PS_OFS_weapon) : 0;
}

static void GunTo(int where, const char *why)
{
    g_unseen = 0;
    if (g_gunIn == where) return;
    Log("gun: %s (%s)", where == GUN_DOM ? "in the gun hand" : where == GUN_OFF ? "in the other hand, the gun hand is free" : where == GUN_AIR ? "in the air" : "on the back, both hands are free", why);
    g_easeFrom = g_gun;
    g_easeT = where >= GUN_AWAY || g_gunIn == GUN_AWAY ? 0 : EASE_SECS;
    g_gunIn = where;
    g_gunWeapon = GunWeapon();
    g_heldN = 0;
    g_openT = 0;
    g_gripHad = 0;
    g_notDrawn = 0;
    if (where != GUN_DOM && g_btnDown[BT_PTRIGGER]) Cbuf("-attack\n");
    if (where != GUN_DOM) memset(g_regrip, 0, sizeof(g_regrip));
    if (where >= GUN_AWAY) g_twoHand = g_support = g_magHold = 0;
    if (where == GUN_AWAY) Reload_GunDropped();
}

void Controls_SimHand(int right)
{
    ccfg.rightHanded = g_gunRight = right;
    if (Reload_SimTime() < 0 && g_gunIn != GUN_DOM) GunTo(GUN_DOM, "the next scene");
}

// Its fingers off the controller: 1, round it: 0, not known: -1.
static int HandOpen(int h)
{
    float s = 0;
    int f;
    if (!g_in.fingersValid[h]) return -1;
    for (f = 1; f < 4; f++) s += g_in.fingers[h].b[f][0] + g_in.fingers[h].b[f][1];
    return s < 6 * 30.0f;
}

// Both hands have the gun: has the gun hand just gone away from it?
static int GunHandLeaves(int dom, int off, float dt)
{
    const vr_pose_t *d = &g_in.hand[dom], *o = &g_in.hand[off];
    vr_pose_t r;
    float apart = HandsApart(d, o), a = 1.0f - expf(-dt / 1.2f), side = 0, along;
    int i, k, open = HandOpen(dom);
    if (!g_heldN) g_gripHad = 0;
    if (Holds()) {   // the grip alone decides, whatever the trigger does
        if (g_closedT[dom] > 0) return 0;
        PoseFrom(o, &g_gun, &g_offRel);
        return 2;
    }
    if (g_in.grip[dom] > 0.65f) g_gripHad = 1;
    else if (!g_gripHad && open == 0) g_gripHad = 2;
    if (g_gripHad && g_in.grip[dom] < 0.35f && g_in.trigger[dom] < 0.35f && (g_gripHad == 1 || open > 0)) {
        PoseFrom(o, &g_gun, &g_offRel);
        Log("gun: the gun hand opened (%s)", g_gripHad == 1 ? "its grip" : "its fingers");
        return 2;
    }
    PoseFrom(o, d, &r);
    if (!g_heldN) { g_heldT = 0; g_apart = apart; memcpy(g_apartV, r.pos, sizeof(g_apartV)); }
    g_heldT += dt;
    along = apart - g_apart;
    for (i = 0; i < 3; i++) side += (r.pos[i] - g_apartV[i]) * (r.pos[i] - g_apartV[i]);
    side = sqrtf(side);
    if (g_heldT > 0.3f && g_in.grip[dom] < 0.35f && g_in.trigger[dom] < 0.35f &&
        (fabsf(along) > (open > 0 ? 0.045f : 0.09f) || side > (open > 0 ? 0.09f : 0.16f))) {
        // the gun as it was before the hand began to go (it follows that hand until now)
        for (k = 1; k < HELD_N && k < g_heldN; k++) {
            int n = (g_heldN - k) % HELD_N;
            g_offRel = g_held[n].rel;
            if (g_heldT - g_held[n].t > 0.6f || (g_heldT - g_held[n].t > 0.1f && fabsf(g_held[n].apart - g_apart) < 0.015f)) break;
        }
        Log("gun: the gun hand leaves the grip, %.0f cm nearer or farther, %.0f cm in all, fingers %s", along * 100, side * 100, open < 0 ? "not known" : open ? "open" : "closed");
        return 1;
    }
    g_apart += along * a;
    for (i = 0; i < 3; i++) g_apartV[i] += (r.pos[i] - g_apartV[i]) * a;
    k = g_heldN++ % HELD_N;
    g_held[k].t = g_heldT;
    g_held[k].apart = apart;
    PoseFrom(o, &g_gun, &g_held[k].rel);
    return 0;
}

// ---------------------------------------------------------------------------
// The gun thrown in the air ([Controllers] ThrowGun). The hand that holds it alone opens its grip while it goes up: the gun leaves
// with that hand's speed, keeps its direction so that it can be caught, and falls. A grip closed on it catches it, and that hand is
// the gun hand from then on (Controls_SetGunHand). On the ground it goes to the player's back, as a gun let go of does. All of it
// in tracking space: the gun goes along with a player who walks or turns.
// ---------------------------------------------------------------------------
#define TOSS_UP      1.2f       // m/s upwards: slower, the grip just opens (the gun stays in the gun hand, or is dropped by the other one)
#define TOSS_HELD    0.35f      // seconds the grip has held it: the gun just taken from the shoulder is not thrown by the same movement
#define TOSS_SECS    3.0f       // no ground found: on the back
#define CATCH_REACH  0.18f      // metres from the gun, from 10 cm behind its grip to 35 cm before it
#define CATCH_EARLY  0.25f      // seconds: a grip closed a little before the gun is there catches it too
#define CATCH_SECS   0.12f      // how fast the grip comes to the hand
#define CATCH_TRIGGER 0.25f     // seconds: g_caughtT
#define FLOOR_STEEP  0.6f       // the up of what it touches: more is the ground, less is a wall
static float  g_tossVel[3], g_tossT;
static int    g_tossNear[2];        // that hand can catch it (a tick)
static int    g_gunFell;
static float  g_caughtT;            // seconds left in which a trigger closed along with the grip that caught it is no shot
static void   ThrowVelocity(int h, float out[3]);
static int    AtWeaponZone(int h);
static int    ZoneAction(int zone);
static int    g_zoneGrip[2];

int Controls_GunFell(void) { int f = g_gunFell; g_gunFell = 0; return f; }

// Hand h has just opened, its grip closed for held seconds until now: does the gun leave it? (GripHolds: at any speed, it falls)
static int Toss(int h, float held)
{
    float v[3];
    if (!ccfg.throwGun || !ccfg.freeGunHand || Reload_SimOn() || held <= 0 || (!Holds() && held < TOSS_HELD) || g_grenadeHand >= 0 || g_gripUseHand == h || Reload_HandBusy() || VR_Vehicle()) return 0;
    if ((MEM(int, ADDR_cls_keyCatchers) & KEYCATCH_UI) || GetTickCount() - g_drawnAt > 200) return 0;   // (a turret, a vehicle: no gun in the hands)
    if (VR_BinocHand() >= 0 || g_zoneGrip[h] == ZA_BINOC) return 0;   // it opens to put the binoculars away
    ThrowVelocity(h, v);
    if (!Holds() && v[2] < TOSS_UP) return 0;
    GunTo(GUN_AIR, h ? "thrown by the right hand" : "thrown by the left hand");
    Log("gun: thrown at %.1f %.1f %.1f m/s", v[0], v[1], v[2]);
    memcpy(g_tossVel, v, sizeof(v));
    g_tossT = 0;
    g_tossNear[h] = 1; g_tossNear[1 - h] = 0;
    return 1;
}

// GripHolds: hand h, which had the gun alone, is open. At a shoulder the gun is put there, anywhere else it leaves the hand as it
// moves and falls; where it cannot fly (held = 0: nobody saw the hand open, a menu was up) it goes straight to the back.
static void LetGo(int h, float held)
{
    if (held > 0 && AtWeaponZone(h)) {
        XR_Haptic(h, 0.5f, 40);
        GunTo(GUN_AWAY, "put back at the shoulder");
    } else if (!Toss(h, held)) GunTo(GUN_AWAY, h ? "the right hand is open" : "the left hand is open");
}

// From a hand to the gun in the air.
static float GunReach(const float p[3])
{
    float d[3], s;
    int i;
    for (i = 0; i < 3; i++) d[i] = p[i] - g_gun.pos[i];
    s = d[0] * g_gun.axis[0][0] + d[1] * g_gun.axis[0][1] + d[2] * g_gun.axis[0][2];
    s = s < -0.10f ? -0.10f : s > 0.35f ? 0.35f : s;
    for (i = 0; i < 3; i++) d[i] -= g_gun.axis[0][i] * s;
    return sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// A thing in the air, one frame of its way. 1 = it touched the ground.
static int FlyStep(float pos[3], float vel[3], float dt)
{
    float to[3], n[3], f;
    int i;
    vel[2] -= 9.81f * ccfg.throwGravity * dt;
    for (i = 0; i < 3; i++) to[i] = pos[i] + vel[i] * dt;
    f = VR_TossPath(pos, to, n);
    if (f >= 1.0f) memcpy(pos, to, sizeof(to));
    else if (n[2] > FLOOR_STEEP) return 1;
    else {   // a wall, a ceiling: it comes off it a little; started inside one: it only falls
        float into = n[0] * vel[0] + n[1] * vel[1] + n[2] * vel[2];
        if (n[0] * n[0] + n[1] * n[1] + n[2] * n[2] < 0.5f) { vel[0] = vel[1] = 0; pos[2] = to[2]; }
        else if (into < 0) for (i = 0; i < 3; i++) vel[i] -= 1.2f * into * n[i];
    }
    return 0;
}

// The gun in the air, one frame. 1 = the gun hand has it again.
static int FlyGun(float dt)
{
    float best = CATCH_REACH;
    int h, i, by = -1;
    if (MEM(int, ADDR_cls_keyCatchers) & KEYCATCH_UI) return 0;   // the game waits
    if (dt > 0.05f) dt = 0.05f;
    g_tossT += dt;
    for (h = 0; h < 2; h++) {
        float d = g_in.handValid[h] ? GunReach(g_in.hand[h].pos) : 9.0f;
        if (d > CATCH_REACH + 0.05f) g_tossNear[h] = 0;
        else if (d < CATCH_REACH && !g_tossNear[h]) { g_tossNear[h] = 1; XR_Haptic(h, 0.25f, 20); }
        if (d < best && g_closedT[h] > 0 && g_closedT[h] < CATCH_EARLY) { best = d; by = h; }
    }
    if (by >= 0) {
        const char *why = by ? "caught by the right hand" : "caught by the left hand";
        Log("gun: %s, %.0f cm from it, %.2f s in the air", why, best * 100, g_tossT);
        for (i = 0; i < 3; i++) g_regrip[i] = g_gun.pos[i] - g_in.hand[by].pos[i];
        g_regripSecs = CATCH_SECS;
        g_caughtT = CATCH_TRIGGER;
        g_trigEaten[by] = 1;
        XR_Haptic(by, 0.7f, 50);
        if (by != g_gunRight) { Controls_SetGunHand(by, why); return 0; }   // in that hand as the next frame starts
        GunTo(GUN_DOM, why);
        g_domGripEaten = g_domGripWas = g_domTrigWas = 1;
        g_offGripWas = 1;
        g_smoothInit = g_aimInit = 0;
        return 1;
    }
    if (FlyStep(g_gun.pos, g_tossVel, dt)) {
        g_gunFell = 1;
        GunTo(GUN_AWAY, "it touched the ground");
        return 0;
    }
    if (g_tossT > TOSS_SECS) GunTo(GUN_AWAY, "no ground under it");
    return 0;
}

static void UpdateGunPose(int dom, int off, float dt)
{
    int grip = g_in.handValid[dom] && g_in.grip[dom] > (g_domGripWas ? 0.35f : 0.65f), trig = g_in.handValid[dom] && g_in.trigger[dom] > (g_domTrigWas ? 0.35f : 0.65f);
    int gripPress = grip && !g_domGripWas, trigPress = trig && !g_domTrigWas, i;
    float opened[2];   // a grip that opens now: how long it was closed
    BYTE *ps = VR_PlayerClient();
    int ui = (MEM(int, ADDR_cls_keyCatchers) & KEYCATCH_UI) != 0;
    g_domGripWas = grip; g_domTrigWas = trig;
    if (!grip) g_domGripEaten = 0;
    if (g_caughtT > 0) { g_caughtT -= dt; g_trigEaten[dom] = 1; }
    for (i = 0; i < 2; i++) {
        opened[i] = 0;
        if (!g_in.handValid[i]) continue;
        if (g_in.grip[i] > (g_closedT[i] > 0 ? 0.35f : 0.65f)) g_closedT[i] += dt > 0 ? dt : 1e-4f;
        else { opened[i] = g_closedT[i]; g_closedT[i] = 0; }
    }
    if (VR_Vehicle()) {   // the hand aims the vehicle's gun, its grip closed or not: the usual hand, as no hand has a weapon
        if (g_gunIn != GUN_DOM) GunTo(GUN_DOM, "in a vehicle");
        g_unseen = 1;     // on foot again: in no hand
        if (g_gunRight != ccfg.rightHanded) Controls_SetGunHand(ccfg.rightHanded, "in a vehicle");
    }
    if (Holds() && !ps) { GunTo(GUN_AWAY, "no level: the hands are empty"); g_notDrawn = 0; }
    else if (g_gunIn != GUN_DOM) {
        // another weapon in use, or none drawn for a while (a turret, a vehicle, a ladder): back to the usual
        if ((MEM(int, ADDR_cls_keyCatchers) & KEYCATCH_UI) || (ps && MEM(int, ps + PS_OFS_pmFlags) & PMF_BINOCULARS)) g_notDrawn = 0;
        if (Holds()) {
            if (GunWeapon() != g_gunWeapon) {   // changed by a button or by the game: it stays in the hand that is closed, or on the back
                g_gunWeapon = GunWeapon();
                if (g_gunIn == GUN_OFF && g_closedT[off] > 0) Controls_SetGunHand(off, "another weapon, in the hand that is closed");
                else GunTo(GUN_AWAY, "another weapon");
            } else if (++g_notDrawn > 60) {
                GunTo(GUN_DOM, "it is not drawn");
                g_unseen = 1;
                g_twoHand = g_support = 0;
            }
        } else if (!ps || GunWeapon() != g_gunWeapon || ++g_notDrawn > 60) {
            GunTo(GUN_DOM, !ps ? "no level" : GunWeapon() != g_gunWeapon ? "another weapon" : "it is not drawn");
            g_twoHand = g_support = 0;
        }
    }
    if (g_gunIn == GUN_AIR) {
        g_gunValid = 1;
        if (!FlyGun(dt)) return;
    }
    if (g_gunIn == GUN_DOM) {
        HoldGun(dom, off, dt);
        if (!Holds() && g_gunValid && ps && !g_twoHand && !g_support && opened[dom] > 0 && Toss(dom, opened[dom])) return;
        if (!g_gunValid) { g_heldN = 0; g_easeT = 0; return; }
        if (Holds() && ps && !ui && g_closedT[dom] <= 0 && GetTickCount() - g_drawnAt <= 200 && !(ccfg.freeGunHand && (g_twoHand || g_support))) {
            LetGo(dom, opened[dom]);   // (held by the other hand too: it stays in that one, below)
            return;
        }
        if (!ccfg.freeGunHand || !(g_twoHand || g_support) || g_grenadeHand >= 0 || !g_in.handValid[off] || !ps || dt <= 0) g_heldN = 0;
        else if ((i = GunHandLeaves(dom, off, dt)) != 0) {
            GunTo(GUN_OFF, i == 2 ? "the gun hand let go" : "the gun hand went away");
            if (i == 2) g_easeT = 0;   // it is where it was
        }
    } else if (g_gunIn == GUN_AWAY) {
        g_gunValid = g_in.handValid[dom];
        if (g_gunValid) g_gun = g_in.hand[dom];
        g_twoHand = g_support = 0;
        g_offGripWas = g_in.grip[off] > 0.35f;
        g_aimInit = 0;
        return;
    }
    if (g_gunIn == GUN_OFF) {
        float far1;
        int busy = Reload_HandBusy() || g_grenadeHand >= 0, held = !g_in.handValid[off] || g_in.grip[off] > 0.35f;
        g_gunValid = 1;
        if (g_in.handValid[off]) PoseOn(&g_in.hand[off], &g_offRel, &g_gun);   // (not tracked for a moment: it stays where it was)
        far1 = g_in.handValid[dom] ? HandsApart(&g_in.hand[dom], &g_gun) : 9.0f;
        g_openT = held ? 0 : g_openT + dt;
        if (Holds()) {
            if (ui) return;
            if (!held && !busy && !(grip && far1 < TAKE_REACH)) { LetGo(off, opened[off]); return; }
        } else if (!held && !busy && opened[off] > 0 && Toss(off, opened[off])) return;
        if (!busy && far1 < TAKE_REACH && ((gripPress && !Reload_BoltNear()) || (trigPress && !Holds()) || !held)) {
            if (grip) g_domGripEaten = 1;
            XR_Haptic(dom, 0.4f, 30);
            GunTo(GUN_DOM, gripPress ? "its grip closed" : trigPress ? "the trigger" : "the other hand let go");
            Log("gun: taken %.0f cm from its grip", far1 * 100);
            for (i = 0; i < 3; i++) g_regrip[i] = g_gun.pos[i] - g_in.hand[dom].pos[i];
            g_regripSecs = REGRIP_SECS;
            g_smoothInit = 0;
            g_offGripWas = 1;
        } else if (g_openT > DROP_SECS) {
            XR_Haptic(off, 0.3f, 30);
            GunTo(GUN_AWAY, "the other hand let go");
            return;
        }
    }
    if (g_easeT > 0) {   // from the one hold to the other
        float w = g_easeT / EASE_SECS, f[3], l[3], u[3];
        for (i = 0; i < 3; i++) {
            if (g_gunIn == GUN_OFF) g_gun.pos[i] += (g_easeFrom.pos[i] - g_gun.pos[i]) * w;   // (taken again: g_regrip does it)
            f[i] = g_gun.axis[0][i] + (g_easeFrom.axis[0][i] - g_gun.axis[0][i]) * w;
            u[i] = g_gun.axis[2][i] + (g_easeFrom.axis[2][i] - g_gun.axis[2][i]) * w;
        }
        g_easeT -= dt;
        Cross3(u, f, l);
        if (Norm(f) > 0.1f && Norm(l) > 0.1f) {
            Cross3(f, l, u);
            memcpy(g_gun.axis[0], f, sizeof(f)); memcpy(g_gun.axis[1], l, sizeof(l)); memcpy(g_gun.axis[2], u, sizeof(u));
        }
    }
}

int Controls_GunHand(vr_pose_t *out)
{
    if (!g_in.active || !g_gunValid) return 0;
    *out = g_gun;
    return 1;
}

int Controls_Active(void) { return g_in.active; }
int Controls_TwoHanded(void) { return g_in.active && g_gunValid && g_twoHand; }
const finger_bends_t *Controls_Fingers(int h) { return g_in.active && g_in.handValid[h] && g_in.fingersValid[h] ? &g_in.fingers[h] : NULL; }
int Controls_MagHold(void) { return Controls_TwoHanded() && g_magHold; }
int Controls_Support(void) { return g_in.active && g_gunValid && g_support; }
void Controls_HandInput(int h, float *grip, float *trigger)
{
    int on = g_in.active && g_in.handValid[h];
    *grip = on ? g_in.grip[h] : 0;
    *trigger = on ? g_in.trigger[h] : 0;
}

float Controls_MoveAmount(void) { float m = sqrtf(g_moveF * g_moveF + g_moveR * g_moveR); return m > 1 ? 1 : m; }
float Controls_TurnRate(void) { return g_turnRate; }
int   Controls_StanceChanged(void) { int c = g_stanceChanged; g_stanceChanged = 0; return c; }

// Which stick moves you: MoveStick, or the off hand's.
static int MoveHand(void)
{
    if (ccfg.moveStick == 0 || ccfg.moveStick == 1) return ccfg.moveStick;
    return ccfg.rightHanded ? 0 : 1;
}

// +1 = the action turns right, -1 = left, 0 = an ordinary action
static int TurnOf(const char *cmd)
{
    if (!_stricmp(cmd, "vr:turnright")) return 1;
    if (!_stricmp(cmd, "vr:turnleft")) return -1;
    return 0;
}

void Controls_SetWindow(HWND w) { g_wnd = w; }

// Cbuf_AddText takes the text in EAX.
static void Cbuf(const char *text)
{
    DWORD fn = ADDR_Cbuf_AddText;
    __asm {
        mov eax, text
        call fn
    }
}

// key: the game's key number (Quake 3 numbering: the ASCII ones are the character), 0 = by window message only
static const struct { const char *name; int vk, key; } g_keys[] = {
    { "ESCAPE", VK_ESCAPE, 27 }, { "ENTER", VK_RETURN, 13 }, { "TAB", VK_TAB, 9 }, { "SPACE", VK_SPACE, 32 },
    { "UPARROW", VK_UP, 0 }, { "DOWNARROW", VK_DOWN, 0 }, { "LEFTARROW", VK_LEFT, 0 }, { "RIGHTARROW", VK_RIGHT, 0 },
    { "BACKSPACE", VK_BACK, 127 },
};

// Sys_QueEvent(time in EAX, type, value, value2, ptrLength, ptr): a key event straight into the
// engine's queue (type 1, as the window procedure queues them: 0x45217e), like the CoD 1 mod's
// QueueEvent. Window messages only arrive when the game's window takes the keyboard, which it
// does not while the player is in the headset (the Menu button did not open the menu).
static void QueueKey(int key, int down)
{
    DWORD fn = ADDR_Sys_QueEvent;
    __asm {
        push 0
        push 0
        push down
        push key
        push 1
        xor eax, eax
        call fn
        add esp, 20
    }
}

// The game reads the keyboard from its window's messages (scan code in lParam).
static void SendKey(int vk, int down)
{
    UINT sc = MapVirtualKeyA(vk, 0);
    LPARAM lp = 1 | (sc << 16) | (down ? 0 : (3u << 30));
    if (vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT) lp |= 1 << 24;   // extended keys
    if (g_wnd) PostMessageA(g_wnd, down ? WM_KEYDOWN : WM_KEYUP, vk, lp);
}

static void SendClick(int down)
{
    if (g_wnd) PostMessageA(g_wnd, down ? WM_LBUTTONDOWN : WM_LBUTTONUP, down ? MK_LBUTTON : 0, 0);
}

static void MenuButtonStates(int now[6]);
static void MoveCursorTo(int x, int y);

void Controls_Command(const char *text) { Cbuf(text); }

// A loading screen or a video (no world, no menu; the controllers are read by the keep-alive thread then): the game goes
// on at a click (ClickToContinue posts WM_LBUTTONDOWN itself), Enter for a video that takes a key. The press may still
// be held as the level comes up: it acts there only once released, as leaving a menu.
void Controls_SkipCinematic(void)
{
    __try {
        ((void (__cdecl *)(void))ADDR_SCR_StopCinematic)();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("cinematic: fault while stopping it");
    }
}

void Controls_ScreenPress(void)
{
    if (MEM(int, ADDR_cls_keyCatchers) & KEYCATCH_UI) {
        // a menu (pregame.menu's full-screen button, "click to start the mission"): the cursor moved to the middle first,
        // so the button under it has the focus a click needs
        MoveCursorTo(321, 241);
        MoveCursorTo(320, 240);
    }
    SendClick(1); SendClick(0);
    QueueKey(13, 1); QueueKey(13, 0);
    g_inMenu = 1;
    MenuButtonStates(g_menuBtn);   // a trigger still held is not a second click
}

static int g_scoresHeld;   // +scores is held (a button or the watch gesture): the objectives are up

static void RunCommand(const char *bind, int down)
{
    char cmd[80];
    const char *bar;
    if (!bind[0]) return;
    // the gun hand is not on the gun: no shot, no reload
    if (down && g_gunIn != GUN_DOM && g_grenadeHand < 0 && (!_stricmp(bind, "+attack") || !_stricmp(bind, "+reload") || !_stricmp(bind, "+usereload"))) {
        static DWORD told;
        if (GetTickCount() - told > 1000) { told = GetTickCount(); Log("gun: %s, the gun hand is not on it", bind); }
        return;
    }
    if (down && VR_Vehicle() && (strstr(bind, "stance") || strstr(bind, "prone") || strstr(bind, "crouch"))) return;   // the driver has none
    if (down && g_gunIn == GUN_AIR && (!_stricmp(bind, "+frag") || !_stricmp(bind, "+smoke"))) return;   // the grenade would be drawn in the gun's place
    if (!VR_Vehicle() && (!_stricmp(bind, "+reload") || !_stricmp(bind, "+usereload")) && (g_grenadeHand < 0 || !down) && Reload_Button(down)) return;   // by hand (reload.c)
    if (!VR_Vehicle() && !_stricmp(bind, "+attack") && (g_grenadeHand < 0 || !down) && Reload_Trigger(down)) return;   // the slide let go, no shot
    if (!_stricmp(bind, "+scores")) g_scoresHeld = down;
    if (!_strnicmp(bind, "vr:", 3)) {   // the mod's own commands; turning is done by the stick code
        if (down && !TurnOf(bind)) VR_Command(bind + 3);
        return;
    }
    if (down && (strstr(bind, "stance") || strstr(bind, "prone") || strstr(bind, "crouch"))) g_stanceChanged = 1;
    if (!_strnicmp(bind, "key:", 4)) {
        int i;
        for (i = 0; i < (int)(sizeof(g_keys) / sizeof(g_keys[0])); i++)
            if (!_stricmp(bind + 4, g_keys[i].name)) {
                if (g_keys[i].key) QueueKey(g_keys[i].key, down);
                else SendKey(g_keys[i].vk, down);
            }
        return;
    }
    if ((bar = strchr(bind, '|')) != NULL) {          // "on press|on release"
        if (down) _snprintf(cmd, sizeof(cmd), "%.*s\n", (int)(bar - bind), bind);
        else _snprintf(cmd, sizeof(cmd), "%s\n", bar + 1);
    } else if (bind[0] == '+') {
        _snprintf(cmd, sizeof(cmd), "%c%s\n", down ? '+' : '-', bind + 1);
    } else if (down) {
        _snprintf(cmd, sizeof(cmd), "%s\n", bind);
    } else return;
    cmd[sizeof(cmd) - 1] = 0;
    if (cmd[0] && cmd[0] != '\n') Cbuf(cmd);
}

static void RunBind(int b, int down) { RunCommand(ccfg.bind[b], down); }

// A button with a hold action: a short press runs its bind (pressed and released at once), held
// HOLD_MS it runs the hold action until released (UpdateHolds).
static void SetButton(int b, int down)
{
    if (g_btnDown[b] == down) return;
    g_btnDown[b] = down;
    if (!ccfg.hold[b][0]) { RunBind(b, down); return; }
    if (down) {
        g_btnAt[b] = GetTickCount();
        g_btnHolding[b] = 0;
    } else if (g_btnHolding[b]) {
        RunCommand(ccfg.hold[b], 0);
        g_btnHolding[b] = 0;
    } else {
        RunBind(b, 1);
        RunBind(b, 0);
    }
}

static void UpdateHolds(void)
{
    int b;
    for (b = 0; b < BT_COUNT; b++)
        if (ccfg.hold[b][0] && g_btnDown[b] && !g_btnHolding[b] && GetTickCount() - g_btnAt[b] >= HOLD_MS) {
            g_btnHolding[b] = 1;
            RunCommand(ccfg.hold[b], 1);
        }
}

static int Pressed(float v, int b) { return g_btnDown[b] ? v > 0.35f : v > 0.65f; }

// Face buttons (as the CoD 1 mod's UpdateFaceButtons). The two buttons of the hand that does not usually hold
// the gun (X and Y right-handed, A and B left-handed) are wildcards when a shortcut is set for them:
// tapped alone, a wildcard runs its own bind; held, the next face button pressed runs that pair's
// shortcut (Shortcut<held><pressed>) instead of its own bind. A wildcard whose bind is a "+" command
// held alone WILD_HOLD_MS holds that command (so +frag can still be held). Every other face button
// acts at once, as before.
enum { FACE_A, FACE_B, FACE_X, FACE_Y };
static const int g_faceBt[4] = { BT_A, BT_B, BT_X, BT_Y };
static int   g_faceDown[4];      // the buttons as read
static int   g_faceShortcut[4];  // 1 + the wildcard whose shortcut a pressed button runs (0 = none)
static int   g_shortcutHeld = -1, g_shortcutUsed, g_wildHold;
static DWORD g_wildAt;
#define WILD_HOLD_MS 200

static int IsWildcard(int f)
{
    int k;
    if (ccfg.rightHanded ? f != FACE_X && f != FACE_Y : f != FACE_A && f != FACE_B) return 0;
    for (k = 0; k < 4; k++) if (ccfg.shortcut[f][k][0]) return 1;
    return 0;
}

static void UpdateFaceButtons(const int down[4])
{
    static const char names[] = "ABXY";
    int f;
    for (f = 0; f < 4; f++) {
        if (down[f] == g_faceDown[f]) continue;
        g_faceDown[f] = down[f];
        if (down[f]) {
            if (g_shortcutHeld >= 0 && f != g_shortcutHeld) {
                const char *cmd = ccfg.shortcut[g_shortcutHeld][f];
                if (g_wildHold) { SetButton(g_faceBt[g_shortcutHeld], 0); g_wildHold = 0; }   // it was a hold: the shortcut takes over
                g_faceShortcut[f] = 1 + g_shortcutHeld;
                g_shortcutUsed = 1;
                Log("shortcut %c + %c: %s", names[g_shortcutHeld], names[f], cmd[0] ? cmd : "(nothing)");
                RunCommand(cmd, 1);
            } else if (IsWildcard(f)) {
                g_shortcutHeld = f;
                g_shortcutUsed = 0;
                g_wildHold = 0;
                g_wildAt = GetTickCount();
            } else {
                SetButton(g_faceBt[f], 1);
            }
        } else if (g_faceShortcut[f]) {
            RunCommand(ccfg.shortcut[g_faceShortcut[f] - 1][f], 0);
            g_faceShortcut[f] = 0;
        } else if (f == g_shortcutHeld) {
            if (g_wildHold) { SetButton(g_faceBt[f], 0); g_wildHold = 0; }   // a hold: let go with the button
            else if (!g_shortcutUsed) { SetButton(g_faceBt[f], 1); SetButton(g_faceBt[f], 0); }   // a tap: its own bind
            g_shortcutHeld = -1;
        } else {
            SetButton(g_faceBt[f], 0);
        }
    }
    if (g_shortcutHeld >= 0 && !g_shortcutUsed && !g_wildHold && ccfg.bind[g_faceBt[g_shortcutHeld]][0] == '+' &&
        g_faceDown[g_shortcutHeld] && GetTickCount() - g_wildAt >= WILD_HOLD_MS) {
        g_wildHold = 1;
        SetButton(g_faceBt[g_shortcutHeld], 1);
    }
}

// Auto ADS (as the CoD 1 mod's UpdateAutoAds, off by default): the gun raised to the eye and lined up
// with the view holds +speed (the game's aim down the sights while held), so the game uses its aimed
// accuracy and zoom. Hysteresis against flicker.
static int g_autoAdsOn;

static void UpdateAutoAds(const vr_pose_t *head)
{
    float d[3], dist, c;
    int i, on = 0;
    if (ccfg.autoAds && !VR_Vehicle() && !VR_ScopeLens() && VR_BinocHand() < 0 && g_gunValid && head && g_gunIn < GUN_AWAY) {
        for (i = 0; i < 3; i++) d[i] = g_gun.pos[i] - head->pos[i];
        dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        c = g_gun.axis[0][0] * head->axis[0][0] + g_gun.axis[0][1] * head->axis[0][1] + g_gun.axis[0][2] * head->axis[0][2];
        on = g_autoAdsOn ? dist < 0.40f && c > 0.94f : dist < 0.32f && c > 0.97f;   // ~20 / ~14 degrees
    }
    if (on == g_autoAdsOn) return;
    g_autoAdsOn = on;
    Cbuf(on ? "+speed\n" : "-speed\n");
}

// Everything let go (menu opened, controllers lost): a short press waiting for its release is
// dropped, not run.
// The binoculars' trigger: the game's use, which spots for the artillery while one looks through them.
static int g_spotOn;
static int g_binocCrawl;   // held, but down: the player crawls (BinocCrawl)
static void SpotButton(int on)
{
    if (on == g_spotOn) return;
    g_spotOn = on;
    Cbuf(on ? "+activate\n" : "-activate\n");
}

static void ReleaseAll(void)
{
    static const int none[4] = { 0, 0, 0, 0 };
    int b;
    if (g_tc.fire) { g_tc.fire = 0; Cbuf("-attack\n"); }
    if (g_tc.use) { g_tc.use = 0; Cbuf("-activate\n"); }
    if (g_tc.on) { g_tc.hold = g_tc.closed[0] = g_tc.closed[1] = 0; g_tc.t = g_tc.idle = 0; VR_TurretHold(0); }   // (a menu: the hands still closed have it again)
    if (g_shortcutHeld >= 0) g_shortcutUsed = 1;   // a wildcard held as everything lets go is no tap
    UpdateFaceButtons(none);                       // a held shortcut lets go too
    if (g_autoAdsOn) { g_autoAdsOn = 0; Cbuf("-speed\n"); }
    SpotButton(0);
    if (g_useEnt) { g_useEnt = 0; Cbuf("-activate\n"); }
    if (g_gripUseEnt) { g_gripUseEnt = 0; g_gripUseHand = -1; Cbuf("-activate\n"); }
    for (b = 0; b < BT_COUNT; b++) {
        if (ccfg.hold[b][0] && g_btnDown[b] && !g_btnHolding[b]) { g_btnDown[b] = 0; continue; }
        SetButton(b, 0);
    }
    g_moveF = g_moveR = 0;
    g_turnRate = 0;
}

static float Dead(float v) { return fabsf(v) < ccfg.deadzone ? 0 : (v - (v > 0 ? ccfg.deadzone : -ccfg.deadzone)) / (1 - ccfg.deadzone); }

static void Cross(const float a[3], const float b[3], float o[3])
{
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}
static float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// Where the hand's ray meets the screen (pose: axis[0] away from the viewer, axis[1] left,
// axis[2] up; width x height metres): 0..1 across and down and the point, 0 = misses.
static int PointAt(const vr_pose_t *hand, const vr_pose_t *scr, float w, float h, float *u, float *v, float at[3])
{
    float d = Dot(hand->axis[0], scr->axis[0]), rel[3], t, hit[3];
    int i;
    if (d <= 0.01f) return 0;
    for (i = 0; i < 3; i++) rel[i] = scr->pos[i] - hand->pos[i];
    t = Dot(rel, scr->axis[0]) / d;
    if (t <= 0) return 0;
    for (i = 0; i < 3; i++) {
        at[i] = hand->pos[i] + hand->axis[0][i] * t;
        hit[i] = at[i] - scr->pos[i];
    }
    *u = 0.5f - Dot(hit, scr->axis[1]) / w;
    *v = 0.5f - Dot(hit, scr->axis[2]) / h;
    return *u > -0.1f && *u < 1.1f && *v > -0.1f && *v < 1.1f;
}

static void MoveCursorTo(int x, int y)
{
    DWORD fn = ADDR_CL_MouseEvent;
    int mx = x - MEM(int, ADDR_ui_cursorX), my = y - MEM(int, ADDR_ui_cursorY);
    if (!mx && !my) return;
    __asm {
        mov eax, mx
        mov edx, my
        call fn
    }
}

void Controls_TestCursor(int x, int y) { MoveCursorTo(x, y); }

static void MenuButton(int slot, int now, void (*fn)(int, int), int arg)
{
    if (now != g_menuBtn[slot]) { g_menuBtn[slot] = now; fn(arg, now); }
}
static void KeyFn(int vk, int down)
{
    if (vk == VK_ESCAPE) QueueKey(27, down);        // as the Menu button: no window focus needed
    else if (vk == VK_RETURN) QueueKey(13, down);
    else SendKey(vk, down);
}
static void ClickFn(int unused, int down) { (void)unused; SendClick(down); }

// The menu buttons' states now (trigger, A, B, Menu, stick up, stick down), as MenuControls reads them.
static void MenuButtonStates(int now[6])
{
    int dom = ccfg.rightHanded ? 1 : 0;
    now[0] = g_in.trigger[dom] > 0.6f;
    now[1] = (g_in.buttons & VRB_A) != 0;
    now[2] = (g_in.buttons & VRB_B) != 0;
    now[3] = (g_in.buttons & VRB_MENU) != 0;
    now[4] = g_in.stick[dom][1] > 0.7f;
    now[5] = g_in.stick[dom][1] < -0.7f;
}

static void MenuControls(const vr_pose_t *screen, float w, float h)
{
    int dom = ccfg.rightHanded ? 1 : 0, i;
    float u, v, at[3];
    if (g_in.handValid[dom]) {
        const vr_pose_t *hand = &g_in.hand[dom];
        if (PointAt(hand, screen, w, h, &u, &v, at)) {
            int x = (int)(u * 640.0f), y = (int)(v * 480.0f);
            MoveCursorTo(x < 0 ? 0 : x > 640 ? 640 : x, y < 0 ? 0 : y > 480 ? 480 : y);
            XR_SetLaser(hand->pos, at, 1);
        } else {
            for (i = 0; i < 3; i++) at[i] = hand->pos[i] + hand->axis[0][i] * 3.0f;   // pointing away: 3 m of beam
            XR_SetLaser(hand->pos, at, 0);
        }
    }
    MenuButton(0, g_in.trigger[dom] > 0.6f, ClickFn, 0);
    MenuButton(1, (g_in.buttons & VRB_A) != 0, KeyFn, VK_RETURN);
    MenuButton(2, (g_in.buttons & VRB_B) != 0, KeyFn, VK_ESCAPE);
    MenuButton(3, (g_in.buttons & VRB_MENU) != 0, KeyFn, VK_ESCAPE);
    MenuButton(4, g_in.stick[dom][1] > 0.7f, KeyFn, VK_UP);
    MenuButton(5, g_in.stick[dom][1] < -0.7f, KeyFn, VK_DOWN);
}

static int AnyMenuButton(void)
{
    int i;
    for (i = 0; i < 6; i++) if (g_menuBtn[i]) return 1;
    return 0;
}

// The stick that does not move you: each direction runs its action (TurnStickUp/Down/Left/Right);
// vr:turnleft / vr:turnright turn the body (snap or smooth, SnapTurn), the others act once per push.
static void FreeStick(int ts, float dt)
{
    static const int dirBt[4] = { BT_STICKUP, BT_STICKDOWN, BT_STICKLEFT, BT_STICKRIGHT };
    float *va = (float *)ADDR_cl_viewangles;
    float sx = g_in.stick[ts][0], sy = g_in.stick[ts][1], push[4], tin = 0;
    int d, best = -1;
    push[0] = sy > 0 ? sy : 0; push[1] = sy < 0 ? -sy : 0;
    push[2] = sx < 0 ? -sx : 0; push[3] = sx > 0 ? sx : 0;
    for (d = 0; d < 4; d++) {
        tin += TurnOf(ccfg.bind[dirBt[d]]) * push[d];
        if (best < 0 || push[d] > push[best]) best = d;
    }
    g_turnRate = 0;
    if (ccfg.snapTurn > 0) {
        if (g_snapReady && fabsf(tin) > 0.7f) { va[1] -= tin > 0 ? ccfg.snapTurn : -ccfg.snapTurn; g_snapReady = 0; }
        else if (fabsf(tin) < 0.3f) g_snapReady = 1;
    } else {
        float t = Dead(tin > 1 ? 1 : tin < -1 ? -1 : tin);
        va[1] -= t * ccfg.turnSpeed * dt;
        g_turnRate = fabsf(t) * ccfg.turnSpeed;
    }
    // the other directions: once per push, when that direction is clearly the one pushed
    for (d = 0; d < 4; d++) {
        if (TurnOf(ccfg.bind[dirBt[d]])) continue;
        if (g_dirReady[d] && d == best && push[d] > 0.75f) {
            SetButton(dirBt[d], 1);
            SetButton(dirBt[d], 0);
            g_dirReady[d] = 0;
        } else if (push[d] < 0.3f) {
            g_dirReady[d] = 1;
        }
    }
}

// ---------------------------------------------------------------------------
// The body (as the CoD 1 mod's always-armed mode). Either hand's grip at the right shoulder takes
// weapon 1, at the left shoulder weapon 2 ("weaponslot primary / primaryb"), and that hand keeps it
// and fires (TakeWeapon); at the lower back it holds a grenade (+frag) that is thrown when the grip lets go.
// Reaching a zone that does something gives a light vibration.
// ---------------------------------------------------------------------------
static const vr_pose_t *g_head;   // this frame's head (Controls_SetHead)
static float g_throwDir[3];       // where the hand threw it (its motion, or where it pointed)
static DWORD g_throwUntil;
static float g_handPrev[2][3], g_handVel[2][3];   // the hands' motion, m/s, smoothed
static int g_zoneIn[2], g_zoneGrip[2], g_gripWas[2];
// Thrown by hand: the hands' last velocities, the throw waiting for the game to make it, and the pin
#define MOTION_N 32
#define THROW_WINDOW 0.12       // seconds before the hand opens in which its fastest moment is the throw
#define PIN_PULL 0.07f          // metres the other hand moves away with the pin
static struct { double t; float v[3]; } g_motion[2][MOTION_N];
static int   g_motionAt[2], g_handPrevOk[2];
static int   g_throwState;      // 0 none, 1 thrown, 2 let go with its pin in
static float g_throwPos[3], g_throwVel[3];
static DWORD g_throwAt;
static int   g_pinIn;           // the grenade in the hand still has its pin
static int   g_pinHand = -1;    // the hand that closed on the pin: its grip and trigger do nothing else until it opens
static int   g_pinHeld;
static float g_pinFrom;         // how far apart the hands were as it closed

static double Seconds(void)
{
    LARGE_INTEGER n, f;
    QueryPerformanceCounter(&n);
    QueryPerformanceFrequency(&f);
    return (double)n.QuadPart / (double)f.QuadPart;
}

void Controls_SetThrowHook(int ok) { g_throwHook = ok; }
int  Controls_ThrowByHand(void) { return ccfg.throwByHand && g_throwHook; }
static int g_pinPulled;
static int HoldsGrenade(int h) { return h >= 0 && (g_zoneGrip[h] == ZA_GRENADE || g_zoneGrip[h] == ZA_SMOKE); }
int  Controls_PinHeld(void) { return g_pinHeld; }
int  Controls_PinInHand(void) { return g_grenadeHand >= 0 && !g_pinIn && g_pinHand >= 0; }
int  Controls_PinPulled(void) { int p = g_pinPulled; g_pinPulled = 0; return p; }
int  Controls_HoldsGrenade(void) { return HoldsGrenade(g_grenadeHand); }
int  Controls_PinIn(void) { return g_grenadeHand >= 0 && g_pinIn; }

// The hand's velocity as it throws: the fingers open a little after the arm is at its fastest, often when it already
// comes down. So the fastest moment of the last THROW_WINDOW, averaged with the 30 ms before it (tracking noise).
static void ThrowVelocity(int h, float out[3])
{
    double now = Seconds(), peakT = 0;
    float best = -1.0f;
    int i, k, n = 0;
    out[0] = out[1] = out[2] = 0;
    for (k = 0; k < MOTION_N; k++) {
        const float *v = g_motion[h][k].v;
        float s = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
        if (now - g_motion[h][k].t <= THROW_WINDOW && s > best) { best = s; peakT = g_motion[h][k].t; }
    }
    if (best < 0) return;
    for (k = 0; k < MOTION_N; k++)
        if (g_motion[h][k].t <= peakT + 0.001 && peakT - g_motion[h][k].t <= 0.03) {
            for (i = 0; i < 3; i++) out[i] += g_motion[h][k].v[i];
            n++;
        }
    for (i = 0; i < 3; i++) out[i] /= n;
}

int Controls_TakeThrow(float pos[3], float vel[3])
{
    int s = g_throwState;
    g_throwState = 0;
    if (!s || GetTickCount() - g_throwAt > 1500) return 0;
    memcpy(pos, g_throwPos, sizeof(g_throwPos));
    memcpy(vel, g_throwVel, sizeof(g_throwVel));
    return s;
}

// The pin: the other hand closes (grip or trigger) at the grenade and moves away with it. Returns the hand that is busy
// with it, -1 = none.
static int UpdatePin(void)
{
    static int closedWas[2], inReach;
    int h = g_grenadeHand, k, holding = HoldsGrenade(h);
    if (holding && g_pinIn && VR_PotatoInHand()) { g_pinIn = 0; Log("grenade: a potato in the %s hand, no pin", h ? "right" : "left"); }
    for (k = 0; k < 2; k++) {
        float lim = closedWas[k] ? 0.35f : 0.65f;
        int closed = g_in.grip[k] > lim || g_in.trigger[k] > lim, press = closed && !closedWas[k];
        closedWas[k] = closed;
        if (g_pinHand == k && !closed) { g_pinHand = -1; g_pinHeld = 0; }
        if (press && holding && g_pinIn && k != h && g_in.handValid[0] && g_in.handValid[1]) {
            float apart = HandsApart(&g_in.hand[0], &g_in.hand[1]);
            Log("grenade: the %s hand closed %.0f cm from it%s", k ? "right" : "left", apart * 100, apart < ccfg.pinReach ? ", on the pin" : "");
            if (apart < ccfg.pinReach) {
                g_pinHand = k;
                g_pinHeld = 1;
                g_pinFrom = apart;
                XR_Haptic(k, 0.3f, 25);
            }
        }
    }
    if (!holding) g_pinHeld = 0;
    // near enough to take the pin: a light tick
    if (!holding || !g_pinIn || !g_in.handValid[0] || !g_in.handValid[1]) inReach = 0;
    else {
        float apart = HandsApart(&g_in.hand[0], &g_in.hand[1]);
        if (!inReach && apart < ccfg.pinReach) { inReach = 1; XR_Haptic(1 - h, 0.25f, 20); }
        else if (inReach && apart > ccfg.pinReach + 0.03f) inReach = 0;
    }
    if (g_pinHeld && g_in.handValid[0] && g_in.handValid[1] && HandsApart(&g_in.hand[0], &g_in.hand[1]) > g_pinFrom + PIN_PULL) {
        g_pinHeld = g_pinIn = 0;
        g_pinPulled = 1;
        XR_Haptic(g_pinHand, 0.9f, 50);
        XR_Haptic(h, 0.6f, 40);
        Log("grenade: pin pulled by the %s hand", g_pinHand ? "right" : "left");
    }
    return g_pinHand;
}
static DWORD g_zoneBuzzAt[2], g_zoneTapTwo[2], g_zoneClickTwo[2];   // HolsterHum: last cue, its second tap, a take's second click

void Controls_SetHead(const vr_pose_t *head) { g_head = head; }

// ---------------------------------------------------------------------------
// The binoculars, or a grenade with its pin in, in the air (GripHolds), as a gun is: the open hand lets go of them with its speed, a
// grip closed on them catches them, and on the ground they go back to their place on the body. For the game they are still in the
// hand: its button stays down until they land. What flies is the controller that held them, so they are drawn as in a hand.
// A grenade without its pin is not among them: the game throws it, for good.
// ---------------------------------------------------------------------------
#define ITEM_REACH   0.20f      // metres from the controller that held it
#define ITEM_GONE_MS 500        // landed: not drawn while the game puts it away
static struct {
    int act;                    // ZA_BINOC, ZA_GRENADE, ZA_SMOKE, 0 = none
    int state;                  // ITEM_*
    int hand;                   // the last that had it: how it is drawn
    vr_pose_t pose;
    float vel[3], t;
    int near_[2];
    DWORD goneAt;
    float shift[3];             // caught: from the hand to where it was, until it is gone
    int eat; float eatT;        // 1 + the hand that caught it: a trigger closed along with the grip is no press
} g_item;

int Controls_ItemAir(void) { return g_item.state; }
static int BinocHeldBy(void) { return g_zoneGrip[0] == ZA_BINOC ? 0 : g_zoneGrip[1] == ZA_BINOC ? 1 : g_item.act == ZA_BINOC ? g_item.hand : -1; }

// The controller that holds it, or held it: what it is drawn on. 0 = not tracked.
int Controls_ItemPose(int h, vr_pose_t *out)
{
    int i;
    if (g_item.state) { *out = g_item.pose; return 1; }
    if (!Controls_HandPose(h, out)) return 0;
    for (i = 0; i < 3; i++) out->pos[i] += g_item.shift[i];
    return 1;
}

// It is put away: on the ground, or a hand takes something else.
static void ItemAway(const char *why)
{
    Log("item: %s, put away (%s)", g_zoneActNames[g_item.act], why);
    if (g_item.act == ZA_BINOC) { if (!g_binocCrawl) Cbuf("-binoculars\n"); g_binocCrawl = 0; }
    else {
        g_throwState = 2;       // its pin in: kept
        g_throwAt = GetTickCount();
        g_throwUntil = g_throwAt + ITEM_GONE_MS;
        memset(g_throwVel, 0, sizeof(g_throwVel));
        memcpy(g_throwPos, g_item.pose.pos, sizeof(g_throwPos));
        Cbuf(g_item.act == ZA_GRENADE ? "-frag\n" : "-smoke\n");
    }
    g_item.state = ITEM_GONE;
    g_item.goneAt = GetTickCount();
}

// Hand h has just opened: does what it holds fly? 0 = it is let go as without GripHolds.
static int ItemToss(int h, int act, int zone)
{
    if (!Holds() || !ccfg.throwGun || !g_in.handValid[h] || ZoneAction(zone) == act) return 0;   // (at its own place: put there)
    if (act == ZA_BINOC ? VR_BinocHand() != h || g_binocCrawl : (act != ZA_GRENADE && act != ZA_SMOKE) || !g_pinIn || !Controls_ThrowByHand() || !VR_GrenadeInHand()) return 0;
    memset(&g_item, 0, sizeof(g_item));
    g_item.act = act;
    g_item.hand = h;
    g_item.pose = g_in.hand[h];
    g_item.near_[h] = 1;
    ThrowVelocity(h, g_item.vel);
    g_item.state = ITEM_AIR;
    Log("item: %s, let go by the %s hand at %.1f %.1f %.1f m/s", g_zoneActNames[act], h ? "right" : "left", g_item.vel[0], g_item.vel[1], g_item.vel[2]);
    return 1;
}

static void UpdateItem(float dt)
{
    float d[3], best = ITEM_REACH;
    int h, i, by = -1;
    for (i = 0; i < 3; i++) g_item.shift[i] *= expf(-dt / CATCH_SECS);
    if (g_item.eat) {
        g_trigEaten[g_item.eat - 1] = 1;
        if ((g_item.eatT -= dt) <= 0) g_item.eat = 0;
    }
    if (g_item.state == ITEM_GONE && GetTickCount() - g_item.goneAt >= ITEM_GONE_MS) g_item.act = g_item.state = 0;
    if (g_item.state != ITEM_AIR) return;
    if (!VR_PlayerClient()) { ItemAway("no level"); return; }
    if (dt > 0.05f) dt = 0.05f;
    g_item.t += dt;
    for (h = 0; h < 2; h++) {
        float q = 9.0f;
        if (g_in.handValid[h]) {
            for (i = 0; i < 3; i++) d[i] = g_in.hand[h].pos[i] - g_item.pose.pos[i];
            q = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        }
        if (q > ITEM_REACH + 0.05f) g_item.near_[h] = 0;
        else if (q < ITEM_REACH && !g_item.near_[h]) { g_item.near_[h] = 1; XR_Haptic(h, 0.25f, 20); }
        if (q < best && g_closedT[h] > 0 && g_closedT[h] < CATCH_EARLY) { best = q; by = h; }
    }
    if (by >= 0) {
        Log("item: %s, caught by the %s hand, %.0f cm from it, %.2f s in the air", g_zoneActNames[g_item.act], by ? "right" : "left", best * 100, g_item.t);
        for (i = 0; i < 3; i++) g_item.shift[i] = g_item.pose.pos[i] - g_in.hand[by].pos[i];
        g_zoneGrip[by] = g_item.act;
        g_gripWas[by] = 1;
        if (g_item.act != ZA_BINOC) g_grenadeHand = by;
        g_item.eat = 1 + by;
        g_item.eatT = CATCH_TRIGGER;
        g_trigEaten[by] = 1;
        g_in.trigger[by] = 0;
        g_item.act = g_item.state = 0;
        XR_Haptic(by, 0.7f, 50);
        return;
    }
    if (FlyStep(g_item.pose.pos, g_item.vel, dt)) { g_gunFell = 1; ItemAway("it touched the ground"); }
    else if (g_item.t > TOSS_SECS) ItemAway("no ground under it");
}

enum { ZONE_NONE, ZONE_SHOULDER_R, ZONE_SHOULDER_L, ZONE_BACK, ZONE_CHEST, ZONE_WAIST_L, ZONE_WAIST_R, ZONE_WAIST_F };

static int HandZone(int h)
{
    const float *p = g_in.hand[h].pos;
    float yaw, c, s, dx, dy, up, fwd, left, reach, chestTop;
    if (!g_head || !g_in.handValid[h]) return ZONE_NONE;
    yaw = atan2f(g_head->axis[0][1], g_head->axis[0][0]); c = cosf(yaw); s = sinf(yaw);
    dx = p[0] - g_head->pos[0]; dy = p[1] - g_head->pos[1]; up = p[2] - g_head->pos[2];
    fwd = dx * c + dy * s; left = -dx * s + dy * c;
    reach = sqrtf(fwd * fwd + left * left);   // reaching out for something on the floor is not a holster
    // the same zones as the CoD 1 mod's HandZone: shoulders, chest, lower back, the waist's left, right and front
    chestTop = ccfg.backHeight + 0.15f;
    if (up > ccfg.backHeight && fwd < 0.05f && fabsf(left) < 0.5f && fabsf(left) > 0.12f && (up > chestTop || fwd < ccfg.chestNear))
        return left > 0 ? ZONE_SHOULDER_L : ZONE_SHOULDER_R;
    // the chest: in front of the body between the shoulders and the waist (not arms held out, fwd < 0.28)
    if (up < chestTop && up > ccfg.hipHeight + 0.2f && fwd > ccfg.chestNear && fwd < 0.28f && fabsf(left) < ccfg.chestWidth)
        return ZONE_CHEST;
    // the hip's sides before the lower back (the two overlapped: a hand at the left hip, a little behind the body's
    // line, was the lower back and took the frag grenade instead of the smoke)
    if (fabsf(up - ccfg.hipHeight) < 0.2f && fwd > -0.10f && fwd < 0.2f && reach < ccfg.waistReach && fabsf(left) > 0.12f && fabsf(left) < 0.5f)
        return left > 0 ? ZONE_WAIST_L : ZONE_WAIST_R;
    if (fabsf(up - ccfg.lowerBackHeight) < 0.32f && fabsf(left) < 0.4f && fwd < -0.03f && fwd > -0.7f && reach < ccfg.waistReach + 0.1f)
        return ZONE_BACK;
    if (fabsf(up - ccfg.hipHeight) < 0.2f && fwd > 0.1f && fwd < 0.5f && reach < ccfg.waistReach && fabsf(left) < 0.12f)
        return ZONE_WAIST_F;
    return ZONE_NONE;
}

static int ZoneAction(int zone)
{
    int act = zone == ZONE_NONE ? ZA_NONE : ccfg.zoneAct[zone - 1];
    return act != ZA_BINOC && VR_Vehicle() ? ZA_NONE : act;   // driving, the binoculars are all there is to take
}

// A hand took a weapon at a shoulder ([Holsters] TakeByHand): it keeps it and becomes the one that fires. The weapon held by
// the other hand until then is put away first, in that hand: the new one is in the hand as it becomes the weapon in use
// (UpdateTake). The weapon that is already in the other hand is not on the back: its shoulder gives nothing, and it does not
// go from one hand to the other.
static int   g_useHand = -1;    // the hand that runs +activate (NoteUseHand)
static DWORD g_useHandAt;
#define TAKE_MS 3000                // the game did not change the weapon within this time: it will not
static int   g_takeHand = -1, g_takeWeapon;
static int   g_takeSlot;            // picked up: the slot to ask for if the game does not put it in the hand by itself
static DWORD g_takeAt;

static void TakeWeapon(int h, int act)
{
    BYTE *ps = VR_PlayerClient();
    const BYTE *slots = ps ? ps + PS_OFS_weaponslots : NULL;
    int used = GunWeapon(), w = 0;
    g_takeHand = -1;   // the last hand at a shoulder counts
    g_takeSlot = 0;
    if (slots) w = act == ZA_PRIMARY ? slots[1] : act == ZA_PRIMARYB ? slots[2] : slots[1] == used ? slots[2] : slots[1];
    if (Holds() && slots) {
        if (!w) return;                                                     // no weapon at that shoulder
        if (w == used) { if (g_gunIn == GUN_AWAY) Controls_SetGunHand(h, "taken at the shoulder"); return; }
        g_takeHand = h;                                                     // the hand stays as it is until the game has changed the weapon
        g_takeWeapon = w;
        g_takeAt = GetTickCount();
    } else if (g_gunIn == GUN_AWAY) {   // no hand has a weapon
        if (ccfg.takeByHand) Controls_SetGunHand(h, "taken at the shoulder");
        else GunTo(GUN_DOM, "taken at the shoulder");
    } else if (ccfg.takeByHand && h != g_gunRight && w && w != used) {
        g_takeHand = h;
        g_takeWeapon = w;
        g_takeAt = GetTickCount();
    }
}

// Once per frame: the weapon taken is the one in use now.
static void UpdateTake(void)
{
    if (g_takeHand < 0) return;
    if (g_grenadeHand >= 0) g_takeAt = GetTickCount();   // the game changes the weapon once the grenade is thrown
    if (!VR_PlayerClient() || GetTickCount() - g_takeAt > TAKE_MS) { g_takeHand = -1; return; }
    if (Holds() && g_in.active && g_in.handValid[g_takeHand] && g_in.grip[g_takeHand] < 0.35f) { g_takeHand = -1; return; }   // it opened: not taken
    if (GunWeapon() != g_takeWeapon) {
        if (g_takeSlot && GetTickCount() - g_takeAt > 300) { Cbuf(g_takeSlot == 1 ? "weaponslot primary\n" : "weaponslot primaryb\n"); g_takeSlot = 0; }
        return;
    }
    if (g_gripUseHand == g_takeHand) {   // picked up with this grip, which stays closed on it now: it is no longer "use"
        g_gripUseEnt = 0;
        g_gripUseHand = -1;
        Cbuf("-activate\n");
    }
    memset(g_regrip, 0, sizeof(g_regrip));
    Controls_SetGunHand(g_takeHand, "it took the weapon");
    g_takeHand = -1;
}

// The game gave the player a weapon picked up, now in that slot (1, 2; 0 = not known). GripHolds: the hand that took it has it while it
// is closed.
void Controls_PickedUp(int weapon, int slot)
{
    int h = g_useHand;
    if (!Holds() || !g_in.active || h < 0 || GetTickCount() - g_useHandAt > 500 || g_in.grip[h] < 0.35f) return;
    g_takeHand = h;
    g_takeWeapon = weapon;
    g_takeSlot = slot;
    g_takeAt = GetTickCount();
}

static int AtWeaponZone(int h)
{
    int act = ZoneAction(HandZone(h));
    return act == ZA_PRIMARY || act == ZA_PRIMARYB || act == ZA_SWITCH;
}

static int ZoneGrip(int h)
{
    int down = g_in.grip[h] > (g_gripWas[h] ? 0.35f : 0.65f), zone = HandZone(h), act;
    int press = down && !g_gripWas[h];
    DWORD now = GetTickCount();
    g_gripWas[h] = down;
    if (zone != g_zoneIn[h]) {
        g_zoneIn[h] = zone;
        // reaching a zone that does something: HolsterHum = two taps of 45 ms, not again within a second (a
        // hand shivering on the zone's edge does not keep buzzing); otherwise one light tick
        if (ZoneAction(zone) != ZA_NONE && ccfg.hapHolsters > 0) {
            if (!ccfg.holsterHum) XR_Haptic(h, 0.25f * ccfg.hapHolsters, 25);
            else if (now - g_zoneBuzzAt[h] > 1000) {
                XR_Haptic(h, 0.35f * ccfg.hapHolsters, 45);
                g_zoneBuzzAt[h] = now;
                g_zoneTapTwo[h] = now + 100;
            }
        }
    }
    if (g_zoneTapTwo[h] && now >= g_zoneTapTwo[h]) { XR_Haptic(h, 0.35f * ccfg.hapHolsters, 45); g_zoneTapTwo[h] = 0; }
    if (g_zoneClickTwo[h] && now >= g_zoneClickTwo[h]) { XR_Haptic(h, 0.85f * ccfg.hapHolsters, 30); g_zoneClickTwo[h] = 0; }
    if (g_zoneGrip[h]) {
        if (!down && ItemToss(h, g_zoneGrip[h], zone)) g_zoneGrip[h] = 0;
        else if (!down) {
            // let go: the grenade taken from the back is thrown now (the game throws at the press of
            // +frag, so it is pressed only here; it flies where the gun aims)
            if (g_zoneGrip[h] == ZA_GRENADE || g_zoneGrip[h] == ZA_SMOKE) {
                float sp = sqrtf(g_handVel[h][0] * g_handVel[h][0] + g_handVel[h][1] * g_handVel[h][1] + g_handVel[h][2] * g_handVel[h][2]);
                int i;
                // thrown with a swing: along it; let go with the hand still: where it points
                for (i = 0; i < 3; i++) g_throwDir[i] = sp > 1.0f ? g_handVel[h][i] / sp : g_in.hand[h].axis[0][i];
                g_throwUntil = GetTickCount() + 500;
                if (Controls_ThrowByHand()) {
                    g_throwState = g_pinIn ? 2 : 1;
                    g_throwAt = GetTickCount();
                    ThrowVelocity(h, g_throwVel);
                    memcpy(g_throwPos, g_in.hand[h].pos, sizeof(g_throwPos));
                }
            }
            // thrown now; still in that hand while the throw is played (g_throwUntil)
            if (g_zoneGrip[h] == ZA_GRENADE) { Cbuf("-frag\n"); g_grenadeHand = h; }
            if (g_zoneGrip[h] == ZA_SMOKE) { Cbuf("-smoke\n"); g_grenadeHand = h; }
            if (g_zoneGrip[h] == ZA_BINOC) Cbuf("-binoculars\n");   // put away as the grip lets go
            g_zoneGrip[h] = 0;
        }
        return 1;
    }
    act = ZoneAction(zone);
    if (!press || act == ZA_NONE) return 0;
    // something made to be used at the hand (a weapon on a table) comes first, as the CoD 1 mod's armed mode: GripUse
    // (but not grenades that lie there, when the body has some: the training's crates of potatoes)
    if (g_in.handValid[h] && VR_UsableNear(g_in.hand[h].pos) && !VR_BodyFirst(g_in.hand[h].pos, act == ZA_GRENADE || act == ZA_SMOKE, act == ZA_SMOKE)) return 0;
    if (g_gunIn == GUN_AIR) GunTo(GUN_AWAY, "a hand took something else");
    if (g_item.state == ITEM_AIR) ItemAway("a hand took a weapon");
    else if (g_item.state == ITEM_GONE && act != ZA_PRIMARY && act != ZA_PRIMARYB && act != ZA_SWITCH) g_item.act = g_item.state = 0;
    g_zoneGrip[h] = act;
    Log("holster: the %s hand's grip at zone %d, %s; from the head %.2f %.2f %.2f", h ? "right" : "left", zone, g_zoneActNames[act],
        g_in.hand[h].pos[0] - g_head->pos[0], g_in.hand[h].pos[1] - g_head->pos[1], g_in.hand[h].pos[2] - g_head->pos[2]);
    if (act == ZA_GRENADE || act == ZA_SMOKE) { g_throwState = 0; g_pinIn = ccfg.pinPull && Controls_ThrowByHand(); }
    if (act == ZA_PRIMARY || act == ZA_PRIMARYB || act == ZA_SWITCH) TakeWeapon(h, act);
    if (act == ZA_PRIMARY) Cbuf("weaponslot primary\n");
    else if (act == ZA_PRIMARYB) Cbuf("weaponslot primaryb\n");
    else if (act == ZA_SWITCH) Cbuf("weapnext\n");   // the other of the two weapons (as the CoD 1 mod's "switch")
    // the pin is pulled now and the grenade stays in the hand until the grip lets go (the mod makes
    // the game's grenades held: GrenadeHold in cod2_vr.c)
    else if (act == ZA_GRENADE) { Cbuf("+frag\n"); g_grenadeHand = h; }
    else if (act == ZA_SMOKE) { Cbuf("+smoke\n"); g_grenadeHand = h; }
    // the binoculars (as the CoD 1 mod's holster): up while the grip holds them
    else if (act == ZA_BINOC) Cbuf("+binoculars\n");
    if (ccfg.hapHolsters > 0) {
        XR_Haptic(h, 0.85f * ccfg.hapHolsters, ccfg.holsterHum ? 30 : 40);
        if (ccfg.holsterHum) g_zoneClickTwo[h] = GetTickCount() + 90;   // taking: a double click
    }
    return 1;
}

// Returns 1 when this hand's grip belongs to a zone this frame (its ordinary use is skipped).
static int UpdateZone(int h)
{
    // the hands are for the gun in the air: a grip closed beside it takes nothing else (GripHolds: a hand well away from it does, so
    // that the other weapon can be taken as soon as this one is let go)
    if (g_gunIn == GUN_AIR && !g_zoneGrip[h] && !(Holds() && g_in.handValid[h] && GunReach(g_in.hand[h].pos) > 0.35f)) {
        g_gripWas[h] = g_in.grip[h] > 0.35f;
        return 1;
    }
    // ... likewise for the binoculars or a grenade: only a weapon can be taken meanwhile
    if (g_item.state == ITEM_AIR && !g_zoneGrip[h] && !AtWeaponZone(h)) {
        g_gripWas[h] = g_in.grip[h] > 0.35f;
        return 1;
    }
    return ZoneGrip(h);
}

// Objectives by gesture: the back of the off hand turned to the eyes (within 55 cm, in front of the
// face, for a quarter of a second) holds +scores; turning it away lets go. The back of the hand is
// the controller's left on the left hand and its right on the right hand.
static int g_gestureOn;

static void HandBack(int h, float out[3])
{
    int i;
    for (i = 0; i < 3; i++) out[i] = h == 0 ? g_in.hand[h].axis[1][i] : -g_in.hand[h].axis[1][i];
}

static void UpdateWatchGesture(int off)
{
    static DWORD since;
    float d[3], back[3], len, facing, ahead;
    int i, want = 0;
    if (ccfg.objGesture && !ReloadHand() && g_head && g_in.handValid[off] && !g_twoHand && !g_support && !g_zoneGrip[off]) {
        for (i = 0; i < 3; i++) d[i] = g_head->pos[i] - g_in.hand[off].pos[i];
        len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (len > 0.05f && len < 0.55f) {
            for (i = 0; i < 3; i++) d[i] /= len;
            HandBack(off, back);
            facing = back[0] * d[0] + back[1] * d[1] + back[2] * d[2];
            ahead = -(g_head->axis[0][0] * d[0] + g_head->axis[0][1] * d[1] + g_head->axis[0][2] * d[2]);
            want = g_gestureOn ? facing > 0.55f && ahead > 0.2f : facing > 0.8f && ahead > 0.4f;
        }
    }
    if (!want) {
        since = 0;
        if (g_gestureOn) { g_gestureOn = 0; RunCommand("+scores", 0); }
        return;
    }
    if (!g_gestureOn) {
        if (!since) since = GetTickCount();
        else if (GetTickCount() - since > 250) { g_gestureOn = 1; RunCommand("+scores", 1); }
    }
}

// The objectives while they are up: on the back of the off hand (4 cm off it, 6 cm towards the
// wrist), flat on it, upright for the eyes. 0 = not up, or that hand is busy / not tracked.
int Controls_ObjectivesPose(const vr_pose_t *head, vr_pose_t *p)
{
    int off = 1 - g_gunRight, i;
    const vr_pose_t *h = &g_in.hand[off];
    float back[3], fw[3], up[3], l[3], d;
    if (!g_scoresHeld || !g_in.active || !g_in.handValid[off] || g_twoHand) return 0;
    HandBack(off, back);
    for (i = 0; i < 3; i++) {
        p->pos[i] = h->pos[i] + back[i] * 0.04f - h->axis[0][i] * 0.06f;
        fw[i] = -back[i];   // away from the viewer: into the hand
    }
    d = head->axis[2][0] * fw[0] + head->axis[2][1] * fw[1] + head->axis[2][2] * fw[2];
    for (i = 0; i < 3; i++) up[i] = head->axis[2][i] - fw[i] * d;   // the eyes' up, laid onto the hand
    if (Norm(up) < 1e-3f) memcpy(up, h->axis[0], sizeof(up));
    Cross3(up, fw, l);
    Norm(l);
    Cross3(fw, l, up);
    memcpy(p->axis[0], fw, sizeof(fw));
    memcpy(p->axis[1], l, sizeof(l));
    memcpy(p->axis[2], up, sizeof(up));
    return 1;
}

int Controls_GrenadePose(vr_pose_t *out)
{
    int h = g_grenadeHand;
    if (h < 0) return 0;
    if (g_item.state && g_item.act != ZA_BINOC) { *out = g_item.pose; return 1; }
    if (!g_zoneGrip[h] && (!g_throwUntil || GetTickCount() >= g_throwUntil)) { g_grenadeHand = -1; return 0; }
    return g_in.active && Controls_ItemPose(h, out);
}

int Controls_ThrowDir(float dir[3])
{
    if (!g_throwUntil || GetTickCount() >= g_throwUntil) return 0;
    memcpy(dir, g_throwDir, sizeof(g_throwDir));
    return 1;
}

static void UpdateHandMotion(float dt)
{
    int h, i;
    for (h = 0; h < 2; h++) {
        int k;
        if (!g_in.handValid[h] || dt <= 0) { memset(g_handVel[h], 0, sizeof(g_handVel[h])); g_handPrevOk[h] = 0; continue; }
        k = g_motionAt[h];
        for (i = 0; i < 3; i++) {
            // the first frame after the hand was lost: no motion known yet
            float v = g_handPrevOk[h] ? (g_in.hand[h].pos[i] - g_handPrev[h][i]) / dt : 0;
            g_handVel[h][i] += (v - g_handVel[h][i]) * 0.5f;
            g_handPrev[h][i] = g_in.hand[h].pos[i];
            g_motion[h][k].v[i] = g_in.velValid[h] ? g_in.vel[h][i] : v;
        }
        g_motion[h][k].t = Seconds();
        g_motionAt[h] = (k + 1) % MOTION_N;
        g_handPrevOk[h] = 1;
    }
}


// Either hand's grip at something made to be used (a trigger_use: a weapon on the training's table, a switch, explosives
// to plant), as the CoD 1 mod's armed mode: +activate is held with the aim on it (UpdateViewAngles) until that grip lets
// go. Not a grip taken at a body zone, nor the off hand on the handguard. Anywhere else the gun hand's grip is its own
// button ([Buttons] PrimaryGrip, +activate: the game's use, where the gun points).
static void GripUse(int dom, int zd, int off, int zo)
{
    int hands[2], k;
    hands[0] = dom; hands[1] = off;
    if (g_gripUseEnt && g_in.grip[g_gripUseHand] < 0.35f) {
        g_gripUseEnt = 0;
        g_gripUseHand = -1;
        Cbuf("-activate\n");
    }
    for (k = 0; k < 2; k++) {
        int hh = hands[k], down = g_in.grip[hh] > (g_gripUseWas[hh] ? 0.35f : 0.65f), press = down && !g_gripUseWas[hh], ent;
        g_gripUseWas[hh] = down;
        if (!press || g_gripUseEnt || g_useEnt || !g_in.handValid[hh]) continue;
        if (k == 0 ? zd : (zo || g_twoHand || g_support)) continue;
        ent = VR_UsableNear(g_in.hand[hh].pos);
        if (!ent) continue;
        g_gripUseEnt = ent;
        g_gripUseHand = hh;
        Cbuf("+activate\n");
        XR_Haptic(hh, 0.4f, 30);
        Log("use: the %s hand's grip uses entity %d", hh == dom ? "gun" : "free", ent);
    }
}

// ---- [Debug] FakeHands: scripted controllers, for tests without a headset ----
// The gun hand holds still; the off hand goes through FAKE_STEPS poses of FAKE_SECS each, then the weapon is changed.
#define FAKE_STEPS 15
#define FAKE_ARM 5      // FakeHands=8: the poses after those, the forearm shown to the eyes
#define FAKE_SECS 1.5f
static int   g_fakeHands, g_fakeStep = -1;
static float g_fakeIn;      // seconds into the step

void Controls_FakeHands(int on) { g_fakeHands = on; }
int  Controls_FakeStep(int *settled) { *settled = g_fakeIn > FAKE_SECS * 0.7f; return g_fakeStep; }

static void FakeInput(vr_input_t *in, int dom)
{
    // the off hand: its place (forward, inwards, up), its forward and up axes likewise; grip, trigger; 1 = place from the gun hand;
    // finger sensors: 0 = none, 1 .. 5 = only the index, middle, ring, little finger, thumb closed
    static const struct { float p[3], f[3], u[3], grip, trigger; int onGun, finger; } st[FAKE_STEPS + FAKE_ARM] = {
        { { 0.45f, 0.10f, -0.08f }, { 1, 0, 0 }, { 0, 0, 1 }, 0, 0, 0 },         // open
        { { 0.45f, 0.10f, -0.08f }, { 1, 0, 0 }, { 0, 0, 1 }, 1, 0, 0 },         // the index points
        { { 0.45f, 0.10f, -0.08f }, { 1, 0, 0 }, { 0, 0, 1 }, 1, 1, 0 },         // a fist
        { { 0.45f, 0.10f, -0.08f }, { 1, 0, 0 }, { 0, -1, 0 }, 0, 0, 0 },        // rolled outwards: the palm up
        { { 0.45f, 0.10f, -0.08f }, { 0, 0, 1 }, { -1, 0, 0 }, 0, 0, 0 },        // the fingers up
        { { 0.45f, 0.10f, -0.08f }, { 0.707f, 0.707f, 0 }, { 0, 0, 1 }, 0.5f, 0.5f, 0 },   // turned inwards, half closed
        { { 0.00f, -0.06f, -0.03f }, { 1, 0, 0 }, { 0, 0, 1 }, 1, 0, 1 },        // against the gun hand
        { { 0.45f, 0.10f, -0.08f }, { 1, 0, 0 }, { 0, 0, 1 }, 0, 0, 0 },         // let go
        { { 0.30f, -0.02f, -0.04f }, { 1, 0, 0 }, { 0, 0, 1 }, 1, 0, 1 },        // on the handguard
        { { 0.45f, 0.10f, -0.08f }, { 1, 0, 0 }, { 0, 0, 1 }, 0, 0, 0 },         // let go
        { { 0.35f, 0.08f, -0.06f }, { 0, 0, 1 }, { 0, -1, 0 }, 0, 0, 0, 1 },   // fingers up, the palm to the face
        { { 0.35f, 0.08f, -0.06f }, { 0, 0, 1 }, { 0, -1, 0 }, 0, 0, 0, 2 },
        { { 0.35f, 0.08f, -0.06f }, { 0, 0, 1 }, { 0, -1, 0 }, 0, 0, 0, 3 },
        { { 0.35f, 0.08f, -0.06f }, { 0, 0, 1 }, { 0, -1, 0 }, 0, 0, 0, 4 },
        { { 0.35f, 0.08f, -0.06f }, { 0, 0, 1 }, { 0, -1, 0 }, 0, 0, 0, 5 },
        { { 0.38f, 0.18f, -0.05f }, { 0, 1, 0 }, { 0.6f, 0, 0.8f }, 1, 0, 0 },       // across the chest, its inner side to the eyes
        { { 0.48f, 0.10f, -0.05f }, { 0.8f, 0, 0.6f }, { 0, -1, 0 }, 0, 0, 0 },      // forward and up, the palm up
        { { 0.38f, 0.18f, -0.05f }, { 0.5f, 0.866f, 0 }, { 0, 0, 1 }, 0, 0, 0 },     // the palm to the chest
        { { 0.38f, 0.18f, -0.05f }, { 0, 1, 0 }, { -0.6f, 0, -0.8f }, 0, 0, 0 },     // turned over: its back to the eyes
        { { 0.30f, -0.02f, -0.04f }, { 1, 0, 0 }, { 0, -0.8f, 0.6f }, 1, 0, 1 },     // on the handguard, the palm under it
    };
    static DWORD start;
    int off = 1 - dom, i, n;
    float t, s = dom ? -1.0f : 1.0f;   // inwards is to the right (-y) for a left hand
    vr_pose_t *g = &in->hand[dom], *o = &in->hand[off];
    memset(in, 0, sizeof(*in));
    in->active = in->handValid[0] = in->handValid[1] = 1;
    for (i = 0; i < 3; i++) g->axis[i][i] = 1;
    g->pos[0] = 0.40f; g->pos[1] = 0.12f * s; g->pos[2] = -0.15f;
    if (!start) start = GetTickCount();
    t = (GetTickCount() - start) / 1000.0f;
    n = (int)(t / FAKE_SECS);
    g_fakeIn = t - n * FAKE_SECS;
    if (n != g_fakeStep && n && n % (g_fakeHands == 8 ? FAKE_ARM : FAKE_STEPS) == 0) Cbuf("weapnext\n");
    g_fakeStep = n;
    n = g_fakeHands == 8 ? FAKE_STEPS + n % FAKE_ARM : n % FAKE_STEPS;
    for (i = 0; i < 3; i++) {
        float m = i == 1 ? s : 1.0f;
        o->pos[i] = (st[n].p[i] - (i == 1 && !st[n].onGun ? 0.20f : 0)) * m + (st[n].onGun ? g->pos[i] : 0);
        o->axis[0][i] = st[n].f[i] * m;
        o->axis[2][i] = st[n].u[i] * m;
    }
    Cross3(o->axis[2], o->axis[0], o->axis[1]);
    if (st[n].finger) {
        static const finger_bends_t open = { { { 12, 15, 8 }, { 14, 18, 10 }, { 16, 20, 10 }, { 18, 20, 10 }, { 40, 10, 5, 8 } } };
        static const finger_bends_t shut = { { { 70, 95, 45 }, { 75, 98, 50 }, { 75, 95, 48 }, { 72, 88, 48 }, { 25, 38, 20, 45 } } };
        in->fingersValid[off] = 1;
        in->fingers[off] = open;
        memcpy(in->fingers[off].b[st[n].finger - 1], shut.b[st[n].finger - 1], sizeof(open.b[0]));
    }
    // the grip closes a moment after the hand is there
    if (g_fakeIn > 0.2f) { in->grip[off] = st[n].grip; in->trigger[off] = st[n].trigger; }
}

// FakeHands=4: both hands held out in front, their grips closed in turn (vr_nade pick in vrtest.gsc).
static void FakeGrips(vr_input_t *in, int dom)
{
    static double start;
    float t;
    int h, i, n;
    if (!start) start = Seconds();
    t = (float)(Seconds() - start);
    n = (int)(t / 0.7f);
    t -= n * 0.7f;
    memset(in, 0, sizeof(*in));
    in->active = in->handValid[0] = in->handValid[1] = 1;
    for (h = 0; h < 2; h++) {
        for (i = 0; i < 3; i++) in->hand[h].axis[i][i] = 1;
        in->hand[h].pos[0] = 0.45f; in->hand[h].pos[1] = h ? -0.12f : 0.12f; in->hand[h].pos[2] = -0.30f;
        if (g_head) {   // [Debug] FakeHead*
            float p[3];
            memcpy(p, in->hand[h].pos, sizeof(p));
            memcpy(in->hand[h].axis, g_head->axis, sizeof(g_head->axis));
            for (i = 0; i < 3; i++) in->hand[h].pos[i] = g_head->pos[i] + p[0] * g_head->axis[0][i] + p[1] * g_head->axis[1][i] + p[2] * g_head->axis[2][i];
        }
        in->grip[h] = (n & 1) == (h == dom) && t > 0.35f ? 1.0f : 0.0f;
    }
    g_fakeStep = n / 2;
    g_fakeIn = (n & 1) && t > 0.35f ? FAKE_SECS : 0;
}

// FakeHands=7: the gun held with its sights before the left eye, by one hand, then by both (vr_nade aim in vrtest.gsc).
static void FakeAim(vr_input_t *in, int dom)
{
    int h, i, both;
    memset(in, 0, sizeof(*in));
    in->active = in->handValid[0] = in->handValid[1] = 1;
    for (h = 0; h < 2; h++) for (i = 0; i < 3; i++) in->hand[h].axis[i][i] = 1;
    both = VR_FakeAim(in->hand[dom].pos);
    memcpy(in->hand[1 - dom].pos, in->hand[dom].pos, 12);
    in->hand[1 - dom].pos[0] += both ? 0.40f : 0.10f;
    in->hand[1 - dom].pos[1] += both ? 0 : dom ? 0.30f : -0.30f;
    in->hand[1 - dom].pos[2] -= both ? ccfg.twoHandGripHeight : 0.20f;
    in->grip[1 - dom] = both > 1 ? 1.0f : 0.0f;
}

static float FakeGlide(float t, float from, float to) { t = (t - from) / (to - from); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }

// FakeHands=9: the binoculars taken at the right hip, brought before the eyes, turned, their trigger pressed, put away; by the
// gun hand, then by the other one. Pictures: 6 each time.
static void FakeBinoc(vr_input_t *in, int dom)
{
    // seconds, the hand from the head (forward, left, up), its turn to the left (degrees), grip, trigger; the picture is taken at the end
    static const struct { float t, p[3], yaw, grip, trigger; } way[] = {
        { 1.5f, { 0.05f, -0.22f, -0.75f }, 0, 0, 0 }, { 2.0f, { 0.05f, -0.22f, -0.75f }, 0, 1, 0 },
        { 4.0f, { 0.40f, -0.10f, -0.20f }, 0, 1, 0 }, { 6.0f, { 0.15f, -0.12f, -0.05f }, 0, 1, 0 },
        { 8.0f, { 0.15f, -0.12f, -0.05f }, 10, 1, 0 }, { 10.0f, { 0.15f, -0.12f, -0.05f }, 10, 1, 1 }, { 11.5f, { 0.05f, -0.22f, -0.75f }, 0, 0, 0 },
    };
    static double start;
    const int steps = sizeof(way) / sizeof(way[0]);
    float t, u, yaw, was;
    int i, k, n, h;
    if (!start) start = Seconds();
    t = (float)(Seconds() - start);
    n = (int)(t / 12.0f);
    t -= n * 12.0f;
    h = n & 1 ? 1 - dom : dom;
    memset(in, 0, sizeof(*in));
    in->active = in->handValid[0] = in->handValid[1] = 1;
    for (k = 0; k < 2; k++) for (i = 0; i < 3; i++) in->hand[k].axis[i][i] = 1;
    in->hand[1 - h].pos[0] = 0.35f; in->hand[1 - h].pos[1] = h ? 0.25f : -0.25f; in->hand[1 - h].pos[2] = -0.35f;
    for (k = 0; k < steps - 1 && t > way[k].t; k++) ;
    was = k ? way[k - 1].t : 0;
    u = FakeGlide(t, was, was + 0.6f);
    for (i = 0; i < 3; i++) {
        float from = way[k ? k - 1 : steps - 1].p[i];
        in->hand[h].pos[i] = from + (way[k].p[i] - from) * u;
        if (i == 1 && !h && way[k].p[2] > -0.5f) in->hand[h].pos[i] = -in->hand[h].pos[i];   // the left hand holds the left tube
    }
    in->stick[ccfg.rightHanded ? 0 : 1][1] = k == 2 && t > 2.8f && t < 3.6f ? 1.0f : 0.0f;   // walks a little
    yaw = 0.0174533f * (way[k ? k - 1 : steps - 1].yaw + (way[k].yaw - way[k ? k - 1 : steps - 1].yaw) * u);
    memset(in->hand[h].axis, 0, sizeof(in->hand[h].axis));   // the fingers up, the thumb's side to the face
    in->hand[h].axis[0][2] = 1;
    in->hand[h].axis[1][1] = cosf(yaw); in->hand[h].axis[1][0] = -sinf(yaw);
    in->hand[h].axis[2][0] = -cosf(yaw); in->hand[h].axis[2][1] = -sinf(yaw);
    in->grip[h] = way[k].grip;
    in->trigger[h] = way[k].trigger;
    g_fakeStep = k < 1 || k > 5 ? -1 : n * 6 + k;
    g_fakeIn = t > way[k].t - 0.3f ? FAKE_SECS : 0;
}

// FakeHands=2: grenades taken at the lower back and thrown, one every FAKE_THROW seconds; 3: only the first case, quicker; 5: the same, from the lower back and the hip in turn;
// 6: each one held 5 s longer than usual, its pin pulled, more than any fuse
// (every kind of grenade: vr_nade in vrtest.gsc).
#define FAKE_THROW 8.0f

static void FakeThrows(vr_input_t *in, int dom)
{
    // the arm's speed (m/s) and climb (degrees); the pin is pulled; seconds the hand opens after its fastest moment (it
    // comes down then); the gun hand throws
    static const struct { float speed, climb; int pin; float late; int gunHand; } c[] = {
        { 6, 40, 1, 0, 0 }, { 6, 40, 0, 0, 0 }, { 6, 40, 1, 0.05f, 0 }, { 3, 40, 1, 0, 1 },
        { 0, 0, 1, 2.1f, 0 },   // held longer than its fuse
    };
    static const float swing = 0.2f;
    static double start;
    const int cases = sizeof(c) / sizeof(c[0]);
    int i, n, h, o, hip;
    float t, hs, os, u, k, back[3], front[3], up[3], dir[3];
    if (!start) start = Seconds();
    t = (float)(Seconds() - start);
    if (g_fakeHands == 3 || g_fakeHands == 5) { n = (int)(t / 5.7f); t -= n * 5.7f - 1.0f; }
    else if (g_fakeHands == 6) { n = (int)(t / 12.0f); t -= n * 12.0f; t = t < 5.4f ? t : t < 10.4f ? 5.4f : t - 5.0f; }   // the arm waits at the back
    else { n = (int)(t / FAKE_THROW); t -= n * FAKE_THROW; }
    memset(in, 0, sizeof(*in));
    in->active = in->handValid[0] = in->handValid[1] = 1;
    for (h = 0; h < 2; h++) for (i = 0; i < 3; i++) in->hand[h].axis[i][i] = 1;
    // pictures: 4 a case (in the front hand, pin pulled, arm back, thrown)
    i = t < 3.0f ? -1 : t < 3.9f ? 0 : t < 4.5f ? 1 : t < 5.5f ? 2 : 3;
    g_fakeStep = i < 0 ? -1 : n * 4 + i;
    g_fakeIn = (i == 0 && t > 3.2f) || (i == 1 && t > 4.2f) || (i == 2 && t > 5.2f) || (i == 3 && t > 5.8f) ? FAKE_SECS : 0;
    hip = g_fakeHands == 5 && (n & 1);
    n = g_fakeHands == 3 || g_fakeHands >= 5 ? 0 : n % cases;
    h = c[n].gunHand ? dom : 1 - dom;
    o = 1 - h;
    hs = h ? -1.0f : 1.0f; os = -hs;   // left is +y
    in->hand[o].pos[0] = 0.40f; in->hand[o].pos[1] = 0.12f * os; in->hand[o].pos[2] = -0.15f;
    back[0] = -0.25f; back[1] = 0.08f * hs; back[2] = -0.70f;
    if (hip) { back[0] = 0.02f; back[1] = 0.22f * hs; }
    front[0] = 0.40f; front[1] = 0.12f * os + 0.10f * hs; front[2] = -0.15f;
    up[0] = -0.05f; up[1] = 0.25f * hs; up[2] = 0.10f;
    // to the back, before the chest, and (the pin pulled) up behind the head
    u = FakeGlide(t, 0.5f, 1.2f); k = FakeGlide(t, 2.2f, 3.0f);
    for (i = 0; i < 3; i++) {
        float rest = i == 0 ? 0.35f : i == 1 ? 0.25f * hs : -0.30f, p = rest + (back[i] - rest) * u;
        p += (front[i] - p) * k;
        in->hand[h].pos[i] = p + (up[i] - p) * FakeGlide(t, 4.6f, 5.2f);
    }
    {   // the arm back: the hand tilted up, then level again as it throws
        float p = 1.05f * (FakeGlide(t, 4.6f, 5.2f) - FakeGlide(t, 5.5f, 5.7f));
        in->hand[h].axis[0][0] = in->hand[h].axis[2][2] = cosf(p);
        in->hand[h].axis[0][2] = sinf(p); in->hand[h].axis[2][0] = -sinf(p);
    }
    in->grip[h] = t > 1.5f && t < 5.5f + swing + c[n].late ? 1.0f : 0.0f;
    if (c[n].pin) {
        in->trigger[o] = t > 3.4f && t < 4.4f ? 1.0f : 0.0f;
        in->hand[o].pos[1] += 0.20f * os * (FakeGlide(t, 3.7f, 4.0f) - FakeGlide(t, 4.6f, 5.0f));
    }
    if (t > 5.5f) {
        float a = c[n].speed / swing, s = t - 5.5f, after = s > swing ? s - swing : 0;
        if (s > swing) s = swing;
        if (after > 0.1f) after = 0.1f;
        dir[0] = cosf(c[n].climb * 0.0174533f); dir[1] = 0; dir[2] = sinf(c[n].climb * 0.0174533f);
        for (i = 0; i < 3; i++) in->hand[h].pos[i] += dir[i] * 0.5f * a * s * s;
        in->hand[h].pos[0] += 0.3f * c[n].speed * after;
        in->hand[h].pos[2] -= 0.7f * c[n].speed * after;
    }
}

// At a fixed machine gun. A grip closed on it takes it (GripUse) and holds it, a trigger of a hand that does fires; with no hand left
// on it, or the move stick pushed, it is left: the game's use key does both, so the grips and triggers run nothing else here.
void Controls_Turret(int on)
{
    int h, hold = g_tc.hold, closed[2], pushed = g_tc.pushed, own = on && (g_in.grip[0] > 0.35f || g_in.grip[1] > 0.35f);   // (not with a button, or put there by a mission)
    closed[0] = g_tc.closed[0]; closed[1] = g_tc.closed[1];
    ReleaseAll();
    memset(&g_tc, 0, sizeof(g_tc));
    VR_TurretHold(0);
    g_twoHand = g_support = g_magHold = 0;
    if (Holds()) { GunTo(GUN_AWAY, on ? "at a fixed machine gun" : "away from a fixed machine gun"); g_notDrawn = 0; }   // the hands are empty after it
    g_closedT[0] = g_closedT[1] = 0;
    if (on) { g_tc.on = g_tc.used = 1; g_tc.own = own; return; }   // (a stick pushed on the way to it: let go first)
    // what is held acts again once let go; but a hand closed on the gun again while the game was leaving it takes it again (GripUse)
    for (h = 0; h < 2; h++) {
        g_trigEaten[h] = 1;
        g_gripUseWas[h] = closed[h] && (pushed || !(hold & (1 << h)));
    }
    g_domGripWas = g_domTrigWas = g_offGripWas = 1;
    if (pushed) g_domGripEaten = g_offGripEaten = 1;
}

static void TurretControls(int dom, int off, float dt)
{
    int h, ms = MoveHand(), fire = 0, face[4], hold = g_tc.hold;
    float push = sqrtf(g_in.stick[ms][0] * g_in.stick[ms][0] + g_in.stick[ms][1] * g_in.stick[ms][1]);
    g_tc.t += dt;
    for (h = 0; h < 2; h++) {
        int down = g_in.grip[h] > (g_tc.closed[h] ? 0.35f : 0.65f), press = down && !g_tc.closed[h], first = g_tc.t < 0.5f;   // first: closed on the way to it
        g_tc.closed[h] = g_gripWas[h] = down;
        if (!down) hold &= ~(1 << h);
        else if ((press || first) && !(hold & (1 << h)) && g_in.handValid[h] && VR_TurretReach(g_in.hand[h].pos)) {
            hold |= 1 << h;
            XR_Haptic(h, 0.4f, 30);
        }
        if ((hold & (1 << h)) && g_in.trigger[h] > (g_tc.fire ? 0.35f : 0.65f)) fire = 1;
    }
    if (hold != g_tc.hold) Log("turret: held by %s", !hold ? "no hand" : hold == 3 ? "both hands" : hold == 1 << dom ? "the gun hand" : "the free hand");
    g_tc.hold = hold;
    VR_TurretHold(hold);
    if (fire != g_tc.fire) { g_tc.fire = fire; Cbuf(fire ? "+attack\n" : "-attack\n"); }

    if (push < 0.3f) g_tc.used = 0;
    g_tc.push = push > 0.7f && !g_tc.used ? g_tc.push + dt : 0;
    if (hold) g_tc.own = 1;
    g_tc.idle = g_tc.own && !hold && g_tc.t > 0.3f ? g_tc.idle + dt : 0;
    if (g_tc.use) {
        if ((g_tc.useT += dt) > 0.15f) { g_tc.use = 0; g_tc.idle = -0.5f; Cbuf("-activate\n"); }   // (still there half a second later: once more)
    } else if (g_tc.push > 0.25f || g_tc.idle > 0.12f) {
        g_tc.pushed = g_tc.push > 0.25f;
        g_tc.use = 1;
        g_tc.useT = 0;
        if (g_tc.pushed) g_tc.used = 1;
        Cbuf("+activate\n");
        Log("turret: %s", g_tc.pushed ? "the move stick leaves it" : "no hand on it, left");
    }

    UpdateWatchGesture(off);
    face[FACE_A] = (g_in.buttons & VRB_A) != 0;
    face[FACE_B] = (g_in.buttons & VRB_B) != 0;
    face[FACE_X] = (g_in.buttons & VRB_X) != 0;
    face[FACE_Y] = (g_in.buttons & VRB_Y) != 0;
    UpdateFaceButtons(face);
    SetButton(BT_LCLICK, (g_in.buttons & VRB_LSTICK) != 0);
    SetButton(BT_RCLICK, (g_in.buttons & VRB_RSTICK) != 0);
    SetButton(BT_MENU, (g_in.buttons & VRB_MENU) != 0);
    UpdateHolds();
}

// FakeHands=12: a fixed machine gun (vr_nade turret in vrtest.gsc), 2.5 s a step: the hands at it, open; closed on it; to the right
// and firing; up; far to the left (past its arc); back; the front hand let go; closed again; both let go (it is left) and the trigger
// pulled; taken again; let go and closed again at once; the move stick forward, the hands still closed; open; closed beside it; open.
#define TURRET_STEP 2.5f
static void FakeTurret(vr_input_t *in, int dom)
{
    static const struct { float side, up; int grip, trigger; float move; } st[] = {
        { 0, 0, 0, 0, 0 }, { 0, 0, 1, 0, 0 }, { -0.25f, 0, 1, 1, 0 }, { 0, 0.25f, 1, 1, 0 }, { 0.95f, 0, 1, 0, 0 }, { 0, 0, 1, 0, 0 },
        { -0.15f, 0, 2, 0, 0 }, { 0, 0, 1, 0, 0 }, { 0, 0, 0, 1, 0 }, { 0, 0, 1, 0, 0 }, { 0, 0, 3, 0, 0 }, { 0, 0, 1, 0, 1 }, { 0, 0, 0, 0, 0 },
        { 0.80f, 0, 1, 0, 0 }, { 0, 0, 0, 0, 0 } };
    static double start;
    static float side, up, at[2][3] = { { 0.52f, 0, -0.50f }, { 0.68f, 0, -0.46f } };
    static int found;
    const int steps = sizeof(st) / sizeof(st[0]);
    int h, i, n, grip;
    float t;
    if (!start) start = Seconds();
    t = (float)(Seconds() - start) - 4.0f;   // the map's script puts the player there first
    n = t < 0 ? 0 : (int)(t / TURRET_STEP);
    t -= n * TURRET_STEP;
    if (n >= steps) { n = steps - 1; t = 1.0f; g_fakeStep = -1; }
    else { g_fakeStep = t < 0 ? -1 : n; g_fakeIn = t > 2.1f ? FAKE_SECS : 0; }
    if (!found && g_fakeStep == 0 && t > 0.5f) found = VR_TurretFake(dom, at) ? 1 : -1;
    memset(in, 0, sizeof(*in));
    in->active = in->handValid[0] = in->handValid[1] = 1;
    side += (st[n].side - side) * 0.15f;
    up += (st[n].up - up) * 0.15f;
    for (h = 0; h < 2; h++) {
        for (i = 0; i < 3; i++) in->hand[h].axis[i][i] = 1;
        memcpy(in->hand[h].pos, at[h != dom], sizeof(at[0]));
        in->hand[h].pos[1] += side; in->hand[h].pos[2] += up;
        grip = st[n].grip == 3 ? t < 0.3f || t > 0.55f : h == dom ? st[n].grip : st[n].grip == 1;
        in->grip[h] = (float)(grip && (t > 0.3f || (n && st[n - 1].grip)));
    }
    in->trigger[dom] = (float)(st[n].trigger && t > 1.0f && t < 2.3f);
    in->stick[MoveHand()][1] = t > 0.5f && t < 1.2f ? st[n].move : 0;
}

// FakeHands=20: a tank driven (libya): still, forward, the gun hand turned aside, steering, +gostand held, shots, backwards;
// from the moment the player drives it, over and over. 21: the tank stays still and shoots at the targets of the tank's test map
// (char.gsc), a little lower each time, to compare where the shells land with the mark. 22: the free hand takes the binoculars (at the
// right hip), aims the turret at the near target through them, the gun hand pointing elsewhere, two shots, then puts them back.
static void FakeTank(vr_input_t *in, int dom)
{
    // seconds (the end), the move stick (forward, right), the gun hand turned to the left and up (degrees), A, the trigger pulled now and then
    static const struct { float t, f, r, yaw, up; int a, fire; } way[] = {
        { 6, 0, 0, 0, 0, 0, 0 }, { 12, 1, 0, 0, 0, 0, 0 }, { 18, 1, 0, 60, 0, 0, 0 }, { 24, 1, 1, 60, 0, 0, 0 }, { 30, 0, 0, 60, 0, 1, 0 },
        { 40, 0, 0, -60, 2, 0, 1 }, { 46, -1, 0, 0, 0, 0, 0 },
    };
    static double start;
    static int was = -1;
    const int steps = sizeof(way) / sizeof(way[0]);
    vr_pose_t *g = &in->hand[dom], *o = &in->hand[1 - dom];
    float t, yaw, up, s = dom ? -1.0f : 1.0f;
    int i, k;
    memset(in, 0, sizeof(*in));
    in->active = in->handValid[0] = in->handValid[1] = 1;
    for (i = 0; i < 3; i++) g->axis[i][i] = o->axis[i][i] = 1;
    g->pos[0] = 0.40f; g->pos[1] = 0.15f * s; g->pos[2] = -0.20f;
    // the free forearm across the chest, its inner side to the eyes (the compass)
    o->pos[0] = 0.38f; o->pos[1] = -0.02f * s; o->pos[2] = -0.05f;
    memset(o->axis, 0, sizeof(o->axis));
    o->axis[0][1] = s; o->axis[2][0] = 0.6f; o->axis[2][2] = 0.8f;
    Cross3(o->axis[2], o->axis[0], o->axis[1]);
    if (!VR_Vehicle()) { start = 0; return; }
    if (!start) start = Seconds();
    t = fmodf((float)(Seconds() - start), way[steps - 1].t);
    for (k = 0; k < steps - 1 && t > way[k].t; k++) ;
    if (k != was && g_fakeHands == 20) { was = k; Log("fake tank: step %d, stick %.0f %.0f, hand %.0f deg left, %.0f up, A %d, trigger %d", k, way[k].f, way[k].r, way[k].yaw, way[k].up, way[k].a, way[k].fire); }
    yaw = way[k].yaw * 0.0174533f; up = way[k].up * 0.0174533f;
    g->axis[0][0] = cosf(yaw) * cosf(up); g->axis[0][1] = sinf(yaw) * cosf(up); g->axis[0][2] = sinf(up);
    g->axis[1][0] = -sinf(yaw); g->axis[1][1] = cosf(yaw); g->axis[1][2] = 0;
    Cross3(g->axis[0], g->axis[1], g->axis[2]);
    in->stick[MoveHand()][1] = way[k].f;
    in->stick[MoveHand()][0] = way[k].r;
    if (way[k].a) in->buttons |= VRB_A;
    in->trigger[dom] = way[k].fire && fmodf(t, 2.0f) < 0.3f ? 1.0f : 0.0f;
    if (g_fakeHands == 23) {
        // the tank still, 6 s each: a hand under the roof past the hatch's rim and one in the opening, a hand over the roof and one
        // through it, the other way round, both at rest (from the head: the rim is 24 cm down, 28 cm forward)
        static const float p[4][2][3] = {
            { { 0.45f, 0.15f, -0.34f }, { 0.24f, -0.12f, -0.20f } }, { { 0.42f, 0.12f, -0.12f }, { 0.48f, -0.12f, -0.24f } },
            { { 0.48f, 0.12f, -0.24f }, { 0.45f, -0.15f, -0.34f } }, { { 0.38f, 0.12f, -0.16f }, { 0.38f, -0.12f, -0.16f } },
        };
        static int told = -1;
        k = (int)(t / 6.0f) % 4;
        for (i = 0; i < 3; i++) { o->pos[i] = p[k][0][i]; g->pos[i] = p[k][1][i]; }
        memset(g->axis, 0, sizeof(g->axis)); memset(o->axis, 0, sizeof(o->axis));
        for (i = 0; i < 3; i++) g->axis[i][i] = o->axis[i][i] = 1;
        memset(in->stick, 0, sizeof(in->stick));
        in->buttons = 0;
        in->trigger[dom] = 0;
        if (told != k) { told = k; Log("fake tank: depth step %d", k); }
        return;
    }
    if (g_fakeHands == 22) {
        // seconds (the end), the free hand from the head, its grip, at the eyes
        static const struct { float t, p[3], grip; } b[] = {
            { 20, { 0.38f, 0.02f, -0.30f }, 0 }, { 22, { 0.05f, -0.22f, -0.75f }, 0 }, { 23, { 0.05f, -0.22f, -0.75f }, 1 },
            { 27, { 0.40f, 0.10f, -0.20f }, 1 }, { 39, { 0.15f, 0.12f, -0.05f }, 1 }, { 43, { 0.40f, 0.10f, -0.20f }, 1 }, { 45, { 0.05f, -0.22f, -0.75f }, 1 }, { 47, { 0.05f, -0.22f, -0.75f }, 0 },
        };
        const int n = sizeof(b) / sizeof(b[0]);
        static int told = -1;
        t = fmodf((float)(Seconds() - start), b[n - 1].t);
        for (k = 0; k < n - 1 && t > b[k].t; k++) ;
        up = FakeGlide(t, k ? b[k - 1].t : 0, (k ? b[k - 1].t : 0) + 0.8f);
        for (i = 0; i < 3; i++) o->pos[i] = b[k ? k - 1 : n - 1].p[i] + (b[k].p[i] - b[k ? k - 1 : n - 1].p[i]) * up;
        if (!dom && k >= 3 && k <= 5) {   // written for the left hand: the right one is at the other tube, its place along the binoculars' left
            const float w = k == 3 ? up : 1.0f, y = -VR_BodyYaw() * 0.0174533f;
            o->pos[0] += w * 0.189f * sinf(y); o->pos[1] -= w * 0.189f * cosf(y);
        }
        in->grip[1 - dom] = b[k].grip;
        if (k >= 3 && k <= 5) {   // the fingers up, the thumb's side to the face (BinocHeld)
            const float y = -VR_BodyYaw() * 0.0174533f, p = -4.2f * 0.0174533f;
            o->axis[2][0] = -cosf(y) * cosf(p); o->axis[2][1] = -sinf(y) * cosf(p); o->axis[2][2] = -sinf(p);
            o->axis[1][0] = -sinf(y); o->axis[1][1] = cosf(y); o->axis[1][2] = 0;
            Cross3(o->axis[1], o->axis[2], o->axis[0]);
        } else if (k) {
            memset(o->axis, 0, sizeof(o->axis));
            for (i = 0; i < 3; i++) o->axis[i][i] = 1;
        }
        yaw = -25 * 0.0174533f;   // the gun hand points to the right
        g->axis[0][0] = cosf(yaw); g->axis[0][1] = sinf(yaw); g->axis[0][2] = 0;
        g->axis[1][0] = -sinf(yaw); g->axis[1][1] = cosf(yaw); g->axis[1][2] = 0;
        Cross3(g->axis[0], g->axis[1], g->axis[2]);
        memset(in->stick, 0, sizeof(in->stick));
        in->buttons = 0;
        in->trigger[dom] = (t > 33 && t < 33.3f) || (t > 37 && t < 37.3f) ? 1.0f : 0.0f;
        if (told != k) { told = k; Log("fake tank: binoculars step %d, grip %.0f", k, b[k].grip); }
        return;
    }
    if (g_fakeHands == 21) {
        // the targets seen from the start: to the left in the world (degrees; the body turns a little at each shot), then the first shot's
        // height and the step down
        static const struct { float yaw, up, step; } at[] = { { 0, -3.6f, 0.2f }, { 20.7f, -0.9f, 0.12f }, { 11.0f, -1.2f, 0.07f } };
        static int shot = -1;
        int n;
        t = (float)(Seconds() - start) - 20.0f;   // the targets come and the words on the screen pass
        n = t < 0 ? 0 : (int)(t / 4.0f);
        k = n / 8 % 3;
        yaw = (at[k].yaw - VR_BodyYaw()) * 0.0174533f; up = (at[k].up - at[k].step * (n % 8)) * 0.0174533f;
        g->axis[0][0] = cosf(yaw) * cosf(up); g->axis[0][1] = sinf(yaw) * cosf(up); g->axis[0][2] = sinf(up);
        g->axis[1][0] = -sinf(yaw); g->axis[1][1] = cosf(yaw); g->axis[1][2] = 0;
        Cross3(g->axis[0], g->axis[1], g->axis[2]);
        memset(in->stick, 0, sizeof(in->stick));
        in->buttons = 0;
        in->trigger[dom] = t > 0 && fmodf(t, 4.0f) > 3.0f && fmodf(t, 4.0f) < 3.3f ? 1.0f : 0.0f;
        if (in->trigger[dom] > 0 && shot != n) { shot = n; Log("fake tank: shot %d, hand %.1f deg left, %.2f up", n, at[k].yaw, at[k].up - at[k].step * (n % 8)); }
    }
}

// FakeHands=10: weapons taken at the shoulders by either hand, a shot after each: the hand that took it has to fire.
// A step each: the hand, the shoulder (1 right, 2 left, 0 none), the hand whose trigger is pressed, and 1 = the gun put on the
// back before (the free hand takes the handguard, then both let go).
static void FakeTakes(vr_input_t *in)
{
    static const struct { int hand, at, trigger, drop; } c[] = {
        { 0, 2, 0, 0 },     // the left hand, the other weapon: it fires
        { 0, 0, 1, 0 },     // ... and the right trigger does not
        { 1, 2, 0, 0 },     // the right hand at the shoulder whose weapon the left one has: nothing changes
        { 1, 1, 1, 0 },     // the right hand, the other weapon
        { 0, 1, 1, 1 },     // on the back, and the same weapon taken by the left hand
        { 1, 2, 1, 0 },     // the right hand again
    };
    static double start;
    static int told = -1;
    const int cases = sizeof(c) / sizeof(c[0]);
    int h, i, n;
    float t;
    if (!start) start = Seconds();
    t = (float)(Seconds() - start) - 4.0f;
    memset(in, 0, sizeof(*in));
    in->active = in->handValid[0] = in->handValid[1] = 1;
    for (h = 0; h < 2; h++) {
        for (i = 0; i < 3; i++) in->hand[h].axis[i][i] = 1;
        in->hand[h].pos[0] = 0.42f; in->hand[h].pos[1] = h ? -0.14f : 0.14f; in->hand[h].pos[2] = -0.18f;
    }
    if (t < 0) return;
    n = (int)(t / 5.0f);
    t -= n * 5.0f;
    if (n >= cases) { g_fakeStep = -1; return; }
    h = c[n].hand;
    if (c[n].drop && t < 1.8f) {   // the free hand to the handguard, the gun hand opens, then the other
        int d = g_gunRight;
        if (t < 1.2f) {
            in->hand[1 - d].pos[0] = in->hand[d].pos[0] + 0.30f; in->hand[1 - d].pos[1] = in->hand[d].pos[1]; in->hand[1 - d].pos[2] = in->hand[d].pos[2] - 0.04f;
        }
        in->grip[d] = t > 0.2f && t < 0.8f ? 1.0f : 0.0f;
        in->grip[1 - d] = t > 0.3f && t < 1.2f ? 1.0f : 0.0f;
    }
    if (c[n].at && t > 1.9f && t < 2.8f && g_head) {   // behind the head, beside it
        in->hand[h].pos[0] = g_head->pos[0] - 0.12f;
        in->hand[h].pos[1] = g_head->pos[1] + (c[n].at == 1 ? -0.20f : 0.20f);
        in->hand[h].pos[2] = g_head->pos[2] - 0.05f;
    }
    if (c[n].at && t > 2.2f && t < 4.5f) in->grip[h] = 1;
    if (t > 3.9f && t < 4.05f) in->trigger[c[n].trigger] = 1;
    g_fakeStep = n;
    g_fakeIn = t > 3.3f ? FAKE_SECS : 0;
    if (t > 4.3f && told != n) {
        BYTE *ps = VR_PlayerClient();
        int rounds = 0;
        told = n;
        for (i = 0; ps && i < 128; i++) rounds += MEM(int, ps + PS_OFS_ammoclip + i * 4);
        Log("faketake %d: weapon %d, slots %d %d, the %s hand fires, gun state %d, %d rounds in all", n, GunWeapon(), ps ? ps[PS_OFS_weaponslots + 1] : 0,
            ps ? ps[PS_OFS_weaponslots + 2] : 0, g_gunRight ? "right" : "left", g_gunIn, rounds);
    }
}

// FakeHands=13: the gun thrown from the gun hand to the other one, thrown back by that one, caught again by the hand that threw it,
// and left to fall; then taken at the shoulder. Again and again.
#define FAKE_TOSS 5.0f
static void FakeToss(vr_input_t *in)
{
    static double start;
    static int cycle = -1, from;
    static float caught[3];
    int i, h, n, by, c;
    float t, side;
    if (!start) start = Seconds();
    t = (float)(Seconds() - start);
    n = (int)(t / FAKE_TOSS);
    t -= n * FAKE_TOSS;
    if (n != cycle) { cycle = n; from = Controls_DominantHand(); Log("throw test: case %d, the %s hand", n % 4, from ? "right" : "left"); }
    c = n % 4;
    by = c < 2 ? 1 - from : from;
    memset(in, 0, sizeof(*in));
    in->active = in->handValid[0] = in->handValid[1] = 1;
    for (h = 0; h < 2; h++) {
        for (i = 0; i < 3; i++) in->hand[h].axis[i][i] = 1;
        in->hand[h].pos[0] = 0.45f; in->hand[h].pos[1] = h ? -0.15f : 0.15f; in->hand[h].pos[2] = -0.35f;
    }
    side = by == from ? 0 : from ? 0.45f : -0.45f;
    if (t > 1.0f && t < 1.25f) {   // up, faster and faster, to 2.5 m/s, and open at the fastest
        float s = t - 1.0f;
        in->hand[from].pos[2] += 5.0f * s * s;
        in->hand[from].pos[1] += side * 2 * s * s;
    } else if (t >= 1.25f && t < 1.6f) in->hand[from].pos[2] += 0.31f * (1.6f - t) / 0.35f;
    if (t > 0.3f && t < 1.22f) in->grip[from] = 1;
    if (c < 3 && g_gunIn == GUN_AIR && g_tossT > 0.3f && g_tossVel[2] < 0) {   // at the gun as it comes down, a little beside its grip
        memcpy(caught, g_gun.pos, sizeof(caught));
        caught[0] += 0.08f; caught[2] -= 0.05f;
        memcpy(in->hand[by].pos, caught, sizeof(caught));
        in->grip[by] = g_tossVel[2] < -0.5f ? 1.0f : 0.0f;
        if (in->grip[by]) in->trigger[by] = 1;   // the whole hand closes: no shot
    } else if (c < 3 && t > 1.6f && t < 3.0f && g_gunIn == GUN_DOM) {   // held there, let go, then back to its place
        memcpy(in->hand[by].pos, caught, sizeof(caught));
        in->grip[by] = in->trigger[by] = t < 2.6f ? 1.0f : 0.0f;
    }
    if (c == 3 && t > 3.2f && t < 4.2f) {
        in->hand[from].pos[0] = -0.15f; in->hand[from].pos[1] = from ? -0.25f : 0.25f; in->hand[from].pos[2] = -0.05f;
        in->grip[from] = t > 3.5f ? 1.0f : 0.0f;
    }
    // pictures: held, in the air, caught (or on the back), at the end
    g_fakeStep = n * 4 + (g_gunIn == GUN_AIR ? 1 : t < 1.5f ? 0 : t < 3.0f ? 2 : 3);
    g_fakeIn = (g_fakeStep & 3) == 0 ? (t > 0.7f && t < 1.0f ? FAKE_SECS : 0) : (g_fakeStep & 3) == 1 ? (g_tossT > 0.25f ? FAKE_SECS : 0) : (g_fakeStep & 3) == 2 ? (t > 2.2f ? FAKE_SECS : 0) : t > 4.5f ? FAKE_SECS : 0;
}

// FakeHands=15 (the binoculars, at the right hip), 16 (a grenade with its pin in, at the lower back): taken, thrown to the other hand and caught, thrown
// back, left to fall; then a grenade is taken again and thrown with its pin out. Again and again, the hands changed.
#define FAKE_ITEM 14.0f
static void FakeItem(vr_input_t *in, int dom)
{
    static double start;
    static int cycle = -1, was;
    static float caught[2][3];
    int binoc = g_fakeHands == 15, i, h, a, b, k;
    float t;
    if (!start) start = Seconds();
    t = (float)(Seconds() - start) - 4.0f;
    memset(in, 0, sizeof(*in));
    in->active = in->handValid[0] = in->handValid[1] = 1;
    k = t < 0 ? 0 : (int)(t / FAKE_ITEM);
    a = k & 1 ? 1 - ccfg.rightHanded : ccfg.rightHanded; b = 1 - a;
    for (h = 0; h < 2; h++) {
        for (i = 0; i < 3; i++) in->hand[h].axis[i][i] = 1;
        in->hand[h].pos[0] = 0.42f; in->hand[h].pos[1] = h ? -0.14f : 0.14f; in->hand[h].pos[2] = -0.25f;
        if (binoc) {   // the fingers up, as they are held
            memset(in->hand[h].axis, 0, sizeof(in->hand[h].axis));
            in->hand[h].axis[0][2] = 1; in->hand[h].axis[1][1] = 1; in->hand[h].axis[2][0] = -1;
        }
    }
    (void)dom;
    if (t < 0) return;
    if (k != cycle) { cycle = k; was = 0; Log("item test: round %d, the %s hand", k, a ? "right" : "left"); }
    t -= k * FAKE_ITEM;
    if (t < 1.6f || (!binoc && t > 9.0f && t < 10.4f)) {   // to its place on the body
        float u = t > 9.0f ? t - 9.0f : t;
        if (u > 0.3f && u < 1.2f && g_head) {
            in->hand[a].pos[0] = g_head->pos[0] + (binoc ? 0.05f : -0.20f);
            in->hand[a].pos[1] = g_head->pos[1] + (binoc ? -0.22f : a ? -0.05f : 0.05f);
            in->hand[a].pos[2] = g_head->pos[2] + (binoc ? -0.75f : -0.70f);
        }
        in->grip[a] = u > 0.8f ? 1.0f : 0.0f;
    } else if (t < 9.0f) {
        // three throws, 2.4 s each: a to b, b to a, a lets go for good
        int n = (int)((t - 1.6f) / 2.4f), from = n == 1 ? b : a, to = 1 - from;
        float s = t - 1.6f - n * 2.4f;
        if (n > 2) n = 2;
        if (s < 1.25f) in->grip[from] = s < 1.22f ? 1.0f : 0.0f;
        if (n && s < 0.6f) for (i = 0; i < 3; i++) in->hand[from].pos[i] = caught[from][i] + (in->hand[from].pos[i] - caught[from][i]) * FakeGlide(s, 0.2f, 0.6f);
        if (n < 2 && s > 1.0f && s < 1.25f) {
            in->hand[from].pos[2] += 5.0f * (s - 1.0f) * (s - 1.0f);
            in->hand[from].pos[1] += (to ? -0.9f : 0.9f) * (s - 1.0f) * (s - 1.0f);
        }
        if (n < 2 && s >= 1.25f && (g_item.state == ITEM_AIR || g_zoneGrip[to])) {
            if (g_item.state == ITEM_AIR && g_item.t > 0.3f && g_item.vel[2] < 0) {
                memcpy(caught[to], g_item.pose.pos, sizeof(caught[to]));
                caught[to][0] += 0.06f; caught[to][2] -= 0.05f;
            }
            if (g_zoneGrip[to] || (g_item.t > 0.3f && g_item.vel[2] < 0)) {
                memcpy(in->hand[to].pos, caught[to], sizeof(caught[to]));
                in->grip[to] = in->trigger[to] = g_zoneGrip[to] || g_item.vel[2] < -0.5f ? 1.0f : 0.0f;
            }
        }
        i = n * 2 + (g_item.state == ITEM_AIR ? 1 : s < 1.25f ? 0 : 2);   // pictures: held, in the air (3 throws), at the end
        g_fakeStep = k * 8 + (i > 6 ? 6 : i);
        g_fakeIn = g_item.state == ITEM_AIR ? (g_item.t > 0.15f ? FAKE_SECS : 0) : s > 0.9f ? FAKE_SECS : 0;
    } else if (!binoc) {   // the pin pulled by the other hand, then thrown
        float s = t - 10.4f;
        in->grip[a] = s < 2.2f ? 1.0f : 0.0f;
        in->hand[b].pos[1] = in->hand[a].pos[1] + (b ? -1 : 1) * (0.10f + 0.20f * FakeGlide(s, 0.8f, 1.1f));
        in->trigger[b] = s > 0.5f && s < 1.4f ? 1.0f : 0.0f;
        if (s > 2.0f && s < 2.3f) { in->hand[a].pos[0] += 15.0f * (s - 2.0f) * (s - 2.0f); in->hand[a].pos[2] += 12.0f * (s - 2.0f) * (s - 2.0f); }
        g_fakeStep = -1;
    } else g_fakeStep = -1;
    i = (g_zoneGrip[0] != 0) + 2 * (g_zoneGrip[1] != 0) + 4 * g_item.state;
    if (i != was) {
        BYTE *ps = VR_PlayerClient();
        int rounds = 0;
        was = i;
        for (h = 0; ps && h < 128; h++) rounds += MEM(int, ps + PS_OFS_ammoclip + h * 4);
        Log("item test: %.1f s: %s, %s; %d rounds and grenades in all, binoculars %s", t, g_zoneGrip[0] ? "in the left hand" : g_zoneGrip[1] ? "in the right hand" : "in no hand",
            g_item.state == ITEM_AIR ? "in the air" : g_item.state ? "put away" : "not in the air", rounds, VR_BinocHand() >= 0 ? "up" : "down");
    }
}

// FakeHands=14: GripHolds. The state expected (GUN_*) is in the log beside the one found, as each step ends.
static void FakeHold(vr_input_t *in)
{
    // a step: each hand's place (0 before the body, 1 right shoulder, 2 left shoulder, 3 on the gun's handguard), its grip,
    // the trigger pressed (-1 none), what is expected: where the gun is and the hand that fires (-1 any)
    static const struct { int at[2], grip[2], trigger, want, hand; } c[] = {   // [0] the left hand
        { { 0, 0 }, { 0, 0 }, 1, GUN_AWAY, -1 },    // the level starts: empty, the trigger does nothing
        { { 0, 1 }, { 0, 0 }, -1, GUN_AWAY, -1 },   // the right hand at its shoulder, open
        { { 0, 1 }, { 0, 1 }, -1, GUN_DOM, 1 },
        { { 0, 0 }, { 0, 1 }, 1, GUN_DOM, 1 },      // held before the body: a shot
        { { 0, 0 }, { 0, 0 }, -1, GUN_AWAY, -1 },   // let go: it falls, then the back
        { { 2, 0 }, { 0, 0 }, -1, GUN_AWAY, -1 },
        { { 2, 0 }, { 1, 0 }, -1, GUN_DOM, 0 },     // the other weapon, the left hand
        { { 0, 0 }, { 1, 0 }, 0, GUN_DOM, 0 },
        { { 0, 3 }, { 1, 0 }, -1, GUN_DOM, 0 },     // the right hand to the handguard
        { { 0, 3 }, { 1, 1 }, -1, GUN_DOM, 0 },
        { { 0, 3 }, { 0, 1 }, 0, GUN_OFF, 0 },      // the left one opens: it stays in the right one, no shot
        { { 0, 3 }, { 0, 0 }, -1, GUN_AWAY, -1 },
        { { 0, 1 }, { 0, 0 }, -1, GUN_AWAY, -1 },
        { { 0, 1 }, { 0, 1 }, -1, GUN_DOM, 1 },
        { { 2, 1 }, { 0, 1 }, -1, GUN_DOM, 1 },
        { { 2, 1 }, { 1, 1 }, -1, GUN_DOM, 0 },     // the left hand takes the other one: one gun at a time
        { { 2, 1 }, { 0, 1 }, -1, GUN_AWAY, -1 },   // put back at the shoulder: the right grip, still closed, has nothing
    };
    static double start;
    static int told = -1;
    const int cases = sizeof(c) / sizeof(c[0]);
    int h, i, n;
    float t;
    if (!start) start = Seconds();
    t = (float)(Seconds() - start) - 4.0f;
    memset(in, 0, sizeof(*in));
    in->active = in->handValid[0] = in->handValid[1] = 1;
    n = t < 0 ? 0 : (int)(t / 2.0f);
    if (n >= cases) { g_fakeStep = -1; n = cases - 1; t = 2.0f * cases - 0.01f; }
    for (h = 0; h < 2; h++) {
        vr_pose_t *p = &in->hand[h];
        for (i = 0; i < 3; i++) p->axis[i][i] = 1;
        p->pos[0] = 0.42f; p->pos[1] = h ? -0.14f : 0.14f; p->pos[2] = -0.18f;
        if ((c[n].at[h] == 1 || c[n].at[h] == 2) && g_head) {
            p->pos[0] = g_head->pos[0] - 0.12f; p->pos[1] = g_head->pos[1] + (c[n].at[h] == 1 ? -0.20f : 0.20f); p->pos[2] = g_head->pos[2] - 0.05f;
        } else if (c[n].at[h] == 3) {
            p->pos[0] = 0.72f; p->pos[1] = h ? 0.14f : -0.14f; p->pos[2] = -0.22f;
        }
        in->grip[h] = (float)c[n].grip[h];
    }
    if (t < 0) return;
    t -= n * 2.0f;
    if (c[n].trigger >= 0 && t > 1.0f && t < 1.15f) in->trigger[c[n].trigger] = 1;
    g_fakeStep = n;
    g_fakeIn = t > 1.3f ? FAKE_SECS : 0;
    if (t > 1.8f && told != n) {
        BYTE *ps = VR_PlayerClient();
        int rounds = 0;
        told = n;
        for (i = 0; ps && i < 128; i++) rounds += MEM(int, ps + PS_OFS_ammoclip + i * 4);
        Log("hold test %d: %s: gun state %d (%d expected), the %s hand fires, weapon %d, %d rounds in all", n,
            g_gunIn == c[n].want && (c[n].hand < 0 || c[n].hand == g_gunRight) ? "ok" : "WRONG", g_gunIn, c[n].want, g_gunRight ? "right" : "left", GunWeapon(), rounds);
    }
}

static void NoteUseHand(int dom, int off);

// ---------------------------------------------------------------------------
// The gun changes hands in the game: the hand that fires is g_gunRight, and everything that goes by the gun hand follows it
// (trigger and grip, the gun drawn mirrored, the free hand's work on a reload, the handguard, the watch gesture). The player's
// choice, RightHanded, is not touched: it keeps the menu pointer, the move stick and the face buttons, which would be lost
// under the thumbs if they changed with the gun, and it has the gun again as a level starts.
// ---------------------------------------------------------------------------
static int g_handNext = -1;         // asked for: the hand that has the gun from the next frame on
static const char *g_handWhy;

// From any place in a frame: the next one starts with the gun in that hand, whatever hand or place it was in.
void Controls_SetGunHand(int right, const char *why)
{
    g_handNext = right != 0;
    g_handWhy = why;
}

static void ApplyGunHand(void)
{
    static const int bts[4] = { BT_PTRIGGER, BT_PGRIP, BT_STRIGGER, BT_SGRIP };
    static int inLevel;
    int k, level = VR_PlayerClient() != NULL;
    if (!level) {
        g_handNext = -1;
        if (inLevel) g_gunRight = ccfg.rightHanded;
    }
    inLevel = level;
    if (g_handNext < 0) return;
    if (g_handNext != g_gunRight) {
        Log("gun: the %s hand fires now (%s)", g_handNext ? "right" : "left", g_handWhy);
        // what the hands hold down was for the gun as it was: let go here, and no press for the other hand's buttons
        for (k = 0; k < 4; k++) {
            if (ccfg.hold[bts[k]][0] && g_btnDown[bts[k]] && !g_btnHolding[bts[k]]) g_btnDown[bts[k]] = 0;   // (a short press, not run)
            else SetButton(bts[k], 0);
        }
        if (g_useEnt) { g_useEnt = 0; Cbuf("-activate\n"); }
        g_gunRight = g_handNext;
        g_trigEaten[0] = g_trigEaten[1] = 1;
        g_domGripEaten = g_domGripWas = g_domTrigWas = 1;
        g_offGripEaten = g_offGripWas = 1;
        g_twoHand = g_support = g_magHold = 0;
        g_heldN = g_gripHad = 0;
        g_smoothInit = g_aimInit = 0;
    }
    k = g_gunIn == GUN_AIR;
    GunTo(GUN_DOM, g_handWhy);
    if (Holds()) g_domGripEaten = g_domGripWas = 1;   // the grip that holds it does nothing else
    if (!k) g_easeT = 0;   // (caught: it turns to the hand)
    g_handNext = -1;
}

// What was held as the gun changed hands does nothing until it is let go.
static void EatInputs(int off)
{
    int h;
    for (h = 0; h < 2; h++) {
        if (g_in.trigger[h] < 0.35f) g_trigEaten[h] = 0;
        if (g_trigEaten[h]) g_in.trigger[h] = 0;
    }
    if (g_in.grip[off] < 0.35f) g_offGripEaten = 0;
}

void Controls_Frame(float dt, const vr_pose_t *menuScreen, float w, float h)
{
    int dom, off, ms, zd, zo, fr, zf;
    int menu = (MEM(int, ADDR_cls_keyCatchers) & KEYCATCH_UI) != 0, pin, binoc;
    UpdateTake();
    ApplyGunHand();
    dom = g_gunRight; off = 1 - dom;
    if (Reload_SimOn()) Reload_SimInput(&g_in, dom);
    else if (g_fakeHands == 4) FakeGrips(&g_in, dom);
    else if (g_fakeHands == 8) FakeInput(&g_in, dom);
    else if (g_fakeHands == 7) FakeAim(&g_in, dom);
    else if (g_fakeHands == 12) FakeTurret(&g_in, dom);
    else if (g_fakeHands >= 20 && g_fakeHands <= 23) FakeTank(&g_in, dom);
    else if (g_fakeHands == 9) FakeBinoc(&g_in, dom);
    else if (g_fakeHands == 13) FakeToss(&g_in);
    else if (g_fakeHands == 14) FakeHold(&g_in);
    else if (g_fakeHands == 15 || g_fakeHands == 16) FakeItem(&g_in, dom);
    else if (g_fakeHands == 10) FakeTakes(&g_in);
    else if (g_fakeHands >= 2) FakeThrows(&g_in, dom);
    else if (g_fakeHands) FakeInput(&g_in, dom);
    else XR_GetInput(&g_in);
    EatInputs(off);
    Reload_Frame(g_gunIn == GUN_OFF ? dom : off, g_in.active, g_gunIn == GUN_OFF || g_gunIn == GUN_AIR ? &g_gun : &g_in.hand[dom], Controls_GunIn());
    g_moveF = g_moveR = 0;
    g_turnRate = 0;
    if (!g_in.active) { ReleaseAll(); return; }
    if (!g_tc.on) UpdateGunPose(dom, off, dt);
    else if ((g_gunValid = g_in.handValid[dom]) != 0) g_gun = g_in.hand[dom];

    if (menu) {
        if (!g_inMenu) {
            // what is held as the menu opens (the Menu button that opened it) acts only after a release:
            // seen as a new press, the Menu button closed the menu it had just opened
            ReleaseAll();
            MenuButtonStates(g_menuBtn);
            g_inMenu = 1;
        }
        MenuControls(menuScreen, w, h);
        return;
    }
    if (g_inMenu) {
        // leaving a menu: buttons still held from it act only once released
        if (AnyMenuButton() || g_in.trigger[0] > 0.3f || g_in.trigger[1] > 0.3f || g_in.buttons) { memset(g_menuBtn, 0, sizeof(g_menuBtn)); return; }
        g_inMenu = 0;
    }

    {
        // a skippable cinematic (the campaign's movies): the trigger or A stops it
        static int cinBtn;
        int h = MEM(int, ADDR_cin_handle), now = g_in.trigger[dom] > 0.6f || (g_in.buttons & VRB_A);
        if (h >= 0 && h < 16 && MEM(BYTE, ADDR_cin_skippable)) {
            if (now && !cinBtn) { Log("cinematic: skipped (the game's own stop)"); Controls_SkipCinematic(); }
            cinBtn = now;
        } else cinBtn = 0;
    }
    UpdateHandMotion(dt);
    UpdateItem(dt);
    if (g_tc.on) { TurretControls(dom, off, dt); return; }
    pin = UpdatePin();   // a hand on a grenade's pin does nothing else
    if (pin >= 0) g_gripWas[pin] = 1;
    {
        // the binoculars in a hand: its trigger spots for the artillery (the game's use), and neither trigger does anything else
        int h = VR_BinocHand();
        SpotButton(h >= 0 && !VR_Vehicle() && !g_item.state && g_in.trigger[h] > (g_spotOn ? 0.35f : 0.65f));
        binoc = h >= 0 || g_binocCrawl;
    }
    SetButton(BT_PTRIGGER, (!binoc || VR_Vehicle()) && pin != dom && Pressed(g_in.trigger[dom], BT_PTRIGGER));
    // the body's zones first: a grip taken there is not "use", melee or the handguard
    // (fr: the hand the reload listens to, zf: its grip is taken)
    fr = g_gunIn == GUN_OFF ? dom : off;
    zd = zo = 0;
    // closed on the gun that both hands hold, or as it takes it again: not a press at a zone (the binoculars, at the hip)
    if (fr == off && !g_zoneGrip[dom] && (g_domGripEaten || g_twoHand || g_support) && g_in.grip[dom] > 0.35f) g_gripWas[dom] = 1;
    if (fr == off) zd = pin == dom ? 1 : UpdateZone(dom);
    if (g_gunIn != GUN_AIR && ReloadHand() && pin != fr && !g_zoneGrip[fr] && !(fr == dom && g_domGripEaten)) {
        // a manual reload under way: this grip takes the magazine at the waist (the lower back counts too, so that no
        // grenade is taken by mistake), holds it, or takes the slide
        int z = HandZone(fr), down = g_in.grip[fr] > (g_gripWas[fr] ? 0.35f : 0.65f);
        Reload_OffGrip(down, z == ZONE_WAIST_L || z == ZONE_WAIST_R || z == ZONE_WAIST_F || z == ZONE_BACK);
        g_gripWas[fr] = down;
        g_zoneIn[fr] = z;
        zf = 1;
    } else {
        Reload_OffGrip(g_gunIn != GUN_AIR && g_in.grip[fr] > 0.5f, 0);
        zf = pin == fr ? 1 : fr == off && (g_twoHand || g_support) ? 0 : UpdateZone(fr);
    }
    if (fr == off) zo = zf; else zd = zf;
    if (g_domGripEaten) zd = 1;   // it took the gun
    if (g_twoHand || g_support) g_gripWas[off] = 1;   // the handguard's grip: not a press at a zone when it lets go
    GripUse(dom, zd, off, zo);
    // (beside a fixed machine gun, only a hand on it takes it, not the use key's look from afar)
    SetButton(BT_PGRIP, !zd && g_gripUseHand != dom && !VR_TurretBy() && Pressed(g_in.grip[dom], BT_PGRIP));
    UpdateWatchGesture(off);

    {
        // The free hand's trigger is "use" (as the CoD 1 mod's) when that HAND is at something made to be used (a
        // trigger_use: switches, explosives to plant): +activate is held with the aim on it (UpdateViewAngles) and it
        // does nothing else; anywhere else it is its own button (aim down the sights). Taken at the press only.
        int down = g_useEnt ? g_in.trigger[off] > 0.35f : g_in.trigger[off] > 0.65f;
        if (down && !binoc && pin != off && !g_useEnt && !g_useTrigWas && !g_btnDown[BT_STRIGGER] && !g_twoHand && g_in.handValid[off]) {
            int ent = VR_UsableNear(g_in.hand[off].pos);
            if (ent && !VR_TurretIs(ent)) {
                g_useEnt = ent;
                Cbuf("+activate\n");
                XR_Haptic(off, 0.4f, 30);
                Log("use: the free hand's trigger uses entity %d", ent);
            }
        } else if (!down && g_useEnt) {
            g_useEnt = 0;
            Cbuf("-activate\n");
        }
        g_useTrigWas = down;
        {
            // a scoped rifle: the free hand's trigger held zooms (aim down the sights, +speed), as the CoD 1 mod's
            static int zoomOn;
            int scoped = VR_ScopedWeapon() && !VR_ScopeLens(), want = 0;   // (looked through: nothing to press)
            if (scoped && !g_useEnt && pin != off && g_gunIn < GUN_AWAY) want = g_in.trigger[off] > (zoomOn ? 0.35f : 0.65f);
            if (want != zoomOn) { zoomOn = want; Cbuf(want ? "+speed\n" : "-speed\n"); }
            SetButton(BT_STRIGGER, !binoc && pin != off && !scoped && !g_useEnt && Pressed(g_in.trigger[off], BT_STRIGGER));
        }
    }
    SetButton(BT_SGRIP, !g_twoHand && !g_support && !g_offGripEaten && !zo && g_gripUseHand != off && Pressed(g_in.grip[off], BT_SGRIP));   // on the handguard it holds the gun
    {
        int face[4];
        face[FACE_A] = (g_in.buttons & VRB_A) != 0;
        face[FACE_B] = (g_in.buttons & VRB_B) != 0;
        face[FACE_X] = (g_in.buttons & VRB_X) != 0;
        face[FACE_Y] = (g_in.buttons & VRB_Y) != 0;
        UpdateFaceButtons(face);
    }
    UpdateAutoAds(g_head);
    SetButton(BT_LCLICK, (g_in.buttons & VRB_LSTICK) != 0);
    SetButton(BT_RCLICK, (g_in.buttons & VRB_RSTICK) != 0);
    SetButton(BT_MENU, (g_in.buttons & VRB_MENU) != 0);
    UpdateHolds();
    NoteUseHand(dom, off);

    // walking: the move stick, relative to where the head points (AddVrMove)
    ms = MoveHand();
    g_moveF = Dead(g_in.stick[ms][1]);
    g_moveR = Dead(g_in.stick[ms][0]);
    // turning, stance and the rest: the other stick
    FreeStick(1 - ms, dt);
}

int Controls_InMenu(void) { return g_inMenu; }

// Which hand runs +activate, the game's use: a grip or the free hand's trigger at something, or a hand's own button bound to
// it. Kept half a second: the game picks the thing up in its next frame, when the hand may have let go already.

static void NoteUseHand(int dom, int off)
{
    static const int bts[4] = { BT_PTRIGGER, BT_PGRIP, BT_STRIGGER, BT_SGRIP };
    int h = -1, k;
    if (g_gripUseEnt) h = g_gripUseHand;
    else if (g_useEnt) h = off;
    else for (k = 0; k < 4 && h < 0; k++)
        if (g_btnDown[bts[k]] && !_stricmp(ccfg.bind[bts[k]], "+activate")) h = k < 2 ? dom : off;
    if (h >= 0) { g_useHand = h; g_useHandAt = GetTickCount(); }
}

int Controls_PickupSlot(int *hand)
{
    int act;
    if (!ccfg.pickupByHand || !g_in.active || g_useHand < 0 || GetTickCount() - g_useHandAt > 500) return 0;
    *hand = g_useHand;
    act = ccfg.zoneAct[g_useHand ? 0 : 1];   // the right shoulder, the left one
    return act == ZA_PRIMARY ? 1 : act == ZA_PRIMARYB ? 2 : 0;
}

// ---------------------------------------------------------------------------
// Key hints (as the CoD 1 mod's HookKeyBindingText): "Press [{+activate}] to use" names the controller button that
// runs the command instead of the keyboard key. The game's binding text function (0x4cdbf0: command in ECX, out[256] in
// ESI, returns how many keys are bound; the cgame's text parser and its hints call it) is detoured; a command no
// controller button runs keeps the game's text.
// ---------------------------------------------------------------------------
static const char *ButtonName(int b)
{
    int right = MoveHand() == 0;   // the stick that does not move you is the right one
    switch (b) {
    case BT_PTRIGGER:  return g_gunRight ? "RIGHT TRIGGER" : "LEFT TRIGGER";
    case BT_PGRIP:     return g_gunRight ? "RIGHT GRIP" : "LEFT GRIP";
    case BT_STRIGGER:  return g_gunRight ? "LEFT TRIGGER" : "RIGHT TRIGGER";
    case BT_SGRIP:     return g_gunRight ? "LEFT GRIP" : "RIGHT GRIP";
    case BT_A:         return "A";
    case BT_B:         return "B";
    case BT_X:         return "X";
    case BT_Y:         return "Y";
    case BT_LCLICK:    return "LEFT STICK CLICK";
    case BT_RCLICK:    return "RIGHT STICK CLICK";
    case BT_MENU:      return "MENU";
    case BT_STICKUP:   return right ? "RIGHT STICK UP" : "LEFT STICK UP";
    case BT_STICKDOWN: return right ? "RIGHT STICK DOWN" : "LEFT STICK DOWN";
    case BT_STICKLEFT: return right ? "RIGHT STICK LEFT" : "LEFT STICK LEFT";
    case BT_STICKRIGHT: return right ? "RIGHT STICK RIGHT" : "LEFT STICK RIGHT";
    }
    return "?";
}

// Does a button's command line run cmd? ("toggleads|leaveads" runs toggleads; the game's hints ask for +speed, the
// hold-to-aim command, which the mod's aim-down-sights button stands for)
static int BindRuns(const char *bind, const char *cmd)
{
    size_t n = strcspn(bind, "|");
    if (!bind[0]) return 0;
    if (strlen(cmd) == n && !_strnicmp(bind, cmd, n)) return 1;
    return !_stricmp(cmd, "+speed") && !_strnicmp(bind, "toggleads", 9);
}

static int __cdecl KeyBindingText(const char *cmd, char *out)
{
    char text[256] = "";
    int b, n = 0, f, m;
    static const char faces[] = "ABXY";
    if (!g_in.active || !cmd || !cmd[0]) return -1;
    if (!_stricmp(cmd, "+forward") || !_stricmp(cmd, "+back") || !_stricmp(cmd, "+moveleft") || !_stricmp(cmd, "+moveright") ||
        (g_tc.on && !_stricmp(cmd, "+activate"))) {   // (at a fixed machine gun: the move stick leaves it)
        _snprintf(text, sizeof(text), "%s STICK", MoveHand() ? "RIGHT" : "LEFT");
        n = 1;
    }
    for (b = 0; b < BT_COUNT && !n; b++) {
        const char *name = ButtonName(b);
        if (BindRuns(ccfg.bind[b], cmd) || BindRuns(ccfg.hold[b], cmd)) {
            size_t len = strlen(text);
            _snprintf(text + len, sizeof(text) - len, "%s%s%s", n ? " or " : "", BindRuns(ccfg.bind[b], cmd) ? "" : "HOLD ", name);
            n++;
        }
    }
    for (m = 0; m < 4 && n < 3; m++)   // a shortcut: the wildcard held, then the other button
        for (f = 0; f < 4; f++)
            if (IsWildcard(m) && BindRuns(ccfg.shortcut[m][f], cmd)) {
                size_t len = strlen(text);
                _snprintf(text + len, sizeof(text) - len, "%s%c + %c", n ? " or " : "", faces[m], faces[f]);
                n++;
            }
    if (!_stricmp(cmd, "+frag") || !_stricmp(cmd, "+smoke") || !_stricmp(cmd, "+binoculars") || !_stricmp(cmd, "+breath_binoculars")) {
        // the body zone that holds that grenade, or the binoculars
        static const char *const where[7] = { "THE RIGHT SHOULDER", "THE LEFT SHOULDER", "THE LOWER BACK", "THE CHEST",
                                              "THE LEFT HIP", "THE RIGHT HIP", "THE FRONT OF THE WAIST" };
        int z, want = !_stricmp(cmd, "+frag") ? ZA_GRENADE : !_stricmp(cmd, "+smoke") ? ZA_SMOKE : ZA_BINOC;
        for (z = 0; z < 7 && n < 3; z++)
            if (ccfg.zoneAct[z] == want) {
                size_t len = strlen(text);
                _snprintf(text + len, sizeof(text) - len, "%sGRIP AT %s", n ? " or " : "", where[z]);
                n++;
            }
    }
    if (!n) return -1;
    text[sizeof(text) - 1] = 0;
    strncpy(out, text, 255);
    out[255] = 0;
    {
        static int logged;
        if (logged < 8) { logged++; Log("key hint: [%s] -> %s", cmd, text); }
    }
    return n;
}

static __declspec(naked) void hk_KeyBinding(void)
{
    __asm {
        pushad
        push esi
        push ecx
        call KeyBindingText
        add esp, 8
        cmp eax, -1
        je fallback
        mov [esp + 28], eax      // pushad's EAX: the count is returned
        popad
        ret
    fallback:
        popad
        sub esp, 0x100           // the 6 bytes moved here
        mov eax, ADDR_KeyBindingText + 6
        jmp eax
    }
}

// The script's getKeyBinding(): what it gives is a reference to a localized text ("SPACE"), put in a hint's text ("Hold SPACE
// to turn the base of your tank"). While the player drives, the reference is one of the mod's, whose text is the button.
#define HINT_REFS 8
static char g_hintText[HINT_REFS][64];
static int  g_hintRefs;

const char *Controls_HintText(const char *ref)
{
    int n;
    if (strncmp(ref, "VR_KEY_", 7)) return NULL;
    n = atoi(ref + 7);
    return n >= 0 && n < g_hintRefs ? g_hintText[n] : NULL;
}

static int __cdecl hk_KeyNames(const char *cmd, char *out)
{
    char text[256];
    int n;
    if (VR_Vehicle() && KeyBindingText(cmd, text) > 0) {
        text[sizeof(g_hintText[0]) - 1] = 0;
        for (n = 0; n < g_hintRefs && strcmp(g_hintText[n], text); n++) ;
        if (n < HINT_REFS) {
            if (n == g_hintRefs) { strcpy(g_hintText[n], text); g_hintRefs++; }
            _snprintf(out, 0x80, "VR_KEY_%d", n);
            out[0x80] = 0;   // the second key: none
            return 1;
        }
    }
    return ((int (__cdecl *)(const char *, char *))ADDR_Key_GetBindingNames)(cmd, out);
}

static void InstallKeyHints(void)
{
    static const BYTE pro[6] = { 0x81, 0xEC, 0x00, 0x01, 0x00, 0x00 };   // sub esp, 100h
    BYTE *p = (BYTE *)ADDR_KeyBindingText;
    DWORD old, site = ADDR_Key_GetBindingNames_call;
    if (MEM(BYTE, site) == 0xE8 && site + 5 + MEM(DWORD, site + 1) == ADDR_Key_GetBindingNames) {
        VirtualProtect((void *)site, 5, PAGE_EXECUTE_READWRITE, &old);
        MEM(DWORD, site + 1) = (DWORD)hk_KeyNames - (site + 5);
        VirtualProtect((void *)site, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), (void *)site, 5);
    } else if (site + 5 + MEM(DWORD, site + 1) != (DWORD)hk_KeyNames) Log("key hints: unexpected call in getKeyBinding, the scripts' hints kept");
    if (p[0] == 0xE9) return;   // done (a new device after vid_restart)
    if (memcmp(p, pro, 6)) { Log("key hints: unexpected bytes at the binding text function, keyboard names kept"); return; }
    VirtualProtect(p, 6, PAGE_EXECUTE_READWRITE, &old);
    p[0] = 0xE9;
    MEM(DWORD, p + 1) = (DWORD)hk_KeyBinding - ((DWORD)p + 5);
    p[5] = 0x90;
    VirtualProtect(p, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 6);
}

// The move stick (-1 .. 1, up = forward) and the hand it is on; 0 = no controllers.
int Controls_MoveStick(float *x, float *y, int *hand)
{
    int ms = MoveHand();
    if (!g_in.active || g_inMenu) return 0;
    *x = g_in.stick[ms][0];
    *y = g_in.stick[ms][1];
    *hand = ms;
    return 1;
}

int Controls_BinocHand(void)
{
    int h = BinocHeldBy();
    return h < 0 ? g_gunRight : h;
}

int Controls_HandPose(int h, vr_pose_t *out)
{
    if (!g_in.active || h < 0 || h > 1 || !g_in.handValid[h]) return 0;
    *out = g_in.hand[h];
    return 1;
}
int Controls_UseTarget(void) { return g_in.active ? (g_useEnt ? g_useEnt : g_gripUseEnt) : 0; }
int Controls_ObjectivesHeld(void) { return g_scoresHeld; }
int Controls_GrenadeHand(void) { return g_grenadeHand; }

static signed char ClampMove(int v) { return (signed char)(v > 127 ? 127 : v < -127 ? -127 : v); }

// CL_FinishMove(EBX = usercmd): the stick is added to the keyboard's movement first. The game
// moves relative to the aim (the gun hand); the stick is meant relative to the head, so it is
// turned by the yaw between them.
static void __cdecl AddVrMove(BYTE *cmd)
{
    float d, c, s, f, r;
    VR_OnCreateCmd();
    // the binoculars held: walking as fast as without them. Lying down the button is left, the game goes by it there
    if (VR_BinocHand() >= 0 && !(MEM(int, ADDR_cg_ps + PS_OFS_pmFlags) & PMF_PRONE)) MEM(int, cmd + USERCMD_buttons) &= ~BUTTON_ADS;
    if (VR_Vehicle()) {
        // a vehicle: the stick is its throttle and its steering, along the hull whatever the head and the hand look at
        cmd[USERCMD_forwardmove] = ClampMove((signed char)cmd[USERCMD_forwardmove] + (int)(g_moveF * 127.0f));
        cmd[USERCMD_rightmove] = ClampMove((signed char)cmd[USERCMD_rightmove] + (int)(g_moveR * 127.0f));
        return;
    }
    if (!VR_StickWalks()) return;   // Blink / Shift: the stick aims a jump, it does not walk
    if (g_moveF == 0 && g_moveR == 0) {
        // lying down with the binoculars held: a move of the head is no crawl, which would put them down (BinocCrawl)
        if ((MEM(int, ADDR_cg_ps + PS_OFS_pmFlags) & PMF_PRONE) && BinocHeldBy() >= 0) return;
        // roomscale: the soldier walks to where the real head went (VR_RoomMove, already relative to the game's view)
        if (VR_RoomMove(&f, &r)) {
            cmd[USERCMD_forwardmove] = ClampMove((signed char)cmd[USERCMD_forwardmove] + (int)(f * 127.0f));
            cmd[USERCMD_rightmove] = ClampMove((signed char)cmd[USERCMD_rightmove] + (int)(r * 127.0f));
        }
        return;
    }
    d = VR_MoveYawOffset() * (3.14159265f / 180.0f);
    c = cosf(d); s = sinf(d);
    f = g_moveF * c + g_moveR * s;
    r = g_moveR * c - g_moveF * s;
    cmd[USERCMD_forwardmove] = ClampMove((signed char)cmd[USERCMD_forwardmove] + (int)(f * 127.0f));
    cmd[USERCMD_rightmove] = ClampMove((signed char)cmd[USERCMD_rightmove] + (int)(r * 127.0f));
}

// The binoculars held while crawling: the game takes them down as the player moves and the held key brings them up again, many
// times a second. They stay down until the player has lain still for a moment.
#define BINOC_CRAWL_MS 400
static void BinocCrawl(const BYTE *cmd)
{
    static DWORD movedAt;
    DWORD now = GetTickCount();
    int crawl;
    if (BinocHeldBy() < 0 || g_item.state == ITEM_GONE) { g_binocCrawl = 0; return; }   // the grip let go: put away there
    if (!(MEM(int, ADDR_cg_ps + PS_OFS_pmFlags) & PMF_PRONE)) crawl = 0;
    else if (cmd[USERCMD_forwardmove] || cmd[USERCMD_rightmove]) { movedAt = now; crawl = 1; }
    else crawl = g_binocCrawl && now - movedAt < BINOC_CRAWL_MS;
    if (crawl == g_binocCrawl) return;
    g_binocCrawl = crawl;
    Cbuf(crawl ? "-binoculars\n" : "+binoculars\n");
}

static void __cdecl FinishVrMove(BYTE *cmd)
{
    AddVrMove(cmd);
    BinocCrawl(cmd);
}

static __declspec(naked) void hk_FinishMove(void)
{
    __asm {
        pushad
        push ebx
        call FinishVrMove
        add esp, 4
        popad
        mov eax, ADDR_CL_FinishMove
        jmp eax
    }
}

int Controls_Install(void)
{
    DWORD site = ADDR_CL_FinishMove_call, old;
    InstallKeyHints();
    if (MEM(BYTE, site) != 0xE8 || site + 5 + MEM(DWORD, site + 1) != ADDR_CL_FinishMove) {
        if (site + 5 + MEM(DWORD, site + 1) == (DWORD)hk_FinishMove) return 1;
        Log("controls: CL_FinishMove call not found, no stick movement");
        return 0;
    }
    VirtualProtect((void *)site, 5, PAGE_EXECUTE_READWRITE, &old);
    MEM(DWORD, site + 1) = (DWORD)hk_FinishMove - (site + 5);
    VirtualProtect((void *)site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)site, 5);
    return 1;
}
