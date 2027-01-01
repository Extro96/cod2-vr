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
                float v[3], p = RAD(ang[PITCH]), r = RAD(ang[2]), x, y, z;
                v[0] = 1 - s * (q[1] * q[1] + q[2] * q[2]);
                v[1] = s * (q[0] * q[1] + q[2] * q[3]);
                v[2] = s * (q[0] * q[2] - q[1] * q[3]);
                // turned as the entity is: roll, pitch, yaw
                y = v[1] * cosf(r) - v[2] * sinf(r);
                z = v[1] * sinf(r) + v[2] * cosf(r);
                x = v[0] * cosf(p) + z * sinf(p);
                v[2] = z * cosf(p) - v[0] * sinf(p);
                v[0] = x; v[1] = y;
                RotateZ(v, ang[YAW], fwd);
                return 1;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int told;
        if (!told) { told = 1; Log("vehicle: fault reading a bone of entity %d", ent); }
    }
    return 0;
}

// Once per world frame, before the eyes are drawn: the barrel, and the compass on the free hand (no arm is drawn in a vehicle).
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
    CompassOnHand(g_lastViewOrg, BodyYaw(g_lastViewFwd));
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
    float at[3], a[3], b[3], f, apart;
    static DWORD next;
    int i, ent = VR_Vehicle();
    if (!ent || !g_veh.on || !g_lastWorld || MenuActive() || BinocularsUp()) return;
    // the game's own line: from the player's eye along its view, which is the hand's aim
    VehicleTrace(g_lastViewOrg, g_lastViewFwd, ent, at);
    VehicleShell(ent, at);
    for (i = 0; i < 3; i++) {
        a[i] = at[i] - g_lastViewOrg[i];
        b[i] = g_veh.hit[i] - g_lastViewOrg[i];
    }
    apart = AngleBetween(a, b);
    if (cfg.vehicleMarks) {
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
