// The recoil of the player's gun (included by cod2_vr.c).
// The flat game kicks the gun on the screen and the camera with it. In VR the camera's part moves the world around a head that
// did not move, and the gun's part is a wobble made for a screen. Both are taken away ([Controllers] GameRecoil 1 keeps them) and
// the gun is kicked in the hand that holds it instead: pushed back and its muzzle lifted, around the grip, then back by itself.
// It is only drawn: the shots keep following the hand, as with the game's own.

// The kicks of every weapon in the game's memory - of the view model (gun kick) and of the camera (view kick), aimed and from the
// hip - are scaled: to nothing, or with GameRecoil by 1 - TwoHandRecoilReduction while the gun is held with both hands. The values
// the game loaded are kept per weapon; a value that is not what was written (a new level loaded the definitions again) is taken
// as the new original.
enum { KICK_ADS_GUN, KICK_ADS_VIEW, KICK_HIP_GUN, KICK_HIP_VIEW, KICK_GROUPS };
#define KICK_VALUES (KICK_GROUPS * 4)
static struct { const BYTE *def; float orig[KICK_VALUES], set[KICK_VALUES]; } g_kick[129];

static void UpdateGameKick(void)
{
    static const int groups[KICK_GROUPS] = { WEAPDEF_OFS_adsGunKick, WEAPDEF_OFS_adsViewKick, WEAPDEF_OFS_hipGunKick, WEAPDEF_OFS_hipViewKick };
    static float applied = 1.0f;
    static DWORD last;
    static int fault;
    float factor = !cfg.gameRecoil ? 0.0f : Controls_TwoHanded() ? 1.0f - cfg.twoHandKick : 1.0f;
    int i, n, g, k;
    if (fault || (factor == 1.0f && applied == 1.0f)) return;
    // on a change, and every second (weapons are loaded as the level uses them)
    if (factor == applied && GetTickCount() - last < 1000) return;
    if (!InLevel()) { applied = 1.0f; return; }
    last = GetTickCount();
    if (factor != applied) Log("recoil: the game's own %s", factor <= 0 ? "taken away" : factor < 1.0f ? "reduced (both hands on the gun)" : "kept");
    applied = factor;
    __try {
        n = MEM(int, ADDR_bg_numWeapons);
        if (n > 128) n = 128;
        for (i = 1; i <= n; i++) {
            BYTE *d = MEM(BYTE *, ADDR_bg_weaponDefs + i * 4);
            if (!d) continue;
            for (g = 0; g < KICK_GROUPS; g++)
                for (k = 0; k < 4; k++) {
                    float *v = (float *)(d + groups[g]) + k;
                    int j = g * 4 + k;
                    if (g_kick[i].def != d || *v != g_kick[i].set[j]) g_kick[i].orig[j] = *v;
                    *v = g_kick[i].set[j] = g_kick[i].orig[j] * factor;
                }
            g_kick[i].def = d;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        fault = 1;
        Log("recoil: fault reading the weapon definitions, left as they are");
    }
}

// A shot of strength 1 with one hand, at its peak: the muzzle up and aside, degrees, and the gun back, metres. Not more of either:
// the shot's own animation already throws the gun back, and the hand, by the eye as one aims, bent out of its sleeve.
#define RECOIL_PITCH 4.5f
#define RECOIL_YAW   1.2f
#define RECOIL_BACK  0.012f
enum { REC_PITCH, REC_YAW, REC_BACK, REC_AXES };
// How fast each answers, 1/s: the peak comes 1 / that after the shot, and it is over after about 6 times as long.
static const float g_recRate[REC_AXES] = { 16.0f, 16.0f, 24.0f };
static float g_recAt[REC_AXES], g_recSpeed[REC_AXES];   // degrees, degrees, metres; and by second
static struct { int on, twoHanded, pictured; DWORD at; char name[64]; float strength, peak[REC_AXES], gun0[3], gun, view0[2], view; } g_recSeen;   // for the log

// Critically damped springs, solved exactly: the same at any frame rate, and the shots of an automatic weapon add up to a limit.
static void RecoilStep(void)
{
    static LARGE_INTEGER last;
    LARGE_INTEGER now, freq;
    float dt;
    int i;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    dt = (float)((double)(now.QuadPart - last.QuadPart) / freq.QuadPart);
    last = now;
    if (dt > 1.0f) dt = 1.0f;
    for (i = 0; i < REC_AXES; i++) {
        float w = g_recRate[i], c = g_recSpeed[i] + w * g_recAt[i], e = expf(-w * dt);
        g_recAt[i] = (g_recAt[i] + c * dt) * e;
        g_recSpeed[i] = (g_recSpeed[i] - w * c * dt) * e;
    }
}

static int WeaponField(const char *name);

// How hard a weapon kicks, 1 = an M1 Garand: by the kick of the camera in its file (the one of the gun is 0 for the G43 and says
// nothing of the others), and by the time between its shots, as those of an automatic weapon add up.
static float RecoilStrength(int w, const BYTE *d)
{
    static int fireTime = -2;
    const float *ads = (const float *)(d + WEAPDEF_OFS_adsViewKick), *hip = (const float *)(d + WEAPDEF_OFS_hipViewKick);
    float s, t;
    if (w < 129 && g_kick[w].def == d) { ads = g_kick[w].orig + KICK_ADS_VIEW * 4; hip = g_kick[w].orig + KICK_HIP_VIEW * 4; }
    s = (ads[0] + ads[1] + hip[0] + hip[1]) / 4 / 65.0f;
    if (fireTime == -2) fireTime = WeaponField("fireTime");
    if (fireTime > 0) {
        t = sqrtf(MEM(int, d + fireTime) / 135.0f);
        s *= t < 0.7f ? 0.7f : t > 1.4f ? 1.4f : t;
    }
    return s < 0.4f ? 0.4f : s > 1.4f ? 1.4f : s;   // also if a value is missing
}

static float RecoilRandom(void)   // -1 .. 1
{
    static DWORD seed = 0x2545f491;
    seed = seed * 1664525 + 1013904223;
    return (int)(seed >> 16 & 0x7fff) / 16383.5f - 1.0f;
}

// The player's own shot (OnFireWeapon).
static void RecoilShot(void)
{
    int w = ViewWeaponIndex(), i;
    const BYTE *d = w > 0 && w <= MEM(int, ADDR_bg_numWeapons) ? MEM(const BYTE *, ADDR_bg_weaponDefs + w * 4) : NULL;
    float s, turn, push, peak[REC_AXES];
    if (!d || MEM(int, d + WEAPDEF_OFS_weaponType) == WEAPTYPE_GRENADE) return;
    RecoilStep();
    s = RecoilStrength(w, d);
    if (!g_recSeen.on) {
        memset(&g_recSeen, 0, sizeof(g_recSeen));
        g_recSeen.on = 1;
        g_recSeen.at = GetTickCount();
        g_recSeen.strength = s;
        g_recSeen.twoHanded = Controls_TwoHanded();
        strncpy(g_recSeen.name, MEM(const char *, d) ? MEM(const char *, d) : "?", sizeof(g_recSeen.name) - 1);
    }
    if (cfg.gameRecoil || cfg.recoil <= 0) return;
    // both hands hold the muzzle down better than they stop the push, which the shoulder takes
    turn = Controls_TwoHanded() ? 1.0f - cfg.twoHandKick : 1.0f;
    push = sqrtf(turn);
    s *= cfg.recoil;
    peak[REC_PITCH] = RECOIL_PITCH * s * turn * (1 + 0.15f * RecoilRandom());
    peak[REC_YAW] = RECOIL_YAW * s * turn * RecoilRandom();
    peak[REC_BACK] = RECOIL_BACK * s * push;
    for (i = 0; i < REC_AXES; i++) g_recSpeed[i] += peak[i] * 2.7182818f * g_recRate[i];
}

// What the shots did to the gun, and what was left of the game's own kick, in the log (the first 40 shots or bursts).
static void RecoilLog(const float gunFwd[3])
{
    static int lines;
    const float *view = ((const cod2_refdef_t *)ADDR_cg_refdef)->viewaxis[0];
    float v[2], a;
    int i;
    if (!g_recSeen.on) return;
    v[0] = AngleNormalize180(PitchOf(view) - g_clPitchCmd);
    v[1] = AngleNormalize180(YawOf(view) - g_aimYawCmd);
    if (g_recSeen.on++ == 1) { memcpy(g_recSeen.gun0, gunFwd, 12); memcpy(g_recSeen.view0, v, sizeof(v)); }
    a = Dot(gunFwd, g_recSeen.gun0);
    a = a >= 1 ? 0 : DEG(acosf(a));
    if (a > g_recSeen.gun) g_recSeen.gun = a;
    for (i = 0; i < 2; i++) if ((a = fabsf(AngleNormalize180(v[i] - g_recSeen.view0[i]))) > g_recSeen.view) g_recSeen.view = a;
    for (i = 0; i < REC_AXES; i++) if (fabsf(g_recAt[i]) > fabsf(g_recSeen.peak[i])) g_recSeen.peak[i] = g_recAt[i];
    if (g_fakeHands == 7 && !g_recSeen.pictured && GetTickCount() - g_recSeen.at >= 60) {   // the aim tour: a picture at the peak, whichever the recoil
        g_recSeen.pictured = 1;
        g_shotStep = 201 + lines;
    }
    // over when the springs are at rest (the game's own takes a few frames to start)
    if (g_recSeen.on < 30 || GetTickCount() - g_recSeen.at < 100 || fabsf(g_recAt[REC_PITCH]) > 0.02f || fabsf(g_recSpeed[REC_PITCH]) > 0.2f) return;
    if (lines < 40) {
        lines++;
        Log("recoil: %s strength %.2f, %d hand(s): muzzle up %.1f, aside %.1f degrees, back %.1f cm; the game's own: gun %.2f, view %.2f degrees",
            g_recSeen.name, g_recSeen.strength, g_recSeen.twoHanded ? 2 : 1, g_recSeen.peak[REC_PITCH], g_recSeen.peak[REC_YAW],
            g_recSeen.peak[REC_BACK] * 100, g_recSeen.gun, g_recSeen.view);
    }
    g_recSeen.on = 0;
}

static void RecoilTurn(float v[3], float pitch, float yaw)
{
    float c = cosf(RAD(pitch)), s = sinf(RAD(pitch)), x = c * v[0] - s * v[2];
    v[2] = s * v[0] + c * v[2];
    c = cosf(RAD(yaw)); s = sinf(RAD(yaw));
    v[0] = c * x - s * v[1];
    v[1] = s * x + c * v[1];
}

// The gun's place and axes in the hand's frame (forward, left, up): turned around the grip, which is its origin, and pushed back.
static void RecoilApply(float at[3], float axis[3][3])
{
    int k;
    RecoilStep();
    RecoilLog(axis[0]);
    if (cfg.gameRecoil || cfg.recoil <= 0) return;
    RecoilTurn(at, g_recAt[REC_PITCH], g_recAt[REC_YAW]);
    for (k = 0; k < 3; k++) RecoilTurn(axis[k], g_recAt[REC_PITCH], g_recAt[REC_YAW]);
    at[0] -= g_recAt[REC_BACK] * cfg.worldScale;
}

// The game's zoomed view (a scope's picture) lifts a little with the shot: the gun is not seen then.
static void RecoilScope(float axis[3][3])
{
    float s = sinf(RAD(g_recAt[REC_PITCH] * 0.3f)), c = cosf(RAD(g_recAt[REC_PITCH] * 0.3f)), f;
    int i;
    for (i = 0; i < 3; i++) {
        f = axis[0][i];
        axis[0][i] = c * f + s * axis[2][i];
        axis[2][i] = c * axis[2][i] - s * f;
    }
}
