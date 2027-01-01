// The vehicle the player drives (the Crusader tanks of libya and 88ridge). Included by cod2_vr.c; notes in
// cod2_addresses.h ("Vehicles").
//
// The game drives it as the flat one does: the move stick is its throttle and its steering, along the HULL (not where the
// player looks), +gostand held turns the hull to the view, and the turret turns at its own speed towards the view, which in VR
// is where the gun hand points. Seen from the hatch the barrel is beside and below the eyes and comes after the hand, so two
// marks say where things are: where a shell fired now would go, and where the hand sends the turret.

#define VEHICLE_RANGE 10240.0f   // units: how far the game itself looks for what the turret is to aim at (0x5108e0)
#define MASK_VEHICLE_AIM 0x280e891

static struct { int on; float muzzle[3], fwd[3], hit[3]; } g_veh;   // the barrel this frame (world)

int VR_Vehicle(void)
{
    const BYTE *ps = (const BYTE *)ADDR_cg_ps;
    int flags, n;
    if (g_mode != MODE_VR || !InLevel()) return 0;
    flags = MEM(int, ps + PS_OFS_eFlags);
    n = MEM(int, ps + PS_OFS_vehicle);
    return (flags & EF_VEHICLE) && !(flags & EF_VEHICLE_RIDER) && n > 0 && n < ENTITYNUM_WORLD ? n : 0;
}

// A bone of an entity as the cgame draws it: origin, then forward, left, up. 0 = no such bone.
static int EntityTag(int ent, int tag, float m[4][3])
{
    DWORD fn = ADDR_CG_DObjGetWorldTag;
    BYTE *cent = (BYTE *)ADDR_cg_entities + ent * CENT_SIZE, *dobj;
    int idx = MEM(short, ADDR_cg_dobjIndex + ent * 2), ok = 0;
    if (idx <= 0 || MEM(short, cent + CENT_OFS_number) != ent) return 0;
    dobj = (BYTE *)ADDR_dobjs + idx * DOBJ_SIZE;
    __try {
        __asm {
            push m
            push cent
            mov eax, tag
            mov ecx, dobj
            call fn
            add esp, 8
            mov ok, eax
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int told;
        if (!told) { told = 1; Log("vehicle: fault reading a bone of entity %d", ent); }
        return 0;
    }
    return ok;
}

// Once per world frame, before the eyes are drawn: the barrel, and the compass on the free hand (no arm is drawn in a vehicle).
static void VehicleFrame(void)
{
    static int was;
    int ent = VR_Vehicle(), i;
    float m[4][3], end[3], f;
    g_veh.on = 0;
    if (ent != was) {
        was = ent;
        Log("vehicle: %s (entity %d)", ent ? "the player drives" : "left", ent);
    }
    if (!ent) return;
    CompassOnHand(g_lastViewOrg, BodyYaw(g_lastViewFwd));
    if (!EntityTag(ent, MEM(WORD, ADDR_tag_flash), m) && !EntityTag(ent, MEM(WORD, ADDR_tag_barrel), m)) return;
    for (i = 0; i < 3; i++) {
        g_veh.muzzle[i] = m[0][i];
        g_veh.fwd[i] = m[1][i];
        end[i] = m[0][i] + m[1][i] * VEHICLE_RANGE;
    }
    f = WorldTrace(m[0], end, ent, MASK_VEHICLE_AIM, NULL, NULL);
    if (!(f > 0 && f <= 1)) f = 1;
    for (i = 0; i < 3; i++) g_veh.hit[i] = m[0][i] + (end[i] - m[0][i]) * f;
    g_veh.on = 1;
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

// In place of the gun's crosshair (UpdateCrosshair): the barrel's mark, and a dot where the hand sends the turret until it is there.
static void VehicleMarks(void)
{
    float end[3], at[3], a[3], b[3], f, apart;
    static DWORD next;
    int i, ent = VR_Vehicle();
    if (!ent || !g_veh.on || !g_lastWorld || MenuActive() || BinocularsUp()) return;
    // the game's own line: from the player's eye along its view, which is the hand's aim
    for (i = 0; i < 3; i++) end[i] = g_lastViewOrg[i] + g_lastViewFwd[i] * VEHICLE_RANGE;
    f = WorldTrace(g_lastViewOrg, end, ent, MASK_VEHICLE_AIM, NULL, NULL);
    for (i = 0; i < 3; i++) {
        at[i] = g_lastViewOrg[i] + g_lastViewFwd[i] * VEHICLE_RANGE * (f > 0 && f <= 1 ? f : 1);
        a[i] = at[i] - g_lastViewOrg[i];
        b[i] = g_veh.hit[i] - g_lastViewOrg[i];
    }
    apart = AngleBetween(a, b);
    if (cfg.vehicleMarks) {
        VehicleMark(g_veh.hit, cfg.crosshair ? cfg.crosshair : 1, cfg.crossSize);
        if (apart > 0.7f) VehicleMark(at, 2, cfg.crossSize * 0.6f);
    }
    if (cfg.fakeHmd && GetTickCount() >= next) {
        float hull[4][3], at2[2][2], d[3];
        int k;
        next = GetTickCount() + 250;
        for (k = 0; k < 2; k++) {   // where both are in the left eye's picture (0 .. 1 from its top left)
            const cod2_refdef_t *e = &g_eyeRef[0];
            for (i = 0; i < 3; i++) d[i] = (k ? at : g_veh.hit)[i] - e->vieworg[i];
            f = Dot(d, e->viewaxis[0]);
            at2[k][0] = f > 1 ? (-Dot(d, e->viewaxis[1]) / f - g_eyes[0].tanLeft) / (g_eyes[0].tanRight - g_eyes[0].tanLeft) : -1;
            at2[k][1] = f > 1 ? (g_eyes[0].tanUp - Dot(d, e->viewaxis[2]) / f) / (g_eyes[0].tanUp - g_eyes[0].tanDown) : -1;
        }
        if (!EntityTag(ent, MEM(WORD, ADDR_tag_body), hull)) memset(hull, 0, sizeof(hull));
        Log("vehicle: eye %.0f %.0f %.0f, hull %.1f, barrel %.1f up %.1f, hand %.1f up %.1f, the marks %.1f deg apart, the shell's at %.0f m, body %.1f, picture %.3f %.3f and %.3f %.3f",
            g_lastViewOrg[0], g_lastViewOrg[1], g_lastViewOrg[2], YawOf(hull[1]), YawOf(g_veh.fwd), -PitchOf(g_veh.fwd), YawOf(a), -PitchOf(a),
            apart, sqrtf(Dot(b, b)) / cfg.worldScale, BodyYaw(g_lastViewFwd), at2[0][0], at2[0][1], at2[1][0], at2[1][1]);
    }
}
