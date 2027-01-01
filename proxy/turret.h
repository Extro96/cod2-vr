// The fixed machine guns (misc_mg42 / misc_turret: the MG42 and the .30 cal) used in VR ([Turret] Enabled).
//
// The flat game glues its camera to the gun (tag_player, a bone that swings with the barrel) and turns the gun with the view. In the
// headset that carried the eye round the gun at every move of the hand, and at the end of the gun's arc the game held its view while
// the hand went on, which turned the world around the player. Here:
//  - the eye stays at a seat behind the gun: tag_player as it was on taking the gun, a little back and up (there, the flat
//    game's eye is over the butt, which cut through the head with the barrel down), on a circle round the gun's pivot (tag_aim)
//    that only the turn stick walks along, the player with it;
//  - the body's yaw is held (BodyYaw), so neither the gun nor the end of its arc turns the world;
//  - a grip closed on the gun holds it, by its pistol grip, under its feed or anywhere behind the pivot, and the barrel turns
//    about the pivot with that hand: to the left, the barrel to the right, as with a real one. With both, each has its say by
//    how far it is from the pivot. The gun keeps the angle it had when it was taken;
//  - let go, the gun stays where it points.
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

static void TurretSeat(void)
{
    float o[3], p[3];
    int i;
    memcpy(p, g_tur.local, sizeof(p));
    p[0] -= cfg.turretSeat[0] * cfg.worldScale;
    p[2] += cfg.turretSeat[1] * cfg.worldScale;
    RotateZ(p, g_tur.seatYaw, o);
    for (i = 0; i < 3; i++) g_tur.seat[i] = g_tur.pivot[i] + o[i];
}

// CG_AddViewWeapon leaves the arms out at a turret (test ah, 3 on ps.eFlags): with 0 there they are drawn, the weapon on the back.
static void TurretShowArms(int on)
{
    if (g_turPatched) MEM(BYTE, ADDR_CG_AddViewWeapon_turret + 2) = on ? 0 : 3;
}

static int TurretEnter(int ent)
{
    const float *ang = (const float *)(ADDR_cg_ps + PS_OFS_viewangles);
    float aim[3], player[3], flash[3], ax[3][3], d[3], level[3][3], flat[2];
    int i, k;
    if (!TurretTag(ent, ADDR_tag_aim, aim) || !TurretTag(ent, ADDR_tag_player, player)) return 0;
    TurretAxis(ang, ax);
    flat[0] = 0; flat[1] = 0;
    TurretAxis(flat, level);
    // the seat and the muzzle in the gun's own frame: the seat as if the gun were level
    for (i = 0; i < 3; i++) d[i] = player[i] - aim[i];
    for (k = 0; k < 3; k++) g_tur.local[k] = Dot(d, ax[k]);
    if (TurretTag(ent, ADDR_tag_flash, flash)) {
        for (i = 0; i < 3; i++) d[i] = flash[i] - aim[i];
        for (k = 0; k < 3; k++) g_tur.muzzle[k] = Dot(d, ax[k]);
    } else { g_tur.muzzle[0] = 30.0f; g_tur.muzzle[1] = g_tur.muzzle[2] = 0; }
    memcpy(g_tur.pivot, aim, sizeof(aim));
    g_tur.ent = ent;
    g_tur.aim[0] = ang[0]; g_tur.aim[1] = ang[1];
    g_tur.seatYaw = ang[1];
    // the way the body faced before; after a load straight onto the gun, the head looks along it
    g_tur.body = g_frameNo - g_tur.bodyFrame < 30 ? g_tur.bodyBefore : AngleNormalize180(ang[1] - YawOf(g_head.axis[0]));
    g_tur.hold = g_tur.holdWas = 0;
    g_tur.vaInit = 0;
    g_tur.release = 0;
    // the head, wherever it is over the tracking origin, is at the seat
    g_tur.refBefore = g_ref[2];
    for (i = 0; i < 3; i++) g_ref[i] = g_head.pos[i];
    g_ref[2] += cfg.heightOffset;
    g_tur.refSet = g_ref[2];
    g_tur.on = 1;
    TurretSeat();
    TurretShowArms(1);
    Controls_Turret(1);
    Log("turret: at entity %d, gun yaw %.1f pitch %.1f, arc yaw %.1f +- %.1f pitch %.1f +- %.1f; from its pivot: the eye %.1f %.1f %.1f, the muzzle %.1f %.1f %.1f",
        ent, ang[1], ang[0], MEM(float, ADDR_cg_ps + PS_OFS_viewAngleClampBase + 4), MEM(float, ADDR_cg_ps + PS_OFS_viewAngleClampRange + 4),
        MEM(float, ADDR_cg_ps + PS_OFS_viewAngleClampBase), MEM(float, ADDR_cg_ps + PS_OFS_viewAngleClampRange),
        g_tur.local[0], g_tur.local[1], g_tur.local[2], g_tur.muzzle[0], g_tur.muzzle[1], g_tur.muzzle[2]);
    return 1;
}

static void TurretLeave(void)
{
    g_tur.on = 0;
    g_tur.release = 3;   // the body's yaw held until the view follows the aim again (UpdateViewAngles)
    g_ref[0] = g_head.pos[0];
    g_ref[1] = g_head.pos[1];
    if (g_ref[2] == g_tur.refSet) g_ref[2] = g_tur.refBefore;   // (recentered meanwhile: that height stays)
    g_roomOrgValid = 0;
    TurretShowArms(0);
    Controls_Turret(0);
    Log("turret: left");
}

// Once per world frame, before anything is placed from the view.
static void TurretFrame(const cod2_refdef_t *rd)
{
    static int frame = -1, refused;
    int ent;
    if (frame == g_frameNo) return;
    frame = g_frameNo;
    ent = cfg.turret && g_mode == MODE_VR ? VR_TurretEntity() : 0;
    if (!ent) refused = 0;
    if (g_tur.on && ent != g_tur.ent) TurretLeave();
    else if (g_tur.release > 0) g_tur.release--;
    if (ent && !g_tur.on && ent != refused && !TurretEnter(ent)) {
        refused = ent;
        Log("turret: entity %d has no tag_aim or tag_player, used as in the flat game", ent);
    }
    if (g_tur.on) {
        float p[3];
        if (TurretTag(g_tur.ent, ADDR_tag_aim, p)) memcpy(g_tur.pivot, p, sizeof(p));
        TurretSeat();
    } else if (!g_tur.release) {
        g_tur.bodyBefore = BodyYaw(rd->viewaxis[0]);
        g_tur.bodyFrame = g_frameNo;
    }
}

// Is a hand (tracking space) at the back of the gun, from its pivot to the eye? reach: metres around the gun's line.
int VR_TurretReach(const float hand[3], float reach)
{
    float w[3], ax[3][3], d[3], along, side = 0;
    int i;
    if (!g_tur.on) return 0;
    TrackingToWorld(hand, g_tur.seat, g_tur.body, w);
    TurretAxis(g_tur.aim, ax);
    for (i = 0; i < 3; i++) d[i] = w[i] - g_tur.pivot[i];
    along = -Dot(d, ax[0]);
    if (along < 4.0f || along > -g_tur.local[0] + 8.0f) return 0;
    for (i = 0; i < 3; i++) { float s = d[i] + ax[0][i] * along; side += s * s; }
    return sqrtf(side) < reach * cfg.worldScale;
}

// Where the hands are drawn on it, from its pivot (units, for the hand named; the other one mirrored): the controller's place and
// its forward and up axes. The pistol grip, and under the feed: neither model has a drum or a belt box, this is where the MG42's
// would hang. A hand closed elsewhere on the gun keeps the place it had.
enum { TUR_FREE, TUR_GRIP, TUR_FEED };
#define TURRET_SNAP 0.25f   // metres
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

// A hand's controller in the gun's frame, as the gun is drawn now.
static int TurretHandIn(int h, float at[3], float hax[3][3])
{
    vr_pose_t p;
    float ax[3][3], w[3], d[3], v[3];
    int i, k;
    if (!Controls_HandPose(h, &p)) return 0;
    TurretAxis((const float *)(ADDR_cg_ps + PS_OFS_viewangles), ax);
    TrackingToWorld(p.pos, g_tur.seat, g_tur.body, w);
    for (i = 0; i < 3; i++) d[i] = w[i] - g_tur.pivot[i];
    for (i = 0; i < 3; i++) at[i] = Dot(d, ax[i]);
    for (k = 0; k < 3; k++) {
        RotateZ(p.axis[k], g_tur.body, v);
        for (i = 0; i < 3; i++) hax[k][i] = Dot(v, ax[i]);
    }
    return 1;
}

void VR_TurretHold(int hands)   // a bit a hand
{
    int h, i, s;
    for (h = 0; h < 2; h++) {
        float at[3], ax[3][3], sp[3], sax[3][3], away[3];
        if (!(hands & (1 << h)) || (g_tur.hold & (1 << h)) || !g_tur.on) continue;
        g_tur.spot[h] = TUR_FREE;
        g_tur.spotW[h] = 0;
        if (!TurretHandIn(h, at, ax)) { g_tur.spot[h] = TUR_GRIP; continue; }
        for (s = TUR_GRIP; s <= TUR_FEED; s++) {
            TurretSpot(s, h, sp, sax);
            for (i = 0; i < 3; i++) sp[i] -= at[i];
            away[s] = sqrtf(Dot(sp, sp)) / cfg.worldScale;
            if ((hands & (1 << (1 - h))) && g_tur.spot[1 - h] == s && (g_tur.hold & (1 << (1 - h)) || h)) away[s] = 9;   // the other hand has it
        }
        s = away[TUR_FEED] < away[TUR_GRIP] ? TUR_FEED : TUR_GRIP;
        if (away[s] < TURRET_SNAP) g_tur.spot[h] = s;
        memcpy(g_tur.handAt[h], at, sizeof(at));
        memcpy(g_tur.handAx[h], ax, sizeof(ax));
        Log("turret: the %s hand on %s (%.0f cm from the grip, %.0f cm from the feed)", h ? "right" : "left",
            g_tur.spot[h] == TUR_FEED ? "the feed" : g_tur.spot[h] == TUR_GRIP ? "the grip" : "the gun, where it is", away[TUR_GRIP] * 100, away[TUR_FEED] * 100);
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
    if (g_tur.spot[h] != TUR_FREE) {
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

static float ClampArc(float a, float base, float range)
{
    float d = AngleNormalize180(a - base);
    range -= 0.1f;   // the game's own clamp does not act
    if (range < 0) range = 0;
    return AngleNormalize180(base + (d > range ? range : d < -range ? -range : d));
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
    if (g_tur.vaInit) {
        // what the turn stick added since: the player walks round the gun, no farther than its arc and a little more
        float turn = AngleNormalize180(va[YAW] - g_tur.vaYaw), from = AngleNormalize180(g_tur.seatYaw - base[1]);
        if (fabsf(from + turn) > range[1] + 20.0f && fabsf(from + turn) > fabsf(from)) turn = 0;
        g_tur.seatYaw = AngleNormalize180(g_tur.seatYaw + turn);
        g_tur.body = AngleNormalize180(g_tur.body + turn);
        TurretSeat();
    }
    if (g_tur.hold) {
        // each hand asks for the barrel's angle that keeps the gun in it; the one farther from the pivot is the surer
        float to[2][2], lever[2] = { 0, 0 }, sum = 0, turn[2] = { 0, 0 };
        for (h = 0; h < 2; h++) {
            vr_pose_t hand;
            float w[3], d[3], len;
            if (!(g_tur.hold & (1 << h)) || !Controls_HandPose(h, &hand)) continue;
            TrackingToWorld(hand.pos, g_tur.seat, g_tur.body, w);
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
    g_tur.vaYaw = va[YAW];
    g_tur.vaInit = 1;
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
