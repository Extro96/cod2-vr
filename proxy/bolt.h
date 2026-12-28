// The bolt action rifles by hand, a part of reload.c (their weapons have spec_t.bolt, and spec_t.enbloc for what they share with
// the Garand: a clip laid on the open gun from above, then pushed down with the thumb).
//
//   free grip at the bolt's handle   takes it: up, back to its stop, forward, down. It has no spring: let go anywhere, it stays there.
//                                    At its stop the case is thrown out, or a round that was not fired: that one goes back to the belt
//   looking into the open gun        shows its rounds, and how many there are
//   free grip at the waist           (open, room in the gun) takes a clip. Laid on the open gun, pushed down with the thumb. The
//                                    clip stays there, empty; the bolt throws it off. Forward earlier: the rounds pushed in so far
//   shut and turned down             a round is in the chamber: ready
//
// Either hand does all this. The game has a bit a weapon for "fired, the bolt not worked yet" (playerState weaponrechamber, in its
// saves too), and works the bolt by itself then: PM_Weapon's call for it is skipped (hk_Rechamber), the bit goes with the hand.
// While it is set, or the bolt is not shut, the trigger does nothing.

#define BLT_TURN  78.5f     // degrees, the handle from down to up
#define BLT_BACK  0.95f     // of its way: at its stop
#define BLT_CATCH 0.12f     // inches before their place: the rounds are in

static struct {
    int   up;               // the handle is up: the bolt can come back
    int   back;             // it was at its stop since it was last shut
    int   reach, guard;     // as g_gar's
    float palm0[3], knob0[3];   // the hand and the handle as it took it (the gun's axes)
    float x0;               // the hand's place along the gun for the bolt forward
    int   heard;            // what this movement was already heard to do (BLT_*)
    int   sounds;
    int   strip;            // the empty clip still on the gun
    float shut[3];          // the handle of the shut bolt (model space), for the simulation
    loose_t clip, round;    // thrown out: the empty clip, a round that was not fired
} g_blt;

static const float g_bltKnob[3] = { 2.14f, -1.67f, -1.39f };   // the handle's ball from j_bolt
static const float g_bltStrip[3] = { -1.025f, -0.014f, 0.024f };   // j_stripper from j_clip
// The gun hand on the handle, from its ball: down, then up (viewmodel_kar98_rechamber, that right hand mirrored)
static const float g_bltDom[2][3][3] = { { { -2.56f, 2.31f, 0.47f }, { 0.93f, -0.29f, -0.22f }, { 0.0f, -0.62f, 0.79f } },
                                         { { -3.24f, 1.89f, -1.25f }, { 0.91f, -0.23f, 0.35f }, { -0.34f, -0.89f, 0.31f } } };

int Reload_BoltSounds(void) { int p = g_blt.sounds; g_blt.sounds = 0; return p; }

static boltgun_t *BoltOf(void) { return &g_bolts[g_index]; }
static int BoltShut(void) { const boltgun_t *b = BoltOf(); return b->turn <= 0 && b->pull <= 0; }
static void BoltReset(void) { memset(&g_blt, 0, sizeof(g_blt)); g_blt.up = g_index > 0 && g_index < MAX_WEAPONS && g_bolts[g_index].turn > 0.9f; }

static void BoltBit(int on)
{
    BYTE *ps = VR_PlayerClient();
    int *m = ps ? (int *)(ps + PS_OFS_weaponrechamber) + (g_index >> 5) : NULL;
    if (m) *m = on ? *m | 1 << (g_index & 31) : *m & ~(1 << (g_index & 31));
}

static void BoltFrame(int clip)
{
    BYTE *ps = VR_PlayerClient();
    boltgun_t *b = BoltOf();
    int fired = MEM(int, ps + PS_OFS_weaponrechamber + (g_index >> 5) * 4) >> (g_index & 31) & 1;
    if (!b->known) {   // (a save from before the bolt was worked)
        b->known = 1;
        b->turn = b->pull = 0;
        b->chamber = fired ? CH_CASE : clip > 0 ? CH_LIVE : CH_EMPTY;
    }
    if (BoltShut()) {
        if (b->chamber == CH_EMPTY && clip <= 0 && fired) BoltBit(0);   // the trigger on an empty gun
        else if (b->chamber != CH_CASE && fired) {
            b->chamber = CH_CASE;
            Controls_Command("-attack\n");   // a trigger still held is not another shot
            Log("manual reload: fired, %d left, the bolt next", clip);
        } else if (b->chamber == CH_LIVE && clip <= 0) b->chamber = CH_EMPTY;
        else if (b->chamber == CH_EMPTY && clip > 0) b->chamber = CH_LIVE;   // filled by the game
    }
    if (g_w[g_index].mag != MAG_HELD) g_gar.turn = 0;
}

static int BoltRoom(int reserve)   // a clip can go in
{
    BYTE *ps = VR_PlayerClient();
    return ps && BoltOf()->pull >= 0.9f && reserve > 0 && g_w[g_index].mag == MAG_IN && !g_blt.strip && *Clip(ps, g_index) < MEM(int, Def(g_index) + WEAPDEF_OFS_clipSize);
}

static int BoltWants(int reserve)
{
    if (g_slideHeld || g_w[g_index].mag == MAG_HELD) return 1;
    if (OnGun()) return 0;
    return g_blt.reach || ((g_w[g_index].mag == MAG_PUSH || BoltRoom(reserve)) && !g_blt.guard);
}

// The trigger with the bolt open, or on a fired case: nothing.
static int BoltHolds(void) { return !BoltShut() || BoltOf()->chamber == CH_CASE; }

static void BoltLaid(void) { g_blt.sounds |= BLT_LAID; g_blt.heard &= ~BLT_SLIDE; }
static void BoltSlides(void) { if (g_push.shown > -0.85f * g_spec->well && !(g_blt.heard & BLT_SLIDE)) { g_blt.heard |= BLT_SLIDE; g_blt.sounds |= BLT_SLIDE; } }
static void BoltIn(void) { g_blt.strip = 1; g_blt.sounds |= BLT_IN; }

// The seated rounds, from the gun. Its model has a floor where the magazine starts: the top one just over it, now on one side,
// now on the other as they are fired.
static void BoltRounds(int inMag, float at[3])
{
    at[0] = -2.26f;
    at[1] = inMag & 1 ? 0.01f : -0.13f;
    at[2] = 0.30f;
}

// The bone of the seated rounds, with the gun's axes until BoltDone gives it its own.
static int BoltSeat(BYTE *dobj, animMat_t *mats, animMat_t *clipB)
{
    const animMat_t *gun = FindBone(dobj, mats, "j_gun");
    BYTE *ps = VR_PlayerClient();
    float g[3][3], at[3];
    if (!gun || !FindBone(dobj, mats, "j_stripper") || !FindBone(dobj, mats, "j_round")) return 0;
    QuatToAxes(gun, g);
    BoltRounds(*Clip(ps, g_index) - (BoltOf()->chamber == CH_LIVE), at);
    if (g_w[g_index].mag != MAG_IN) at[1] = -0.06f;
    Place(clipB, (const float (*)[3])g, gun->t, at);
    return 1;
}

static void BoltKnob(float turn, float pull, float o[3])   // from the gun
{
    float a = turn * BLT_TURN * 0.0174533f, c = cosf(a), s = sinf(a);
    o[0] = g_spec->boltAt[0] + g_bltKnob[0] - pull * g_spec->slideTravel;
    o[1] = g_spec->boltAt[1] + g_bltKnob[1] * c + g_bltKnob[2] * s;
    o[2] = g_spec->boltAt[2] - g_bltKnob[1] * s + g_bltKnob[2] * c;
}

static void BoltThrow(loose_t *l, const reload_in_t *in, const float g[3][3], const float *gunT, const float at[3], float up, float right, float back)
{
    float p[3], w[3];
    int i, j;
    memset(l, 0, sizeof(*l));
    l->on = 1;
    Out(g, at, p);
    for (i = 0; i < 3; i++) p[i] += gunT[i];
    Out(in->ax, p, w);
    for (i = 0; i < 3; i++) l->pos[i] = in->org[i] + w[i];
    for (j = 0; j < 3; j++) Out(in->ax, g[j], l->rot[j]);
    for (i = 0; i < 3; i++) l->vel[i] = (l->rot[2][i] * up - l->rot[1][i] * right - l->rot[0][i] * back) * in->worldScale;
    l->thin = 1;
    l->half = 0.25f;
    l->since = l->last = GetTickCount();
}

// At its stop: what is in the chamber comes out.
static void BoltEject(const reload_in_t *in, const float g[3][3], const float *gunT, int *clip, int *reserve)
{
    static const float port[3] = { -3.2f, -0.3f, 1.5f };
    boltgun_t *b = BoltOf();
    BYTE *ps = VR_PlayerClient();
    if (b->chamber == CH_LIVE && *clip > 0) {
        --*Clip(ps, g_index); ++*Reserve(ps, g_index);
        --*clip; ++*reserve;
        BoltThrow(&g_blt.round, in, g, gunT, port, 2.0f, 1.2f, 0.5f);
        g_blt.sounds |= BLT_CASE;
        Log("manual reload: bolt open, a round that was not fired out, %d in the gun, %d in reserve", *clip, *reserve);
    } else if (b->chamber == CH_CASE) {
        int n = MEM(int, ps + PS_OFS_eventSequence);   // the game's own case, as at the end of its rechamber (0x4dd790)
        MEM(int, ps + PS_OFS_events + (n & 3) * 4) = EV_EJECT_BRASS;
        MEM(int, ps + PS_OFS_eventParms + (n & 3) * 4) = 0;
        MEM(int, ps + PS_OFS_eventSequence) = n + 1;
        g_blt.sounds |= BLT_CASE;
        Log("manual reload: bolt open, the case out, %d in the gun, %d in reserve", *clip, *reserve);
    } else Log("manual reload: bolt open, %d in the gun, %d in reserve", *clip, *reserve);
    b->chamber = CH_EMPTY;
}

// The bolt goes forward: the clip leaves, whatever it still has goes back to the belt.
static void BoltClears(const reload_in_t *in, const float g[3][3], const float *gunT, int *clip, int *reserve)
{
    float at[3];
    BoltRounds(0, at);
    at[0] += g_bltStrip[0]; at[1] = -0.06f; at[2] += g_spec->well;
    if (g_w[g_index].mag == MAG_PUSH) {
        BYTE *ps = VR_PlayerClient();
        int size = MEM(int, Def(g_index) + WEAPDEF_OFS_clipSize), n = (int)(5 * (g_push.shown + g_spec->well) / g_spec->well + 0.1f);
        if (n > size - *clip) n = size - *clip;
        if (n > *reserve) n = *reserve;
        if (n > 0) { *Clip(ps, g_index) += n; *Reserve(ps, g_index) -= n; *clip += n; *reserve -= n; }
        g_w[g_index].mag = MAG_IN;
        g_blt.strip = 1;
        Log("manual reload: the clip left early, %d rounds in, %d in the gun, %d in reserve", n > 0 ? n : 0, *clip, *reserve);
    }
    if (!g_blt.strip) return;
    g_blt.strip = 0;
    BoltThrow(&g_blt.clip, in, g, gunT, at, 2.2f, 1.0f, 0.2f);
    g_blt.sounds |= BLT_STRIP;
}

// The bolt: taken, turned, drawn, let go. palm: the free hand's (model space), NULL = no hand.
static void BoltWork(BYTE *dobj, animMat_t *mats, reload_in_t *in, const float *palm, int *clip, int *reserve)
{
    static const float wellAt[3] = { -2.0f, -0.1f, 1.2f }, showAt[3] = { 3.5f, -0.1f, 2.6f };
    const animMat_t *gun = FindBone(dobj, mats, "j_gun"), *wr = FindBone(dobj, mats, "j_wrist_le");
    animMat_t *bolt = FindBone(dobj, mats, "j_bolt");
    boltgun_t *b = BoltOf();
    float g[3][3], k[3], p[3], q[3], r[3][3], d[3], cm = in->worldScale / 100.0f, a = 1e9f, away = 1e9f, was = b->pull, turned = b->turn;
    int i;
    QuatToAxes(gun, g);
    BoltKnob(0, 0, k);
    Out((const float (*)[3])g, k, g_blt.shut);
    for (i = 0; i < 3; i++) g_blt.shut[i] += gun->t[i];
    BoltKnob(b->turn, b->pull, k);

    if (palm) {
        for (i = 0; i < 3; i++) d[i] = palm[i] - gun->t[i];
        for (i = 0; i < 3; i++) p[i] = Dot3(d, g[i]);   // the hand, from the gun
        for (i = 0; i < 3; i++) d[i] = p[i] - k[i];
        a = sqrtf(Dot3(d, d));
        if (g_byDom) {
            for (i = 0; i < 3; i++) d[i] = in->offReal[i] - in->gunPos[i];
            away = sqrtf(Dot3(d, d));
        } else if (wr) {
            QuatToAxes(wr, r);
            Out((const float (*)[3])r, g_palm, q);
            for (i = 0; i < 3; i++) q[i] += wr->t[i];
            away = FromLine(palm, q, g[0], -3.0f, 10.0f);
        }
        if (!g_gripWas) {
            // the handle is right above the grip: a little more for whichever is next
            float next = !g_byDom ? 0 : BoltHolds() ? 3.0f * cm : -1.5f * cm;
            g_blt.reach = g_w[g_index].mag != MAG_HELD && a < rcfg.slideCm * cm && a < away + next;
            g_blt.guard = away < 12.0f * cm && !g_blt.reach;
        }
        if (g_gripWas && g_slidePress) {
            if (g_blt.reach && !OnGun()) {
                g_slideHeld = 1;
                memcpy(g_blt.palm0, p, sizeof(p));
                memcpy(g_blt.knob0, k, sizeof(k));
                g_blt.x0 = p[0] + b->pull * g_spec->slideTravel;
                XR_Haptic(g_off, 0.5f, 30);
            }
            if (g_slideHeld || g_blt.guard)
                Log("manual reload: grip, the palm %.0f cm from the bolt, %.0f from the %s: %s", a / cm, away / cm, g_byDom ? "grip" : "handguard",
                    g_slideHeld ? "bolt" : g_byDom ? "grip" : "handguard");
        }
    } else g_blt.reach = 0;

    if (g_slideHeld && palm) {
        if (g_blt.up) {
            b->pull = (g_blt.x0 - p[0]) / g_spec->slideTravel;
            if (b->pull < 0) { b->pull = 0; g_blt.x0 = p[0]; }
            if (b->pull > 1) b->pull = 1;
            if (b->pull > 0.04f) b->turn = 1;
            else if (was > 0.04f) {   // forward again: its turn starts from where the hand is now
                b->pull = 0;
                BoltKnob(1, 0, g_blt.knob0);
                memcpy(g_blt.palm0, p, sizeof(p));
            }
        }
        if (!g_blt.up || b->pull <= 0.04f) {
            float y = g_blt.knob0[1] + p[1] - g_blt.palm0[1] - g_spec->boltAt[1], z = g_blt.knob0[2] + p[2] - g_blt.palm0[2] - g_spec->boltAt[2], t;
            if (y * y + z * z > 0.25f) {
                t = (atan2f(g_bltKnob[2], g_bltKnob[1]) - atan2f(z, y)) * 57.29578f;
                if (t < -180) t += 360;
                if (t > 180) t -= 360;
                t /= BLT_TURN;
                b->turn = t < 0.06f ? 0 : t > 1 ? 1 : t;
            }
            if (!g_blt.up && b->turn > 0.92f) { g_blt.up = 1; g_blt.x0 = p[0]; XR_Haptic(g_off, 0.35f, 15); }
            else if (g_blt.up && b->turn < 0.8f) g_blt.up = 0;
            if (!g_blt.up) b->pull = 0;
        }
    }

    // what this movement does, and is heard to do
    if (b->turn <= 0 && turned <= 0) g_blt.heard &= ~BLT_LIFT;
    if (b->turn > 0.35f && turned <= 0.35f && !(g_blt.heard & BLT_LIFT)) { g_blt.heard |= BLT_LIFT; g_blt.sounds |= BLT_LIFT; BoltBit(1); }
    if (b->pull > 0.15f && was <= 0.15f && !(g_blt.heard & BLT_PULL)) { g_blt.heard |= BLT_PULL; g_blt.sounds |= BLT_PULL; }
    if (b->pull >= BLT_BACK && !g_blt.back) {
        g_blt.back = 1;
        g_blt.heard &= ~BLT_PUSH;
        g_blt.sounds |= BLT_STOP;
        XR_Haptic(g_off, 0.7f, 35);
        XR_Haptic(DomHand(), 0.4f, 25);
        BoltEject(in, (const float (*)[3])g, gun->t, clip, reserve);
    }
    if (g_blt.back && b->pull < 0.85f && was >= 0.85f) {
        BoltClears(in, (const float (*)[3])g, gun->t, clip, reserve);
        if (!(g_blt.heard & BLT_PUSH)) { g_blt.heard |= BLT_PUSH; g_blt.sounds |= BLT_PUSH; }
    }
    if (b->pull <= 0 && was > 0) {
        if (g_blt.back) { g_blt.sounds |= BLT_FRONT; XR_Haptic(g_off, 0.5f, 25); }
        g_blt.back = 0;
        g_blt.heard &= ~BLT_PULL;
    }
    if (b->turn <= 0 && b->pull <= 0 && turned > 0) {
        if (b->chamber == CH_EMPTY && *clip > 0) b->chamber = CH_LIVE;
        BoltBit(b->chamber == CH_CASE);
        g_blt.sounds |= BLT_LOCK;
        XR_Haptic(g_off, 0.8f, 35);
        XR_Haptic(DomHand(), 0.5f, 25);
        Log("manual reload: bolt shut, %s, %d in the gun, %d in reserve", b->chamber == CH_LIVE ? "ready" : b->chamber == CH_CASE ? "on the fired case" : "empty", *clip, *reserve);
    }

    if (!BoltShut()) {
        float t = b->turn * BLT_TURN * 0.0174533f, br[3][3], at[3];
        for (i = 0; i < 3; i++) {
            br[0][i] = g[0][i];
            br[1][i] = g[1][i] * cosf(t) - g[2][i] * sinf(t);
            br[2][i] = g[1][i] * sinf(t) + g[2][i] * cosf(t);
        }
        memcpy(at, g_spec->boltAt, sizeof(at));
        at[0] -= b->pull * g_spec->slideTravel;
        Out((const float (*)[3])g, at, d);
        for (i = 0; i < 3; i++) bolt->t[i] = gun->t[i] + d[i];
        AxesToQuat((const float (*)[3])br, bolt);
    }

    BoltKnob(b->turn, b->pull, k);
    if (g_slideHeld) {
        float t[3], h[3][3];
        int j;
        Out((const float (*)[3])g, k, t);
        for (i = 0; i < 3; i++) t[i] += gun->t[i];
        for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) h[j][i] = g_byDom ? g_bltDom[0][j][i] + (g_bltDom[1][j][i] - g_bltDom[0][j][i]) * b->turn : g_spec->slideHand[j][i];
        in->hand.fingers = g_byDom ? HAND_KNOB_DOM : HAND_BOLT;
        in->hand.placed = 1;
        HandOn((const float (*)[3])h, (const float (*)[3])g, t, in->hand.r, in->hand.t);
    }

    if (b->pull >= 0.9f) {   // looked into, from above
        float w[3], see[3], up[3], l;
        Out((const float (*)[3])g, wellAt, q);
        for (i = 0; i < 3; i++) q[i] += gun->t[i];
        Out(in->ax, q, w);
        for (i = 0; i < 3; i++) see[i] = w[i] + in->org[i] - in->eye[i];
        Out(in->ax, g[2], up);
        l = sqrtf(Dot3(see, see));
        if (l < 80.0f * cm && Dot3(see, in->headFwd) > 0.82f * l && -Dot3(see, up) > 0.35f * l) {
            in->showRounds = 1;
            in->inGun = *clip;
            in->onBelt = *reserve;
            Out((const float (*)[3])g, showAt, q);   // before the opening, which stays free
            for (i = 0; i < 3; i++) q[i] += gun->t[i];
            Out(in->ax, q, in->roundsAt);
            for (i = 0; i < 3; i++) in->roundsAt[i] += in->org[i];
        }
    }
}

// Last: the rounds in the gun, the empty clip, a loose round. clipB: where the clip or the seated rounds are, with the gun's axes.
static void BoltDone(const reload_in_t *in, BYTE *dobj, animMat_t *mats, animMat_t *clipB, int clip)
{
    static const float mid[3] = { 0, 0, 0 }, roundMid[3] = { 0.38f, 0, 0 };
    const animMat_t *gun = FindBone(dobj, mats, "j_gun");
    animMat_t *strip = FindBone(dobj, mats, "j_stripper"), *round = FindBone(dobj, mats, "j_round");
    int mag = g_w[g_index].mag, inMag = clip - (BoltOf()->chamber == CH_LIVE), elsewhere = mag != MAG_IN || g_fall.on, i;
    float g[3][3], c[3][3], own[3][3], at[3];
    QuatToAxes(gun, g);
    QuatToAxes(clipB, c);
    // the empty clip
    if (mag == MAG_HELD || (mag == MAG_IN && g_fall.on)) Place(strip, (const float (*)[3])c, clipB->t, g_bltStrip);
    else if (mag == MAG_PUSH || g_blt.strip) {
        BoltRounds(0, at);
        at[1] = -0.06f;
        for (i = 0; i < 3; i++) at[i] += g_bltStrip[i];
        at[2] += g_spec->well;
        Place(strip, (const float (*)[3])g, gun->t, at);
    } else if (!g_blt.clip.on || !Loose(in, &g_blt.clip, mid, strip)) Hide(strip);
    // the top round in the gun, while the clip's are somewhere else; or one thrown out
    if (g_blt.round.on && Loose(in, &g_blt.round, roundMid, round)) ;
    else if (elsewhere && inMag > 0 && BoltOf()->pull > 0) {
        BoltRounds(inMag, at);
        at[0] -= 0.17f; at[2] += 0.78f;
        Place(round, (const float (*)[3])g, gun->t, at);
    } else Hide(round);
    if (!elsewhere && (inMag <= 0 || BoltOf()->pull <= 0)) Hide(clipB);   // (shut, nothing is seen of them)
    // their own axes: y up along the clip, z to the right
    for (i = 0; i < 2; i++) {
        animMat_t *m = i ? strip : clipB;
        int j;
        QuatToAxes(m, c);
        for (j = 0; j < 3; j++) { own[0][j] = c[0][j]; own[1][j] = c[2][j]; own[2][j] = -c[1][j]; }
        AxesToQuat((const float (*)[3])own, m);
    }
}
