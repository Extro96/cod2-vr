// The vehicle the player drives (the Crusader tanks of libya and 88ridge). Included by cod2_vr.c; notes in
// cod2_addresses.h ("Vehicles").
//
// The game drives it as the flat one does: the move stick is its throttle and its steering, along the HULL (not where the
// player looks), +gostand held turns the hull to the view, and the turret turns at its own speed towards the view, which in VR
// is where the gun hand points. Seen from the hatch the barrel is beside and below the eyes and comes after the hand, so two
// marks say where things are: where a shell fired now would go, and where the hand sends the turret.

#define VEHICLE_RANGE 10240.0f   // units: how far the game itself looks for what the turret is to aim at (0x5108e0)
#define MASK_VEHICLE_AIM 0x280e891
#define VEHICLE_SHELL_OFF 10.0f   // degrees: how far off the barrel a shell may leave (fireturret, 0x514260)

static struct { int on; float muzzle[3], fwd[3], hit[3]; int hitEnt; } g_veh;   // the barrel this frame, and where its shell would land (world)

int VR_Vehicle(void)
{
    const BYTE *ps = (const BYTE *)ADDR_cg_ps;
    int flags, n;
    if (g_mode != MODE_VR || !InLevel()) return 0;
    flags = MEM(int, ps + PS_OFS_eFlags);
    n = MEM(int, ps + PS_OFS_vehicle);
    return (flags & EF_VEHICLE) && !(flags & EF_VEHICLE_RIDER) && n > 0 && n < ENTITYNUM_WORLD ? n : 0;
}

// The way the soldier's body faces in the world (degrees), for the scripted hands.
float VR_BodyYaw(void) { return AngleNormalize180(BodyYaw(g_lastViewFwd)); }

// A direction turned as an entity is (ang = pitch, yaw, roll): roll, pitch, yaw.
static void EntityTurn(const float ang[3], const float in[3], float out[3])
{
    float p = RAD(ang[PITCH]), r = RAD(ang[2]), x, y, z, v[3];
    y = in[1] * cosf(r) - in[2] * sinf(r);
    z = in[1] * sinf(r) + in[2] * cosf(r);
    x = in[0] * cosf(p) + z * sinf(p);
    v[0] = x; v[1] = y; v[2] = z * cosf(p) - in[0] * sinf(p);
    RotateZ(v, ang[YAW], out);
}

// A bone of an entity as the cgame draws it: where it is, and the way its x axis points. 0 = no such bone.
static int EntityTag(int ent, int tag, float at[3], float fwd[3])
{
    DWORD fn = ADDR_CG_DObjGetWorldTag;
    BYTE *cent = (BYTE *)ADDR_cg_entities + ent * CENT_SIZE, *dobj, *skel;
    int idx = MEM(short, ADDR_cg_dobjIndex + ent * 2), ok = 0, m, b, n, base = 0;
    if (idx <= 0 || MEM(short, cent + CENT_OFS_number) != ent) return 0;
    dobj = (BYTE *)ADDR_dobjs + idx * DOBJ_SIZE;
    __try {
        __asm {
            push at
            push cent
            mov eax, tag
            mov ecx, dobj
            call fn
            add esp, 8
            mov ok, eax
        }
        if (!ok || !(skel = MEM(BYTE *, dobj + DOBJ_OFS_skel))) return 0;
        // the same bone in the skeleton it has just worked out, for its direction
        for (m = 0; m < MEM(BYTE, dobj + DOBJ_OFS_numModels); m++, base += n) {
            const BYTE *parts = MEM(const BYTE *, MEM(DWORD, dobj + DOBJ_OFS_models + m * 4));
            const WORD *names = MEM(const WORD *, MEM(DWORD, parts + 4));
            n = MEM(short, parts);
            for (b = 0; b < n && names[b] != tag; b++) ;
            if (b < n) {
                const float *q = (const float *)(skel + SKEL_OFS_mats + (base + b) * 0x20), s = q[7];   // x y z w, place, 2 / its square
                const float *ang = (const float *)(cent + CENT_OFS_lerpAngles);
                float v[3];
                v[0] = 1 - s * (q[1] * q[1] + q[2] * q[2]);
                v[1] = s * (q[0] * q[1] + q[2] * q[3]);
                v[2] = s * (q[0] * q[2] - q[1] * q[3]);
                EntityTurn(ang, v, fwd);
                return 1;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int told;
        if (!told) { told = 1; Log("vehicle: fault reading a bone of entity %d", ent); }
    }
    return 0;
}

// The player's seat. The game ties the eye to the turret's tag_player, 60 units over it in the turret's own axes: 36 cm left of the hatch's
// middle, the aerial in the face. The head goes over the middle of the opening (-16.6 .. 5.6 forward, 22 to each side
// on the model), as high over its rim as the game has it. Only what is drawn moves: the aim and the shell still
// start at the game's eye. Any other vehicle, or a model whose tag_player is elsewhere, keeps the game's eye.
static void VehicleSeat(const float raw[3], float ofs[3])
{
    static const float playerAt[3] = { -24.89f, 14.26f, -45.08f }, seat[3] = { -29.04f, 0, 14.92f };   // from tag_turret
    int i, k, ent = VR_Vehicle();
    BYTE *cent, *dobj;
    float at[3], fwd[3], r[3][3], rp[3][3], t[3], tp[3], ax[3][3], d[3], eye[3], want;
    const float *ang;
    ofs[0] = ofs[1] = ofs[2] = 0;
    if (!ent || (!EntityTag(ent, MEM(WORD, ADDR_tag_flash), at, fwd) && !EntityTag(ent, MEM(WORD, ADDR_tag_barrel), at, fwd))) return;   // (it works the turret's bones out)
    cent = (BYTE *)ADDR_cg_entities + ent * CENT_SIZE;
    dobj = (BYTE *)ADDR_dobjs + MEM(short, ADDR_cg_dobjIndex + ent * 2) * DOBJ_SIZE;
    if (!Reload_BoneAt(dobj, "tag_turret", r, t) || !Reload_BoneAt(dobj, "tag_player", rp, tp)) return;
    for (i = 0; i < 3; i++) d[i] = tp[i] - t[i];
    for (k = 0; k < 3; k++) if (fabsf(Dot(d, r[k]) - playerAt[k]) > 2.0f) return;
    ang = (const float *)(cent + CENT_OFS_lerpAngles);
    for (k = 0; k < 3; k++) EntityTurn(ang, r[k], ax[k]);
    EntityTurn(ang, d, eye);   // tag_player from the turret, in the world
    for (i = 0; i < 3; i++) eye[i] += 60.0f * ax[2][i];
    for (i = 0; i < 3; i++) {
        want = 0;
        for (k = 0; k < 3; k++) want += ax[k][i] * (seat[k] + (k == 1 ? -1.0f : 1.0f) * cfg.vehicleSeat[k] * 0.01f * cfg.worldScale);
        ofs[i] = want - eye[i];
    }
    if (cfg.fakeHmd) {   // the head in the turret's axes, where it is drawn, and how steady
        static float was[3], jump, tagOff; static int n; static DWORD next;
        float w[3], h[3], tw[3];
        EntityTurn(ang, t, w);
        EntityTurn(ang, tp, tw);
        for (i = 0; i < 3; i++) { w[i] = raw[i] + ofs[i] - w[i] - ((const float *)(cent + CENT_OFS_lerpAngles))[i - 3]; tw[i] = raw[i] - tw[i] - ang[i - 3]; }
        for (k = 0; k < 3; k++) h[k] = Dot(w, ax[k]);
        for (i = 0; i < 3; i++) { if (n++ > 90) jump = max(jump, fabsf(h[i] - was[i])); was[i] = h[i]; tagOff = max(tagOff, fabsf(tw[i] - 60.0f * ax[2][i])); }
        if (GetTickCount() >= next) {
            next = GetTickCount() + 500;
            Log("seat: the head %.2f %.2f %.2f from the turret, moved %.2f %.2f %.2f, the game's eye %.2f %.2f %.2f over tag_player (off by %.2f at most), from one frame to the next %.3f at most, tilt %.1f",
                h[0], h[1], h[2], ofs[0], ofs[1], ofs[2], tw[0], tw[1], tw[2], tagOff, jump, DEG(acosf(min(1.0f, ax[2][2]))));
            jump = tagOff = 0;
        }
    }
}

// The soldier's two arms in the vehicle, where the game draws none (hk_VehicleView lets the view weapon through): the weapon itself is
// away, as with empty hands on foot (GripHolds), and each hand is at its controller.
int VR_VehicleHands(void) { return VR_Vehicle() && cfg.vehicleHands && cfg.armBones && !ArmsHidden() && Controls_Active(); }

static int VehicleHands(BYTE *ent)
{
    const cod2_refdef_t *rd = (const cod2_refdef_t *)ADDR_cg_refdef;
    float *org = (float *)(ent + VIEWENT_origin), (*ax)[3] = (float (*)[3])(ent + VIEWENT_axis);
    float base[3], body, wrist[3], elbow[3], palm[3], up[3];
    int i, k, w = ViewWeaponIndex();
    arms_in_t a;
    vr_pose_t h;
    if (!VR_VehicleHands() || w <= 0 || w >= 256 || fabsf(Dot(rd->viewaxis[0], rd->viewaxis[0]) - 1.0f) > 0.05f) return 0;
    body = BodyYaw(rd->viewaxis[0]);
    ShakeFilter(rd->vieworg);
    for (i = 0; i < 3; i++) base[i] = org[i] = rd->vieworg[i] + g_shakeOfs[i];
    for (k = 0; k < 3; k++) {
        const float e[3] = { (float)(k == 0), (float)(k == 1), (float)(k == 2) };
        RotateZ(e, body, ax[k]);
    }
    Proxy_SetMirrorGun(0);
    Proxy_SetTrigger(0);
    Proxy_SetScale(0, 1, NULL);
    memset(&a, 0, sizeof(a));
    TrackingToWorld(g_head.pos, base, body, a.eye);
    RotateZ(g_head.axis[0], body, a.headFwd);
    memcpy(a.gunAxis, ax, sizeof(a.gunAxis));
    memcpy(a.gunPos, org, sizeof(a.gunPos));
    a.rightHanded = 1;   // no weapon: the model's arms are the player's, whichever hand is the gun's
    a.gunFree = a.gunAway = 1;
    if (Controls_HandPose(0, &h)) {
        a.offValid = 1;
        TrackingToWorld(h.pos, base, body, a.offPos);
        for (k = 0; k < 3; k++) RotateZ(h.axis[k], body, a.offAxis[k]);
    }
    if (Controls_HandPose(1, &h)) {
        a.domValid = 1;
        TrackingToWorld(h.pos, base, body, a.domPos);
        for (k = 0; k < 3; k++) RotateZ(h.axis[k], body, a.domAxis[k]);
        Controls_HandInput(1, &a.domGrip, &a.domTrigger);
        a.domFingers = cfg.fingerTracking ? Controls_Fingers(1) : NULL;
    }
    ArmsCommon(&a, 1);
    a.gun = ViewWeaponName();
    Arms_Pose(MEM(BYTE *, ADDR_weaponInfo + w * WEAPONINFO_SIZE), org, (const float (*)[3])ax, &a);
    RotateZ(g_head.axis[2], body, up);
    if (Arms_Forearm(Controls_DominantHand() ? 0 : 1, wrist, elbow, palm)) { PlaceCompass(wrist, elbow, palm, a.eye, up); g_vehicleArms = g_frameNo; }
    return 1;
}

// The view weapon is drawn in front of the vehicle, and the vehicle in front of the world, each in its own range of depth and the weapon with
// its own near plane: one saw the arms through the hull. In an eye's picture (w = how far ahead), with n and g the near planes as the two
// projections have them ([14]) and c = [10]: the hull is at min + (0.5 - min)(c - n / w), the arms at max (c - g / w). The two ranges are
// taken so that these are the same, and the hull hides what of the arms is under it. The world and both projections stay as they are.
static void VehicleDepth(void)
{
    const float *m = (const float *)(g_vp + VIEWPARMS_OFS_proj);
    float c = m[10], n = -m[14], g = MEM(float, g_vp + VIEWPARMS_OFS_gunNear), size;
    g_gunDepth = 0;
    if (g_mode == MODE_VR && cfg.vehicleDepth && VR_Vehicle() && (VR_VehicleHands() || VR_BinocHand() >= 0) && c > 0.9f && g > 0 && n > g) {
        size = 0.5f * g / (c * n + (1 - c) * g);   // of the hull's range
        g_gunDepth = size * n / g;
        Proxy_SetHullDepth(0.5f - size, g_gunDepth);
    } else Proxy_SetHullDepth(0, 0);
}

// The binoculars are at the eyes: the turret is theirs (UpdateViewAngles). Lowered a little they keep it, not to lose it by a tremor.
static int VehicleSights(void)
{
    static int on;
    int was = on;
    on = VR_Vehicle() && VR_BinocHand() >= 0 && BinocPose() && g_binoc.near_ > (on ? 0.3f : 0.7f);
    if (on != was) Log("vehicle: the turret follows %s", on ? "the binoculars" : "the gun hand");
    return on;
}

// What the controllers feel of it ([Vehicles] Rumble): the tracks, quicker and stronger with the speed, the bumps of the ground, and
// the shells that hit it, longer and stronger the less armour is left; and the gun hand, its own gun loaded again. (the game's own "playrumble" does nothing on a PC)
#define VEHICLE_HEALTH_SPARE 2000   // _tank.gsc's healthbuffer: the tank is destroyed below it, not below 0
static void VehicleRumble(int ent)
{
    static float last[3], speed, climb, bump;
    static DWORD at, next;
    static int was, health, whole, loading;
    DWORD now = GetTickCount();
    float here[3], fwd[3], dt = (now - at) / 1000.0f, v, amp;
    const BYTE *gent = (const BYTE *)ADDR_g_entities + ent * GENTITY_SIZE, *veh = MEM(const BYTE *, gent + GENT_OFS_vehicle);
    int hp = MEM(int, gent + GENT_OFS_health), reload = veh ? MEM(int, veh + VEH_OFS_reload) : 0;
    if (cfg.vehicleRumble <= 0 || MenuActive()) { was = 0; return; }
    if (was == ent && hp < health && hp > 0) {
        float left = whole > VEHICLE_HEALTH_SPARE ? (float)(hp - VEHICLE_HEALTH_SPARE) / (whole - VEHICLE_HEALTH_SPARE) : 1;
        int ms;
        left = min(1.0f, max(0.0f, left));
        amp = min(1.0f, (1.0f - 0.4f * left) * cfg.vehicleRumble / 0.6f);
        ms = (int)(600 - 400 * left);
        XR_Haptic(0, amp, ms);
        XR_Haptic(1, amp, ms);
        g_vehicleQuiet = now + ms + 20;
        if (cfg.fakeHmd) Log("vehicle: hit, %d, left %d of %d, rumble %.2f for %d ms", health - hp, hp, whole, amp, ms);
    }
    health = hp;
    whole = was == ent ? max(whole, hp) : hp;
    if (was != ent) loading = 0;
    if (loading && reload <= 0 && hp > 0) {
        XR_Haptic(Controls_DominantHand(), min(1.0f, 0.35f * cfg.vehicleRumble / 0.6f), 40);
        g_vehicleQuiet = max(g_vehicleQuiet, now + 150);   // the tracks' rumble would cover it
        if (cfg.fakeHmd) Log("vehicle: its gun is loaded");
    }
    loading = reload > 0;
    if (was == ent && dt < 0.05f) return;
    if (!EntityTag(ent, MEM(WORD, ADDR_tag_body), here, fwd)) return;
    if (was != ent || dt > 0.5f) {
        was = ent; at = now; speed = climb = bump = 0;
        memcpy(last, here, sizeof(last));
        return;
    }
    v = (here[2] - last[2]) / dt;
    bump *= expf(-dt / 0.15f);
    bump = max(bump, fabsf(v - climb) / 150.0f);
    climb = v;
    v = sqrtf((here[0] - last[0]) * (here[0] - last[0]) + (here[1] - last[1]) * (here[1] - last[1])) / dt;
    speed += (v - speed) * (1.0f - expf(-dt / 0.2f));
    memcpy(last, here, sizeof(last));
    at = now;
    if (now < next || now < g_vehicleQuiet || (speed < 15 && bump < 0.1f)) return;
    v = min(1.0f, speed / 500.0f);   // 46 km/h
    amp = (0.12f + 0.38f * v + min(0.5f, bump)) * cfg.vehicleRumble / 0.6f;
    XR_Haptic(0, min(1.0f, amp), 45);
    XR_Haptic(1, min(1.0f, amp), 45);
    next = now + (DWORD)(150 - 80 * v);
    if (cfg.fakeHmd) {
        static DWORD told;
        if (now > told) { told = now + 1000; Log("vehicle: %.0f units/s, rumble %.2f", speed, amp); }
    }
}

// Once per world frame, before the eyes are drawn: the barrel, and the compass on the free hand when no arm is drawn.
static void VehicleFrame(void)
{
    static int was;
    int ent = VR_Vehicle();
    g_veh.on = 0;
    if (ent != was) {
        was = ent;
        Log("vehicle: %s (entity %d)", ent ? "the player drives" : "left", ent);
    }
    if (!ent) return;
    if (g_vehicleArms != g_frameNo) CompassOnHand(g_lastViewOrg, BodyYaw(g_lastViewFwd));
    VehicleRumble(ent);
    if (!EntityTag(ent, MEM(WORD, ADDR_tag_flash), g_veh.muzzle, g_veh.fwd) &&
        !EntityTag(ent, MEM(WORD, ADDR_tag_barrel), g_veh.muzzle, g_veh.fwd)) return;
    g_veh.on = 1;
}

// What a line of VEHICLE_RANGE meets, the way the game traces the tank's aim: where, and the entity (ENTITYNUM_WORLD = the map).
static int VehicleTrace(const float from[3], const float dir[3], int ent, float at[3])
{
    float end[3], f;
    int i, hit = 0;
    for (i = 0; i < 3; i++) end[i] = from[i] + dir[i] * VEHICLE_RANGE;
    f = TraceAll(from, end, NULL, NULL, ent, MASK_VEHICLE_AIM, 1, NULL, &hit, NULL);
    if (!(f >= 0 && f <= 1)) f = 1;
    for (i = 0; i < 3; i++) at[i] = from[i] + (end[i] - from[i]) * f;
    return hit;
}

// Where a shell fired now would land, the game's own way (fireturret, 0x514260): from tag_flash towards the point the view
// aims at, but never more than 10 degrees off the barrel, in yaw and in pitch each. With the muzzle in something
// (VEH_OFS_blocked) it goes along the barrel, from further back.
static void VehicleShell(int ent, const float aim[3])
{
    float from[3], d[3], dir[3], len, yaw, pitch, off, back = 0;
    const BYTE *veh = MEM(const BYTE *, ADDR_g_entities + ent * GENTITY_SIZE + GENT_OFS_vehicle);
    int i, blocked = veh && MEM(int, veh + VEH_OFS_blocked);
    for (i = 0; i < 3; i++) { d[i] = aim[i] - g_veh.muzzle[i]; dir[i] = g_veh.fwd[i]; }
    len = sqrtf(Dot(d, d));
    if (blocked) back = MEM(float, veh + VEH_OFS_blockedBack);
    else if (len > 1) {
        for (i = 0; i < 3; i++) d[i] /= len;
        off = AngleNormalize180(YawOf(d) - YawOf(g_veh.fwd));
        yaw = RAD(YawOf(g_veh.fwd) + (off > VEHICLE_SHELL_OFF ? VEHICLE_SHELL_OFF : off < -VEHICLE_SHELL_OFF ? -VEHICLE_SHELL_OFF : off));
        off = PitchOf(d) - PitchOf(g_veh.fwd);
        pitch = RAD(PitchOf(g_veh.fwd) + (off > VEHICLE_SHELL_OFF ? VEHICLE_SHELL_OFF : off < -VEHICLE_SHELL_OFF ? -VEHICLE_SHELL_OFF : off));
        dir[0] = cosf(pitch) * cosf(yaw);
        dir[1] = cosf(pitch) * sinf(yaw);
        dir[2] = -sinf(pitch);
    }
    for (i = 0; i < 3; i++) from[i] = g_veh.muzzle[i] - dir[i] * back;
    g_veh.hitEnt = VehicleTrace(from, dir, ent, g_veh.hit);
}

static int VehicleLanding(float at[3])
{
    if (!VR_Vehicle() || !g_veh.on || !cfg.vehicleMarks) return 0;
    memcpy(at, g_veh.hit, sizeof(g_veh.hit));
    return 1;
}

// A mark at a point of the world, facing the head, its size an angle.
static void VehicleMark(const float at[3], int style, float degrees)
{
    static const float z[3] = { 0, 0, 1 };
    float c[3], d[3], right[3], up[3], col[4], len, f;
    int i;
    WorldToTracking(at, BodyYaw(g_lastViewFwd), c);
    for (i = 0; i < 3; i++) d[i] = c[i] - g_head.pos[i];
    len = sqrtf(Dot(d, d));
    if (len < 0.1f) return;
    for (i = 0; i < 3; i++) d[i] /= len;
    Cross(d, z, right);
    if (sqrtf(Dot(right, right)) < 0.05f) return;   // straight up or down
    f = sqrtf(Dot(right, right));
    for (i = 0; i < 3; i++) right[i] /= f;
    Cross(right, d, up);
    for (i = 0; i < 3; i++) col[i] = cfg.crossColor[i] * cfg.crossAlpha;
    col[3] = cfg.crossAlpha;
    XR_SetReticle(style, c, right, up, len * tanf(RAD(degrees * 0.5f)), col);
}

static float AngleBetween(const float a[3], const float b[3])
{
    float c = Dot(a, b) / sqrtf(Dot(a, a) * Dot(b, b) + 1e-12f);
    return DEG(acosf(c > 1 ? 1 : c < -1 ? -1 : c));
}

// The sight the flat game draws in the middle of its screen in a vehicle: in VR the barrel does not point there.
static __declspec(naked) void hk_VehicleReticle(void)
{
    __asm {
        cmp g_veh.on, 0
        je orig
        cmp cfg.vehicleMarks, 0
        je orig
        ret
    orig:
        mov eax, ADDR_CG_DrawVehicleReticle
        jmp eax
    }
}

// In place of the gun's crosshair (UpdateCrosshair): the barrel's mark, and a dot where the hand sends the turret until it is there.
static void VehicleMarks(void)
{
    float from[3], at[3], a[3], b[3], f, apart;
    static DWORD next;
    int i, ent = VR_Vehicle();
    int seen = !BinocularsUp() || (VR_BinocHand() >= 0 && !VehicleSights());   // (at the eyes, the mark is in their picture: LensEnd)
    if (!ent || !g_veh.on || !g_lastWorld || MenuActive()) return;
    // the game's own line: from its eye (not the player's seat) along its view, which is the hand's aim
    for (i = 0; i < 3; i++) from[i] = g_lastViewOrg[i] - g_seatOfs[i];
    VehicleTrace(from, g_lastViewFwd, ent, at);
    VehicleShell(ent, at);
    for (i = 0; i < 3; i++) {
        a[i] = at[i] - g_lastViewOrg[i];
        b[i] = g_veh.hit[i] - g_lastViewOrg[i];
    }
    apart = AngleBetween(a, b);
    if (cfg.vehicleMarks && seen) {
        VehicleMark(g_veh.hit, cfg.crosshair ? cfg.crosshair : 1, cfg.crossSize);
        if (apart > 0.7f) VehicleMark(at, 2, cfg.crossSize * 0.6f);
    }
    if (cfg.fakeHmd && GetTickCount() >= next) {
        float hullAt[3], hull[3], at2[2][2], d[3];
        int k;
        next = GetTickCount() + 250;
        for (k = 0; k < 2; k++) {   // where both are in the left eye's picture (0 .. 1 from its top left)
            const cod2_refdef_t *e = &g_eyeRef[0];
            for (i = 0; i < 3; i++) d[i] = (k ? at : g_veh.hit)[i] - e->vieworg[i];
            f = Dot(d, e->viewaxis[0]);
            at2[k][0] = f > 1 ? (-Dot(d, e->viewaxis[1]) / f - g_eyes[0].tanLeft) / (g_eyes[0].tanRight - g_eyes[0].tanLeft) : -1;
            at2[k][1] = f > 1 ? (g_eyes[0].tanUp - Dot(d, e->viewaxis[2]) / f) / (g_eyes[0].tanUp - g_eyes[0].tanDown) : -1;
        }
        if (!EntityTag(ent, MEM(WORD, ADDR_tag_body), hullAt, hull)) memset(hull, 0, sizeof(hull));
        Log("vehicle: eye %.0f %.0f %.0f, hull %.1f, barrel %.1f up %.1f, hand %.1f up %.1f, the marks %.1f deg apart, the shell's at %.0f m (%.0f %.0f %.0f), body %.1f, picture %.3f %.3f and %.3f %.3f, on entity %d",
            g_lastViewOrg[0], g_lastViewOrg[1], g_lastViewOrg[2], YawOf(hull), YawOf(g_veh.fwd), -PitchOf(g_veh.fwd), YawOf(g_lastViewFwd), -PitchOf(g_lastViewFwd),
            apart, sqrtf(Dot(b, b)) / cfg.worldScale, g_veh.hit[0], g_veh.hit[1], g_veh.hit[2], BodyYaw(g_lastViewFwd), at2[0][0], at2[0][1], at2[1][0], at2[1][1], g_veh.hitEnt);
    }
}
