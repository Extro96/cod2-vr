// Where each gun's sights look, and where it sits in the hand (included by cod2_vr.c).
// The guns are drawn in the flat game's pose from the hip. In it they are a little askew, each in its own way: the line through
// the sights is up to 2.2 degrees off the view's (the hand's) forward, which the shots follow, so they missed what the sights
// covered. And all of them were hung from the hand at one same spot, WeaponOffset*, though each animation has its own hand
// somewhere else on them: the hand drawn on a rifle was up to 22 cm away from its controller.
// Worked out from the game's own animations: the hip's pose is the end of adsDownAnim (tag_torso) with idleAnim (tag_weapon),
// and at the end of adsUpAnim the line through the sights is the view's x axis.
// Units and axes of the game's view (forward, left, up):
//   dir   the line through the sights, from the hip
//   at    a point of that line, level with the general spot (10 forward)
//   move  what to add to WeaponOffset* (forward, right, up) for the wrist to be where the free hand's is from its controller
//         (OffHandX / Y / Z as they come). 0: the pistols and the guns that were within 9 cm, left as they are
//   roll  radians: what the turn leaves the gun leaning by, to be taken off it
typedef struct { const char *name; float dir[3], at[3], move[3], roll; } gunsight_t;
static const gunsight_t g_sights[] = {
    { "tt30", { 0.9994f, -0.0002f, 0.0339f }, { 10.00f, -4.31f, -2.80f }, { 0, 0, 0 } },   // the Colt's animations: its own sights are 0.4 degrees higher
    { "colt", { 0.9997f, -0.0002f, 0.0262f }, { 10.00f, -4.30f, -2.89f }, { 0, 0, 0 } },
    { "luger", { 0.9997f, -0.0002f, 0.0262f }, { 10.00f, -5.78f, -2.72f }, { 0, 0, 0 } },
    { "webley", { 0.9997f, -0.0007f, 0.0227f }, { 10.00f, -4.86f, -1.84f }, { 0, 0, 0 } },
    { "thompson", { 0.9996f, 0.0142f, -0.0259f }, { 10.00f, -2.52f, -2.48f }, { 0, 0, 0 } },
    { "thompson_latewar", { 0.9996f, 0.0142f, -0.0259f }, { 10.00f, -2.52f, -2.48f }, { 0, 0, 0 } },
    { "sten", { 0.9998f, -0.0148f, 0.0130f }, { 10.00f, -2.68f, -3.55f }, { -5.97f, -0.33f, -0.92f } },
    { "mp40", { 0.9998f, -0.0136f, 0.0157f }, { 10.00f, -2.69f, -2.97f }, { -3.82f, -0.50f, -1.03f } },
    { "pps42", { 0.9998f, -0.0136f, 0.0157f }, { 10.00f, -2.68f, -2.65f }, { 0, 0, 0 } },
    { "ppsh", { 0.9999f, 0.0116f, -0.0037f }, { 10.00f, -3.32f, -2.26f }, { -3.64f, -0.25f, 3.04f } },
    { "mp44", { 1.0000f, 0.0018f, -0.0027f }, { 10.00f, -3.78f, -2.92f }, { -4.14f, 0.42f, -0.83f } },
    { "bar", { 1.0000f, 0.0002f, -0.0053f }, { 10.00f, -2.76f, -1.96f }, { -4.91f, -0.18f, 3.45f } },
    { "bren", { 0.9999f, -0.0094f, 0.0075f }, { 10.00f, -3.20f, -3.63f }, { 0, 0, 0 } },
    { "m1garand", { 1.0000f, 0.0026f, 0.0087f }, { 10.00f, -2.77f, -2.80f }, { -4.69f, 0.24f, 1.34f } },
    { "m1carbine", { 0.9993f, 0.0013f, 0.0386f }, { 10.00f, -2.54f, -3.27f }, { -4.55f, -0.35f, 1.40f } },
    { "g43", { 0.9998f, 0.0087f, 0.0151f }, { 10.00f, -1.91f, -1.22f }, { -5.49f, -1.85f, 3.93f } },
    { "g43_sniper", { 1.0000f, 0.0012f, 0.0017f }, { 10.00f, -3.20f, -1.96f }, { -4.30f, -1.16f, 2.51f } },
    { "svt40", { 0.9999f, 0.0009f, 0.0121f }, { 10.00f, -2.25f, -1.65f }, { -5.49f, -1.39f, 3.78f } },
    { "kar98k", { 0.9999f, 0.0013f, 0.0121f }, { 10.00f, -2.56f, -3.09f }, { -8.17f, -0.68f, 2.78f } },
    { "kar98k_sniper", { 1.0000f, 0, 0 }, { 10.00f, -2.54f, -1.28f }, { -7.23f, -0.77f, 3.29f } },
    { "mosin_nagant", { 1.0000f, 0, 0 }, { 10.00f, -2.50f, -2.72f }, { -6.19f, -0.82f, 2.65f } },
    { "mosin_nagant_sniper", { 1.0000f, 0, 0 }, { 10.00f, -2.40f, -1.49f }, { -6.19f, -0.82f, 2.65f } },
    { "enfield", { 1.0000f, 0.0010f, -0.0057f }, { 10.00f, -2.62f, -3.36f }, { -4.47f, -1.05f, 1.94f } },
    { "enfield_scope", { 0.9998f, 0.0009f, -0.0176f }, { 10.00f, -1.86f, -3.33f }, { -4.56f, -0.28f, 1.95f } },
    { "springfield", { 1.0000f, 0, 0 }, { 10.00f, -2.40f, -1.57f }, { -5.49f, -0.85f, 1.62f } },
    { "panzerschreck", { 0.7121f, 0.5771f, -0.3999f }, { 10.00f, 4.65f, -3.60f }, { -4.44f, 0.23f, -3.39f }, 0.119f },   // the flat game holds it at the hip 45 degrees across; aimed, the line goes by its window and its front sight
};

// The Panzerschreck is fired aimed only: the trigger has the game raise it, and it swung by 45 degrees in the hand. Its bones hang
// from tag_torso, which alone moves then: at the hip it lies so (axes, place), and is put back there from wherever it is.
static const float g_tubeHip[4][3] = { { 0.67458f, 0.62915f, -0.38615f }, { -0.63362f, 0.76188f, 0.13443f }, { 0.37878f, 0.15398f, 0.91259f }, { -2.165f, -11.412f, 5.387f } };
static void TubeAtHip(BYTE *dobj, float org[3], float ax[3][3])
{
    float r[3][3], t[3], m[3][3], a[3], o[3][3];
    int i, k, j;
    if (!Reload_BoneAt(dobj, "tag_torso", r, t)) return;
    for (k = 0; k < 3; k++) for (i = 0; i < 3; i++) m[k][i] = r[0][k] * g_tubeHip[0][i] + r[1][k] * g_tubeHip[1][i] + r[2][k] * g_tubeHip[2][i];   // where each axis goes
    for (i = 0; i < 3; i++) for (a[i] = g_tubeHip[3][i], k = 0; k < 3; k++) a[i] -= t[k] * m[k][i];
    for (k = 0; k < 3; k++) for (i = 0; i < 3; i++) for (o[k][i] = 0, j = 0; j < 3; j++) o[k][i] += m[k][j] * ax[j][i];
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) org[i] += a[j] * ax[j][i];
    memcpy(ax, o, sizeof(o));
}

static const gunsight_t *SightOf(const char *name)
{
    int i;
    for (i = 0; name && i < (int)(sizeof(g_sights) / sizeof(g_sights[0])); i++) if (!_stricmp(name, g_sights[i].name)) return &g_sights[i];
    return NULL;
}

// The turn that brings the line through the sights onto the hand's forward: its rows. mirrored: for a gun drawn mirrored.
static void SightTurn(const gunsight_t *s, int mirrored, float q[3][3])
{
    float l;
    q[0][0] = s->dir[0]; q[0][1] = mirrored ? -s->dir[1] : s->dir[1]; q[0][2] = s->dir[2];
    l = sqrtf(Dot(q[0], q[0]));
    q[0][0] /= l; q[0][1] /= l; q[0][2] /= l;
    l = sqrtf(q[0][0] * q[0][0] + q[0][1] * q[0][1]);
    q[1][0] = -q[0][1] / l; q[1][1] = q[0][0] / l; q[1][2] = 0;   // level: the gun does not roll
    Cross(q[0], q[1], q[2]);
    if (s->roll != 0) {
        float c = cosf(s->roll), t = sinf(mirrored ? -s->roll : s->roll), y;
        int i;
        for (i = 0; i < 3; i++) { y = q[1][i]; q[1][i] = c * y + t * q[2][i]; q[2][i] = c * q[2][i] - t * y; }
    }
}

static void SightApply(const float q[3][3], float v[3])
{
    float o[3];
    int i;
    for (i = 0; i < 3; i++) o[i] = Dot(q[i], v);
    memcpy(v, o, sizeof(o));
}
