// Manual reload, prototype ([ManualReload] Enabled=1; weapons of g_specs only, the others keep the game's reload).
//
//   reload button           the magazine falls out (a round in the chamber stays; the rest goes back to the reserve)
//   free grip at the waist  takes a new magazine; letting go drops it
//   up into the gun's well  a quarter of the way in, the hand opens and turns under the magazine; the player's hand then
//                           pushes it home, a grip no longer needed. A round is still in the chamber: ready
//   chamber empty           the slide is held back: pull it with the free hand and let go, press the reload button or
//                           the trigger (that press chambers the round, the next one fires)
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
} spec_t;

static const spec_t g_specs[] = {
    { "TT30", { 0.26f, 0.0f, 0.27f }, { 0.224f, 0.0f, 0.975f }, 3.7f, 1.7f, { 0.2f, 0.0f, -0.35f },
      { { -3.35f, 0.25f, -1.35f }, { 0.96f, 0.28f, 0.0f }, { 0.27f, -0.94f, -0.19f } },
      { { -2.75f, 0.35f, -2.12f }, { 0.95f, -0.20f, -0.22f }, { 0.224f, 0.0f, 0.975f } },
      { { -1.55f, 3.75f, 0.8f }, { 0.40f, -0.90f, -0.12f }, { -0.05f, -0.10f, -1.0f } }, { 148, 669, 152, 412, 0 } },
};

enum { MAG_IN, MAG_OUT, MAG_HELD, MAG_PUSH };   // MAG_PUSH: in the well, the palm under it
#define PIVOT_SECS 0.15f    // the hand turns under it
#define PUSH_SLACK 1.5f     // cm the hand comes back before it pushes again (a hand that trembles does not push)
typedef struct { int mag, needRack; } wstate_t;

static struct { int enabled, simulate; float insertCm, slideCm, pushCm; } rcfg;
static wstate_t g_w[MAX_WEAPONS];
static const spec_t *g_spec;         // the weapon in the hand, NULL = not one of ours
static int    g_index, g_off, g_active, g_pressTaken, g_trigTaken;
static int    g_gripWas, g_slideHeld, g_slidePress;
static float  g_slideStart, g_slidePull;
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
static int    g_near;                // the held magazine is at the well (one tick of vibration)
// The loose magazine: its middle, speed and axes (world; rot[j] = axis j). from: 1 = out of the gun, 2 = out of the hand.
static struct { int on, from, rest; float pos[3], vel[3], rot[3][3], n[3]; DWORD since, last; } g_fall;
static struct { DWORD at; float pos[3], vel[3], rot[3][3]; } g_carry;   // the one in the hand (world), for the drop
static const float g_palm[3] = { 3.2f, -0.2f, 0.9f };   // the middle of the hand from the wrist bone, in its frame
static float  g_simSlide[3];         // the same to the slide's grip, held back
static float  g_simPalm[3], g_simMag[3], g_simAxis[3];   // from the free controller to the palm and to the magazine held
static float  g_simWell[3];          // metres from the gun hand to the seated magazine, in its axes (Simulate)
static int    g_simWellOk;

static float g_simT = -1;
const float g_simShots[SIM_SHOTS] = { 0.7f, 3.15f, 3.35f, 3.9f, 5.2f, 6.9f, 7.02f, 7.15f, 14.0f, 17.75f, 18.05f, 18.9f, 19.2f, 21.2f, 24.2f };   // Simulate: the pictures
float Reload_SimTime(void) { return g_simT; }
int Reload_SimOn(void) { return rcfg.simulate; }

void Reload_LoadConfig(int (*getInt)(const char *, const char *, int), float (*getFloat)(const char *, const char *, float))
{
    static int logged = -1;
    rcfg.enabled  = getInt("ManualReload", "Enabled", 0);
    rcfg.simulate = getInt("ManualReload", "Simulate", 0);
    rcfg.insertCm = getFloat("ManualReload", "InsertRadius", 5.0f);
    rcfg.slideCm  = getFloat("ManualReload", "SlideRadius", 10.0f);
    rcfg.pushCm   = getFloat("ManualReload", "PushTravel", 2.5f);
    if (rcfg.pushCm < 0.5f) rcfg.pushCm = 0.5f;
    if (rcfg.enabled != logged) { logged = rcfg.enabled; Log("manual reload: %s", logged ? "on" : "off"); }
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

// The reserve fills the clip (PM_ReloadClip).
static void FillClip(void)
{
    BYTE *ps = VR_PlayerClient();
    int *c, *r, n;
    if (!ps || !g_spec) return;
    c = Clip(ps, g_index); r = Reserve(ps, g_index);
    n = MEM(int, Def(g_index) + WEAPDEF_OFS_clipSize) - *c;
    if (n > *r) n = *r;
    if (n > 0) { *c += n; *r -= n; }
    Log("manual reload: %s ready, %d in the gun, %d in reserve", g_spec->name, *c, *r);
}

static int DomHand(void) { return 1 - g_off; }

static void Chamber(void)
{
    g_w[g_index].needRack = 0;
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
    if (!Rounds(&clip, &reserve)) return;
    XR_Haptic(g_off, 0.9f, 45);
    XR_Haptic(DomHand(), 0.7f, 45);
    if (clip > 0) { Log("manual reload: magazine in"); FillClip(); }
    else { s->needRack = 1; Log("manual reload: magazine in, chamber empty: the slide next"); }
}

// ---- once per controller frame --------------------------------------------------------------------------------------
void Reload_Frame(int offHand, int controllersActive)
{
    BYTE *ps = VR_PlayerClient();
    int w, clip, reserve;
    wstate_t *s;
    g_off = offHand;
    if (!ps) {   // no level: every gun is whole again
        memset(g_w, 0, sizeof(g_w));
        Proxy_SetTwoSidedGun(NULL);
        g_spec = NULL; g_active = 0; g_fall.on = 0; g_simWellOk = 0;
        return;
    }
    w = MEM(int, ps + PS_OFS_weapon);
    if (w != g_index || !g_spec) {
        if (g_index > 0 && g_index < MAX_WEAPONS && (g_w[g_index].mag == MAG_HELD || g_w[g_index].mag == MAG_PUSH)) g_w[g_index].mag = MAG_OUT;
        g_index = w;
        g_spec = SpecOf(w);
        g_slideHeld = 0; g_slidePull = 0; g_near = 0; g_fall.on = 0;
    }
    g_active = rcfg.enabled && controllersActive && g_spec && !(MEM(int, ps + PS_OFS_pmFlags) & (PMF_BINOCULARS | 0x10));
    if (!rcfg.simulate || fmodf(g_simT, 24.5f) < 19.05f || fmodf(g_simT, 24.5f) > 19.3f) Proxy_SetTwoSidedGun(g_active ? g_spec->verts : NULL);
    if (!g_spec || !Rounds(&clip, &reserve)) return;
    s = &g_w[g_index];
    // the game filled the gun itself (a checkpoint loaded, a script): it has its magazine
    if ((s->mag != MAG_IN && clip > 1) || (s->needRack && clip > 0)) {
        Log("manual reload: the gun was filled by the game (%d)", clip);
        s->mag = MAG_IN;
        s->needRack = 0;
    }
}

int Reload_Button(int down)
{
    int clip, reserve, keep;
    wstate_t *s;
    BYTE *ps;
    if (!down) { int t = g_pressTaken; g_pressTaken = 0; return t; }
    if (!g_active || !Rounds(&clip, &reserve)) return 0;
    g_pressTaken = 1;
    s = &g_w[g_index];
    if (s->needRack) { Log("manual reload: slide let go (button)"); Chamber(); return 1; }
    if (s->mag != MAG_IN) return 1;
    keep = clip > 0 ? 1 : 0;
    if (reserve + clip - keep <= 0) { XR_Haptic(DomHand(), 0.2f, 20); return 1; }   // no other round: the magazine stays
    ps = VR_PlayerClient();
    *Reserve(ps, g_index) += clip - keep;
    *Clip(ps, g_index) = keep;
    s->mag = MAG_OUT;
    memset(&g_fall, 0, sizeof(g_fall));
    g_fall.on = g_fall.from = 1;
    XR_Haptic(DomHand(), 0.6f, 35);
    Log("manual reload: magazine out, %d in the chamber, %d in reserve", keep, reserve + clip - keep);
    return 1;
}

// The slide back on a new magazine: the trigger lets it go. The press is taken whole, so it never fires as well.
int Reload_Trigger(int down)
{
    int clip, reserve;
    if (!down) { int t = g_trigTaken; g_trigTaken = 0; return t; }
    if (!g_active || !g_w[g_index].needRack || !Rounds(&clip, &reserve)) return 0;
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
    if (!g_active || !Rounds(&clip, &reserve)) return 0;
    return s->mag == MAG_HELD || s->mag == MAG_PUSH || (s->mag == MAG_OUT && reserve > 0) || s->needRack;
}

void Reload_OffGrip(int down, int atPouch)
{
    int press = down && !g_gripWas;
    wstate_t *s;
    g_gripWas = down;
    if (!g_active) return;
    if (press) g_slidePress = 1;   // Pose sees whether the slide is there
    s = &g_w[g_index];
    if (press && s->mag == MAG_OUT && atPouch) {
        s->mag = MAG_HELD;
        g_near = 0;
        g_fall.on = 0;
        g_carry.at = 0;
        XR_Haptic(g_off, 0.6f, 40);
        Log("manual reload: magazine taken");
    } else if (!down && s->mag == MAG_HELD) {
        s->mag = MAG_OUT;
        memset(&g_fall, 0, sizeof(g_fall));
        g_fall.on = 1;
        g_fall.from = 2;
        Log("manual reload: magazine dropped");
    }
    if (!down && g_slideHeld) {
        g_slideHeld = 0;
        if (s->needRack) { Log("manual reload: slide let go (hand)"); Chamber(); }
    }
}

// ---- the engine's reload starts -------------------------------------------------------------------------------------
int __cdecl Reload_Blocks(const BYTE *ps)
{
    return g_active && MEM(int, ps + PS_OFS_weapon) == g_index;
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

int Reload_Install(void)
{
    static const struct { DWORD site; BYTE op; } at[2] = { { ADDR_PM_StartReload_jmp, 0xE9 }, { ADDR_PM_StartReload_call, 0xE8 } };
    int i;
    for (i = 0; i < 2; i++) {
        DWORD to = at[i].site + 5 + MEM(DWORD, at[i].site + 1);
        if (MEM(BYTE, at[i].site) == at[i].op && to == (DWORD)hk_StartReload) return 1;   // done (vid_restart)
        if (MEM(BYTE, at[i].site) != at[i].op || to != ADDR_PM_StartReload) {
            Log("manual reload: unexpected code at %08x, off", at[i].site);
            rcfg.enabled = 0;
            return 0;
        }
    }
    for (i = 0; i < 2; i++) {
        DWORD old;
        VirtualProtect((void *)at[i].site, 5, PAGE_EXECUTE_READWRITE, &old);
        MEM(DWORD, at[i].site + 1) = (DWORD)hk_StartReload - (at[i].site + 5);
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
static void FallMove(float scale, float dt)
{
    const float half = 0.28f;   // half its thickness
    float end[3], n[3] = { 0, 0, 0 }, f, vn;
    int i;
    if (g_fall.rest) {
        // turned flat, and still something under it?
        float a[3], x[3], s, c;
        for (i = 0; i < 3; i++) a[i] = Dot3(g_fall.rot[1], g_fall.n) < 0 ? -g_fall.rot[1][i] : g_fall.rot[1][i];
        x[0] = a[1] * g_fall.n[2] - a[2] * g_fall.n[1];
        x[1] = a[2] * g_fall.n[0] - a[0] * g_fall.n[2];
        x[2] = a[0] * g_fall.n[1] - a[1] * g_fall.n[0];
        s = sqrtf(Dot3(x, x));
        c = Dot3(a, g_fall.n);
        if (s > 0.001f) {
            for (i = 0; i < 3; i++) x[i] /= s;
            Turn(g_fall.rot, x, atan2f(s, c) * (1.0f - expf(-dt / 0.05f)));
        }
        memcpy(end, g_fall.pos, sizeof(end));
        end[2] -= 1.0f;
        if (VR_TraceItem(g_fall.pos, end, half, n) < 1.0f) return;
        g_fall.rest = 0;
        g_fall.vel[0] = g_fall.vel[1] = g_fall.vel[2] = 0;
    }
    g_fall.vel[2] -= 9.81f * scale * dt;
    for (i = 0; i < 3; i++) end[i] = g_fall.pos[i] + g_fall.vel[i] * dt;
    f = VR_TraceItem(g_fall.pos, end, half, n);
    if (f >= 1.0f || Dot3(n, n) < 0.5f) {   // clear (or it started inside something: let through)
        memcpy(g_fall.pos, end, sizeof(end));
        Turn(g_fall.rot, g_fall.rot[1], 2.5f * dt);
        return;
    }
    for (i = 0; i < 3; i++) g_fall.pos[i] += (end[i] - g_fall.pos[i]) * f + n[i] * 0.03f;
    vn = Dot3(g_fall.vel, n);
    if (n[2] > 0.7f && -vn < 1.2f * scale) {
        g_fall.rest = 1;
        memcpy(g_fall.n, n, sizeof(n));
        Log("manual reload: magazine on the ground after %lu ms, %.2f m under the eyes", g_fall.last - g_fall.since, (g_eyeZ - g_fall.pos[2]) / scale);
        return;
    }
    for (i = 0; i < 3; i++) g_fall.vel[i] = (g_fall.vel[i] - n[i] * vn) * 0.6f - n[i] * vn * 0.3f;
}

// Its place this frame, in the model's space. 0 = not to be seen.
static int Fall(const reload_in_t *in, const animMat_t *seated, const float seatR[3][3], const float axis[3], animMat_t *clip)
{
    DWORD now = GetTickCount();
    float d[3], c[3], ax[3][3], dt;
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
        }
        g_fall.since = g_fall.last = now;
        g_fall.from = 0;
    }
    if (now - g_fall.since > 30000) { g_fall.on = 0; return 0; }
    dt = (now - g_fall.last) / 1000.0f;
    if (dt > 0.05f) dt = 0.05f;
    g_fall.last = now;
    g_eyeZ = in->eye[2];
    if (dt > 0) FallMove(in->worldScale, dt);
    // the view weapon is drawn over the world: hidden here when a wall is before it
    if (VR_TraceItem(in->eye, g_fall.pos, 0.0f, d) < 0.98f) return 0;
    for (i = 0; i < 3; i++) d[i] = g_fall.pos[i] - in->org[i];
    for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) ax[j][i] = Dot3(g_fall.rot[j], in->ax[i]);
    Out((const float (*)[3])ax, g_spec->magCentre, c);
    for (i = 0; i < 3; i++) clip->t[i] = Dot3(d, in->ax[i]) - c[i];
    AxesToQuat((const float (*)[3])ax, clip);
    return 1;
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

// The wrist on a part of the gun: h = its place, x and z in the part's frame (spec_t); r, t = the part.
static void HandOn(const float h[3][3], const float r[3][3], const float t[3], float wr[3][3], float wt[3])
{
    float x[3], y[3], z[3], l, d;
    int i;
    l = sqrtf(Dot3(h[1], h[1]));
    for (i = 0; i < 3; i++) x[i] = h[1][i] / l;
    d = Dot3(h[2], x);
    for (i = 0; i < 3; i++) z[i] = h[2][i] - x[i] * d;
    l = sqrtf(Dot3(z, z));
    for (i = 0; i < 3; i++) z[i] /= l;
    y[0] = z[1] * x[2] - z[2] * x[1]; y[1] = z[2] * x[0] - z[0] * x[2]; y[2] = z[0] * x[1] - z[1] * x[0];
    Out(r, x, wr[0]); Out(r, y, wr[1]); Out(r, z, wr[2]);
    Out(r, h[0], wt);
    for (i = 0; i < 3; i++) wt[i] += t[i];
}

static void Pose(BYTE *dobj, reload_in_t *in)
{
    BYTE *skel = MEM(BYTE *, dobj + DOBJ_OFS_skel);
    animMat_t *mats, *clipB, *slideB;
    float seatR[3][3], slideR[3][3], cm = in->worldScale / 100.0f, c[3], seat[3], axis[3];
    float ctrl[3], wrist[3], magR[3][3], handR[3][3], magT[3], palm[3];   // the free hand: its wrist, a magazine held in it, its middle
    static const float zero[3];
    int i, j, clip, reserve, haveOff = in->offValid;
    wstate_t *s = &g_w[g_index];
    if (!skel || !Rounds(&clip, &reserve)) return;
    mats = (animMat_t *)(skel + SKEL_OFS_mats);
    clipB = FindBone(dobj, mats, "j_clip");
    slideB = FindBone(dobj, mats, "j_bolt");
    if (!clipB || !slideB) return;   // another weapon's model for a moment (a switch)
    QuatToAxes(clipB, seatR);
    QuatToAxes(slideB, slideR);
    Out(seatR, g_spec->magCentre, c);
    Out(seatR, g_spec->magAxis, axis);
    for (i = 0; i < 3; i++) seat[i] = clipB->t[i] + c[i];   // the seated magazine's middle (model space)

    if (haveOff) {
        float w[3], offR[3][3], gunR[3][3], rel[3];
        for (i = 0; i < 3; i++)
            w[i] = in->offPos[i] - in->org[i] + (in->offAxis[0][i] * in->offHand[0] + in->offAxis[1][i] * in->offHand[1] + in->offAxis[2][i] * in->offHand[2]) * cm;
        for (i = 0; i < 3; i++) wrist[i] = Dot3(w, in->ax[i]);
        for (i = 0; i < 3; i++) w[i] = in->offReal[i] - in->org[i];
        for (i = 0; i < 3; i++) ctrl[i] = Dot3(w, in->ax[i]);
        for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) {
            offR[j][i] = Dot3(in->offAxis[j], in->ax[i]);
            gunR[j][i] = Dot3(in->gunAxis[j], in->ax[i]);
        }
        // a magazine in the hand is turned with the free controller as the seated one is with the gun's (offR * gunR^T *
        // seatR), and the hand is closed round it: that gives the hand's own turn, then the magazine's place in the palm
        for (j = 0; j < 3; j++) {
            float v[3];
            for (i = 0; i < 3; i++) v[i] = Dot3(gunR[i], seatR[j]);
            Out((const float (*)[3])offR, v, magR[j]);
        }
        HandOn(g_spec->magHand, (const float (*)[3])magR, zero, handR, rel);
        for (i = 0; i < 3; i++) magT[i] = wrist[i] - rel[i];
        Out((const float (*)[3])handR, g_palm, palm);
        for (i = 0; i < 3; i++) palm[i] += wrist[i];
    }

    if (rcfg.simulate && haveOff) {
        // Simulate: where the well and the slide are from the gun hand, the palm and the magazine from the free controller (metres)
        float w[3], e[3], sl[3], m[3];
        Out((const float (*)[3])slideR, g_spec->slideGrip, sl);
        for (i = 0; i < 3; i++) sl[i] += slideB->t[i] - slideR[0][i] * g_spec->slideTravel;
        Out((const float (*)[3])magR, g_spec->magCentre, m);
        for (i = 0; i < 3; i++) m[i] += magT[i];
#define FROM(p, from, axes, out) do { Out(in->ax, p, w); for (i = 0; i < 3; i++) e[i] = w[i] + in->org[i] - from[i]; \
        for (i = 0; i < 3; i++) out[i] = Dot3(e, axes[i]) / in->worldScale; } while (0)
        FROM(seat, in->gunPos, in->gunAxis, g_simWell);
        FROM(sl, in->gunPos, in->gunAxis, g_simSlide);
        FROM(palm, in->offPos, in->offAxis, g_simPalm);
        FROM(m, in->offPos, in->offAxis, g_simMag);
#undef FROM
        Out(in->ax, axis, w);
        for (i = 0; i < 3; i++) g_simAxis[i] = Dot3(w, in->gunAxis[i]);
        g_simWellOk = 1;
    }

    if (s->mag == MAG_HELD && haveOff) {
        float pos[3], d[3], along, side = 0, up;
        Out((const float (*)[3])magR, g_spec->magCentre, c);
        for (i = 0; i < 3; i++) pos[i] = magT[i] + c[i];
        for (i = 0; i < 3; i++) d[i] = pos[i] - seat[i];
        along = Dot3(d, axis);
        for (i = 0; i < 3; i++) { float v = d[i] - axis[i] * along; side += v * v; }
        side = sqrtf(side);
        up = Dot3(magR[2], seatR[2]);
        if (side < rcfg.insertCm * cm && up > 0.6f && along > -1.3f * g_spec->magLen && along < 0.4f * g_spec->magLen) {
            if (!g_near) { g_near = 1; XR_Haptic(g_off, 0.3f, 20); }
            if (along > -0.75f * g_spec->magLen) {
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
            for (i = 0; i < 3; i++) pos[i] = seat[i] + axis[i] * along;
            memcpy(magR, seatR, sizeof(magR));
        } else g_near = 0;
        if (s->mag == MAG_HELD) {
            Out((const float (*)[3])magR, g_spec->magCentre, c);
            for (i = 0; i < 3; i++) clipB->t[i] = pos[i] - c[i];
            AxesToQuat((const float (*)[3])magR, clipB);
            Carry(in, pos, (const float (*)[3])magR);
            in->hand.fingers = HAND_FIST;
            in->hand.placed = 1;
            HandOn(g_spec->magHand, (const float (*)[3])magR, clipB->t, in->hand.r, in->hand.t);
        }
    } else if (s->mag != MAG_IN && s->mag != MAG_PUSH) {
        animMat_t seated = *clipB;
        if (!g_fall.on || !Fall(in, &seated, (const float (*)[3])seatR, axis, clipB))
            for (i = 0; i < 3; i++) clipB->t[i] -= seatR[2][i] * 5000.0f;   // no magazine: out of sight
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
                Log("manual reload: the palm %s the magazine, %.0f%% in", g_push.away ? "leaves" : "is back under", 100 + 100 * g_push.depth / g_spec->magLen);
            }
            if (g_push.away) g_push.touch = a + PUSH_SLACK * cm;
            else {
                if (a > g_push.touch) {
                    g_push.depth += (a - g_push.touch) * -g_push.from / (rcfg.pushCm * cm);
                    if (g_push.depth > 0) g_push.depth = 0;
                    g_push.touch = a;
                } else if (a < g_push.touch - PUSH_SLACK * cm) g_push.touch = a + PUSH_SLACK * cm;
                gap = g_push.touch - a;
            }
        }
        if (k >= 1) g_push.shown += (g_push.depth - g_push.shown) * (1.0f - expf(-dt / 0.03f));
        for (i = 0; i < 3; i++) clipB->t[i] += axis[i] * g_push.shown;
        if (haveOff && !g_push.away) {
            // the hand opens and turns from the magazine's side to under it, a little away from it on the way
            k = k > 1 ? 1 : k; k = k * k * (3 - 2 * k);
            for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) h[j][i] = g_spec->magHand[j][i] + (g_spec->palmHand[j][i] - g_spec->magHand[j][i]) * k;
            for (i = 0; i < 3; i++) h[0][i] -= g_spec->magAxis[i] * (sinf(k * 3.14159f) + gap * k);
            in->hand.fingers = HAND_OPEN;
            in->hand.placed = 1;
            HandOn((const float (*)[3])h, (const float (*)[3])seatR, clipB->t, in->hand.r, in->hand.t);
        }
        if (g_push.shown > -0.04f * g_spec->magLen) Seat();
    }

    // the slide: held back on an empty chamber, drawn further by the hand that has it
    if (s->needRack && haveOff) {
        float g[3], d[3], back, dist;
        Out((const float (*)[3])slideR, g_spec->slideGrip, g);
        for (i = 0; i < 3; i++) d[i] = palm[i] - (slideB->t[i] + g[i] - slideR[0][i] * g_spec->slideTravel);
        dist = sqrtf(Dot3(d, d));
        back = -Dot3(d, slideR[0]);
        if (!g_slideHeld && g_gripWas && g_slidePress && dist < rcfg.slideCm * cm) {
            g_slideHeld = 1;
            g_slideStart = back;
            XR_Haptic(g_off, 0.5f, 30);
        }
        if (g_slideHeld) {
            g_slidePull = back - g_slideStart;
            if (g_slidePull < 0) g_slidePull = 0;
            if (g_slidePull > 0.3f) g_slidePull = 0.3f;   // it is at its stop: a little give
        }
    }
    g_slidePress = 0;
    if (clip <= 0)
        for (i = 0; i < 3; i++) slideB->t[i] -= slideR[0][i] * (g_spec->slideTravel + (g_slideHeld ? g_slidePull : 0));
    if (g_slideHeld && haveOff) {
        in->hand.fingers = HAND_SLIDE;
        in->hand.placed = 1;
        HandOn(g_spec->slideHand, (const float (*)[3])slideR, slideB->t, in->hand.r, in->hand.t);
    }
}

void Reload_PoseWeapon(BYTE *dobj, reload_in_t *in)
{
    if (!g_active || !dobj) return;
    __try {
        Pose(dobj, in);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int logged;
        if (!logged) { logged = 1; Log("manual reload: fault on the view weapon's skeleton"); }
    }
}

// Simulate: the whole skeleton in the log at the pictures' moments (raw = as the game built it, fin = as it is drawn), for
// tools/dev/skel.py.
void Reload_SimDump(BYTE *dobj, int fin, const reload_in_t *in)
{
    static int n[2];
    int models, m, base = 0, b, i, k = n[fin];
    animMat_t *mats;
    BYTE *mt = MEM(BYTE *, ADDR_scrMemTreeBuf);
    if (!rcfg.simulate || !dobj || !g_active || k >= SIM_SHOTS || g_simT < g_simShots[k]) return;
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
                Log("skel %s%d %s %.5f %.5f %.5f %.5f %.4f %.4f %.4f", fin ? "fin" : "raw", k, (const char *)(mt + names[b] * 8 + 4),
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
                Log("skel fin%d %s %.5f %.5f %.5f %.5f %.4f %.4f %.4f", k, m ? "ctrl_off" : "ctrl_gun", a.q[0], a.q[1], a.q[2], a.q[3],
                    Dot3(d, in->ax[0]), Dot3(d, in->ax[1]), Dot3(d, in->ax[2]));
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("simulate: fault in the dump");
    }
}

// ---- Simulate: a whole reload with made-up hands, for tests without a headset ---------------------------------------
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
    if (!g_active) {   // the pistol first
        static DWORD next;
        start = 0;
        if (GetTickCount() >= next) {
            next = GetTickCount() + 2500;
            BYTE *ps = VR_PlayerClient();
            int w, n = MEM(int, ADDR_bg_numWeapons);
            for (w = 1; ps && w <= n && w < MAX_WEAPONS; w++) {
                if (!SpecOf(w)) continue;
                MEM(int, ps + PS_OFS_weapons + (w >> 5) * 4) |= 1 << (w & 31);
                MEM(BYTE, ps + PS_OFS_weaponslots + 1) = (BYTE)w;   // the primary slot
                *Clip(ps, w) = 8;
                *Reserve(ps, w) = 24;
                Log("simulate: weapon %d put in the first slot", w);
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
    if (round == 2 || (round == 1 && rcfg.simulate >= 2)) { static int done; if (!done) { done = 1; Log("simulate: done"); Controls_Command("quit\n"); } }
#define TAP(a) (t >= (a) && t < (a) + 0.15f)
    // 1: two shots, a magazine change with a round in the chamber
    if (TAP(0.0f) || TAP(1.0f)) in->trigger[dom] = 1;
    if (TAP(3.0f)) in->buttons |= VRB_B;
    // 2: the gun emptied, a change with the slide by hand (every other round: with the button)
    for (i = 0; i < 10; i++) if (TAP(9.0f + i * 0.4f)) in->trigger[dom] = 1;
    if (TAP(13.5f) || (round & 1 && TAP(20.5f))) in->buttons |= VRB_B;
    if (rcfg.simulate == 3) {   // with the trigger: held a second (no shot), then pressed again (one shot)
        static const float at[3] = { 20.4f, 21.6f, 22.8f };
        static int n;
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
