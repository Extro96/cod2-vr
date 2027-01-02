// The fixed machine guns (misc_mg42 / misc_turret: the MG42 and the .30 cal) used in VR ([Turret] Enabled).
//
// The flat game glues its camera to the gun (tag_player, a bone that swings with the barrel) and turns the gun with the view. In the
// headset that carried the eye round the gun at every move of the hand, and at the end of the gun's arc the game held its view while
// the hand went on, which turned the world around the player. Here:
//  - the eye stays where it was as the hand closed on the gun, but for a step: one closes on whatever part of the gun is there, often
//    with its butt already past the head, so the player is moved level until the hand that closed is at its own place on the gun (the
//    pistol grip, TurretStep). The head moves from there as it does anywhere. The game does put its player in a place of its own
//    behind the gun, and back where he stood as he leaves it: neither is seen, the soldier walks back under the head (room scale);
//  - the body's yaw is held (BodyYaw), so neither the gun nor the end of its arc turns the world;
//  - a grip closed on the gun takes it (VR_TurretNear) and holds it, by its pistol grip or under its feed, and the barrel turns about the pivot with that hand: to the left, the barrel to the right, as with a real one. With both, each
//    has its say by how far it is from the pivot. The gun keeps the angle it had when it was taken;
//  - with no hand on it any more, it is left (TurretControls), and the player walks as before.
// The gun in the game is drawn and fired along ps.viewangles, so cl.viewangles is written for it, less delta_angles, kept inside the
// arc (viewAngleClampBase / Range) that the game would otherwise clamp to by changing delta_angles.
// Hands, trigger and leaving the gun: controls.c (TurretControls). Included by cod2_vr.c.

static DWORD g_turPatched;          // the view weapon's test for a turret can be switched (TurretShowArms)

static float GameAngle(int a) { return AngleNormalize180((float)(short)a * (360.0f / 65536.0f)); }   // delta_angles

static void TurretAxis(const float ang[2], float ax[3][3])   // pitch (down is positive), yaw: forward, left, up
{
    float cp = cosf(RAD(ang[0])), sp = sinf(RAD(ang[0])), cy = cosf(RAD(ang[1])), sy = sinf(RAD(ang[1]));
    ax[0][0] = cp * cy; ax[0][1] = cp * sy; ax[0][2] = -sp;
    ax[1][0] = -sy;     ax[1][1] = cy;      ax[1][2] = 0;
    ax[2][0] = sp * cy; ax[2][1] = sp * sy; ax[2][2] = cp;
}

// The turret the player is at, as the cgame has it: its entity, 0 = none. (A vehicle's seat is another flag.)
int VR_TurretEntity(void)
{
    const BYTE *ps = (const BYTE *)ADDR_cg_ps;
    int f, e;
    if (!InLevel()) return 0;
    f = MEM(int, ps + PS_OFS_eFlags);
    e = MEM(int, ps + PS_OFS_viewlocked_entNum);
    return (f & EF_TURRET) && !(f & EF_VEHICLE) && e > 0 && e < ENTITYNUM_WORLD - 0x400 ? e : 0;
}

// Where one of its bones is this frame, in the world (CG_DObjGetWorldTagPos).
static int TurretTag(int ent, DWORD tagAddr, float at[3])
{
    BYTE *cent = (BYTE *)ADDR_cg_entities + ent * CENTITY_SIZE, *dobj;
    int k = MEM(short, ADDR_clientDObjIndex + ent * 2), id = MEM(WORD, tagAddr), ok = 0;
    DWORD fn = ADDR_CG_DObjGetWorldTagPos;
    if (!k || !id) return 0;
    dobj = (BYTE *)ADDR_dobjs + k * DOBJ_SIZE;
    __try {
        __asm {
            push at
            push cent
            mov ecx, dobj
            mov eax, id
            call fn
            add esp, 8
            mov ok, eax
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
    }
    return ok;
}

static float ClampArc(float a, float base, float range)
{
    float d = AngleNormalize180(a - base);
    range -= 0.1f;   // the game's own clamp does not act
    if (range < 0) range = 0;
    return AngleNormalize180(base + (d > range ? range : d < -range ? -range : d));
}

// The way from the game's eye at a gun (tag_player) to its muzzle: it turns with the gun.
static int TurretWay(int ent, float aim[3], float way[2])
{
    float player[3], flash[3], d[3];
    int i;
    if (!TurretTag(ent, ADDR_tag_aim, aim) || !TurretTag(ent, ADDR_tag_player, player) || !TurretTag(ent, ADDR_tag_flash, flash)) return 0;
    for (i = 0; i < 3; i++) d[i] = flash[i] - player[i];
    if (Dot(d, d) < 1.0f) return 0;
    way[0] = PitchOf(d); way[1] = YawOf(d);
    return 1;
}

// CG_AddViewWeapon leaves the arms out at a turret (test ah, 3 on ps.eFlags): with 0 there they are drawn, the weapon on the back.
static void TurretShowArms(int on)
{
    if (g_turPatched) MEM(BYTE, ADDR_CG_AddViewWeapon_turret + 2) = on ? 0 : 3;
}

// Is a hand (world) on a gun, from a little ahead of its pivot to a little behind its grip?
#define TURRET_REACH 0.35f   // metres around the gun's line
#define TURRET_AHEAD 10.0f   // units ahead of the pivot
#define TURRET_BACK  42.0f   // units behind the pivot: the grips are at 31, the chest of a player standing there at 47 or more
static int TurretOn(const float w[3], const float pivot[3], const float ang[2])
{
    float ax[3][3], d[3], along, side = 0;
    int i;
    TurretAxis(ang, ax);
    for (i = 0; i < 3; i++) d[i] = w[i] - pivot[i];
    along = -Dot(d, ax[0]);
    if (along < -TURRET_AHEAD || along > TURRET_BACK) return 0;
    for (i = 0; i < 3; i++) { float s = d[i] + ax[0][i] * along; side += s * s; }
    return sqrtf(side) < TURRET_REACH * cfg.worldScale;
}

// The guns around the player that nobody is at, as they are drawn (TurretScan).
#define TURRETS_NEAR 4
#define TURRET_WAY 7.0f   // degrees: the muzzle is that much lower than the game's eye, seen along the barrel (nearly the same for both models)
static struct { int ent; float aim[3], way[2]; } g_turNear[TURRETS_NEAR];
static int g_turNearN;

static void TurretScan(void)
{
    int i, k;
    g_turNearN = 0;
    if (!cfg.turret || g_mode != MODE_VR || !InLevel() || g_tur.on) return;
    for (i = 1; i < 1022 && g_turNearN < TURRETS_NEAR; i++) {
        const BYTE *e = (const BYTE *)ADDR_g_entities + i * GENTITY_SIZE;
        const float *o = (const float *)(e + GENT_OFS_currentOrigin);
        float d = 0;
        if (MEM(int, e + GENT_OFS_contents) != CONTENTS_TURRET || MEM(BYTE, e + GENT_OFS_eType) != ET_TURRET) continue;
        for (k = 0; k < 3; k++) d += (o[k] - g_lastViewOrg[k]) * (o[k] - g_lastViewOrg[k]);
        if (d > 200.0f * 200.0f || !TurretWay(i, g_turNear[g_turNearN].aim, g_turNear[g_turNearN].way)) continue;
        g_turNear[g_turNearN++].ent = i;
    }
}

// Is this hand (world) on that one?
static int VR_TurretNear(int ent, const float w[3])
{
    float ang[2];
    int i;
    for (i = 0; i < g_turNearN && g_turNear[i].ent != ent; i++) ;
    if (i == g_turNearN) return 1;   // not one TurretEnter knows either: as anything else that can be used
    ang[0] = g_turNear[i].way[0] - TURRET_WAY; ang[1] = g_turNear[i].way[1];
    if (!TurretOn(w, g_turNear[i].aim, ang)) return 0;
    return 1;
}

int VR_TurretIs(int ent)   // one of those?
{
    int i;
    for (i = 0; i < g_turNearN; i++) if (g_turNear[i].ent == ent) return 1;
    return 0;
}

int VR_TurretBy(void)   // is the player beside one of those?
{
    int i;
    for (i = 0; i < g_turNearN; i++) {
        float x = g_turNear[i].aim[0] - g_lastViewOrg[0], y = g_turNear[i].aim[1] - g_lastViewOrg[1];
        if (x * x + y * y < 90.0f * 90.0f) return 1;
    }
    return 0;
}

static int TurretEnter(int ent, const cod2_refdef_t *rd)
{
    const float *ang = (const float *)(ADDR_cg_ps + PS_OFS_viewangles);
    const float *base = (const float *)(ADDR_cg_ps + PS_OFS_viewAngleClampBase), *range = (const float *)(ADDR_cg_ps + PS_OFS_viewAngleClampRange);
    float aim[3], player[3], flash[3], ax[3][3], d[3], way[2];
    int i, k, fresh = g_frameNo - g_tur.bodyFrame < 30;
    if (!TurretTag(ent, ADDR_tag_aim, aim) || !TurretTag(ent, ADDR_tag_player, player)) return 0;
    TurretAxis(ang, ax);
    // the muzzle in the gun's own frame
    if (TurretTag(ent, ADDR_tag_flash, flash)) {
        for (i = 0; i < 3; i++) d[i] = flash[i] - aim[i];
        for (k = 0; k < 3; k++) g_tur.muzzle[k] = Dot(d, ax[k]);
    } else { g_tur.muzzle[0] = 30.0f; g_tur.muzzle[1] = g_tur.muzzle[2] = 0; }
    memcpy(g_tur.pivot, aim, sizeof(aim));
    g_tur.ent = ent;
    for (i = 0; i < 2; i++) g_tur.aim[i] = ang[i];
    // the angle it had in the last frame away from it (TurretScan): taken, the game points it where the player looks
    for (k = 0; fresh && k < g_turNearN; k++)
        if (g_turNear[k].ent == ent && TurretWay(ent, d, way))
            for (i = 0; i < 2; i++) g_tur.aim[i] = ClampArc(AngleNormalize180(g_turNear[k].way[i] - way[i] + ang[i]), base[i], range[i]);
    // the eye and the body as they were in the last frame away from it; after a load straight onto the gun, the game's place, the head along it
    memcpy(g_tur.seat, fresh ? g_lastViewOrg : rd->vieworg, sizeof(g_tur.seat));
    memcpy(g_tur.seatTo, g_tur.seat, sizeof(g_tur.seatTo));
    g_tur.body = fresh ? g_tur.bodyBefore : AngleNormalize180(ang[1] - YawOf(g_head.axis[0]));
    g_tur.hold = g_tur.holdWas = 0;
    g_tur.release = 0;
    g_tur.ofs[0] = g_tur.ofs[1] = g_tur.ofs[2] = 0;
    g_tur.on = 1;
    TurretShowArms(1);
    Controls_Turret(1);
    Log("turret: at entity %d, gun yaw %.1f pitch %.1f (the view's %.1f %.1f), arc yaw %.1f +- %.1f pitch %.1f +- %.1f; the eye %.1f %.1f %.1f, the game's %.1f %.1f %.1f, the pivot %.1f %.1f %.1f, the muzzle from it %.1f %.1f %.1f",
        ent, g_tur.aim[1], g_tur.aim[0], ang[1], ang[0], base[1], range[1], base[0], range[0],
        g_tur.seat[0], g_tur.seat[1], g_tur.seat[2], player[0], player[1], player[2], aim[0], aim[1], aim[2], g_tur.muzzle[0], g_tur.muzzle[1], g_tur.muzzle[2]);
    return 1;
}

static void TurretLeave(const cod2_refdef_t *rd)
{
    float z = g_crouchCorr, len;
    int i;
    g_tur.on = 0;
    g_tur.release = 3;   // the body's yaw held until the view follows the aim again (UpdateViewAngles)
    // the game puts the player back where he took it: what is left between the two eyes goes away gently (TurretFrame)
    SetCrouchCorrection(rd->vieworg);
    for (i = 0; i < 3; i++) g_tur.ofs[i] = g_tur.seat[i] - rd->vieworg[i];
    if (cfg.positional && g_tur.ofs[0] * g_tur.ofs[0] + g_tur.ofs[1] * g_tur.ofs[1] < 60.0f * 60.0f) {
        // level, nothing is seen at all: as if the head had moved there, and the soldier walks under it (UpdateRoomScale)
        float back[3];
        RotateZ(g_tur.ofs, -g_tur.body, back);
        for (i = 0; i < 2; i++) { g_ref[i] -= back[i] / cfg.worldScale; g_tur.ofs[i] = 0; }
        g_tur.walk = GetTickCount() + 10000;
    }
    g_tur.ofs[2] += (z - g_crouchCorr) * cfg.worldScale;
    len = sqrtf(Dot(g_tur.ofs, g_tur.ofs));
    if (len > 40.0f) g_tur.ofs[0] = g_tur.ofs[1] = g_tur.ofs[2] = 0;   // moved by the mission: there at once
    g_roomOrgValid = 0;
    TurretShowArms(0);
    Controls_Turret(0);
    Log("turret: left, the game's eye %.1f units from the one seen", len);
}

// Once per world frame, before anything is placed from the view.
static void TurretFrame(const cod2_refdef_t *rd)
{
    static int frame = -1, refused;
    static DWORD last;
    DWORD now = GetTickCount();
    int ent, i;
    if (frame == g_frameNo) return;
    frame = g_frameNo;
    for (i = 0; i < 3; i++) g_tur.ofs[i] *= expf(-(float)(now - last) / 100.0f);
    for (i = 0; i < 3 && g_tur.on; i++) g_tur.seat[i] += (g_tur.seatTo[i] - g_tur.seat[i]) * (1.0f - expf(-(float)(now - last) / 80.0f));
    last = now;
    ent = cfg.turret && g_mode == MODE_VR ? VR_TurretEntity() : 0;
    if (!ent) refused = 0;
    if (g_tur.on && ent != g_tur.ent) TurretLeave(rd);
    else if (g_tur.release > 0) g_tur.release--;
    if (ent && !g_tur.on && ent != refused && !TurretEnter(ent, rd)) {
        refused = ent;
        Log("turret: entity %d has no tag_aim or tag_player, used as in the flat game", ent);
    }
    if (g_tur.on) {
        float p[3];
        if (TurretTag(g_tur.ent, ADDR_tag_aim, p)) memcpy(g_tur.pivot, p, sizeof(p));
    } else if (TurretScan(), !g_tur.release) {
        g_tur.bodyBefore = BodyYaw(rd->viewaxis[0]);
        g_tur.bodyFrame = g_frameNo;
    }
}

// Is a hand (tracking space) on the gun the player is at?
int VR_TurretReach(const float hand[3])
{
    float w[3];
    if (!g_tur.on) return 0;
    TrackingToWorld(hand, g_tur.seatTo, g_tur.body, w);
    return TurretOn(w, g_tur.pivot, g_tur.aim);
}

// Where the hands are drawn on it, from its pivot (units, for the hand named; the other one mirrored): the controller's place and
// its forward and up axes. The pistol grip, and under the feed: neither model has a drum or a belt box, this is where the MG42's
// would hang.
enum { TUR_NONE, TUR_GRIP, TUR_FEED };
static const struct { float at[3], fwd[3], up[3]; } g_turSpots[2][3] = {   // left hand: +y is the outer side
    { { { 0 } }, { { -31.3f, 1.4f, -2.2f }, { 1, 0, 0 }, { 0, 0, 1 } }, { { -24.0f, -1.5f, -0.6f }, { 0.5f, -0.866f, 0 }, { 0.866f, 0.5f, 0 } } },   // the MG42
    { { { 0 } }, { { -31.5f, 1.4f,  0.7f }, { 1, 0, 0 }, { 0, 0, 1 } }, { { -21.7f, -1.3f, -1.1f }, { 0.5f, -0.866f, 0 }, { 0.866f, 0.5f, 0 } } },   // the .30 cal
};
static int TurretModel(void) { return g_tur.muzzle[0] < 8.5f; }   // the .30 cal's barrel is the shorter one (6.2, the MG42's 10.9)

static void TurretSpot(int spot, int h, float at[3], float ax[3][3])
{
    int i;
    float s = h ? -1.0f : 1.0f;
    for (i = 0; i < 3; i++) {
        float m = i == 1 ? s : 1.0f;
        at[i] = g_turSpots[TurretModel()][spot].at[i] * m;
        ax[0][i] = g_turSpots[TurretModel()][spot].fwd[i] * m;
        ax[2][i] = g_turSpots[TurretModel()][spot].up[i] * m;
    }
    ax[1][0] = ax[2][1] * ax[0][2] - ax[2][2] * ax[0][1];
    ax[1][1] = ax[2][2] * ax[0][0] - ax[2][0] * ax[0][2];
    ax[1][2] = ax[2][0] * ax[0][1] - ax[2][1] * ax[0][0];
}

// A hand's controller in the gun's frame, at the angle the gun is sent to.
static int TurretHandIn(int h, float at[3], float hax[3][3])
{
    vr_pose_t p;
    float ax[3][3], w[3], d[3], v[3];
    int i, k;
    if (!Controls_HandPose(h, &p)) return 0;
    TurretAxis(g_tur.aim, ax);
    TrackingToWorld(p.pos, g_tur.seatTo, g_tur.body, w);
    for (i = 0; i < 3; i++) d[i] = w[i] - g_tur.pivot[i];
    for (i = 0; i < 3; i++) at[i] = Dot(d, ax[i]);
    for (k = 0; k < 3; k++) {
        RotateZ(p.axis[k], g_tur.body, v);
        for (i = 0; i < 3; i++) hax[k][i] = Dot(v, ax[i]);
    }
    return 1;
}

// The first hand closed on the gun: the player is moved level (eased, TurretFrame) until that hand is at its place on it, as far as
// nothing is in the way. Without it, the hand drawn on the grip would be far from the real one.
#define TURRET_STEP_MAX 40.0f   // units
static void TurretStep(int h)
{
    vr_pose_t p;
    float sp[3], sax[3][3], ax[3][3], w[3], d[3], to[3], len, frac;
    int i;
    if (!Controls_HandPose(h, &p)) return;
    TurretSpot(g_tur.spot[h], h, sp, sax);
    TurretAxis(g_tur.aim, ax);
    TrackingToWorld(p.pos, g_tur.seatTo, g_tur.body, w);
    for (i = 0; i < 2; i++) d[i] = g_tur.pivot[i] + sp[0] * ax[0][i] + sp[1] * ax[1][i] + sp[2] * ax[2][i] - w[i];
    d[2] = 0;
    len = sqrtf(Dot(d, d));
    if (len < 0.5f) return;
    frac = len > TURRET_STEP_MAX ? TURRET_STEP_MAX / len : 1.0f;
    for (i = 0; i < 3; i++) { d[i] *= frac; to[i] = g_tur.seatTo[i] + d[i]; }
    for (i = 0; i < 3; i++) to[i] += d[i] / (len * frac) * 8.0f;   // room for the head
    frac = WorldTrace(g_tur.seatTo, to, g_tur.ent, 1, NULL, NULL);
    len = sqrtf(Dot(d, d));
    frac = (frac * (len + 8.0f) - 8.0f) / len;
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    for (i = 0; i < 2; i++) g_tur.seatTo[i] += d[i] * frac;
    Log("turret: the player moved %.0f cm (of %.0f asked) for the hand to be at its place on it", len * frac / cfg.worldScale * 100, len / cfg.worldScale * 100);
}

void VR_TurretHold(int hands)   // a bit a hand
{
    int n, first = !g_tur.hold;
    for (n = 0; n < 2; n++) {
        int h = n ? 1 - Controls_DominantHand() : Controls_DominantHand(), other = 1 - h, i;
        float at[3], ax[3][3], sp[3], sax[3][3], d[2];
        if (!(hands & (1 << h)) || (g_tur.hold & (1 << h)) || !g_tur.on) continue;
        // the gun hand's place is the pistol grip, the other one's the feed; the one that is left, if the other hand has it
        g_tur.spot[h] = n ? TUR_FEED : TUR_GRIP;
        if ((g_tur.hold & (1 << other)) && g_tur.spot[other] == g_tur.spot[h]) g_tur.spot[h] = TUR_GRIP + TUR_FEED - g_tur.spot[h];
        g_tur.spotW[h] = 0;
        if (first) { TurretStep(h); first = 0; }
        if (!TurretHandIn(h, at, ax)) { TurretSpot(g_tur.spot[h], h, at, ax); }
        memcpy(g_tur.handAt[h], at, sizeof(at));
        memcpy(g_tur.handAx[h], ax, sizeof(ax));
        for (i = 0; i < 2; i++) {
            int k;
            TurretSpot(TUR_GRIP + i, h, sp, sax);
            for (k = 0; k < 3; k++) sp[k] -= at[k];
            d[i] = sqrtf(Dot(sp, sp)) / cfg.worldScale * 100;
        }
        Log("turret: the %s hand on the %s, now %.0f cm from the grip, %.0f cm from the feed", h ? "right" : "left", g_tur.spot[h] == TUR_FEED ? "feed" : "grip", d[0], d[1]);
    }
    g_tur.hold = hands;
}

// Where a hand that holds the gun is drawn (world): on it, whatever the controller does.
static void TurretHand(int h, float pos[3], float axis[3][3])
{
    float at[3], hax[3][3], ax[3][3], n, d, w;
    int i, k;
    if (!g_tur.on || !(g_tur.hold & (1 << h))) return;
    memcpy(at, g_tur.handAt[h], sizeof(at));
    memcpy(hax, g_tur.handAx[h], sizeof(hax));
    {
        float sp[3], sax[3][3];
        TurretSpot(g_tur.spot[h], h, sp, sax);
        w = g_tur.spotW[h] += (1.0f - g_tur.spotW[h]) * 0.2f;   // eased there
        for (i = 0; i < 3; i++) at[i] += (sp[i] - at[i]) * w;
        for (k = 0; k < 3; k++) for (i = 0; i < 3; i++) hax[k][i] += (sax[k][i] - hax[k][i]) * w;
        n = sqrtf(Dot(hax[0], hax[0]));
        if (n < 0.1f) { memcpy(hax, sax, sizeof(hax)); n = 1; }
        for (i = 0; i < 3; i++) hax[0][i] /= n;
        d = Dot(hax[2], hax[0]);
        for (i = 0; i < 3; i++) hax[2][i] -= hax[0][i] * d;
        n = sqrtf(Dot(hax[2], hax[2]));
        if (n < 0.1f) { memcpy(hax, sax, sizeof(hax)); n = 1; }
        for (i = 0; i < 3; i++) hax[2][i] /= n;
        hax[1][0] = hax[2][1] * hax[0][2] - hax[2][2] * hax[0][1];
        hax[1][1] = hax[2][2] * hax[0][0] - hax[2][0] * hax[0][2];
        hax[1][2] = hax[2][0] * hax[0][1] - hax[2][1] * hax[0][0];
    }
    TurretAxis((const float *)(ADDR_cg_ps + PS_OFS_viewangles), ax);
    for (i = 0; i < 3; i++) {
        pos[i] = g_tur.pivot[i] + at[0] * ax[0][i] + at[1] * ax[1][i] + at[2] * ax[2][i];
        for (k = 0; k < 3; k++) axis[k][i] = hax[k][0] * ax[0][i] + hax[k][1] * ax[1][i] + hax[k][2] * ax[2][i];
    }
}

// The gun's aim into cl.viewangles. 0 = not at a turret.
static float g_turJump;   // tests: the most the gun turned in one frame (TurretProbe)

static int TurretAim(void)
{
    static LARGE_INTEGER last;
    LARGE_INTEGER now, freq;
    const BYTE *ps = (const BYTE *)ADDR_cg_ps;
    const float *base = (const float *)(ps + PS_OFS_viewAngleClampBase), *range = (const float *)(ps + PS_OFS_viewAngleClampRange);
    float *va = (float *)ADDR_cl_viewangles, dt, k;
    int i, h, n = 0;
    if (!g_tur.on) return 0;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    dt = last.QuadPart ? (float)((double)(now.QuadPart - last.QuadPart) / (double)freq.QuadPart) : 0.0f;
    last = now;
    if (dt > 0.1f) dt = 0.1f;
    if (g_tur.hold) {
        // each hand asks for the barrel's angle that keeps the gun in it; the one farther from the pivot is the surer
        float to[2][2], lever[2] = { 0, 0 }, sum = 0, turn[2] = { 0, 0 };
        for (h = 0; h < 2; h++) {
            vr_pose_t hand;
            float w[3], d[3], len;
            if (!(g_tur.hold & (1 << h)) || !Controls_HandPose(h, &hand)) continue;
            TrackingToWorld(hand.pos, g_tur.seatTo, g_tur.body, w);
            for (i = 0; i < 3; i++) d[i] = g_tur.pivot[i] - w[i];
            len = sqrtf(Dot(d, d));
            if (len < 6.0f) continue;
            for (i = 0; i < 3; i++) d[i] /= len;
            to[h][0] = PitchOf(d); to[h][1] = YawOf(d);
            lever[h] = len * len;
            sum += lever[h];
            n |= 1 << h;
        }
        k = dt > 0 ? 1.0f - expf(-dt / 0.04f) : 0.0f;
        for (h = 0; h < 2; h++) {
            if (!(n & (1 << h))) continue;
            for (i = 0; i < 2; i++) {
                if (n != g_tur.holdWas)   // taken, or a hand more or less: the gun stays as it is at that moment
                    g_tur.off[h][i] = AngleNormalize180(g_tur.aim[i] - to[h][i]);
                turn[i] += AngleNormalize180(to[h][i] + g_tur.off[h][i] - g_tur.aim[i]) * lever[h] / sum;
            }
        }
        for (i = 0; n && i < 2; i++) {
            float want = ClampArc(g_tur.aim[i] + turn[i], base[i], range[i]);
            want = AngleNormalize180(want - g_tur.aim[i]) * k;
            if (fabsf(want) > g_turJump) g_turJump = fabsf(want);
            g_tur.aim[i] = AngleNormalize180(g_tur.aim[i] + want);
        }
    }
    g_tur.holdWas = n;
    va[PITCH] = AngleNormalize180(g_tur.aim[0] - GameAngle(MEM(int, ps + PS_OFS_delta_angles)));
    va[YAW] = AngleNormalize180(g_tur.aim[1] - GameAngle(MEM(int, ps + PS_OFS_delta_angles + 4)));
    return 1;
}

// Where the barrel's line starts, and its direction, in the world.
static void TurretLine(float from[3], float ax[3][3])
{
    int i;
    TurretAxis((const float *)(ADDR_cg_ps + PS_OFS_viewangles), ax);
    for (i = 0; i < 3; i++) from[i] = g_tur.pivot[i] + ax[0][i] * g_tur.muzzle[0] + ax[1][i] * g_tur.muzzle[1] + ax[2][i] * g_tur.muzzle[2];
}

// Its shots: the game starts them on a line from tag_player, the flat game's eye, beside the barrel. From the muzzle instead,
// unless something stands between the pivot and it.
static void __cdecl VR_TurretBullet(BYTE *wp, BYTE *turret)
{
    const float *f = (const float *)wp, *r = (const float *)(wp + 0x0c), *u = (const float *)(wp + 0x18);
    float m[3];
    int i;
    if (g_mode != MODE_VR || !g_tur.on || !wp || turret != (BYTE *)ADDR_g_entities + g_tur.ent * GENTITY_SIZE) return;
    for (i = 0; i < 3; i++) m[i] = g_tur.pivot[i] + f[i] * g_tur.muzzle[0] - r[i] * g_tur.muzzle[1] + u[i] * g_tur.muzzle[2];
    if (WorldTrace(g_tur.pivot, m, g_tur.ent, MASK_SHOT, NULL, NULL) < 1.0f) return;
    {
        static int logged;
        if (logged < 4) {
            logged++;
            Log("turret: shot from %.1f %.1f %.1f (the game's %.1f %.1f %.1f) along %.3f %.3f %.3f", m[0], m[1], m[2], MEM(float, wp + 0x24),
                MEM(float, wp + 0x28), MEM(float, wp + 0x2c), f[0], f[1], f[2]);
        }
    }
    memcpy(wp + 0x24, m, sizeof(m));
}

static __declspec(naked) void hk_TurretBullet(void)
{
    __asm {
        pushad
        push ebx
        push eax
        call VR_TurretBullet
        add esp, 8
        popad
        mov ecx, ADDR_Bullet_Fire
        jmp ecx
    }
}

// [Debug] FakeHands=12: where the grip and the feed of the nearest gun are, in tracking space, from the eye as it is now.
int VR_TurretFake(int dom, float at[2][3])
{
    float best = 1e9f, *aim = NULL, ang[2], ax[3][3], sp[3], sax[3][3], w[3];
    int i, s, ent = 0;
    for (i = 0; i < g_turNearN; i++) {
        float *p = g_turNear[i].aim, x = p[0] - g_lastViewOrg[0], y = p[1] - g_lastViewOrg[1];
        if (x * x + y * y >= best) continue;
        best = x * x + y * y;
        ent = g_turNear[i].ent;
        aim = p;
        ang[0] = g_turNear[i].way[0] - TURRET_WAY; ang[1] = g_turNear[i].way[1];
    }
    if (!ent) return 0;
    TurretAxis(ang, ax);
    for (s = TUR_GRIP; s <= TUR_FEED; s++) {
        TurretSpot(s, s == TUR_GRIP ? dom : 1 - dom, sp, sax);
        for (i = 0; i < 3; i++) w[i] = aim[i] + sp[0] * ax[0][i] + sp[1] * ax[1][i] + sp[2] * ax[2][i];
        WorldToTracking(w, BodyYaw(g_lastViewFwd), at[s - TUR_GRIP]);
    }
    Log("fake turret: entity %d points at yaw %.1f pitch %.1f; its grip at %.2f %.2f %.2f, its feed at %.2f %.2f %.2f (metres)", ent, ang[1], ang[0],
        at[0][0], at[0][1], at[0][2], at[1][0], at[1][1], at[1][2]);
    return 1;
}

// [Debug] FakeHands=12: what the eye, the body and the gun do, twice a second, and a picture of each step.
static void TurretProbe(const float eye[3], float body)
{
    static DWORD next;
    const float *ang = (const float *)(ADDR_cg_ps + PS_OFS_viewangles);
    float cam[3] = { 0, 0, 0 };
    int ent = VR_TurretEntity(), settled, step = Controls_FakeStep(&settled);
    FakeShot();
    if (GetTickCount() < next) return;
    next = GetTickCount() + 500;
    if (ent) TurretTag(ent, ADDR_tag_player, cam);
    Log("turret probe: entity %d, step %d, eye %.1f %.1f %.1f, body %.1f, gun yaw %.1f pitch %.1f, held %d, most in a frame %.1f, tag_player %.1f %.1f %.1f", ent, step,
        eye[0], eye[1], eye[2], body, ang[1], ang[0], g_tur.hold, g_turJump, cam[0], cam[1], cam[2]);
    g_turJump = 0;
}
