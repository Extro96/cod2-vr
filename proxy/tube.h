// The Panzerschreck, reloaded by hand (included by reload.c). The muzzle lowered, so that the rear of the tube is before the
// player: a rocket from the belt goes in there, its nose first, then the cocking handle, before the trigger, is drawn back.
// The free hand has the rocket in its fist behind the warhead, the nose below. The rocket is 66 cm long, more than an arm would
// follow: once its nose is in, the hand goes from there to the mouth of the tube, along the rocket, while all of it goes in.
// Lengths in inches, along the tube from its mouth, positive outside.
#define TUBE_MOUTH -33.5f       // the ring at its rear, from the gun's bone
#define TUBE_NOSE 12.5f         // the nose and the tail, from the rocket's bone
#define TUBE_TAIL 13.4f
#define TUBE_FROM (TUBE_NOSE + 3.2f)   // where the hand is as the nose is at the mouth (magHand: it has the rocket 3.2 behind its middle)

// Its triangles in the gun's surface: it is no bone (Proxy_SetLever).
static const tintpart_t g_tubeLever[] = {
    { 2889, 2479, 39 }, { 2889, 2528, 2 }, { 2889, 2532, 2 }, { 2889, 2540, 2 }, { 2889, 2544, 2 }, { 2889, 2552, 2 }, { 2889, 2560, 1 },
    { 2889, 2622, 2 }, { 2889, 2626, 2 }, { 2889, 2638, 2 }, { 2889, 2648, 2 }, { 2889, 2651, 1 }, { 2889, 2660, 2 }, { 2889, 2668, 2 },
    { 2889, 2672, 3 }, { 2889, 2678, 2 }, { 2889, 2684, 4 }, { 2889, 2689, 2 }, { 2889, 2702, 7 }, { 2889, 2712, 15 }, { 2889, 2729, 2 },
    { 2889, 2737, 1 }, { 2889, 2758, 2 }, { 2889, 2764, 2 }, { 2889, 2774, 1 }, { 2889, 2780, 2 }, { 2889, 2821, 1 }, { 2889, 2826, 2 },
    { 2889, 2832, 2 }, { 2889, 2836, 3 }, { 2889, 2858, 1 }, { 2889, 2886, 1 }, { 2889, 2894, 4 }, { 2889, 2904, 2 }, { 0 } };

// The rocket's place in the tube, whatever the animation does with it (at rest it has it far from the gun). 0 = no gun.
static int TubeSeat(BYTE *dobj, animMat_t *mats, animMat_t *rocket)
{
    static const float at[3] = { -18.72f, 0, 1.17f };
    const animMat_t *gun = FindBone(dobj, mats, "j_gun");
    float g[3][3], r[3][3], d[3];
    int i;
    if (!gun) return 0;
    QuatToAxes(gun, g);
    for (i = 0; i < 3; i++) { r[0][i] = -g[0][i]; r[1][i] = -g[1][i]; r[2][i] = g[2][i]; }   // its bone's x is to the tail
    AxesToQuat((const float (*)[3])r, rocket);
    Out((const float (*)[3])g, at, d);
    for (i = 0; i < 3; i++) rocket->t[i] = gun->t[i] + d[i];
    return 1;
}

// The rocket in the hand. seat: the middle of the seated one; axis: into the tube; magR, magT: the rocket as the hand has it.
static void TubeHeld(reload_in_t *in, animMat_t *rocket, const float seatR[3][3], const float seat[3], const float axis[3], const float palm[3],
                     float magR[3][3], const float magT[3], float cm, int reserve)
{
    const float well = g_spec->well;
    float hand[3][3], c[3], pos[3], v[3], out, side = 0, line, k, l;
    int i;
    memcpy(hand, g_spec->magHand, sizeof(hand));
    Out((const float (*)[3])magR, g_spec->magCentre, c);
    for (i = 0; i < 3; i++) pos[i] = magT[i] + c[i];
    for (i = 0; i < 3; i++) v[i] = palm[i] - seat[i];
    out = -Dot3(v, axis) - (-18.72f - TUBE_MOUTH);   // the hand, outside the mouth
    line = -Dot3(magR[0], axis);
    // how far from the middle of the tube: the rocket, there where it is at the mouth; once it is in, the hand
    k = g_near || line < 0.3f ? 0 : out / line;
    for (i = 0; i < 3; i++) v[i] -= magR[0][i] * k;
    l = Dot3(v, axis);
    for (i = 0; i < 3; i++) { float q = v[i] - axis[i] * l; side += q * q; }
    side = sqrtf(side);
    if (g_near ? side < 22.0f * cm && line > 0 && out < TUBE_FROM + 3.0f : side < 1.6f * rcfg.insertCm * cm && line > 0.6f && out < TUBE_FROM + 1.0f && out > TUBE_FROM - 7.0f) {
        float in1 = (TUBE_FROM - out) / TUBE_FROM, along;
        if (!g_near) {
            g_near = 1;
            XR_Haptic(g_off, 0.4f, 25);
            Log("manual reload: the rocket's nose in the tube");
        }
        in1 = in1 < 0 ? 0 : in1 > 1 ? 1 : in1;
        if (!g_snd.touched && in1 > 0.12f) { g_snd.touched = 1; g_snd.want |= MAGS_TOUCH; }
        along = -well * (1 - in1);
        for (i = 0; i < 3; i++) pos[i] = seat[i] + axis[i] * along;
        // in line with the tube, turned as the hand turns it
        memcpy(magR[0], seatR[0], sizeof(v));
        l = Dot3(magR[1], magR[0]);
        for (i = 0; i < 3; i++) magR[1][i] -= magR[0][i] * l;
        l = sqrtf(Dot3(magR[1], magR[1]));
        if (l < 0.05f) { memcpy(magR[1], seatR[1], sizeof(v)); l = 1; }
        for (i = 0; i < 3; i++) magR[1][i] /= l;
        for (i = 0; i < 3; i++) magR[2][i] = magR[0][(i + 1) % 3] * magR[1][(i + 2) % 3] - magR[0][(i + 2) % 3] * magR[1][(i + 1) % 3];
        // the hand where it is along it
        l = (-18.72f + along) - TUBE_MOUTH + (out < 0 ? 0 : out);
        hand[0][0] += (l > TUBE_TAIL ? TUBE_TAIL : l) - 3.2f;
        if (in1 > 0.93f) {
            memcpy(rocket->t, seat, sizeof(v));
            Seat();
        }
    } else {
        if (g_near) Log("manual reload: the rocket out of the tube again");
        g_near = g_snd.touched = 0;
    }
    Out((const float (*)[3])magR, g_spec->magCentre, c);
    for (i = 0; i < 3; i++) rocket->t[i] = pos[i] - c[i];
    AxesToQuat((const float (*)[3])magR, rocket);
    if (g_w[g_index].mag != MAG_HELD) return;
    Carry(in, pos, (const float (*)[3])magR);
    in->hand.fingers = HAND_FIST;
    in->hand.elbow = 0;
    in->hand.placed = 1;
    HandOn((const float (*)[3])hand, (const float (*)[3])magR, rocket->t, in->hand.r, in->hand.t);
    if (!g_near) {   // how many there are
        in->showRounds = 1;
        in->inGun = 1;
        in->onBelt = reserve > 1 ? reserve - 1 : 0;
        Out(in->ax, pos, in->roundsAt);
        for (i = 0; i < 3; i++) in->roundsAt[i] += in->org[i];
        in->roundsAt[2] += 6.0f * cm;
    }
}

// The cocking handle, as the hand has it; let go, forward again.
static void TubeLever(void)
{
    static DWORD last;
    DWORD now = GetTickCount();
    if (g_slideHeld) g_handlePull = g_slidePull > g_spec->slideTravel ? g_spec->slideTravel : g_slidePull;
    else g_handlePull *= expf(-(float)(now - last) / 50.0f);
    last = now;
    Proxy_SetLever(g_tubeLever, g_handlePull);
}
