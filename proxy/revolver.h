// The Webley by hand, a part of reload.c (its weapon has spec_t.revolver).
//
//   reload button           breaks the gun open, or closes it. Open it does not fire
//   looked at, open         the rounds left, on the cylinder
//   the cylinder's rear     to the ground (the barrel up, or the gun turned over): the six cases fall out; the rounds not fired go
//                           back to the belt
//   free grip at the waist  takes a speedloader; pushed on the empty cylinder it leaves its rounds there and stays in the hand,
//                           empty, until the grip lets go
//   a flick of the wrist    closes the gun
//
// The rounds in the cylinder stay in ammoclip[] while it is open. The model has it all: gun_pivot (the barrel, hinged) carries
// joint3 > j_chamber > j_bullet1..6; j_quickloader has its rounds, j_quickloader_bullets.

#define REV_CASES 6
#define REV_SWING 64.0f     // degrees (viewmodel_webley_reload)
#define REV_TIP   1.45f     // the rounds of a speedloader before its frame's seat: how far out they meet the cylinder
enum { LOADER_NONE, LOADER_FULL, LOADER_EMPTY };

static struct {
    int   open, held;           // held: the chambers with something in them, a round or a fired case
    int   loaded;               // since it was opened: it only has to be closed
    int   hold;                 // LOADER_*: in the free hand
    float k;                    // 0 = closed .. 1 = open, as drawn
    LONGLONG last;              // Pose's last frame
    DWORD openAt, ejectAt, loadAt, tipAt;
    int   caught, stuck;        // the loader is led to the cylinder; it is there, empty, until the hand draws it back
    float from, turn, off[3];   // where it was caught along the way in; 0 = turned as in the hand .. 1 = as the cylinder; what is left of a jump
    float drawn[3];             // where it was last (model space)
    int   looseFull, looking;
    loose_t cases[REV_CASES], loader;
    // the flick
    LONGLONG poseAt;
    float fwd[3], rate, top;    // degrees a second
} g_rev;

static const float g_bulletAt[REV_CASES][3] = {   // j_bullet1..6 from j_chamber
    { 0, 0.525f, 0.305f }, { 0, 0.54f, -0.313f }, { 0, -0.014f, -0.627f }, { 0, -0.543f, -0.306f }, { 0, -0.55f, 0.321f }, { 0, 0.004f, 0.627f } };
static const tintpart_t g_revCylinder[] = { { 650, 0, 598 }, { 0 } }, g_revBarrel[] = { { 492, 0, 322 }, { 0 } };
static const tintpart_t g_revCases[] = {   // all of that surface but the trigger, which is mixed with them
    { 555, 0, 110 }, { 555, 111, 2 }, { 555, 114, 2 }, { 555, 117, 2 }, { 555, 120, 2 }, { 555, 123, 2 }, { 555, 126, 2 }, { 555, 129, 2 },
    { 555, 132, 20 }, { 555, 153, 2 }, { 555, 156, 2 }, { 555, 159, 2 }, { 555, 162, 2 }, { 555, 165, 2 }, { 555, 168, 2 }, { 555, 171, 2 },
    { 555, 174, 2 }, { 555, 177, 20 }, { 555, 198, 2 }, { 555, 201, 2 }, { 555, 204, 2 }, { 555, 207, 2 }, { 555, 210, 2 }, { 555, 213, 2 },
    { 555, 216, 2 }, { 555, 219, 2 }, { 555, 222, 20 }, { 555, 243, 2 }, { 555, 246, 2 }, { 555, 249, 2 }, { 555, 252, 2 }, { 555, 255, 2 },
    { 555, 258, 2 }, { 555, 261, 2 }, { 555, 264, 2 }, { 555, 267, 20 }, { 555, 288, 2 }, { 555, 291, 2 }, { 555, 294, 2 }, { 555, 297, 2 },
    { 555, 300, 2 }, { 555, 303, 2 }, { 555, 306, 2 }, { 555, 309, 2 }, { 555, 312, 2 },
    { 0 } };

static float Seconds(LONGLONG *last)
{
    static LARGE_INTEGER f;
    LARGE_INTEGER n;
    float dt;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&n);
    dt = *last ? (float)((double)(n.QuadPart - *last) / (double)f.QuadPart) : 0;
    *last = n.QuadPart;
    return dt;
}

int Reload_Open(void) { return g_active && g_spec->revolver && (g_rev.open || g_rev.k > 0.05f); }

static void RevReset(void) { memset(&g_rev, 0, sizeof(g_rev)); g_rev.held = REV_CASES; }

// Put away or taken out: closed, the hand empty. What is in the cylinder stays.
static void RevPutAway(void) { int held = g_rev.held; RevReset(); g_rev.held = held; }

static void RevClose(const char *how)
{
    int clip = 0, reserve = 0;
    Rounds(&clip, &reserve);
    g_rev.open = g_rev.loaded = 0;
    g_rev.caught = 0;
    g_snd.want |= MAGS_SHUT;
    XR_Haptic(DomHand(), 0.8f, 40);
    Log("manual reload: webley closed (%s, %.0f deg/s), %d in the gun, %d in reserve", how, g_rev.rate, clip, reserve);
}

static void RevButton(void)
{
    if (g_rev.open) { RevClose("button"); return; }
    g_rev.open = 1;
    g_rev.loaded = 0;
    g_rev.openAt = GetTickCount();
    g_rev.tipAt = 0;
    g_snd.want |= MAGS_OUT;
    XR_Haptic(DomHand(), 0.6f, 35);
    Log("manual reload: webley open, %d cases in it", g_rev.held);
}

static void RevGrip(int press, int down, int atPouch, int reserve)
{
    if (press && atPouch && g_rev.open && g_rev.hold == LOADER_NONE && reserve > 0) {
        g_rev.hold = LOADER_FULL;
        g_rev.caught = g_rev.stuck = 0;
        g_rev.turn = 0;
        g_rev.off[0] = g_rev.off[1] = g_rev.off[2] = 0;
        g_rev.loader.on = 0;
        g_carry.at = 0;
        XR_Haptic(g_off, 0.6f, 40);
        Log("manual reload: speedloader taken");
    } else if (!down && g_rev.hold != LOADER_NONE) {
        g_rev.looseFull = g_rev.hold == LOADER_FULL;
        g_rev.hold = LOADER_NONE;
        g_rev.caught = g_rev.stuck = 0;
        memset(&g_rev.loader, 0, sizeof(g_rev.loader));
        if (g_carry.at) g_rev.loader.on = g_rev.loader.from = 1;
        Log("manual reload: speedloader dropped%s", g_rev.looseFull ? " with its rounds" : "");
    }
}

// Once per controller frame: a quick turn of the barrel, up or to a side, closes the open gun. Emptying it turns the barrel up too:
// that is slower, asked for more while there are fired cases in it, and nothing counts just after, nor with the loader at the
// cylinder. gun: the controller (tracking space).
static void RevFrame(const vr_pose_t *gun, int clip, int reserve)
{
    float dt = Seconds(&g_rev.poseAt), v[3], up, speed, want;
    DWORD now = GetTickCount();
    int i;
    if (clip > g_rev.held) g_rev.held = REV_CASES;   // the game filled the gun itself (a checkpoint, a script)
    if (!g_active) { if (g_rev.open || g_rev.hold) RevPutAway(); return; }
    if (dt > 0 && dt < 0.1f) {
        for (i = 0; i < 3; i++) v[i] = (gun->axis[0][i] - g_rev.fwd[i]) / dt * 57.29578f;
        speed = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        up = v[0] * gun->axis[2][0] + v[1] * gun->axis[2][1] + v[2] * gun->axis[2][2];
        if (up < -0.3f * speed) speed = 0;
        g_rev.rate += (speed - g_rev.rate) * (1.0f - expf(-dt / 0.02f));
    } else g_rev.rate = 0;
    memcpy(g_rev.fwd, gun->axis[0], sizeof(g_rev.fwd));
    if (g_rev.rate > g_rev.top) g_rev.top = g_rev.rate;
    if (!g_rev.open) { g_rev.top = 0; return; }
    want = rcfg.flick * (g_rev.held > clip ? 1.5f : 1.0f);
    if (rcfg.flick > 0 && g_rev.rate > want && now - g_rev.openAt > 300 && now - g_rev.ejectAt > 600 && now - g_rev.loadAt > 300
        && !g_rev.caught && !g_rev.stuck) RevClose("flick");
}

static const tintpart_t *RevTint(int clip, int reserve)   // what is to be done next
{
    if (!g_rev.open) return clip <= 0 && reserve > 0 ? g_revCylinder : NULL;
    if (g_rev.loaded) return g_rev.stuck ? NULL : g_revBarrel;
    if (clip > 0 || reserve <= 0) return NULL;
    return g_rev.held ? g_revCases : g_revCylinder;
}

static float RevTintShare(void) { return g_rev.looking ? 0.4f : 1.0f; }   // the numbers are on it: still to be read

static void Place(animMat_t *b, const float r[3][3], const float from[3], const float at[3])   // at, in the frame r at from
{
    float d[3];
    int i;
    Out(r, at, d);
    for (i = 0; i < 3; i++) b->t[i] = from[i] + d[i];
    AxesToQuat(r, b);
}

static void Hide(animMat_t *b) { b->t[2] = -5000.0f; }

static void RevPose(BYTE *dobj, reload_in_t *in)
{
    static const float pivotAt[3] = { 2.286f, 0, 0.439f }, jointAt[3] = { -1.16f, 0.118f, -0.409f }, chamberAt[3] = { -1.349f, -0.119f, 1.272f };
    static const float seatAt[3] = { -1.25f, 0, 0 }, loaderMid[3] = { 0.62f, 0, 0 }, caseMid[3] = { 0.53f, 0, 0 }, roundsAt[3] = { 0.918f, 0, 0 };
    static const float one[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, zero[3];
    BYTE *skel = MEM(BYTE *, dobj + DOBJ_OFS_skel);
    animMat_t *mats, *gun, *pivot, *joint, *chamber, *loader, *rounds, *bullet[REV_CASES];
    float g[3][3], r[3][3], left[3], w[3], cm = in->worldScale / 100.0f, dt = Seconds(&g_rev.last), s;
    int i, j, clip, reserve;
    char name[16];
    DWORD now = GetTickCount();
    if (!skel || !Rounds(&clip, &reserve)) return;
    mats = (animMat_t *)(skel + SKEL_OFS_mats);
    gun = FindBone(dobj, mats, "j_gun"); pivot = FindBone(dobj, mats, "gun_pivot"); joint = FindBone(dobj, mats, "joint3");
    chamber = FindBone(dobj, mats, "j_chamber"); loader = FindBone(dobj, mats, "j_quickloader"); rounds = FindBone(dobj, mats, "j_quickloader_bullets");
    if (!gun || !pivot || !joint || !chamber || !loader || !rounds) return;   // another weapon's model for a moment
    for (i = 0; i < REV_CASES; i++) {
        _snprintf(name, sizeof(name), "j_bullet%d", i + 1);
        if (!(bullet[i] = FindBone(dobj, mats, name))) return;
    }
    if (dt > 0.1f) dt = 0.1f;

    // the hinge
    g_rev.k += (g_rev.open ? dt : -dt) / 0.13f;
    g_rev.k = g_rev.k < 0 ? 0 : g_rev.k > 1 ? 1 : g_rev.k;
    s = g_rev.k * g_rev.k * (3 - 2 * g_rev.k);
    QuatToAxes(gun, g);
    memcpy(r, g, sizeof(r));
    memcpy(left, g[1], sizeof(left));
    Turn(r, left, REV_SWING * s * 0.0174533f);
    Place(pivot, (const float (*)[3])g, gun->t, pivotAt);
    AxesToQuat((const float (*)[3])r, pivot);
    Place(joint, (const float (*)[3])r, pivot->t, jointAt);
    Place(chamber, (const float (*)[3])r, joint->t, chamberAt);
    Out(in->ax, r[0], w);   // the way the rounds point (world)

    // tipped: all of them out
    if (g_rev.open && g_rev.k >= 1 && g_rev.held > 0 && !g_rev.stuck && w[2] > 0.1f) {
        if (!g_rev.tipAt) g_rev.tipAt = now;
        else if (now - g_rev.tipAt > 60) {
            BYTE *ps = VR_PlayerClient();
            for (i = 0; i < g_rev.held; i++) {
                loose_t *l = &g_rev.cases[i];
                float c[3], d[3];
                memset(l, 0, sizeof(*l));
                for (j = 0; j < 3; j++) c[j] = g_bulletAt[i][j] + caseMid[j];
                Out((const float (*)[3])r, c, d);
                for (j = 0; j < 3; j++) d[j] += chamber->t[j];
                Out(in->ax, d, c);
                for (j = 0; j < 3; j++) l->pos[j] = in->org[j] + c[j];
                for (j = 0; j < 3; j++) Out(in->ax, r[j], l->rot[j]);
                for (j = 0; j < 3; j++) l->vel[j] = (-w[j] * (0.5f + 0.07f * i) + (l->rot[1][j] * g_bulletAt[i][1] + l->rot[2][j] * g_bulletAt[i][2]) * 0.3f) * in->worldScale;
                l->on = 1;
                l->thin = 1;
                l->half = 0.25f;
                l->since = l->last = now;
            }
            *Reserve(ps, g_index) += clip;
            *Clip(ps, g_index) = 0;
            Log("manual reload: %d cases out, %d not fired back to the belt, %d in reserve", g_rev.held, clip, reserve + clip);
            reserve += clip;
            clip = 0;
            g_rev.held = g_rev.loaded = 0;
            g_rev.ejectAt = now;
            g_rev.tipAt = 0;
            g_snd.want |= MAGS_DRAW;
            XR_Haptic(DomHand(), 0.5f, 50);
        }
    } else g_rev.tipAt = 0;

    for (i = 0; i <= REV_CASES; i++) {   // heard as they touch the ground, once: two of the cases, and the loader
        loose_t *l = i < REV_CASES ? &g_rev.cases[i] : &g_rev.loader;
        if (!l->on || l->down != 1) continue;
        l->down = 2;
        if (i < 2) g_snd.want |= MAGS_CASES;
        else if (i == REV_CASES) g_snd.want |= MAGS_GROUND;
    }

    // the speedloader in the free hand
    if (g_rev.hold != LOADER_NONE && in->offValid) {
        float h[3][3], hl[3][3], unused[3], l[3][3], pos[3], seat[3], d[3], mid[3], at[3], along, side = 0, out = 0, handed[3][3];
        int led = 0;
        // the hand as its controller has it (arms.c, FreeHand), the loader in it
        for (i = 0; i < 3; i++) { h[0][i] = Dot3(in->offAxis[0], in->ax[i]); h[1][i] = Dot3(in->offAxis[2], in->ax[i]); }
        h[2][0] = h[0][1] * h[1][2] - h[0][2] * h[1][1]; h[2][1] = h[0][2] * h[1][0] - h[0][0] * h[1][2]; h[2][2] = h[0][0] * h[1][1] - h[0][1] * h[1][0];
        HandOn(g_spec->magHand, one, zero, hl, unused);
        for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) l[j][i] = h[0][i] * hl[0][j] + h[1][i] * hl[1][j] + h[2][i] * hl[2][j];
        for (i = 0; i < 3; i++)
            w[i] = in->offPos[i] - in->org[i] + (in->offAxis[0][i] * in->offHand[0] + in->offAxis[1][i] * in->offHand[1] + in->offAxis[2][i] * in->offHand[2]) * cm;
        Out((const float (*)[3])l, g_spec->magHand[0], d);
        for (i = 0; i < 3; i++) pos[i] = Dot3(w, in->ax[i]) - d[i];
        Out((const float (*)[3])r, seatAt, d);
        for (i = 0; i < 3; i++) seat[i] = chamber->t[i] + d[i];

        if (rcfg.simulate) {   // metres: the seat from the gun hand, the loader from the free controller
            Out(in->ax, seat, w);
            for (i = 0; i < 3; i++) d[i] = w[i] + in->org[i] - in->gunPos[i];
            for (i = 0; i < 3; i++) g_simWell[i] = Dot3(d, in->gunAxis[i]) / in->worldScale;
            Out(in->ax, pos, w);
            for (i = 0; i < 3; i++) d[i] = w[i] + in->org[i] - in->offReal[i];
            for (i = 0; i < 3; i++) g_simMag[i] = Dot3(d, in->offAxis[i]) / in->worldScale;
            Out(in->ax, r[0], w);
            for (i = 0; i < 3; i++) g_simAxis[i] = Dot3(w, in->gunAxis[i]);
            g_simWellOk = 1;
        }

        for (i = 0; i < 3; i++) d[i] = pos[i] - seat[i];
        along = Dot3(d, r[0]);
        for (i = 0; i < 3; i++) { float v = d[i] - r[0][i] * along; side += v * v; }
        side = sqrtf(side);
        if (g_rev.hold == LOADER_FULL) {
            int there = g_rev.open && g_rev.k >= 1 && Dot3(l[0], r[0]) > 0.45f && along < 1.0f;
            if (there && !g_rev.caught && side < rcfg.insertCm * cm && along > -REV_TIP - 0.7f) {
                if (!g_rev.held) {
                    g_rev.caught = 1;
                    g_snd.want |= MAGS_TOUCH;
                    g_rev.from = along < -0.6f ? along : -0.6f;
                    for (i = 0; i < 3; i++) g_rev.off[i] = g_rev.drawn[i] - (seat[i] + r[0][i] * g_rev.from);
                    XR_Haptic(g_off, 0.3f, 20);
                }
            } else if (g_rev.caught && (!there || side > 1.8f * rcfg.insertCm * cm || along < g_rev.from - 0.8f)) {
                g_rev.caught = 0;
                for (i = 0; i < 3; i++) g_rev.off[i] = g_rev.drawn[i] - pos[i];
            }
            if (g_rev.caught) {
                // two controllers meet before two hands would: the hand has PushTravel cm to push, at most, for the whole way
                float gain = -g_rev.from / (rcfg.pushCm * cm);
                if (gain < 1) gain = 1;
                out = g_rev.from + (along - g_rev.from) * gain;
                led = 1;
                if (out > -0.08f) {
                    BYTE *ps = VR_PlayerClient();
                    int n = reserve < REV_CASES ? reserve : REV_CASES;
                    *Clip(ps, g_index) = n;
                    *Reserve(ps, g_index) -= n;
                    clip = n; reserve -= n;
                    g_rev.held = n;
                    g_rev.loaded = g_rev.stuck = 1;
                    g_rev.caught = 0;
                    g_rev.hold = LOADER_EMPTY;
                    g_rev.from = along;
                    g_rev.loadAt = now;
                    for (i = 0; i < REV_CASES; i++) g_rev.cases[i].on = 0;
                    g_snd.want |= MAGS_IN;
                    XR_Haptic(g_off, 0.9f, 45);
                    XR_Haptic(DomHand(), 0.7f, 45);
                    for (i = 0; i < 3; i++) d[i] = in->offReal[i] - in->gunPos[i];
                    Log("manual reload: webley loaded, %d in the gun, %d in reserve (the controllers %.0f cm apart)", clip, reserve, sqrtf(Dot3(d, d)) / cm);
                }
            }
        } else if (g_rev.stuck) {
            if (along > g_rev.from) g_rev.from = along;   // pushed a little more
            out = along - g_rev.from;
            led = 1;
            if (!g_rev.open || out < -REV_TIP || side > 8.0f * cm) {
                g_rev.stuck = led = 0;
                for (i = 0; i < 3; i++) g_rev.off[i] = g_rev.drawn[i] - pos[i];
            }
        }
        if (led) for (i = 0; i < 3; i++) pos[i] = seat[i] + r[0][i] * (out > 0 ? 0 : out);
        g_rev.turn += ((led ? 1.0f : 0.0f) - g_rev.turn) * (1.0f - expf(-dt / 0.05f));
        for (i = 0; i < 3; i++) {
            g_rev.off[i] *= expf(-dt / 0.05f);
            g_rev.drawn[i] = pos[i];
            pos[i] += g_rev.off[i];
        }
        for (i = 0; i < 3; i++) g_rev.drawn[i] = pos[i];
        Mix((const float (*)[3])l, (const float (*)[3])r, g_rev.turn, handed);
        Place(loader, (const float (*)[3])handed, pos, zero);
        if (g_rev.hold == LOADER_FULL) Place(rounds, (const float (*)[3])handed, pos, roundsAt); else Hide(rounds);
        Out((const float (*)[3])handed, loaderMid, mid);
        for (i = 0; i < 3; i++) at[i] = pos[i] + mid[i];
        Carry(in, at, (const float (*)[3])handed);
        in->hand.fingers = HAND_LOADER;
        in->hand.placed = 1;
        HandOn(g_spec->magHand, (const float (*)[3])handed, pos, in->hand.r, in->hand.t);
    } else {
        if (g_rev.loader.on && g_rev.loader.from) {
            loose_t *l = &g_rev.loader;
            memcpy(l->pos, g_carry.pos, sizeof(l->pos));
            memcpy(l->rot, g_carry.rot, sizeof(l->rot));
            memcpy(l->vel, g_carry.vel, sizeof(l->vel));
            l->since = l->last = now;
            l->from = 0;
            l->half = 0.6f;
        }
        if (g_rev.loader.on && Loose(in, &g_rev.loader, loaderMid, loader)) {
            float h[3][3];
            QuatToAxes(loader, h);
            if (g_rev.looseFull) Place(rounds, (const float (*)[3])h, loader->t, roundsAt); else Hide(rounds);
        } else { Hide(loader); Hide(rounds); }
    }

    for (i = 0; i < REV_CASES; i++) {
        if (i < g_rev.held) Place(bullet[i], (const float (*)[3])r, chamber->t, g_bulletAt[i]);
        else if (!g_rev.cases[i].on || !Loose(in, &g_rev.cases[i], caseMid, bullet[i])) Hide(bullet[i]);
    }

    // looked at: the rounds, on the cylinder's rear face
    if (g_rev.open && g_rev.k >= 1 && !g_rev.caught && !g_rev.stuck) {
        float face[3], e[3], len;
        Out(in->ax, chamber->t, face);
        Out(in->ax, r[0], w);
        for (i = 0; i < 3; i++) { face[i] += in->org[i]; e[i] = in->eye[i] - face[i]; }
        len = sqrtf(Dot3(e, e));
        if (len > 1.0f) {
            for (i = 0; i < 3; i++) e[i] /= len;
            g_rev.looking = -Dot3(e, w) > (g_rev.looking ? 0.35f : 0.45f) && -Dot3(e, in->headFwd) > (g_rev.looking ? 0.74f : 0.80f);
            if (g_rev.looking) {
                in->showRounds = 1;
                in->roundsSize = 0.6f;
                in->inGun = clip;
                in->onBelt = reserve;
                for (i = 0; i < 3; i++) in->roundsAt[i] = face[i] + e[i] * 0.8f * cm - w[i] * 0.4f * cm;
            }
        }
    } else g_rev.looking = 0;
}
