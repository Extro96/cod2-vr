// The binoculars held in the hand and looked through with both eyes ([Scope] BinocularsInHand), as the scopes are (scope.h).
//
// The game keeps them up as it does (+binoculars: its own raise, zoom and script events); only what is seen of it changes. Its
// first person model goes into the hand that took them, by the bone j_gun alone: none of the game's own placement is kept.
// They are drawn smaller, so that the eyepieces are as far apart as the eyes. Near the eyes they slip into place before them:
// two controllers and a headset cannot be brought as near as binoculars are.
// Included by cod2_vr.c.

// Measured on viewmodel_binoculars, in the frame of j_gun (x ahead, y left, z up; units): the discs of the eyepieces.
#define BINOC_VERTS  1156
#define BINOC_X     (-3.72f)    // just behind them (-3.6915)
#define BINOC_Y      0.0078f    // the middle between the two
#define BINOC_HALF   1.546f     // from there to each
#define BINOC_Z     (-0.786f)
#define BINOC_R      0.867f
static const float g_binocHold[3] = { 0.2f, -4.6f, -1.5f };   // the controller: the palm at the right tube, where the game's hand has it
// The front: the model has no glass there, one saw through it.
#define BINOC_FRONT_X  3.95f    // a little behind the rim (4.157)
#define BINOC_FRONT_Y  3.394f
#define BINOC_FRONT_Z (-1.171f)
#define BINOC_FRONT_R  1.605f   // the wall, one sheet with 18 sides: 1.609 to 1.634
// The bodies behind the front tubes, the arms and the axis between them: closed at the back, open at the front (x there).
static const gunfront_t g_binocFronts[] = {
    { 36, 3, -0.530f }, { 53, 5, -0.530f }, { 59, 1, -0.530f }, { 84, 1, -0.530f }, { 86, 4, -0.530f }, { 433, 7, -0.530f }, { 569, 1, -0.530f }, { 571, 6, -0.530f }, { 578, 1, -0.530f }, { 607, 8, -0.530f }, { 616, 1, -0.530f },
    { 39, 14, 1.150f }, { 58, 1, 1.150f }, { 60, 22, 1.150f }, { 83, 1, 1.150f },
    { 82, 1, 1.763f }, { 85, 1, 1.763f }, { 311, 1, 1.763f }, { 313, 92, 1.763f }, { 418, 5, 1.763f }, { 441, 18, 1.763f }, { 475, 1, 1.763f }, { 477, 18, 1.763f }, { 513, 18, 1.763f },
    { 459, 6, 1.150f }, { 466, 1, 1.150f }, { 495, 10, 1.150f }, { 506, 1, 1.150f }, { 531, 12, 1.150f }, { 627, 4, 1.150f }, { 635, 2, 1.150f }, { 639, 2, 1.150f },
    { 621, 6, -0.530f }, { 631, 4, -0.530f }, { 637, 2, -0.530f }, { 641, 18, -0.530f }, { 665, 4, -0.530f }, { 673, 2, -0.530f }, { 677, 2, -0.530f },
    { 1043, 41, 1.763f }, { 1086, 16, 1.763f }, { 1120, 18, 1.763f }, { 1142, 32, 1.763f }, { 1178, 32, 1.763f }, { 1214, 14, 1.763f },
    { 1084, 2, 1.472f }, { 1138, 4, 1.472f }, { 1174, 4, 1.472f }, { 1210, 4, 1.472f }, { 1300, 76, 1.472f },
    { 0 }
};
#define BINOC_RELIEF 0.025f     // metres from the eyes to the glass once in place
#define BINOC_PULL   0.16f      // metres from there where they start to slip into it
#define BINOC_SNAP   0.07f      // ... and are in it

static struct { int ok, hand; vr_pose_t pose; float scale, near_; } g_binoc;   // tracking space; near_: 1 = at the eyes

static void TurnAbout(const float axis[3], float deg, float v[3])   // right-hand
{
    float c = cosf(RAD(deg)), s = sinf(RAD(deg)), x[3], d = Dot(axis, v);
    int i;
    Cross(axis, v, x);
    for (i = 0; i < 3; i++) v[i] = c * v[i] + s * x[i] + (1 - c) * d * axis[i];
}

// Which way the hand holds them: as the game's own hand does, the fingers up along the tube, the thumb's side to the face. So with the
// fingers up they look ahead. The fingers go along the controller, turned as the free hand drawn is ([Hands] FreeHand*). Then the
// player's own turn of them about their axes (BinocularsPitch / Yaw / Roll), for the right hand; the left one's is its mirror image.
static void BinocHeld(const vr_pose_t *h, int hand, float f[3], float u[3])
{
    float finger[3], thumb[3], left[3], side = hand ? 1.0f : -1.0f;
    int i;
    memcpy(finger, h->axis[0], 12);
    memcpy(thumb, h->axis[2], 12);
    for (i = 0; i < 3; i++) {
        float deg = i == 1 ? cfg.freeAngles[i] : -side * cfg.freeAngles[i];
        TurnAbout(h->axis[i], deg, finger);
        TurnAbout(h->axis[i], deg, thumb);
    }
    for (i = 0; i < 3; i++) { f[i] = -thumb[i]; u[i] = finger[i]; }
    TurnAbout(u, side * cfg.binocTurn[1], f);                        // + = the front to the left
    Cross(u, f, left);
    TurnAbout(left, -cfg.binocTurn[0], f);                           // + = the front up
    TurnAbout(left, -cfg.binocTurn[0], u);
    TurnAbout(f, side * cfg.binocTurn[2], u);                        // + = the top to the right
}

// Where they are: the way the holding hand has them, smoothed at the eyes, and the place of j_gun. Worked out each time it is asked.
static int BinocPose(void)
{
    static LARGE_INTEGER last;
    static float sf[3], su[3];
    LARGE_INTEGER now, freq;
    vr_pose_t h;
    float f[3], l[3], u[3], v[3], at[3], want[3], mid[3], side, dt, a, d, w;
    int i, hand = VR_BinocHand(), fresh;
    if (hand < 0) { g_binoc.ok = 0; return 0; }
    if (!Controls_ItemPose(hand, &h)) return g_binoc.ok;   // not tracked for a moment: they stay
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    dt = (float)((double)(now.QuadPart - last.QuadPart) / (double)freq.QuadPart);
    fresh = !g_binoc.ok || g_binoc.hand != hand || !last.QuadPart || dt > 0.3f;
    last = now;
    side = hand ? 1.0f : -1.0f;
    BinocHeld(&h, hand, f, u);
    if (fresh) {
        for (d = 0, i = 0; i < 3; i++) { v[i] = g_eyes[0].pos[i] - g_eyes[1].pos[i]; }
        d = sqrtf(Dot(v, v)) * cfg.worldScale / (2 * BINOC_HALF);
        g_binoc.scale = d < 0.7f ? 0.7f : d > 1.1f ? 1.1f : d;
        g_binoc.near_ = 0;
        memcpy(sf, f, sizeof(sf)); memcpy(su, u, sizeof(su));
        if (!g_binoc.ok) Log("binoculars: in the %s hand, eyes %.1f cm apart, drawn at %.2f of their size", hand ? "right" : "left", sqrtf(Dot(v, v)) * 100, g_binoc.scale);
    } else {
        // the tremor taken out, a movement followed: the farther behind, the quicker. In the hand, away from the eyes, not at all
        float tau = cfg.binocSteady * g_binoc.near_;
        for (i = 0; i < 3; i++) v[i] = f[i] - sf[i];
        d = DEG(sqrtf(Dot(v, v))) / 1.5f;
        tau /= 1 + d * d;
        a = tau > 0.001f ? 1.0f - expf(-dt / tau) : 1.0f;
        for (i = 0; i < 3; i++) { sf[i] += (f[i] - sf[i]) * a; su[i] += (u[i] - su[i]) * a; }
    }
    d = sqrtf(Dot(sf, sf));
    if (d < 0.1f) { memcpy(sf, f, sizeof(sf)); d = 1; }
    for (i = 0; i < 3; i++) { sf[i] /= d; f[i] = sf[i]; }
    // two rounds: how near the eyes they are decides how much the head's own tilt counts, which moves them a little
    for (i = 0; i < 3; i++) mid[i] = 0.5f * (g_eyes[0].pos[i] + g_eyes[1].pos[i]);
    for (i = 0; i < 3; i++) u[i] = su[i] + (g_head.axis[2][i] - su[i]) * g_binoc.near_;
    Cross(u, f, l);
    d = sqrtf(Dot(l, l));
    if (d < 0.05f) { memcpy(l, h.axis[1], sizeof(l)); d = 1; }
    for (i = 0; i < 3; i++) l[i] /= d;
    Cross(f, l, u);
    for (i = 0; i < 3; i++) {
        float k = g_binoc.scale / cfg.worldScale;
        at[i] = h.pos[i] - k * (g_binocHold[0] * f[i] + side * g_binocHold[1] * l[i] + g_binocHold[2] * u[i]);
        want[i] = mid[i] + BINOC_RELIEF * f[i] - k * (BINOC_X * f[i] + side * BINOC_Y * l[i] + BINOC_Z * u[i]);
        v[i] = want[i] - at[i];
    }
    w = (BINOC_PULL - sqrtf(Dot(v, v))) / (BINOC_PULL - BINOC_SNAP);
    w = w < 0 ? 0 : w > 1 ? 1 : w * w * (3 - 2 * w);
    d = (Dot(f, g_head.axis[0]) - 0.64f) / 0.17f;   // looked along: nothing from 50 degrees, all of it within 36
    w *= d < 0 ? 0 : d > 1 ? 1 : d;
    if (Controls_ItemAir()) w = 0;   // let go: they fall, also from the eyes
    g_binoc.near_ += (w - g_binoc.near_) * (fresh ? 1.0f : 1.0f - expf(-dt / 0.06f));
    for (i = 0; i < 3; i++) g_binoc.pose.pos[i] = at[i] + v[i] * g_binoc.near_;
    memcpy(g_binoc.pose.axis[0], f, sizeof(f));
    memcpy(g_binoc.pose.axis[1], l, sizeof(l));
    memcpy(g_binoc.pose.axis[2], u, sizeof(u));
    g_binoc.hand = hand;
    g_binoc.ok = 1;
    return 1;
}

// Which way they point (tracking space): the player's aim while they are up.
static int BinocAim(float dir[3])
{
    if (Controls_ItemAir() || !BinocPose()) return 0;   // (in the air they aim at nothing)
    memcpy(dir, g_binoc.pose.axis[0], 12);
    return 1;
}

static struct { int placed; float c[2][3], ax[3][3], r; } g_binocFront;   // the front glasses (world)

// At the end of an eye's view: the two front glasses, dark and bulged, with the sky's sheen on the side turned up.
static void DrawBinocFront(int eye)
{
    enum { RINGS = 5, SIDES = 32 };
    typedef struct { float x, y, z, rhw; DWORD col; } frontv_t;
    static frontv_t at[RINGS + 1][SIDES + 1], o[2 * RINGS * SIDES * 6];
    IDirect3DStateBlock9 *sb;
    DWORD cull;
    int g, i, j, k, n = 0;
    if (g_binocFront.placed != g_frameNo || g_mode != MODE_VR) return;
    for (g = 0; g < 2; g++) {
        int seen = 1;
        for (i = 0; i <= RINGS; i++) for (j = 0; j <= SIDES; j++) {
            float q = (float)i / RINGS, a = 6.2831853f * j / SIDES, y = cosf(a) * q, z = sinf(a) * q, p[3], m[3], v[3], d, sky, edge;
            for (k = 0; k < 3; k++) {
                p[k] = g_binocFront.c[g][k] + g_binocFront.r * (y * g_binocFront.ax[1][k] + z * g_binocFront.ax[2][k] + 0.08f * (1 - q * q) * g_binocFront.ax[0][k]);
                m[k] = g_binocFront.ax[0][k] + 0.5f * (y * g_binocFront.ax[1][k] + z * g_binocFront.ax[2][k]);
                v[k] = p[k] - g_eyeRef[eye].vieworg[k];
            }
            if (!EyePoint(p, &at[i][j].x)) seen = 0;
            d = sqrtf(Dot(m, m)); for (k = 0; k < 3; k++) m[k] /= d;
            d = sqrtf(Dot(v, v)); if (d > 0.01f) for (k = 0; k < 3; k++) v[k] /= d;
            d = Dot(v, m);
            sky = (v[2] - 2 * d * m[2] + 0.5f) / 1.2f;   // how far up the mirrored look goes: some of it on the ground too, the glass is often seen from above
            sky = sky < 0 ? 0 : sky > 1 ? 1 : sky * sky * (3 - 2 * sky);
            edge = 1 + d; edge = edge < 0 ? 0 : edge > 1 ? 1 : edge * edge;   // brighter looked at aslant
            sky *= 0.35f + 0.65f * edge;
            at[i][j].col = D3DCOLOR_XRGB((int)(9 + 78 * sky), (int)(10 + 82 * sky), (int)(16 + 112 * sky));
        }
        for (i = 0; seen && i < RINGS; i++) for (j = 0; j < SIDES; j++) {
            o[n++] = at[i][j]; o[n++] = at[i + 1][j]; o[n++] = at[i + 1][j + 1];
            o[n++] = at[i][j]; o[n++] = at[i + 1][j + 1]; o[n++] = at[i][j + 1];
        }
    }
    if (!n || !(sb = EyeDrawBegin(eye, &cull))) return;
    IDirect3DDevice9Ex_SetRenderState(g_dev, D3DRS_ZFUNC, D3DCMP_LESSEQUAL);   // (whatever PinOnTop)
    IDirect3DDevice9Ex_DrawPrimitiveUP(g_dev, D3DPT_TRIANGLELIST, n / 3, o, sizeof(o[0]));
    EyeDrawEnd(sb, cull);
}

// The view weapon is the binoculars, in a hand: placed there, the arms, the glasses. 0 = something else.
static int BinocWeapon(BYTE *ent)
{
    const cod2_refdef_t *rd = (const cod2_refdef_t *)ADDR_cg_refdef;
    float *org = (float *)(ent + VIEWENT_origin), (*ax)[3] = (float (*)[3])(ent + VIEWENT_axis);
    float base[3], body, p[3], b[3][3], r[3][3], t[3], side;
    int i, k, j, w, mirror;
    BYTE *dobj;
    if (VR_BinocHand() < 0 || !BinocPose()) return 0;
    w = ViewWeaponIndex();
    if (w <= 0 || w >= 256 || fabsf(Dot(rd->viewaxis[0], rd->viewaxis[0]) - 1.0f) > 0.05f) return 0;
    dobj = MEM(BYTE *, ADDR_weaponInfo + w * WEAPONINFO_SIZE);
    if (!Reload_BoneAt(dobj, "j_gun", r, t)) return 0;
    body = BodyYaw(rd->viewaxis[0]);
    ShakeFilter(rd->vieworg);
    for (i = 0; i < 3; i++) base[i] = rd->vieworg[i] + g_shakeOfs[i];
    TrackingToWorld(g_binoc.pose.pos, base, body, p);
    for (k = 0; k < 3; k++) RotateZ(g_binoc.pose.axis[k], body, b[k]);
    // the glasses: each eye has its own
    side = BINOC_HALF * g_binoc.scale;
    for (i = 0; i < 3; i++) {
        float m = p[i] + g_binoc.scale * (BINOC_X * b[0][i] + BINOC_Z * b[2][i]);
        g_lens.c[0][i] = m + side * b[1][i];
        g_lens.c[1][i] = m - side * b[1][i];
        g_lens.from[i] = base[i] - g_seatOfs[i];   // the soldier's eye, where the artillery's script looks from and a tank's aim starts
    }
    memcpy(g_lens.n, b, sizeof(b));
    memcpy(g_lens.ax, b, sizeof(b));
    g_lens.r = BINOC_R * g_binoc.scale;
    g_lens.cross = 0;
    g_lens.binoc = 1;
    if (Controls_ItemAir() != ITEM_GONE) g_lens.placed = g_frameNo;
    for (i = 0; i < 3; i++) {
        float m = p[i] + g_binoc.scale * (BINOC_FRONT_X * b[0][i] + BINOC_FRONT_Z * b[2][i]);
        g_binocFront.c[0][i] = m + BINOC_FRONT_Y * g_binoc.scale * b[1][i];
        g_binocFront.c[1][i] = m - BINOC_FRONT_Y * g_binoc.scale * b[1][i];
    }
    memcpy(g_binocFront.ax, b, sizeof(b));
    g_binocFront.r = BINOC_FRONT_R * g_binoc.scale;
    if (Controls_ItemAir() != ITEM_GONE) g_binocFront.placed = g_frameNo;
    // the model so that its j_gun is there. In the left hand it is mirrored, as a gun is: its only hand is the right one
    mirror = g_binoc.hand == 0;
    for (k = 0; k < 3; k++) for (i = 0; i < 3; i++) for (ax[k][i] = 0, j = 0; j < 3; j++) ax[k][i] += r[j][k] * (j == 1 && mirror ? -b[j][i] : b[j][i]);
    for (i = 0; i < 3; i++) org[i] = p[i] - t[0] * ax[0][i] - t[1] * ax[1][i] - t[2] * ax[2][i];
    Proxy_SetMirrorGun(mirror);
    Proxy_SetTrigger(0);
    Proxy_SetScale(BINOC_VERTS, g_binoc.scale, g_binocFronts);
    if (g_fakeHands == 9) FakeShot();
    if (cfg.armBones && !ArmsHidden()) {
        arms_in_t a;
        vr_pose_t off;
        float wrist[3], elbow[3], palm[3], up[3];
        memset(&a, 0, sizeof(a));
        TrackingToWorld(g_head.pos, base, body, a.eye);
        RotateZ(g_head.axis[0], body, a.headFwd);
        memcpy(a.gunAxis, b, sizeof(a.gunAxis));
        memcpy(a.gunPos, p, sizeof(a.gunPos));
        if (Controls_HandPose(1 - g_binoc.hand, &off)) {
            a.offValid = 1;
            TrackingToWorld(off.pos, base, body, a.offPos);
            for (k = 0; k < 3; k++) RotateZ(off.axis[k], body, a.offAxis[k]);
        }
        a.rightHanded = g_binoc.hand;
        a.gun = "binoculars";
        // its hand comes in as far as the tube it holds
        for (i = 0; i < 3; i++) a.gunHandShift[i] = (1 - g_binoc.scale) * (-g_binocHold[1] * r[1][i] - g_binocHold[2] * r[2][i]);
        ArmsCommon(&a, g_binoc.hand);
        if (Controls_ItemAir()) LooseHand(&a, g_binoc.hand, base, body);
        Arms_Pose(dobj, org, (const float (*)[3])ax, &a);
        RotateZ(g_head.axis[2], body, up);
        if (Arms_Forearm(g_binoc.hand == Controls_DominantHand() ? 0 : 1, wrist, elbow, palm)) PlaceCompass(wrist, elbow, palm, a.eye, up);
    }
    else if (Controls_ItemAir() == ITEM_GONE) org[2] -= 20000.0f;
    return 1;
}
