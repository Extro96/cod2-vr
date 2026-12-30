// arms: the soldier's arms follow the controllers (as the CoD 1 mod's bone-driven arms, HANDS_EXPERIMENT.md there), on
// the view weapon's own skeleton. Only seen when the arms are not hidden (no main\zz_cod2vr.iwd, launcher Player hands
// = Shown).
//
// CoD2's view weapon is a DObj (weaponInfo 0xf48d80 + weapon * 0x1b8, the DObj at +0): its models (+0x18 count, +0x1c
// the XModel pointers; the hands model first, the gun hung from tag_weapon after it) and its skeleton (+4) of
// DObjAnimMat { quat x y z w, trans xyz, transWeight = 2 / |q|^2 }, 0x20 bytes per bone from skeleton + 0x30, in the
// entity's own frame (model space). The cgame builds it each frame (0x4b6c80 -> DObjCalcSkel 0x472af0) before
// CG_AddViewWeapon places the entity; the renderer skins it after re.AddRefEntityToScene. In between, when the entity's
// place is known (FixViewWeapon), the arm bones are rewritten here.
//
// The hands models (viewmodel_hands_*, 69 bones each, the same rig): tag_torso -> j_shoulder_le / ri -> j_elbow ->
// j_wrist -> the fingers (j_index / mid / ring / pinky / thumb _0 .. _3) and j_flesh; the sleeves (sleave_extra_*,
// sleeve_extra_upper_le), j_sleaveaim and j_wristtwist hang from the elbow. The right arm holds the gun (also when the
// gun is mirrored into the left hand: then it is seen on the left).
//
// The geometry, as in the CoD 1 mod: the shoulders are the player's own (from the eyes, along a torso yaw that follows
// the head slowly); the arm's line is stretched by the model's arm length over the player's, so a straight real arm is
// straight in the game; two-bone IK with the elbow down and out; the upper arm and the forearm are rebuilt from the bend
// plane (no twist at the elbow); each bone group moves rigidly (the forearm with its sleeves, the hand with its fingers).
// The gun hand stays where the animation holds it on the gun: only its arm comes from the real shoulder. The other hand
// goes to its controller and turns with it, the same with every weapon, its fingers closed by the grip and the trigger
// ([Hands] OffHandFollow; 0 = turned as the animation holds it relative to the gun's controller), unless it holds the gun
// (then it goes to the animation's hand, fingers included).
#define _CRT_SECURE_NO_WARNINGS
#include "arms.h"
#include "cod2_addresses.h"
#include <math.h>
#include <string.h>
#include <stdio.h>

#define MEM(type, addr) (*(type *)(addr))
#define MAX_BONES 128

typedef struct { float q[4], t[3], tw; } animMat_t;
typedef struct { float c[3][3]; } rot_t;   // c[j] = the rotation of axis j (column j)

enum { G_NONE, G_UPPER, G_FORE, G_HAND, G_GUN };   // G_GUN: the weapon's own models (in the ri side's groups)
static struct {
    BYTE *dobj;
    void *models[4];
    int   count;                      // bones in the DObj
    signed char group[2][MAX_BONES];  // per side (0 = le, 1 = ri): the group of each bone
    int   shoulder[2], elbow[2], wrist[2];
    int   finger[2][5][4];            // per side: index, mid, ring, pinky, thumb; -1 = none
    int   knuckle[3];                 // the gun hand's (ri): the first joint of its index, middle and little finger
    int   body, pin[2];               // a grenade's: j_gun, and its pin's (j_clip, j_clip_pin); -1 = none
    int   ok;
} g_rig;

static const char *BoneName(WORD id)
{
    BYTE *mt = MEM(BYTE *, ADDR_scrMemTreeBuf);
    return id && mt ? (const char *)(mt + id * 8 + 4) : NULL;
}

static int Side(const char *n)
{
    if (strstr(n, "_le")) return 0;
    if (strstr(n, "_ri")) return 1;
    return -1;
}

// The rig's bones, by name (once per DObj and its models).
static int FindRig(BYTE *dobj)
{
    int nModels = MEM(BYTE, dobj + DOBJ_OFS_numModels), m, base = 0, s, b;
    void **models = (void **)(dobj + DOBJ_OFS_models);
    if (nModels < 1 || nModels > 4) return 0;
    if (g_rig.dobj == dobj && !memcmp(g_rig.models, models, nModels * sizeof(void *))) return g_rig.ok;
    memset(&g_rig, 0, sizeof(g_rig));
    g_rig.dobj = dobj;
    memcpy(g_rig.models, models, nModels * sizeof(void *));
    for (s = 0; s < 2; s++) g_rig.shoulder[s] = g_rig.elbow[s] = g_rig.wrist[s] = -1;
    for (b = 0; b < 40; b++) g_rig.finger[b / 20][b / 4 % 5][b % 4] = -1;
    for (b = 0; b < 3; b++) g_rig.knuckle[b] = -1;
    g_rig.body = g_rig.pin[0] = g_rig.pin[1] = -1;
    for (m = 0; m < nModels; m++) {
        BYTE *parts = models[m] ? MEM(BYTE *, models[m]) : NULL;
        WORD *names;
        int n;
        if (!parts) return 0;
        n = MEM(short, parts);
        names = MEM(WORD *, MEM(BYTE *, parts + 4));
        if (n <= 0 || base + n > MAX_BONES || !names) return 0;
        for (b = 0; b < n; b++) {
            const char *nm = BoneName(names[b]);
            int i = base + b, side, grp = G_NONE;
            if (m > 0) g_rig.group[1][i] = G_GUN;
            if (!nm) continue;
            if (m > 0 && !strcmp(nm, "j_gun")) g_rig.body = i;
            if (m > 0 && !strcmp(nm, "j_clip")) g_rig.pin[0] = i;
            if (m > 0 && !strcmp(nm, "j_clip_pin")) g_rig.pin[1] = i;
            side = Side(nm);
            if (side < 0) continue;
            if (!strncmp(nm, "j_shoulder", 10)) { grp = G_UPPER; g_rig.shoulder[side] = i; }
            else if (!strncmp(nm, "j_elbow", 7)) { grp = G_FORE; g_rig.elbow[side] = i; }
            else if (!strncmp(nm, "j_sleaveaim", 11) || !strncmp(nm, "j_wristtwist", 12) || !strncmp(nm, "sleave_extra", 12) ||
                     !strncmp(nm, "sleeve_extra", 12)) grp = G_FORE;
            else if (!strncmp(nm, "j_wrist", 7)) { grp = G_HAND; g_rig.wrist[side] = i; }
            else if (!strncmp(nm, "j_flesh", 7) || !strncmp(nm, "j_index", 7) || !strncmp(nm, "j_mid", 5) || !strncmp(nm, "j_ring", 6) ||
                     !strncmp(nm, "j_pinky", 7) || !strncmp(nm, "j_thumb", 7)) grp = G_HAND;
            if (grp != G_NONE) g_rig.group[side][i] = (signed char)grp;
            if (side == 1 && !strcmp(nm, "j_index_ri_0")) g_rig.knuckle[0] = i;
            if (side == 1 && !strcmp(nm, "j_mid_ri_0")) g_rig.knuckle[1] = i;
            if (side == 1 && !strcmp(nm, "j_pinky_ri_0")) g_rig.knuckle[2] = i;
            if (grp == G_HAND) {
                static const char *fns[2][5] = { { "j_index_le_", "j_mid_le_", "j_ring_le_", "j_pinky_le_", "j_thumb_le_" },
                                                 { "j_index_ri_", "j_mid_ri_", "j_ring_ri_", "j_pinky_ri_", "j_thumb_ri_" } };
                const char *const *fn = fns[side];
                int f;
                for (f = 0; f < 5; f++) {
                    size_t l = strlen(fn[f]);
                    if (!strncmp(nm, fn[f], l) && nm[l] >= '0' && nm[l] <= '3' && !nm[l + 1]) g_rig.finger[side][f][nm[l] - '0'] = i;
                }
            }
        }
        base += n;
    }
    g_rig.count = base;
    g_rig.ok = g_rig.shoulder[0] >= 0 && g_rig.elbow[0] >= 0 && g_rig.wrist[0] >= 0 &&
               g_rig.shoulder[1] >= 0 && g_rig.elbow[1] >= 0 && g_rig.wrist[1] >= 0;
    Log("arms: %s (%d bones in %d models)", g_rig.ok ? "the view weapon has both arms" : "no j_shoulder / j_elbow / j_wrist _le and _ri in the view weapon",
        base, nModels);
    return g_rig.ok;
}

// ---- vector and rotation helpers ----
static float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void  Cross3(const float a[3], const float b[3], float o[3])
{
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}
static float Norm3(float v[3])
{
    float l = sqrtf(Dot3(v, v));
    if (l > 1e-6f) { v[0] /= l; v[1] /= l; v[2] /= l; }
    return l;
}
static void Apply(const rot_t *r, const float v[3], float o[3])
{
    int i;
    for (i = 0; i < 3; i++) o[i] = r->c[0][i] * v[0] + r->c[1][i] * v[1] + r->c[2][i] * v[2];
}
// a * b
static void Mul(const rot_t *a, const rot_t *b, rot_t *o)
{
    int j;
    for (j = 0; j < 3; j++) Apply(a, b->c[j], o->c[j]);
}
// a * transpose(b)
static void MulT(const rot_t *a, const rot_t *b, rot_t *o)
{
    int j, i;
    for (j = 0; j < 3; j++)
        for (i = 0; i < 3; i++) o->c[j][i] = a->c[0][i] * b->c[0][j] + a->c[1][i] * b->c[1][j] + a->c[2][i] * b->c[2][j];
}
// Right-hand rotation of a frame about an axis in the same model space.
static void RotateAroundAxis(rot_t *frame, const float axis[3], float degrees)
{
    float angle, c, s;
    int j, k;
    if (degrees == 0.0f) return;
    angle = degrees * 0.01745329252f;
    c = cosf(angle);
    s = sinf(angle);
    for (j = 0; j < 3; j++) {
        float cross[3], along = Dot3(axis, frame->c[j]);
        Cross3(axis, frame->c[j], cross);
        for (k = 0; k < 3; k++)
            frame->c[j][k] = c * frame->c[j][k] + s * cross[k] + (1.0f - c) * along * axis[k];
    }
}
// the game's ConvertQuatToMat (0x420270): axis 0 = (1 - (yy + zz), xy + zw, xz - yw) ..., the products times transWeight
static void QuatToRot(const animMat_t *m, rot_t *r)
{
    float tw = m->tw, x = m->q[0], y = m->q[1], z = m->q[2], w = m->q[3];
    float xx = x * x * tw, yy = y * y * tw, zz = z * z * tw, xy = x * y * tw, xz = x * z * tw, yz = y * z * tw;
    float xw = x * w * tw, yw = y * w * tw, zw = z * w * tw;
    r->c[0][0] = 1 - (yy + zz); r->c[0][1] = xy + zw; r->c[0][2] = xz - yw;
    r->c[1][0] = xy - zw; r->c[1][1] = 1 - (xx + zz); r->c[1][2] = yz + xw;
    r->c[2][0] = xz + yw; r->c[2][1] = yz - xw; r->c[2][2] = 1 - (xx + yy);
}
static void RotToQuat(const rot_t *r, float q[4])
{
    // R[i][j] = c[j][i]
    float t = r->c[0][0] + r->c[1][1] + r->c[2][2], s;
    if (t > 0) {
        s = 0.5f / sqrtf(t + 1.0f);
        q[3] = 0.25f / s;
        q[0] = (r->c[1][2] - r->c[2][1]) * s;
        q[1] = (r->c[2][0] - r->c[0][2]) * s;
        q[2] = (r->c[0][1] - r->c[1][0]) * s;
    } else if (r->c[0][0] > r->c[1][1] && r->c[0][0] > r->c[2][2]) {
        s = 2.0f * sqrtf(1.0f + r->c[0][0] - r->c[1][1] - r->c[2][2]);
        q[3] = (r->c[1][2] - r->c[2][1]) / s;
        q[0] = 0.25f * s;
        q[1] = (r->c[1][0] + r->c[0][1]) / s;
        q[2] = (r->c[2][0] + r->c[0][2]) / s;
    } else if (r->c[1][1] > r->c[2][2]) {
        s = 2.0f * sqrtf(1.0f + r->c[1][1] - r->c[0][0] - r->c[2][2]);
        q[3] = (r->c[2][0] - r->c[0][2]) / s;
        q[0] = (r->c[1][0] + r->c[0][1]) / s;
        q[1] = 0.25f * s;
        q[2] = (r->c[2][1] + r->c[1][2]) / s;
    } else {
        s = 2.0f * sqrtf(1.0f + r->c[2][2] - r->c[0][0] - r->c[1][1]);
        q[3] = (r->c[0][1] - r->c[1][0]) / s;
        q[0] = (r->c[2][0] + r->c[0][2]) / s;
        q[1] = (r->c[2][1] + r->c[1][2]) / s;
        q[2] = 0.25f * s;
    }
}

// A frame from the bend plane of a chain a -> b -> c: x along a -> b, z the plane's normal (pole: when straight).
static void BendFrame(const float a[3], const float b[3], const float c[3], const float pole[3], rot_t *f)
{
    float x[3], d2[3], n[3], y[3];
    int i;
    for (i = 0; i < 3; i++) { x[i] = b[i] - a[i]; d2[i] = c[i] - b[i]; }
    Norm3(x);
    Cross3(x, d2, n);
    if (Norm3(n) < 1e-4f) { Cross3(x, pole, n); if (Norm3(n) < 1e-4f) { n[0] = 0; n[1] = 0; n[2] = 1; } }
    Cross3(n, x, y);
    for (i = 0; i < 3; i++) { f->c[0][i] = x[i]; f->c[1][i] = y[i]; f->c[2][i] = n[i]; }
}

// A frame with x along x, z the normal n made perpendicular to it.
static void FrameXN(const float xIn[3], const float nIn[3], rot_t *f)
{
    float x[3], n[3], y[3];
    int i;
    memcpy(x, xIn, sizeof(x));
    Norm3(x);
    for (i = 0; i < 3; i++) n[i] = nIn[i] - x[i] * Dot3(nIn, x);
    if (Norm3(n) < 1e-4f) { n[0] = 0; n[1] = 0; n[2] = 1; }
    Cross3(n, x, y);
    for (i = 0; i < 3; i++) { f->c[0][i] = x[i]; f->c[1][i] = y[i]; f->c[2][i] = n[i]; }
}

// A rotation g about pivot pOld moved to pNew, applied to every bone of a group (one side).
static void MoveGroup(animMat_t *mats, int side, int grp, const rot_t *g, const float pOld[3], const float pNew[3])
{
    float gq[4], d[3], o[3], len;
    int i, k;
    RotToQuat(g, gq);
    for (i = 0; i < g_rig.count; i++) {
        animMat_t *m = &mats[i];
        float q[4];
        if (g_rig.group[side][i] != grp) continue;
        for (k = 0; k < 3; k++) d[k] = m->t[k] - pOld[k];
        Apply(g, d, o);
        for (k = 0; k < 3; k++) m->t[k] = o[k] + pNew[k];
        len = sqrtf(m->q[0] * m->q[0] + m->q[1] * m->q[1] + m->q[2] * m->q[2] + m->q[3] * m->q[3]);
        if (len < 1e-6f) continue;
        for (k = 0; k < 4; k++) q[k] = m->q[k] / len;
        // gq * q (Hamilton, x y z w)
        m->q[0] = gq[3] * q[0] + gq[0] * q[3] + gq[1] * q[2] - gq[2] * q[1];
        m->q[1] = gq[3] * q[1] - gq[0] * q[2] + gq[1] * q[3] + gq[2] * q[0];
        m->q[2] = gq[3] * q[2] + gq[0] * q[1] - gq[1] * q[0] + gq[2] * q[3];
        m->q[3] = gq[3] * q[3] - gq[0] * q[0] - gq[1] * q[1] - gq[2] * q[2];
        len = m->q[0] * m->q[0] + m->q[1] * m->q[1] + m->q[2] * m->q[2] + m->q[3] * m->q[3];
        m->tw = len > 1e-6f ? 2.0f / len : 2.0f;
    }
}

static void ToModel(const float w[3], const float org[3], const float ax[3][3], float m[3])
{
    float d[3];
    int i;
    for (i = 0; i < 3; i++) d[i] = w[i] - org[i];
    for (i = 0; i < 3; i++) m[i] = Dot3(d, ax[i]);
}
static void DirToModel(const float w[3], const float ax[3][3], float m[3])
{
    int i;
    for (i = 0; i < 3; i++) m[i] = Dot3(w, ax[i]);
}

// One arm: shoulder S (model space, the player's), hand target H and its rotation (NULL = the animation's), pole: where
// the elbow points. carry: the gun goes with the hand.
static void PoseArm(animMat_t *mats, int side, const float S[3], const float H[3], const rot_t *handRot, const float pole[3],
                    float realArm, int keepHand, int carry)
{
    animMat_t *ms = &mats[g_rig.shoulder[side]], *me = &mats[g_rig.elbow[side]], *mw = &mats[g_rig.wrist[side]];
    float As[3], Ae[3], Aw[3], L1, L2, d[3], dist, k, Se[3], E[3], p[3], a, h, t[3];
    rot_t fa, fn, g1, g2, f2a, f2n, wristRot, g3;
    int i;
    memcpy(As, ms->t, 12); memcpy(Ae, me->t, 12); memcpy(Aw, mw->t, 12);
    for (i = 0; i < 3; i++) t[i] = Ae[i] - As[i];
    L1 = sqrtf(Dot3(t, t));
    for (i = 0; i < 3; i++) t[i] = Aw[i] - Ae[i];
    L2 = sqrtf(Dot3(t, t));
    if (L1 < 1.0f || L2 < 1.0f) return;
    // the line from the hand to the player's shoulder, stretched by the model's arm over the player's
    k = realArm > 1.0f ? (L1 + L2) / realArm : 1.0f;
    if (k < 0.6f) k = 0.6f;
    if (k > 1.6f) k = 1.6f;
    for (i = 0; i < 3; i++) Se[i] = H[i] - (H[i] - S[i]) * k;
    for (i = 0; i < 3; i++) d[i] = H[i] - Se[i];
    dist = Norm3(d);
    if (dist > (L1 + L2) * 0.999f) dist = (L1 + L2) * 0.999f;
    if (dist < fabsf(L1 - L2) + 0.1f) dist = fabsf(L1 - L2) + 0.1f;
    // the hand has its place (its controller, the gun, a magazine): the shoulder gives way, not the hand
    if (keepHand) for (i = 0; i < 3; i++) Se[i] = H[i] - d[i] * dist;
    // the elbow: in the plane of the arm's line and the pole
    a = (L1 * L1 - L2 * L2 + dist * dist) / (2.0f * dist);
    h = L1 * L1 - a * a;
    h = h > 0 ? sqrtf(h) : 0;
    for (i = 0; i < 3; i++) p[i] = pole[i] - d[i] * Dot3(pole, d);
    if (Norm3(p) < 1e-4f) { p[0] = 0; p[1] = 0; p[2] = -1; }
    for (i = 0; i < 3; i++) E[i] = Se[i] + d[i] * a + p[i] * h;
    {
        // the hand where the arm ends (the IK may have shortened the line)
        float Hn[3];
        for (i = 0; i < 3; i++) Hn[i] = Se[i] + d[i] * dist;
        // upper arm and forearm from the bend plane
        BendFrame(As, Ae, Aw, pole, &fa);
        BendFrame(Se, E, Hn, p, &fn);
        MulT(&fn, &fa, &g1);
        {
            // the forearm: x along it, the same bend plane's normal
            float xa[3], xn[3];
            for (i = 0; i < 3; i++) { xa[i] = Aw[i] - Ae[i]; xn[i] = Hn[i] - E[i]; }
            FrameXN(xa, fa.c[2], &f2a);
            FrameXN(xn, fn.c[2], &f2n);
        }
        MulT(&f2n, &f2a, &g2);
        // the hand: its own rotation, or carried by the forearm (the gun hand: it stays where the animation has it)
        QuatToRot(mw, &wristRot);
        if (handRot) MulT(handRot, &wristRot, &g3);
        else {
            memset(&g3, 0, sizeof(g3));
            g3.c[0][0] = g3.c[1][1] = g3.c[2][2] = 1;
        }
        MoveGroup(mats, side, G_HAND, &g3, Aw, Hn);
        if (carry && handRot) MoveGroup(mats, side, G_GUN, &g3, Aw, Hn);   // what it holds goes with it
        MoveGroup(mats, side, G_FORE, &g2, Ae, E);
        MoveGroup(mats, side, G_UPPER, &g1, As, Se);
    }
}

// ---- the free hand's fingers ----------------------------------------------------------------------------------------
// Degrees. The four fingers: spread, then the bend of each joint; the thumb: azimuth, elevation and roll of its first bone
// in the wrist's frame (x to the fingers, y to the thumb's side, z out of the palm), then the bend of the two others.
// tools/dev/handpose.py draws the same numbers.
typedef struct { float v[5][5]; } fingers_t;
static const fingers_t g_open = { { { 2, 18, 18, 10 }, { 0, 20, 20, 12 }, { -5, 24, 22, 12 }, { -12, 28, 24, 12 }, { 38, 12, -17, -5, -10 } } };
static const fingers_t g_fist = { { { -8, 70, 78, 45 }, { -16, 76, 80, 50 }, { -19, 72, 80, 45 }, { -20, 68, 70, 50 }, { 28, 34, 0, -12, -28 } } };     // also round a magazine
static const fingers_t g_onSlide = { { { 0, 70, 48, 25 }, { -4, 68, 46, 25 }, { -9, 66, 44, 25 }, { -16, 62, 44, 25 }, { 20, 45, -10, -10, -25 } } };   // over a slide
static const fingers_t g_onLoader = { { { -8, 48, 30, 20 }, { -10, 78, 69, 46 }, { -18, 83, 59, 30 }, { -29, 77, 62, 50 }, { 29, 60, 19, -21, -7 } } };   // a speedloader between thumb and index (viewmodel_webley_reload)
static const fingers_t g_under = { { { 11, 65, 34, 41 }, { 6, 58, 51, -7 }, { 4, 53, 89, -23 }, { -21, 80, 71, 12 }, { 24, 51, 7, -19, 6 } } };   // a rifle's magazine, the palm under it (viewmodel_svt40_reload)
static const fingers_t g_onTop = { { { -4, -10, 55, 20 }, { -3, 17, 41, 15 }, { -1, 16, 41, -7 }, { -3, 0, 20, 14 }, { 62, 57, -24, -13, -23 } } };   // the side of a Bren's magazine (viewmodel_bren_reload, its right hand)
static const fingers_t g_onBolt = { { { -4, 72, 92, 65 }, { -8, 74, 92, 62 }, { -12, 72, 88, 60 }, { -16, 68, 80, 60 }, { 28, 24, -18, -18, -28 } } };   // hooked round a bolt's handle (the submachine guns' reload_empty)
// a Garand's clip in the hand, then the thumb on it (viewmodel_m1garand_reload, its right hand)
static const fingers_t g_onClip = { { { -8, 30, 70, 38 }, { -10, 46, 79, 1 }, { -7, 53, 72, 9 }, { -12, 42, 74, 10 }, { 55, 4, -54, -31, -9 } } };
static const fingers_t g_thumb = { { { -5, 16, 12, 19 }, { -10, 29, 11, -16 }, { -10, 30, 8, -11 }, { -13, 25, 18, 3 }, { 44, 14, -60, -25, 19 } } };
static const fingers_t g_onBoltDom = { { { -1, 36, 31, 48 }, { -4, 39, 44, 43 }, { -4, 46, 35, 30 }, { -8, 44, 32, 36 }, { 29, 16, -33, -11, -33 } } };   // the gun hand on a handle on its own side (viewmodel_carbine_reload_empty)
// a bolt action rifle's (viewmodel_kar98_rechamber and _reload, its right hand): on the bolt's handle, a clip of five held, pushed down
static const fingers_t g_onKnobDom = { { { -13, 28, 85, 24 }, { -14, 42, 97, 17 }, { 0, 39, 75, 49 }, { 5, 18, 37, 42 }, { 30, 21, -33, -63, 11 } } };
static const fingers_t g_onStrip = { { { -16, -6, 50, 21 }, { -9, 57, 100, 43 }, { -1, 61, 92, 31 }, { 1, 43, 94, 58 }, { 2, 49, 14, -8, -3 } } };
static const fingers_t g_onRound = { { { 7, 43, 39, 58 }, { 10, 50, 51, 30 }, { 16, 74, 53, 42 }, { 5, 56, 52, 39 }, { 24, 36, -16, -21, -8 } } };   // one round, between the thumb and two fingers (viewmodel_kar98scoped_reload_loop)
static const fingers_t g_stripIn = { { { -17, -11, 8, 21 }, { -11, 12, 58, 44 }, { -4, 11, 58, 5 }, { -9, -1, 55, 15 }, { 26, 51, -5, 2, 9 } } };
// Per side: 0 = le, the free hand; 1 = ri, the gun hand when it has let go
static struct {
    fingers_t fingerNow;
    float fingerW;             // 0 = the animation's fingers, 1 = fingerNow
    float freeW;               // 0 = the hand as the animation has it (on the gun), 1 = at its controller
    float placeW;              // 1 = where the reload put it (on a magazine, on the slide)
    float placeT[3];
    rot_t placeR;
    float raise;               // hand_pose_t.elbow, followed
} g_side[2];

#include "stock.h"
#include "hold.h"

static void SetRot(animMat_t *m, const rot_t *r) { RotToQuat(r, m->q); m->tw = 2.0f; }

// a to b by w (quaternions, the short way)
static void MixRot(const rot_t *a, const rot_t *b, float w, rot_t *o)
{
    animMat_t m;
    float p[4], q[4], d = 0, l = 0;
    int i;
    RotToQuat(a, p);
    RotToQuat(b, q);
    for (i = 0; i < 4; i++) d += p[i] * q[i];
    for (i = 0; i < 4; i++) { m.q[i] = p[i] * (1 - w) + (d < 0 ? -q[i] : q[i]) * w; l += m.q[i] * m.q[i]; }
    if (l < 1e-6f) { *o = *b; return; }
    m.tw = 2.0f / l;
    QuatToRot(&m, o);
}

static void FingerRot(const float v[5], int thumb, int joint, rot_t *r)
{
    float a, s, z0[3], x[3], y[3];
    int i;
    if (joint) {   // a hinge
        a = v[(thumb ? 2 : 1) + joint] * 0.01745329252f;
        memset(r, 0, sizeof(*r));
        r->c[0][0] = r->c[1][1] = cosf(a); r->c[0][1] = sinf(a); r->c[1][0] = -sinf(a); r->c[2][2] = 1;
        return;
    }
    s = v[0] * 0.01745329252f;
    a = v[1] * 0.01745329252f;
    x[0] = cosf(a) * cosf(s); x[1] = cosf(a) * sinf(s); x[2] = sinf(a);
    if (thumb) {
        float ro = v[2] * 0.01745329252f, y0[3];
        y0[0] = -sinf(s); y0[1] = cosf(s); y0[2] = 0;
        Cross3(x, y0, z0);
        for (i = 0; i < 3; i++) y[i] = cosf(ro) * y0[i] + sinf(ro) * z0[i];
    } else {
        y[0] = -sinf(a) * cosf(s); y[1] = -sinf(a) * sinf(s); y[2] = cosf(a);
    }
    memcpy(r->c[0], x, 12);
    memcpy(r->c[1], y, 12);
    Cross3(x, y, r->c[2]);
}

// Fingers known one by one, as this skeleton takes them: the spread and the thumb's roll go with the bend.
static void FromBends(const finger_bends_t *in, fingers_t *o)
{
    int f;
    for (f = 0; f < 4; f++) {
        float c = in->b[f][0] / 70.0f;
        c = c < 0 ? 0 : c > 1 ? 1 : c;
        o->v[f][0] = g_open.v[f][0] + c * (g_fist.v[f][0] - g_open.v[f][0]);
        o->v[f][1] = in->b[f][0]; o->v[f][2] = in->b[f][1]; o->v[f][3] = in->b[f][2];
        o->v[f][4] = 0;
    }
    o->v[4][0] = in->b[4][0];
    o->v[4][1] = in->b[4][1];
    {
        float c = (in->b[4][2] + in->b[4][3]) / 60.0f;
        o->v[4][2] = g_open.v[4][2] * (c > 1 ? 0 : 1 - c);
    }
    o->v[4][3] = -in->b[4][2];
    o->v[4][4] = -in->b[4][3];
}

// The gun hand on the stock: the animation's wrist (H, R) to its place there. How much of it: all of it while the animation has the
// hand at the stock (a shot throws it back along the gun: it stays where it holds), nothing once it is away, in the game's own reload.
static const stock_t *g_stock;       // the one the hand is on, for its fingers
static float StockHand(const animMat_t *mats, const char *gun, float H[3], rot_t *R)
{
    const stock_t *s = NULL;
    rot_t body, want, to;
    float d[3], l[3], p[3], w;
    int i;
    if (!gun || g_rig.body < 0) return 0;
    for (i = 0; i < (int)(sizeof(g_stocks) / sizeof(g_stocks[0])); i++) if (!_stricmp(gun, g_stocks[i].name)) { s = &g_stocks[i]; break; }
    if (!s) return 0;
    QuatToRot(&mats[g_rig.body], &body);
    for (i = 0; i < 3; i++) d[i] = H[i] - mats[g_rig.body].t[i];
    for (i = 0; i < 3; i++) l[i] = Dot3(d, body.c[i]) - s->from[i];
    if (l[0] < 0) l[0] *= 0.25f;
    w = (2.6f - sqrtf(Dot3(l, l))) / 1.3f;
    if (w <= 0) return 0;
    w = w > 1 ? 1 : w * w * (3 - 2 * w);
    Apply(&body, s->at, p);
    for (i = 0; i < 3; i++) H[i] += (p[i] + mats[g_rig.body].t[i] - H[i]) * w;
    if (R) {
        memcpy(to.c, s->axis, sizeof(to.c));
        Mul(&body, &to, &want);
        MixRot(R, &want, w, R);
    }
    g_stock = s;
    return w;
}

// The free hand under the barrel (hold.h): the animation's wrist (H, R) to its place there, along the barrel where its controller is
// (ctrl, model space; NULL = not tracked: where it was). As with the stock, nothing once the animation takes the hand away.
static const hold_t *g_hold;         // the one the hand has, for its fingers
static float BarrelHand(const animMat_t *mats, const char *gun, const float *ctrl, float H[3], rot_t *R)
{
    static float slide;
    const hold_t *s = NULL;
    rot_t body, want, to;
    float d[3], l[3], p[3], w;
    int i;
    if (!gun || g_rig.body < 0) return 0;
    for (i = 0; i < (int)(sizeof(g_holds) / sizeof(g_holds[0])); i++) if (!_stricmp(gun, g_holds[i].name)) { s = &g_holds[i]; break; }
    if (!s) return 0;
    QuatToRot(&mats[g_rig.body], &body);
    if (ctrl) {
        for (i = 0; i < 3; i++) d[i] = ctrl[i] - mats[g_rig.body].t[i];
        slide = Dot3(d, body.c[0]) - s->palm;
        slide = slide < 0 ? 0 : slide > s->reach ? s->reach : slide;
    }
    for (i = 0; i < 3; i++) d[i] = H[i] - mats[g_rig.body].t[i];
    for (i = 0; i < 3; i++) l[i] = Dot3(d, body.c[i]) - s->from[i];
    if (l[0] < 0) l[0] *= 0.25f;
    w = (2.6f - sqrtf(Dot3(l, l))) / 1.3f;
    if (w <= 0) return 0;
    w = w > 1 ? 1 : w * w * (3 - 2 * w);
    memcpy(d, s->at, sizeof(d));
    d[0] += slide;
    Apply(&body, d, p);
    for (i = 0; i < 3; i++) H[i] += (p[i] + mats[g_rig.body].t[i] - H[i]) * w;
    memcpy(to.c, s->axis, sizeof(to.c));
    Mul(&body, &to, &want);
    MixRot(R, &want, w, R);
    g_hold = s;
    return w;
}

void Arms_StockWrist(BYTE *dobj, const char *gun, float at[3])
{
    __try {
        BYTE *skel;
        if (!dobj || !FindRig(dobj) || !(skel = MEM(BYTE *, dobj + DOBJ_OFS_skel))) return;
        StockHand((const animMat_t *)(skel + SKEL_OFS_mats), gun, at, NULL);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// The free hand's fingers: each as its sensor has it; without sensors the index closes with the trigger, the others with
// the grip.
// on = 0: back to the animation's. held: HAND_OPEN, HAND_FIST, HAND_SLIDE, HAND_LOADER = as the reload has the hand, whatever the sensors say.
static void PoseFingers(animMat_t *mats, int s, int on, int held, int hook, float grip, float trigger, const finger_bends_t *each, float dt)
{
    int f, k, i;
    float a = 1.0f - expf(-dt / 0.045f), quick = 1.0f - expf(-dt / 0.02f);   // the sensors move by themselves: little to smooth
    fingers_t real;
    if (held == HAND_ANIM) { on = 0; held = HAND_FREE; }
    if (held != HAND_FREE) { on = 1; each = NULL; }
    if (on && each) FromBends(each, &real);
    if (on) {
        for (f = 0; f < 5; f++) for (i = 0; i < 5; i++) {
            float c = f == 0 ? trigger : grip, to = each ? real.v[f][i] : g_open.v[f][i] + c * (g_fist.v[f][i] - g_open.v[f][i]);
            if (held != HAND_FREE) to = (held == HAND_SLIDE ? &g_onSlide : held == HAND_LOADER ? &g_onLoader : held == HAND_BOLT ? &g_onBolt : held == HAND_BOLT_DOM ? &g_onBoltDom : held == HAND_CLIP ? &g_onClip : held == HAND_THUMB ? &g_thumb : held == HAND_KNOB_DOM ? &g_onKnobDom : held == HAND_STRIP ? &g_onStrip : held == HAND_STRIP_IN ? &g_stripIn : held == HAND_ROUND ? &g_onRound : held == HAND_UNDER ? &g_under : held == HAND_TOP ? &g_onTop : held == HAND_OPEN ? &g_open : held == HAND_STOCK && g_stock ? &g_stock->fingers : held == HAND_BARREL && g_hold ? &g_hold->fingers : &g_fist)->v[f][i];
            if (hook && f == 1 && fabsf(g_fist.v[f][i]) > fabsf(to)) to = g_fist.v[f][i];
            if (g_side[s].fingerW < 0.01f) g_side[s].fingerNow.v[f][i] = to;
            else g_side[s].fingerNow.v[f][i] += (each ? quick : a) * (to - g_side[s].fingerNow.v[f][i]);
        }
    }
    g_side[s].fingerW += a * ((on ? 1.0f : 0.0f) - g_side[s].fingerW);
    if (g_side[s].fingerW < 0.01f) return;
    for (f = 0; f < 5; f++) {
        rot_t oldP, newP, oldR, newR, loc, want;
        float oldPt[3], newPt[3], d[3], o[3], l[3];
        int b = g_rig.finger[s][f][0];
        if (b < 0) continue;
        QuatToRot(&mats[g_rig.wrist[s]], &oldP);
        newP = oldP;
        memcpy(oldPt, mats[g_rig.wrist[s]].t, 12);
        memcpy(newPt, oldPt, 12);
        for (k = 0; k < 4 && (b = g_rig.finger[s][f][k]) >= 0; k++) {
            // the bone in its parent's frame, as the animation has it
            QuatToRot(&mats[b], &oldR);
            for (i = 0; i < 3; i++) d[i] = mats[b].t[i] - oldPt[i];
            for (i = 0; i < 3; i++) l[i] = Dot3(d, oldP.c[i]);
            for (i = 0; i < 3; i++) { loc.c[i][0] = Dot3(oldR.c[i], oldP.c[0]); loc.c[i][1] = Dot3(oldR.c[i], oldP.c[1]); loc.c[i][2] = Dot3(oldR.c[i], oldP.c[2]); }
            if (k < 3) {
                FingerRot(g_side[s].fingerNow.v[f], f == 4, k, &want);
                MixRot(&loc, &want, g_side[s].fingerW, &loc);
            }
            Mul(&newP, &loc, &newR);
            Apply(&newP, l, o);
            memcpy(oldPt, mats[b].t, 12);
            oldP = oldR;
            for (i = 0; i < 3; i++) newPt[i] += o[i];
            newP = newR;
            memcpy(mats[b].t, newPt, 12);
            SetRot(&mats[b], &newR);
        }
    }
}

static float g_torsoYaw;   // world, degrees: follows the head slowly
static int   g_torsoInit;
static float g_lastPole[2][3];

static int   g_support;     // the free hand held against the gun hand: 1 = drawn on the gun, -1 = too far from its place there

// A free hand at its controller (model space): the wrist bone OffHand* behind the grip, and its rotation. side 1, the gun hand,
// is the other one mirrored; its wrist's x and y are turned round in the skeleton (its fingers go along -x).
static void FreeHand(const arms_in_t *in, int side, const float org[3], const float ax[3][3], float cm, const rot_t *animHand, float T[3], rot_t *hr)
{
    float w[3];
    const float *at = side ? in->domPos : in->offPos, (*axis)[3] = side ? in->domAxis : in->offAxis;
    rot_t ctrlOff, ctrlGun, turn;
    int i;
    for (i = 0; i < 3; i++)
        w[i] = at[i] + (axis[0][i] * in->offHand[0] + axis[1][i] * (side ? -in->offHand[1] : in->offHand[1]) + axis[2][i] * in->offHand[2]) * cm;
    ToModel(w, org, ax, T);
    for (i = 0; i < 3; i++) { DirToModel(axis[i], ax, ctrlOff.c[i]); DirToModel(in->gunAxis[i], ax, ctrlGun.c[i]); }
    if (in->follow) {
        // the same with every weapon: the fingers along the controller, the thumb's side up, the palm turned inwards. The
        // left axis is worked out in the model's space: for a gun drawn mirrored (left hand) all of this is mirrored with it.
        Cross3(ctrlOff.c[2], ctrlOff.c[0], ctrlOff.c[1]);
        memcpy(hr->c[0], ctrlOff.c[0], 12);
        memcpy(hr->c[1], ctrlOff.c[2], 12);
        Cross3(hr->c[0], hr->c[1], hr->c[2]);
        if (side) for (i = 0; i < 3; i++) { hr->c[0][i] = -hr->c[0][i]; hr->c[1][i] = -hr->c[1][i]; }
        for (i = 0; i < 3; i++) RotateAroundAxis(hr, ctrlOff.c[i], side && i != 1 ? -in->freeAngles[i] : in->freeAngles[i]);
        return;
    }
    // the hand turned with the off controller as the animation holds it relative to the gun's: (ctrlOff * ctrlGun^T) * animHand
    MulT(&ctrlOff, &ctrlGun, &turn);
    Mul(&turn, animHand, hr);
    // Correct the wrist orientation in the controller's local X (forward), Y (left), Z (up) frame.
    // The hand's position and the controller used by gameplay are independent of this visual offset.
    if (!side) for (i = 0; i < 3; i++) RotateAroundAxis(hr, ctrlOff.c[i], in->offHandAngles[i]);
}

// A frame with x along x, y the side given made perpendicular to it.
static void FrameXY(const float xIn[3], const float yIn[3], rot_t *f)
{
    float d;
    int i;
    memcpy(f->c[0], xIn, 12);
    Norm3(f->c[0]);
    d = Dot3(yIn, f->c[0]);
    for (i = 0; i < 3; i++) f->c[1][i] = yIn[i] - f->c[0][i] * d;
    Norm3(f->c[1]);
    Cross3(f->c[0], f->c[1], f->c[2]);
}

// The hand that holds a grenade, at its controller as the free hand is (model space): the game's animations of it (the pin
// pulled, the throw) would carry it about. The palm is told from its knuckles, which do not move in it. 0 = not known.
static int GrenadeHand(const animMat_t *mats, const arms_in_t *in, const float org[3], const float ax[3][3], float cm, float T[3], rot_t *hr)
{
    const float *wr = mats[g_rig.wrist[1]].t;
    float w[3], f[3], u[3], fa[3], ua[3];
    rot_t want, have, turn, now;
    int i;
    if (g_rig.knuckle[0] < 0 || g_rig.knuckle[1] < 0 || g_rig.knuckle[2] < 0) return 0;
    for (i = 0; i < 3; i++) {
        w[i] = in->gunPos[i] + (in->gunAxis[0][i] * in->offHand[0] - in->gunAxis[1][i] * in->offHand[1] + in->gunAxis[2][i] * in->offHand[2]) * cm;
        fa[i] = mats[g_rig.knuckle[1]].t[i] - wr[i];
        ua[i] = mats[g_rig.knuckle[0]].t[i] - mats[g_rig.knuckle[2]].t[i];
    }
    if (Dot3(fa, fa) < 0.01f || Dot3(ua, ua) < 0.01f) return 0;
    ToModel(w, org, ax, T);
    DirToModel(in->gunAxis[0], ax, f);
    DirToModel(in->gunAxis[2], ax, u);
    FrameXY(f, u, &want);
    FrameXY(fa, ua, &have);
    MulT(&want, &have, &turn);
    QuatToRot(&mats[g_rig.wrist[1]], &now);
    Mul(&turn, &now, hr);
    if (in->probe) {
        float d[3];
        for (i = 0; i < 3; i++) d[i] = T[i] - wr[i];
        Log("fakehands: step %d, the grenade's hand: the animation had it %.1f units from its controller, turn match %.2f", in->probe - 1,
            sqrtf(Dot3(d, d)), (turn.c[0][0] + turn.c[1][1] + turn.c[2][2]) / 3.0f);
    }
    return 1;
}

// A grenade's pin (the skeleton as the arms have left it). The game's animation pulls it as the grenade is taken, and
// carries it off to where its own other hand would be. In: on the grenade, where it is in the animation's first moment;
// pulled: at the index of the hand that pulled it, until that opens; then out of sight.
static void PosePin(animMat_t *mats, const arms_in_t *in, BYTE *dobj)
{
    static struct { BYTE *dobj; rot_t r[2]; float t[2][3]; } rest;
    static DWORD last;
    const float *at = NULL;
    rot_t body, r;
    DWORD now = GetTickCount();
    int k, i, j, fresh = now - last > 300 || rest.dobj != dobj;
    last = now;
    if (g_rig.body < 0 || g_rig.pin[0] < 0) return;
    QuatToRot(&mats[g_rig.body], &body);
    if (fresh) rest.dobj = dobj;
    for (k = 0; k < 2; k++) {
        animMat_t *m = &mats[g_rig.pin[k]];
        float d[3];
        if (g_rig.pin[k] < 0) continue;
        if (fresh) {
            QuatToRot(m, &r);
            for (i = 0; i < 3; i++) d[i] = m->t[i] - mats[g_rig.body].t[i];
            for (i = 0; i < 3; i++) {
                rest.t[k][i] = Dot3(d, body.c[i]);
                for (j = 0; j < 3; j++) rest.r[k].c[i][j] = Dot3(r.c[i], body.c[j]);
            }
        }
        if (in->pin == PIN_GONE) { m->t[2] -= 20000.0f; continue; }
        if (in->pin == PIN_PULLED && g_rig.finger[0][0][2] >= 0) at = mats[g_rig.finger[0][0][2]].t;
        for (i = 0; i < 3; i++) d[i] = rest.t[k][i] - (at ? rest.t[0][i] : 0);
        Apply(&body, d, m->t);
        for (i = 0; i < 3; i++) m->t[i] += at ? at[i] : mats[g_rig.body].t[i];
        Mul(&body, &rest.r[k], &r);
        SetRot(m, &r);
    }
}

int Arms_Bones(BYTE *dobj, float gunAxis[3][3], float gun[3], float wrist[2][3])
{
    BYTE *skel;
    const animMat_t *mats;
    rot_t r;
    int s;
    if (!dobj || !FindRig(dobj) || g_rig.body < 0 || !(skel = MEM(BYTE *, dobj + DOBJ_OFS_skel))) return 0;
    mats = (const animMat_t *)(skel + SKEL_OFS_mats);
    QuatToRot(&mats[g_rig.body], &r);
    memcpy(gunAxis, r.c, sizeof(r.c));
    memcpy(gun, mats[g_rig.body].t, 12);
    for (s = 0; s < 2; s++) memcpy(wrist[s], mats[g_rig.wrist[s]].t, 12);
    return 1;
}

// [Debug] FakeHands: how the free hand sits on its controller and on the gun, in numbers.
static void Probe(const arms_in_t *in, const rot_t *animHand, const rot_t *hand, const float H[3], const float animT[3], const float ax[3][3])
{
    float f[3], u[3], d[3];
    int i;
    DirToModel(in->offAxis[0], ax, f);
    DirToModel(in->offAxis[2], ax, u);
    for (i = 0; i < 3; i++) d[i] = H[i] - animT[i];
    Log("fakehands: step %d, on the controller %.2f; fingers along it %.2f, thumb up %.2f; from the animation's hand %.1f units, turn match %.2f; fingers %.2f",
        in->probe - 1, g_side[0].freeW, Dot3(hand->c[0], f), Dot3(hand->c[1], u), sqrtf(Dot3(d, d)),
        (Dot3(hand->c[0], animHand->c[0]) + Dot3(hand->c[1], animHand->c[1]) + Dot3(hand->c[2], animHand->c[2])) / 3.0f, g_side[0].fingerW);
}

static struct { int ok; float at[3], dir[3], side[3], finger[3]; } g_cue;

int Arms_Cue(float at[3], float dir[3], float side[3], float finger[3])
{
    memcpy(at, g_cue.at, 12); memcpy(dir, g_cue.dir, 12); memcpy(side, g_cue.side, 12); memcpy(finger, g_cue.finger, 12);
    return g_cue.ok;
}

static void PlaceCue(const animMat_t *mats, const arms_in_t *in, const float org[3], const float ax[3][3])
{
    rot_t body;
    float p[3];
    int i, f = g_rig.finger[0][in->cue == CUE_CORD ? 1 : 0][2];   // a ring on the index, the German bead at the middle finger
    if (in->cue == CUE_NONE || g_rig.body < 0 || f < 0) return;
    QuatToRot(&mats[g_rig.body], &body);
    Apply(&body, in->cueAt, p);
    for (i = 0; i < 3; i++) p[i] += mats[g_rig.body].t[i];
    for (i = 0; i < 3; i++) {
        float s = in->cueAt[2] < 0 ? -1.0f : 1.0f;   // out of the end it is fixed to
        g_cue.at[i] = org[i] + p[0] * ax[0][i] + p[1] * ax[1][i] + p[2] * ax[2][i];
        g_cue.finger[i] = org[i] + mats[f].t[0] * ax[0][i] + mats[f].t[1] * ax[1][i] + mats[f].t[2] * ax[2][i];
        g_cue.dir[i] = s * (body.c[2][0] * ax[0][i] + body.c[2][1] * ax[1][i] + body.c[2][2] * ax[2][i]);
        g_cue.side[i] = body.c[0][0] * ax[0][i] + body.c[0][1] * ax[1][i] + body.c[0][2] * ax[2][i];
    }
    g_cue.ok = 1;
}

void Arms_Pose(BYTE *dobj, const float org[3], const float ax[3][3], const arms_in_t *in)
{
    animMat_t *mats;
    BYTE *skel;
    float tf[3], tl[3], up[3] = { 0, 0, 1 }, sh[2][3], cm = in->worldScale / 100.0f, realArm;
    int s, i;
    g_cue.ok = 0;
    if (!dobj) return;
    __try {
        if (!FindRig(dobj)) return;
        skel = MEM(BYTE *, dobj + DOBJ_OFS_skel);
        if (!skel) return;
        mats = (animMat_t *)(skel + SKEL_OFS_mats);
        // the torso: the head's yaw, followed slowly (1.5 s) or at once past 35 degrees, so looking around does not move the arms
        {
            float hy = atan2f(in->headFwd[1], in->headFwd[0]) * 57.29578f, dy;
            if (!g_torsoInit) { g_torsoYaw = hy; g_torsoInit = 1; }
            dy = fmodf(hy - g_torsoYaw + 540.0f, 360.0f) - 180.0f;
            if (fabsf(dy) > 35.0f) g_torsoYaw += dy - (dy > 0 ? 35.0f : -35.0f);
            else g_torsoYaw += dy * (in->dt > 0 ? 1.0f - expf(-in->dt / 1.5f) : 0.0f);
        }
        tf[0] = cosf(g_torsoYaw / 57.29578f); tf[1] = sinf(g_torsoYaw / 57.29578f); tf[2] = 0;
        tl[0] = -tf[1]; tl[1] = tf[0]; tl[2] = 0;
        // the player's shoulders (world), from the eyes: down, to the side, back
        for (s = 0; s < 2; s++) {
            float side = s == 0 ? 1.0f : -1.0f;   // 0 = left, 1 = right (of the player)
            for (i = 0; i < 3; i++)
                sh[s][i] = in->eye[i] - up[i] * in->shoulderDown * cm + tl[i] * side * in->shoulderSide * cm - tf[i] * in->shoulderBack * cm;
        }
        realArm = in->armLength * in->worldScale;
        for (s = 0; s < 2; s++) {
            // model side s: 1 (ri) holds the gun, 0 (le) is the other hand. Which of the player's shoulders: the gun hand's side
            int gunArm = s == 1, playerLeft = gunArm ? !in->rightHanded : in->rightHanded;
            float S[3], H[3], pole[3], poleW[3], outW[3];
            rot_t hr, *hrp = NULL;
            const hand_pose_t *hp = !in->grenade && gunArm == (in->handIsGun != 0) ? in->hand : NULL;   // the reload's, for the hand that does it
            ToModel(sh[playerLeft ? 0 : 1], org, ax, S);
            // the elbow: down and out, a little of last frame's side so it does not flip
            for (i = 0; i < 3; i++) outW[i] = tl[i] * (playerLeft ? 1.0f : -1.0f);
            for (i = 0; i < 3; i++) poleW[i] = -up[i] + outW[i] * 0.8f;
            if (hp) {
                g_side[s].raise += (1.0f - expf(-in->dt / 0.10f)) * (hp->elbow - g_side[s].raise);
                for (i = 0; i < 3; i++) poleW[i] += (outW[i] + up[i] * 0.4f - poleW[i]) * g_side[s].raise;
            }
            DirToModel(poleW, ax, pole);
            for (i = 0; i < 3; i++) pole[i] += g_lastPole[s][i] * 0.6f;
            Norm3(pole);
            memcpy(g_lastPole[s], pole, sizeof(pole));
            memcpy(H, mats[g_rig.wrist[s]].t, 12);   // the animation's hand (on the gun)
            if (gunArm && in->grenade) {
                g_side[1].freeW = g_side[1].placeW = g_side[1].fingerW = 0;
                if (GrenadeHand(mats, in, org, ax, cm, H, &hr)) PoseArm(mats, s, S, H, &hr, pole, realArm, 1, 1);
                else PoseArm(mats, s, S, H, NULL, pole, realArm, in->follow, 0);
            } else {
                // the free hand (le), or the gun hand (ri): on the gun but when it has let go
                int valid = gunArm ? in->domValid : in->offValid, away = valid && (gunArm ? in->gunFree : !in->twoHanded || in->gunAway), placed;
                float T[3];
                rot_t animHand, freeHand;
                float stock = 0, barrel = 0;
                QuatToRot(&mats[g_rig.wrist[s]], &animHand);
                if (gunArm && (stock = StockHand(mats, in->gun, H, &animHand)) > 0) { hr = animHand; hrp = &hr; }
                if (!gunArm && in->ownHold) {
                    float c[3];
                    if (valid) ToModel(in->offPos, org, ax, c);
                    if ((barrel = BarrelHand(mats, in->gun, valid ? c : NULL, H, &animHand)) > 0) { hr = animHand; hrp = &hr; }
                }
                if (valid) FreeHand(in, s, org, ax, cm, &animHand, T, &freeHand);
                if (gunArm) ;
                else if (away && in->support && barrel <= 0) {
                    // held against the gun hand (a pistol in both hands): on the gun if the animation's hand is near, else
                    // (a rifle, its hand far down the barrel) it stays at its controller. Decided as the grip takes it.
                    if (!g_support) {
                        float d[3];
                        for (i = 0; i < 3; i++) d[i] = T[i] - H[i];
                        g_support = sqrtf(Dot3(d, d)) < 25.0f * cm ? 1 : -1;
                    }
                    if (g_support > 0) away = 0;
                } else g_support = 0;
                if (!in->follow || !valid) g_side[s].freeW = (float)away;
                else {
                    // between the controller and the gun in a tenth of a second
                    g_side[s].freeW += (1.0f - expf(-in->dt / 0.04f)) * ((float)away - g_side[s].freeW);
                    if (fabsf(g_side[s].freeW - away) < 0.01f) g_side[s].freeW = (float)away;
                }
                if (g_side[s].freeW > 0) {
                    for (i = 0; i < 3; i++) H[i] += (T[i] - H[i]) * g_side[s].freeW;
                    MixRot(&animHand, &freeHand, g_side[s].freeW, &hr);
                    hrp = &hr;
                }
                {
                    // the reload: the hand round the magazine or on the slide, reached in a tenth of a second
                    float a = 1.0f - expf(-in->dt / 0.04f);
                    placed = hp && hp->placed;
                    if (placed) {
                        memcpy(g_side[s].placeT, hp->t, sizeof(g_side[s].placeT));
                        memcpy(g_side[s].placeR.c, hp->r, sizeof(g_side[s].placeR.c));
                        g_side[s].placeW += a * (1.0f - g_side[s].placeW);
                        if (g_side[s].placeW > 0.99f) g_side[s].placeW = 1.0f;
                    } else g_side[s].placeW -= a * g_side[s].placeW;
                    if (g_side[s].placeW > 0.01f) {
                        for (i = 0; i < 3; i++) H[i] += (g_side[s].placeT[i] - H[i]) * g_side[s].placeW;
                        MixRot(hrp ? hrp : &animHand, &g_side[s].placeR, g_side[s].placeW, &hr);
                        hrp = &hr;
                    }
                }
                if (in->probe && !gunArm) Probe(in, &animHand, hrp ? hrp : &animHand, H, mats[g_rig.wrist[s]].t, ax);
                PoseArm(mats, s, S, H, hrp, pole, realArm, in->follow || placed || stock > 0, 0);
                if (gunArm) PoseFingers(mats, 1, in->follow && away, hp && hp->fingers != HAND_FREE ? hp->fingers : !away && stock > 0.5f ? HAND_STOCK : HAND_FREE, 0, in->domGrip, in->domTrigger, in->domFingers, in->dt);
                else PoseFingers(mats, 0, in->follow && away, hp && hp->fingers != HAND_FREE ? hp->fingers : !away && barrel > 0.5f ? HAND_BARREL : HAND_FREE, in->hook, in->offGrip, in->offTrigger, in->offFingers, in->dt);
            }
        }
        if (in->gunAway && !in->grenade)
            for (i = 0; i < g_rig.count; i++) if (g_rig.group[1][i] == G_GUN) mats[i].t[2] -= 20000.0f;
        if (in->grenade) { PosePin(mats, in, dobj); PlaceCue(mats, in, org, ax); }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int logged;
        if (!logged) { logged = 1; Log("arms: fault on the view weapon's skeleton, arms left as the animation has them"); }
        g_rig.ok = 0;
    }
}
