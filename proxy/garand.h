// The M1 Garand by hand, a part of reload.c (its weapon has spec_t.enbloc).
//
//   free grip at the bolt's handle   draws it back, at any time. A little open, it shows the rounds left; let go, it closes
//   drawn all the way back           the clip is thrown out with its ping, its rounds go back to the belt; the bolt stays open, as
//                                    after the last shot
//   free grip at the waist           takes a new clip. Laid on the open receiver it stays there, the hand opens and its thumb comes on
//                                    it (the game's own reload): pushed down, it goes in and the bolt goes forward by itself: ready
//
// Either hand does all this: with the gun left in the other one (GUN_OFF), the gun hand is the free one, as in the game's reload.
//
// The reload button does nothing. States: MAG_IN with rounds in the gun, MAG_OUT open and empty, MAG_HELD a clip in the hand, MAG_PUSH
// on the receiver. In the
// model j_stripper is the clip in the gun, empty; j_clip one with its rounds, hidden in the stock but during the game's reload.

#define GAR_PEEK  0.15f     // of the bolt's way: from there on the rounds are shown
#define GAR_EJECT 0.95f
#define GAR_CATCH 1.0f      // inches before its place: the gun takes the clip from there

static struct {
    float k;                // 0 = closed .. 1 = open, as drawn
    int   fresh;            // just taken out: drawn as it is at once
    int   had;              // the rounds at the last frame
    int   reach, guard;     // the free hand is at the handle, or at the handguard (kept while its grip is closed)
    int   shown;
    int   sounds;           // GAR_PING.. to be played
    int   cracked;          // the bolt's cracks already heard on this pull (bits)
    float open;             // how far it went before it shuts
    int   slid;             // the slides heard for this clip
    DWORD seated;           // the clip went in: the bolt starts forward a moment later
    DWORD falling;          // when the clip thrown out by hand should be down, 0 = heard
    float turn;             // the clip in the hand: 0 = as the hand has it .. 1 = as the receiver takes it
    float palm0;            // along the barrel as it took the handle
    loose_t spent;          // the empty clip after the last shot
    LONGLONG last, held;
} g_gar;

// The gun hand on the bolt's handle: the right hand of viewmodel_carbine_reload_empty (the same handle), mirrored as all of them are
static const float g_garBoltDom[3][3] = { { -5.81f, -0.11f, -2.31f }, { 0.86f, 0.37f, 0.36f }, { 0.47f, -0.84f, -0.27f } };

static void BoltLaid(void);   // bolt.h
static void GarReset(void) { memset(&g_gar, 0, sizeof(g_gar)); g_gar.fresh = 1; }

int Reload_GarandSounds(void) { int p = g_gar.sounds; g_gar.sounds = 0; return p; }

static void GarLanded(void) { if (g_gar.falling) { g_gar.falling = 0; g_gar.sounds |= GAR_FALL; } }

static void GarIn(void) { g_gar.seated = GetTickCount(); g_gar.sounds |= GAR_IN; }
static void GarDropped(void) { g_gar.falling = (GetTickCount() + 1000) | 1; }

// The clip sliding down under the thumb: heard at two places of its way.
static void GarSlides(void)
{
    float way = (g_push.shown + g_spec->well) / (g_spec->well - GAR_CATCH);
    int at = way > 0.65f ? 2 : way > 0.25f ? 1 : 0;
    if (at > g_gar.slid) g_gar.sounds |= at == 2 ? GAR_SLIDE2 : GAR_SLIDE1;
    if (at > g_gar.slid) g_gar.slid = at;
}

static void GarFrame(int clip)
{
    wstate_t *s = &g_w[g_index];
    if (clip > 0 && s->mag != MAG_IN) {
        Log("manual reload: the gun was filled by the game (%d)", clip);
        s->mag = MAG_IN;
    } else if (clip <= 0 && s->mag == MAG_IN) {   // the last shot: the game has its ping
        s->mag = MAG_OUT;
        g_fall.on = 0;
        memset(&g_gar.spent, 0, sizeof(g_gar.spent));
        if (g_gar.had > 0) { g_gar.spent.on = g_gar.spent.from = 1; Log("manual reload: last shot, the bolt stays open"); }
    }
    g_gar.had = clip;
    // the next clip was taken before it was down (one is drawn at a time): heard all the same
    if (g_fall.on ? g_fall.down : (int)(GetTickCount() - g_gar.falling) >= 0) GarLanded();
    if (s->mag != MAG_HELD) g_gar.turn = 0;
}

static int GarWants(int reserve)
{
    int onGun = OnGun();
    if (g_slideHeld || g_w[g_index].mag == MAG_HELD) return 1;
    if (onGun) return 0;
    return g_gar.reach || (g_w[g_index].mag != MAG_IN && reserve > 0 && !g_gar.guard);
}

// The clip's bone where it is in the gun, whatever the animation does with it. 0 = another weapon's model for a moment.
static int GarSeat(BYTE *dobj, animMat_t *mats, animMat_t *clipB)
{
    static const float at[3] = { -2.0f, 0, -0.67f };   // (above the gun in its reload: x -2.1 .. -1.9)
    const animMat_t *gun = FindBone(dobj, mats, "j_gun");
    float g[3][3];
    if (!gun || !FindBone(dobj, mats, "j_stripper") || !FindBone(dobj, mats, "joint1")) return 0;
    QuatToAxes(gun, g);
    Place(clipB, (const float (*)[3])g, gun->t, at);
    return 1;
}

// The clip in the hand near the open receiver: turned and led over it, down to its mouth, then left there under the thumb.
// along: from its place in the gun; pos, r: as the hand has it, out: as drawn.
static void GarMouth(const float seat[3], const float axis[3], float along, const float ctrl[3], const float seatR[3][3], float pos[3], float r[3][3])
{
    float dt = Seconds(&g_gar.held);
    int i, there = along > -g_spec->well;
    if (dt > 0.05f) dt = 0.05f;
    if (there) along = -g_spec->well;
    g_gar.turn += ((g_near ? 1.0f : 0.0f) - g_gar.turn) * (1.0f - expf(-dt / 0.05f));
    for (i = 0; i < 3; i++) pos[i] += (seat[i] + axis[i] * along - pos[i]) * g_gar.turn;
    Mix((const float (*)[3])r, seatR, g_gar.turn, r);
    if (!g_near || !there || g_gar.turn < 0.9f) return;
    g_w[g_index].mag = MAG_PUSH;
    memset(&g_push, 0, sizeof(g_push));
    g_push.at = g_push.last = GetTickCount();
    g_push.from = g_push.depth = g_push.shown = -g_spec->well;
    memcpy(g_push.start, ctrl, sizeof(g_push.start));
    g_push.touch = Dot3(ctrl, axis);
    XR_Haptic(g_off, 0.4f, 25);
    if (g_spec->bolt) BoltLaid();
    else g_gar.sounds |= GAR_LAID;
    g_gar.slid = 0;
    Log("manual reload: clip on the open gun, the thumb on it");
}

// The bolt: taken, drawn, let go. palm: the free hand's (model space), NULL = no hand.
static void GarBolt(BYTE *dobj, animMat_t *mats, reload_in_t *in, const float *palm, int *clip, int *reserve)
{
    static const float shownAt[3] = { 1.5f, 0.0f, 1.6f }, stripperMid[3] = { 0, 0.05f, 0.2f }, stripperAt[3] = { -2.15f, -0.02f, -0.34f };
    const animMat_t *gun = FindBone(dobj, mats, "j_gun"), *wr = FindBone(dobj, mats, "j_wrist_le");
    animMat_t *bolt = FindBone(dobj, mats, "j_bolt"), *lug = FindBone(dobj, mats, "joint1"), *stripper = FindBone(dobj, mats, "j_stripper");
    wstate_t *s = &g_w[g_index];
    float g[3][3], h[3], p[3], a = 1e9f, b = 1e9f, cm = in->worldScale / 100.0f, dt = Seconds(&g_gar.last), to, x;
    int i;
    QuatToAxes(gun, g);
    Out((const float (*)[3])g, g_spec->boltAt, h);
    for (i = 0; i < 3; i++) h[i] += gun->t[i];
    if (dt > 0.1f) dt = 0.1f;

    if (palm) {
        float d[3], along;
        for (i = 0; i < 3; i++) d[i] = palm[i] - h[i];
        a = sqrtf(Dot3(d, d));
        along = Dot3(d, g[0]);
        if (g_byDom) {   // its own grip on the gun, which takes the gun again (controls.c)
            float v[3];
            for (i = 0; i < 3; i++) v[i] = in->offReal[i] - in->gunPos[i];
            b = sqrtf(Dot3(v, v));
        } else if (wr) {
            float r[3][3];
            QuatToAxes(wr, r);
            Out((const float (*)[3])r, g_palm, p);
            for (i = 0; i < 3; i++) p[i] += wr->t[i];
            b = FromLine(palm, p, g[0], -3.0f, 10.0f);
        }
        if (!g_gripWas) {
            g_gar.reach = s->mag == MAG_IN && *clip > 0 && a < rcfg.slideCm * cm && a < b;
            g_gar.guard = b < 12.0f * cm && !g_gar.reach;
        }
        if (g_gripWas && g_slidePress) {
            if (g_gar.reach && !OnGun()) {
                g_slideHeld = 1;
                g_gar.palm0 = along;
                g_gar.shown = g_gar.cracked = 0;
                XR_Haptic(g_off, 0.5f, 30);
            }
            if (g_slideHeld || g_gar.guard)
                Log("manual reload: grip, the palm %.0f cm from the bolt, %.0f from the %s: %s", a / cm, b / cm, g_byDom ? "grip" : "handguard",
                    g_slideHeld ? "bolt" : g_byDom ? "grip" : "handguard");
        }
        if (g_slideHeld && s->mag == MAG_IN) {
            g_gar.k = (g_gar.palm0 - along) / g_spec->slideTravel;
            g_gar.k = g_gar.k < 0 ? 0 : g_gar.k > 1 ? 1 : g_gar.k;
            if (g_gar.k < 0.05f) g_gar.cracked = 0;
            else if (g_gar.k < 0.45f) g_gar.cracked &= ~2;
            if (g_gar.k > 0.60f && !(g_gar.cracked & 2)) { g_gar.cracked = 3; g_gar.sounds |= GAR_CRACK2; }
            else if (g_gar.k > 0.10f && !(g_gar.cracked & 1)) { g_gar.cracked |= 1; g_gar.sounds |= GAR_CRACK1; }
            if (g_gar.k > GAR_PEEK && !g_gar.shown) {
                g_gar.shown = 1;
                XR_Haptic(g_off, 0.25f, 15);
                Log("manual reload: bolt opened, %d in the gun, %d in reserve", *clip, *reserve);
            }
            if (g_gar.k >= GAR_EJECT) {
                BYTE *ps = VR_PlayerClient();
                g_gar.k = 1;
                *Reserve(ps, g_index) += *clip;
                *Clip(ps, g_index) = 0;
                *reserve += *clip;
                Log("manual reload: clip out with %d rounds, %d in reserve", *clip, *reserve);
                *clip = g_gar.had = 0;
                s->mag = MAG_OUT;
                memset(&g_fall, 0, sizeof(g_fall));
                g_fall.on = g_fall.from = 1;
                g_gar.spent.on = 0;
                g_gar.sounds |= GAR_PING;
                g_gar.falling = (GetTickCount() + 1000) | 1;
                XR_Haptic(g_off, 0.8f, 40);
                XR_Haptic(DomHand(), 0.6f, 40);
            }
        }
    } else g_gar.reach = 0;

    if (!g_slideHeld || s->mag != MAG_IN) {   // its spring, or the empty gun that keeps it open
        to = *clip > 0 && GetTickCount() - g_gar.seated > 80 ? 0.0f : 1.0f;
        x = dt / (to > 0 ? 0.03f : 0.07f);
        if (g_gar.fresh) g_gar.k = to;
        else g_gar.k += to > g_gar.k ? (to - g_gar.k < x ? to - g_gar.k : x) : (g_gar.k - to < x ? to - g_gar.k : -x);
    }
    if (g_gar.k > g_gar.open) g_gar.open = g_gar.k;
    if (g_gar.k <= 0 && g_gar.open > 0) {
        if (!g_gar.fresh && g_gar.open > 0.05f) g_gar.sounds |= g_gar.open > 0.8f ? GAR_SHUT : GAR_SOFT;
        g_gar.open = 0;
    }
    g_gar.fresh = 0;
    if (g_gar.k > 0 || g_slideHeld) {   // (closed, the shots' animation moves it)
        static const float lugAt[3] = { -3.64f, 0.47f, 1.42f };
        float at[3];
        memcpy(at, g_spec->boltAt, sizeof(at));
        at[0] -= g_gar.k * g_spec->slideTravel;
        Place(bolt, (const float (*)[3])g, gun->t, at);
        memcpy(at, lugAt, sizeof(at));
        x = g_gar.k * g_spec->slideTravel;
        at[0] -= x > 2.04f ? 2.04f : x;
        Place(lug, (const float (*)[3])g, gun->t, at);
    }

    // the empty clip: only on its way after the last shot
    if (g_gar.spent.on && g_gar.spent.from) {
        loose_t *l = &g_gar.spent;
        float w[3];
        int j;
        for (i = 0; i < 3; i++) w[i] = stripperAt[i] + stripperMid[i];
        Out((const float (*)[3])g, w, p);
        for (i = 0; i < 3; i++) p[i] += gun->t[i];
        Out(in->ax, p, w);
        for (i = 0; i < 3; i++) l->pos[i] = in->org[i] + w[i];
        for (j = 0; j < 3; j++) Out(in->ax, g[j], l->rot[j]);
        for (i = 0; i < 3; i++) l->vel[i] = (l->rot[2][i] * 2.6f - l->rot[1][i] * 0.6f - l->rot[0][i] * 0.2f) * in->worldScale;
        l->thin = 1;
        l->half = 0.35f;
        l->since = l->last = GetTickCount();
        l->from = 0;
    }
    if (!g_gar.spent.on || !Loose(in, &g_gar.spent, stripperMid, stripper)) Hide(stripper);

    if (g_slideHeld) {
        float t[3];
        for (i = 0; i < 3; i++) t[i] = h[i] - g[0][i] * g_gar.k * g_spec->slideTravel;
        in->hand.fingers = g_byDom ? HAND_BOLT_DOM : HAND_BOLT;
        in->hand.placed = 1;
        HandOn(g_byDom ? g_garBoltDom : g_spec->slideHand, (const float (*)[3])g, t, in->hand.r, in->hand.t);
        if (*clip > 0 && g_gar.k > GAR_PEEK) {
            in->showRounds = 1;
            in->inGun = *clip;
            in->onBelt = *reserve;
            Out((const float (*)[3])g, shownAt, p);
            for (i = 0; i < 3; i++) p[i] += gun->t[i];
            Out(in->ax, p, in->roundsAt);
            for (i = 0; i < 3; i++) in->roundsAt[i] += in->org[i];
            in->roundsAt[2] += 11.0f * cm;   // over the hand and the arm
        }
    }
}
