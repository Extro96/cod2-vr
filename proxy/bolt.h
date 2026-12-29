// The bolt action rifles by hand, a part of reload.c (their weapons have spec_t.bolt, and spec_t.enbloc for what they share with
// the Garand: a clip laid on the open gun from above, then pushed down with the thumb). What differs from one to the other is in
// g_forms. As in the game: clips of five for the Kar98k, the Mosin-Nagant and the Lee-Enfields (only with room for all five), round by
// round for the Springfield and the scoped Kar98k and Mosin-Nagant.
//
//   free grip at the bolt's handle   takes it: up, back to its stop, forward, down. It has no spring: let go anywhere, it stays there.
//                                    At its stop the case is thrown out, or a round that was not fired: that one goes back to the belt
//   looking into the open gun        shows its rounds, and how many there are
//   free grip at the waist           (open, room in the gun) takes a clip. Laid on the open gun, pushed down with the thumb. The
//                                    clip stays there, empty; the bolt throws it off. Forward earlier: the rounds pushed in so far
//                                    count. Round by round, the hand takes all that are missing: each time it goes down over the
//                                    opening one goes in, then it comes up for the next. After the last one it is free; it can
//                                    open earlier, the rounds left in it are still on the belt
//                                    ([ManualReload] BoltLockZone: turned down to within that share of its own rifle's turn, or let
//                                    go there, it finishes by itself)
//   shut and turned down             a round is in the chamber: ready
//
// Either hand does all this. The game has a bit a weapon for "fired, the bolt not worked yet" (playerState weaponrechamber, in its
// saves too), and works the bolt by itself then: PM_Weapon's call for it is skipped (hk_Rechamber), the bit goes with the hand.
// While it is set, or the bolt is not shut, the trigger does nothing.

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
    int   armed;            // round by round: the hand was up since the last one, there is one between its fingers
    float top;              // how far up it was since it was last shut
    int   snap;             // going down by itself
    int   kept;             // it did, still in the hand: a little lift does not open it again
    LONGLONG last;
    float shut[3];          // the handle of the shut bolt (model space), for the simulation
    loose_t clip, round;    // thrown out: the empty clip, a round that was not fired
    loose_t brass;          // the case, never drawn (the game's own is seen): when it is heard on the ground
} g_blt;
static guncopies_t g_bltDraw;

static const float g_bltStrip[3] = { -1.025f, -0.014f, 0.024f };   // j_stripper from j_clip
// The gun hand on the handle, from its ball: down, then up (viewmodel_kar98_rechamber, that right hand mirrored)
static const float g_bltDom[2][3][3] = { { { -2.56f, 2.31f, 0.47f }, { 0.93f, -0.29f, -0.22f }, { 0.0f, -0.62f, 0.79f } },
                                         { { -3.24f, 1.89f, -1.25f }, { 0.91f, -0.23f, 0.35f }, { -0.34f, -0.89f, 0.31f } } };

int Reload_BoltSounds(void) { int p = g_blt.sounds; g_blt.sounds = 0; return p && g_spec && g_spec->bolt == 2 ? p | BLT_NAGANT : p; }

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
    return ps && BoltOf()->pull >= 0.9f && reserve > 0 && g_w[g_index].mag == MAG_IN && !g_blt.strip && MEM(int, Def(g_index) + WEAPDEF_OFS_clipSize) - *Clip(ps, g_index)
        >= (MEM(int, Def(g_index) + WEAPDEF_OFS_clipSize) > 5 && !Form()->single ? 5 : 1);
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
static void BoltIn(void) { g_blt.strip = Form()->strip != NULL; g_blt.sounds |= BLT_IN; }

// The seated rounds, from the gun. Its model has a floor where the magazine starts: the top one just over it, now on one side,
// now on the other as they are fired. inMag < 0: in the middle.
static void BoltRounds(int inMag, float at[3])
{
    memcpy(at, Form()->seat, 3 * sizeof(float));
    if (inMag >= 0) at[1] += inMag & 1 ? 0.07f : -0.07f;
}

// The bone of the seated rounds, with the gun's axes until BoltDone gives it its own.
static int BoltSeat(BYTE *dobj, animMat_t *mats, animMat_t *clipB)
{
    const animMat_t *gun = FindBone(dobj, mats, "j_gun");
    const form_t *f = Form();
    BYTE *ps = VR_PlayerClient();
    float g[3][3], at[3];
    if (!gun || (f->strip && !FindBone(dobj, mats, f->strip)) || (f->rear && !FindBone(dobj, mats, f->rear))) return 0;
    QuatToAxes(gun, g);
    BoltRounds(g_w[g_index].mag != MAG_IN || f->single ? -1 : *Clip(ps, g_index) - (BoltOf()->chamber == CH_LIVE), at);
    Place(clipB, (const float (*)[3])g, gun->t, at);
    return 1;
}

// Round by round: the hand over the opening. along, side (cm): the round from its place in the gun; pos, r: as the hand has it, out: as drawn.
static void BoltSingle(const float seat[3], const float axis[3], float along, float side, float up, const float seatR[3][3], float pos[3], float r[3][3],
                       int *clip, int *reserve)
{
    BYTE *ps = VR_PlayerClient();
    float dt = Seconds(&g_gar.held);
    int i, size = MEM(int, Def(g_index) + WEAPDEF_OFS_clipSize), near_ = side < 1.2f * rcfg.insertCm && along > -2.6f && along < 1.5f && up > 0.2f;
    if (dt > 0.05f) dt = 0.05f;
    if (near_ && !g_near) XR_Haptic(g_off, 0.3f, 20);
    g_near = near_;
    if (!near_ || along < -1.5f) { g_blt.armed = 1; g_blt.heard &= ~BLT_SLIDE; }
    g_gar.turn += ((near_ ? 1.0f : 0.0f) - g_gar.turn) * (1.0f - expf(-dt / 0.05f));
    for (i = 0; i < 3; i++) pos[i] += (seat[i] + axis[i] * (along > 0 ? 0 : along) - pos[i]) * g_gar.turn;
    Mix((const float (*)[3])r, seatR, g_gar.turn, r);
    if (!near_ || !g_blt.armed) return;
    if (along > -0.9f && !(g_blt.heard & BLT_SLIDE)) { g_blt.heard |= BLT_SLIDE; g_blt.sounds |= BLT_SLIDE; }
    if (along < -0.35f || g_gar.turn < 0.7f) return;
    g_blt.armed = 0;
    ++*Clip(ps, g_index); --*Reserve(ps, g_index);
    ++*clip; --*reserve;
    g_blt.sounds |= BLT_IN;
    XR_Haptic(g_off, 0.7f, 35);
    XR_Haptic(DomHand(), 0.4f, 25);
    Log("manual reload: a round in, %d in the gun, %d in reserve", *clip, *reserve);
    if (*clip < size && *reserve > 0) return;
    g_w[g_index].mag = MAG_IN;
    g_near = 0;
    Log("manual reload: %s, the hand is free", *clip < size ? "no other round" : "full");
}

static void BoltKnob(float turn, float pull, float o[3])   // from the gun
{
    float a = turn * Form()->turn * 0.0174533f, c = cosf(a), s = sinf(a);
    o[0] = g_spec->boltAt[0] + Form()->knob[0] - pull * g_spec->slideTravel;
    o[1] = g_spec->boltAt[1] + Form()->knob[1] * c + Form()->knob[2] * s;
    o[2] = g_spec->boltAt[2] - Form()->knob[1] * s + Form()->knob[2] * c;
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
        BoltThrow(&g_blt.brass, in, g, gunT, port, 2.0f, 1.2f, 0.5f);
        g_blt.sounds |= BLT_CASE;
        Log("manual reload: bolt open, the case out, %d in the gun, %d in reserve", *clip, *reserve);
    } else Log("manual reload: bolt open, %d in the gun, %d in reserve", *clip, *reserve);
    b->chamber = CH_EMPTY;
}

// The bolt goes forward: the clip leaves, whatever it still has goes back to the belt.
static void BoltClears(const reload_in_t *in, const float g[3][3], const float *gunT, int *clip, int *reserve)
{
    float at[3];
    BoltRounds(-1, at);
    at[0] += g_bltStrip[0]; at[2] += g_spec->well;
    if (g_w[g_index].mag == MAG_PUSH) {
        BYTE *ps = VR_PlayerClient();
        int size = MEM(int, Def(g_index) + WEAPDEF_OFS_clipSize), n = (int)(5 * (g_push.shown + g_spec->well) / g_spec->well + 0.1f);
        if (n > size - *clip) n = size - *clip;
        if (n > *reserve) n = *reserve;
        if (n > 0) { *Clip(ps, g_index) += n; *Reserve(ps, g_index) -= n; *clip += n; *reserve -= n; }
        g_w[g_index].mag = MAG_IN;
        g_blt.strip = Form()->strip != NULL;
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
    static const float wellAt[3] = { -2.0f, -0.1f, 1.2f };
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
        if (!g_blt.snap && (!g_blt.up || b->pull <= 0.04f)) {
            float y = g_blt.knob0[1] + p[1] - g_blt.palm0[1] - g_spec->boltAt[1], z = g_blt.knob0[2] + p[2] - g_blt.palm0[2] - g_spec->boltAt[2], t;
            if (y * y + z * z > 0.25f) {
                t = (atan2f(Form()->knob[2], Form()->knob[1]) - atan2f(z, y)) * 57.29578f;
                if (t < -180) t += 360;
                if (t > 180) t -= 360;
                t /= Form()->turn;
                if (g_blt.kept) {   // from where the hand went down to
                    if (t < 0 || t > 0.25f) { g_blt.kept = t < 0; BoltKnob(0, 0, g_blt.knob0); memcpy(g_blt.palm0, p, sizeof(p)); }
                    t = 0;
                }
                b->turn = t < 0.06f ? 0 : t > 1 ? 1 : t;
            }
            if (!g_blt.up && b->turn > 0.92f) { g_blt.up = 1; g_blt.x0 = p[0]; XR_Haptic(g_off, 0.35f, 15); }
            else if (g_blt.up && b->turn < 0.8f) g_blt.up = 0;
            if (!g_blt.up) b->pull = 0;
        }
    }

    // the end of its way down, by itself
    {
        float dt = Seconds(&g_blt.last), zone = rcfg.boltZone;
        if (!g_slideHeld) g_blt.kept = 0;
        if (b->turn > g_blt.top) g_blt.top = b->turn;
        if (!g_blt.snap && zone > 0 && b->pull <= 0 && b->turn > 0 && b->turn <= zone && (!g_slideHeld || g_blt.top > zone + 0.1f)) {
            g_blt.snap = 1;
            g_blt.up = 0;
            Log("manual reload: bolt %.0f%% up %s: it goes down by itself", 100 * b->turn, g_slideHeld ? "in the hand" : "let go");
        }
        if (g_blt.snap) {
            b->turn -= (dt > 0.05f ? 0.05f : dt) / 0.12f;
            if (b->turn <= 0) {
                b->turn = 0;
                g_blt.snap = 0;
                g_blt.kept = g_slideHeld && palm;
                if (g_blt.kept) { BoltKnob(0, 0, g_blt.knob0); memcpy(g_blt.palm0, p, sizeof(p)); }
            }
        }
        if (b->turn <= 0) g_blt.top = 0;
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
        float t = b->turn * Form()->turn * 0.0174533f, br[3][3], at[3];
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
        if (Form()->rear) {
            animMat_t *rear = FindBone(dobj, mats, Form()->rear);
            for (i = 0; i < 3; i++) rear->t[i] -= g[0][i] * b->pull * g_spec->slideTravel;
        }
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
            Out((const float (*)[3])g, Form()->showAt, q);   // before the opening, which stays free
            for (i = 0; i < 3; i++) q[i] += gun->t[i];
            Out(in->ax, q, in->roundsAt);
            for (i = 0; i < 3; i++) in->roundsAt[i] += in->org[i];
        }
    }
}

// One more round to draw, at t with the axes r.
static void BoltCopy(guncopies_t *c, const animMat_t *base, const float r[3][3], const float t[3])
{
    float b[3][3], d[3];
    int i, j;
    if (c->n >= (int)(sizeof(c->m) / sizeof(c->m[0]))) return;
    QuatToAxes(base, b);
    for (i = 0; i < 3; i++) d[i] = t[i] - base->t[i];
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) c->m[c->n][i][j] = Dot3(b[i], r[j]);
        c->m[c->n][i][3] = Dot3(b[i], d);
    }
    c->n++;
}

// A clip's bones have their own axes: y up along it, z to the right.
static void BoltTurned(animMat_t *m)
{
    float c[3][3], own[3][3];
    int j;
    if (!m) return;
    QuatToAxes(m, c);
    for (j = 0; j < 3; j++) { own[0][j] = c[0][j]; own[1][j] = c[2][j]; own[2][j] = -c[1][j]; }
    AxesToQuat((const float (*)[3])own, m);
}

// Last: the rounds in the gun, the empty clip, loose rounds. clipB: where the clip, the seated rounds or the hand's round are, with
// the gun's axes.
static void BoltDone(const reload_in_t *in, BYTE *dobj, animMat_t *mats, animMat_t *clipB, int clip)
{
    static const float mid[3] = { 0, 0, 0 };
    const form_t *f = Form();
    const animMat_t *gun = FindBone(dobj, mats, "j_gun");
    animMat_t *strip = f->strip ? FindBone(dobj, mats, f->strip) : NULL, *round = f->round ? FindBone(dobj, mats, f->round) : NULL;
    animMat_t *other = f->other ? FindBone(dobj, mats, f->other) : NULL, loose, none;
    int mag = g_w[g_index].mag, inMag = clip - (BoltOf()->chamber == CH_LIVE), elsewhere = mag != MAG_IN || g_fall.on, open = BoltOf()->pull > 0, i, thrown;
    float g[3][3], c[3][3], at[3], p[3], roundMid[3] = { 0.38f, 0, 0 };
    guncopies_t *draw = &g_bltDraw;
    QuatToAxes(gun, g);
    QuatToAxes(clipB, c);
    if (f->single) memcpy(roundMid, g_spec->magCentre, sizeof(roundMid));
    else if (f->own) roundMid[0] = 0;
    thrown = g_blt.round.on && Loose(in, &g_blt.round, roundMid, &loose);
    if (g_blt.brass.on) Loose(in, &g_blt.brass, mid, &none);
    for (i = 0; i < 2; i++) {   // heard as it touches the ground, once
        loose_t *l = i ? &g_blt.round : &g_blt.brass;
        if (!l->on || l->down != 1) continue;
        l->down = 2;
        g_blt.sounds |= BLT_GROUND;
        if (!i) l->on = 0;
    }
    draw->verts = f->verts;
    draw->own = f->own;
    draw->skip = f->single;
    draw->n = 0;

    if (f->single) {
        animMat_t held = *clipB;
        BYTE *ps = VR_PlayerClient();
        int left = MEM(int, Def(g_index) + WEAPDEF_OFS_clipSize) - clip, reserve = *Reserve(ps, g_index);
        BoltRounds(-1, at);
        Place(clipB, (const float (*)[3])g, gun->t, at);
        if (thrown) { float r[3][3]; QuatToAxes(&loose, r); BoltCopy(draw, clipB, (const float (*)[3])r, loose.t); }
        for (i = 0; open && i < 2 && i < inMag; i++) {   // the top two
            BoltRounds(inMag - i, at);
            at[2] -= i * 0.17f;
            Out((const float (*)[3])g, at, p);
            for (int k = 0; k < 3; k++) p[k] += gun->t[k];
            BoltCopy(draw, clipB, (const float (*)[3])g, p);
        }
        if (mag != MAG_HELD) { Proxy_SetCopies(draw); return; }
        if (left > reserve) left = reserve;
        for (i = 0; i < left; i++) {   // one between the fingers, the others in the palm
            static const float palm[4][3] = { { -1.35f, 1.75f, 0.35f }, { -1.40f, 1.95f, 0.02f }, { -1.35f, 2.10f, -0.30f }, { -1.60f, 2.05f, 0.45f } };
            int k = i - g_blt.armed;
            memset(at, 0, sizeof(at));
            if (k >= 0) memcpy(at, palm[k & 3], sizeof(at));
            if (g_byDom) at[1] = -at[1];
            Out((const float (*)[3])c, at, p);
            for (int j = 0; j < 3; j++) p[j] += held.t[j];
            BoltCopy(draw, clipB, (const float (*)[3])c, p);
        }
        Proxy_SetCopies(draw);
        return;
    }

    // the empty clip
    if (!strip) ;
    else if (mag == MAG_HELD || (mag == MAG_IN && g_fall.on)) Place(strip, (const float (*)[3])c, clipB->t, g_bltStrip);
    else if (mag == MAG_PUSH || g_blt.strip) {
        BoltRounds(-1, at);
        for (i = 0; i < 3; i++) at[i] += g_bltStrip[i];
        at[2] += g_spec->well;
        Place(strip, (const float (*)[3])g, gun->t, at);
    } else if (!g_blt.clip.on || !Loose(in, &g_blt.clip, mid, strip)) Hide(strip);
    // the top rounds in the gun, while the clip's are somewhere else
    if (other) {
        if (elsewhere && inMag > 0 && open) {
            BoltRounds(inMag, at);
            Place(other, (const float (*)[3])g, gun->t, at);
            BoltTurned(other);
        } else Hide(other);
    }
    if (!elsewhere && (inMag <= 0 || !open)) Hide(clipB);   // (shut, nothing is seen of them)
    BoltTurned(clipB);
    BoltTurned(strip);
    BoltRounds(inMag, at);
    at[0] += f->top[0]; at[2] += f->top[1];
    if (round) {
        if (thrown) *round = loose;
        else if (!other && elsewhere && inMag > 0 && open) Place(round, (const float (*)[3])g, gun->t, at);
        else Hide(round);
    } else if (f->verts) {
        if (thrown) { float r[3][3]; QuatToAxes(&loose, r); BoltCopy(draw, clipB, (const float (*)[3])r, loose.t); }
        if (elsewhere && inMag > 0 && open) {
            Out((const float (*)[3])g, at, p);
            for (i = 0; i < 3; i++) p[i] += gun->t[i];
            BoltCopy(draw, clipB, (const float (*)[3])g, p);
        }
    }
    Proxy_SetCopies(draw);
}
