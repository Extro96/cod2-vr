// The scope of a scoped rifle, looked through as a real one ([Scope] Lens): bring the eye to the eyepiece, no button.
//
// The world is drawn once more, before the eyes, from where the shots start, along the barrel, into a texture (g_lensTex),
// without the gun; at the end of each eye's view the eyepiece's glass is drawn with it, against the view weapon's depth. The picture is
// not a screen stuck on the glass: each point of the glass shows what lies in the direction it is seen in, divided by the
// magnification. So it is far away for the eyes, the reticle is on the aim wherever the eye is, and the picture darkens from one side
// as the eye leaves the axis, as in a real scope.
// Included by cod2_vr.c.

#define LENS_RINGS 5
#define LENS_SIDES 40

// The eyepiece's glass, in the frame of a bone: its centre, its radius (the game's units).
typedef struct { const char *name, *bone; float at[3], radius; int cross; } lens_t;   // cross: thin lines; otherwise a post and two bars
static const lens_t g_lenses[] = {
#include "scope_glass.h"
};

static const lens_t *LensOf(const char *name)
{
    int i;
    for (i = 0; name && i < (int)(sizeof(g_lenses) / sizeof(g_lenses[0])); i++) if (!_stricmp(name, g_lenses[i].name)) return &g_lenses[i];
    return NULL;
}

static struct {
    int placed;                   // g_frameNo when the gun was last placed with its glass
    float c[2][3], n[3][3], ax[3][3], r;   // the glass before each eye (world; a scope's is the same for both): centre, its bone's axes; the gun hand's axes; its radius
    int on, cross;                // drawn this frame
    int binoc;                    // the binoculars' (binoc.h)
    float mag, tanV, tanH;        // the magnification; the picture's half height and width (tangents)
    float eye[2][3], fade[2];
    float from[3];                // where the shots start (world)
    cod2_refdef_t view;
} g_lens;

// The eyepiece's place this frame: the view weapon at org, ax, the gun hand's axes.
static void PlaceLens(BYTE *dobj, const char *name, const float org[3], const float ax[3][3], const float hax[3][3])
{
    const lens_t *l = cfg.scopeLens && g_lensTex ? LensOf(name) : NULL;
    float r[3][3], t[3], p[3], n[3][3];
    int i, k, j;
    if (!l || !Reload_BoneAt(dobj, l->bone, r, t)) return;
    for (i = 0; i < 3; i++) p[i] = t[i] + l->at[0] * r[0][i] + l->at[1] * r[1][i] + l->at[2] * r[2][i];
    for (k = 0; k < 3; k++) for (i = 0; i < 3; i++) for (n[k][i] = 0, j = 0; j < 3; j++) n[k][i] += r[k][j] * ax[j][i];
    for (i = 0; i < 3; i++) g_lens.c[0][i] = g_lens.c[1][i] = org[i] + p[0] * ax[0][i] + p[1] * ax[1][i] + p[2] * ax[2][i];
    memcpy(g_lens.n, n, sizeof(n));
    memcpy(g_lens.ax, hax, sizeof(g_lens.ax));
    g_lens.r = l->radius;
    g_lens.cross = l->cross;
    g_lens.binoc = 0;
    g_lens.placed = g_frameNo;
}

// A point of the glass: a turn round it, how far from its middle (0 .. 1).
static void LensPoint(int eye, float a, float q, float out[3])
{
    float y = cosf(a) * q * g_lens.r, z = sinf(a) * q * g_lens.r;
    int i;
    for (i = 0; i < 3; i++) out[i] = g_lens.c[eye][i] + g_lens.n[1][i] * y + g_lens.n[2][i] * z;
}

// Which way a point is seen from an eye: tangents to the left and up of the scope's axis. 0 = not ahead.
static int LensDir(int eye, const float p[3], float *left, float *up)
{
    float d[3], f;
    int i;
    for (i = 0; i < 3; i++) d[i] = p[i] - g_lens.eye[eye][i];
    if ((f = Dot(d, g_lens.ax[0])) < 0.2f) return 0;
    *left = Dot(d, g_lens.ax[1]) / f;
    *up = Dot(d, g_lens.ax[2]) / f;
    return 1;
}

// Is an eye behind the eyepiece, and the view to draw for it (RenderStereo, once the eyes are placed).
static void LensFrame(const cod2_refdef_t *game)
{
    const float cm = cfg.worldScale / 100.0f;
    float need = 0, l;
    int e, i, k;
    g_lens.on = 0;
    if (g_mode != MODE_VR || !g_lensTex || g_lens.placed != g_frameNo || g_scopeWanted || BinocularsUp() != g_lens.binoc) return;
    g_lens.mag = g_lens.binoc ? cfg.binocZoom : cfg.lensZoom;
    for (e = 0; e < 2; e++) {
        float d[3], back, side[2], off;
        memcpy(g_lens.eye[e], g_eyeRef[e].vieworg, sizeof(g_lens.eye[e]));
        g_lens.fade[e] = 0;
        for (i = 0; i < 3; i++) d[i] = g_lens.eye[e][i] - g_lens.c[e][i];
        back = -Dot(d, g_lens.ax[0]);
        side[0] = Dot(d, g_lens.ax[1]); side[1] = Dot(d, g_lens.ax[2]);
        off = sqrtf(side[0] * side[0] + side[1] * side[1]);
        if (back < 1.0f * cm || back > cfg.lensReach * 100.0f * cm || off > 2.0f * cfg.lensEyebox * 100.0f * cm) continue;
        l = (cfg.lensReach * 100.0f * cm - back) / (8.0f * cm);
        g_lens.fade[e] = l > 1 ? 1 : l;
        l = (2.0f - off / (cfg.lensEyebox * 100.0f * cm)) / 0.4f;   // the other eye, beside the scope: nothing, and no wider picture for it
        if (l < 1) g_lens.fade[e] *= l;
        if (l < 0.3f) continue;
        for (i = 0; i < 16; i++) {
            float p[3], a, b, y = 6.2831853f * i / 16;
            LensPoint(e, y, 1, p);
            for (k = 0; k < 3; k++) d[k] = p[k] - g_lens.c[e][k];
            a = Dot(d, g_lens.ax[1]) / g_lens.r + side[0] / (cfg.lensEyebox * 100.0f * cm);
            b = Dot(d, g_lens.ax[2]) / g_lens.r + side[1] / (cfg.lensEyebox * 100.0f * cm);
            if (a * a + b * b > 1.2f * 1.2f) continue;   // dark there (DrawLens): no picture needed
            if (!LensDir(e, p, &a, &b)) continue;
            need = max(need, max(fabsf(a), fabsf(b)));
        }
    }
    if (need <= 0) return;
    g_lens.tanV = need / g_lens.mag * 1.03f;
    if (g_lens.tanV < 0.004f) g_lens.tanV = 0.004f;
    if (g_lens.tanV > 0.5f) g_lens.tanV = 0.5f;
    g_lens.tanH = g_lens.tanV * g_hudW / g_hudH;
    g_lens.view = *game;
    memcpy(g_lens.view.vieworg, g_lens.from, sizeof(g_lens.from));
    memcpy(g_lens.view.viewaxis, g_lens.ax, sizeof(g_lens.ax));   // turned with the gun, so that the picture's up is the reticle's
    g_lens.view.fov_x = 2.0f * DEG(atanf(g_lens.tanH));
    g_lens.view.fov_y = 2.0f * DEG(atanf(g_lens.tanV));
    g_lens.on = 1;
    {
        static int logged;
        if (logged < 5) {
            logged++;
            Log("scope: the %s eye at the eyepiece of %s, x%.1f, the picture %.1f degrees high", g_lens.fade[0] <= 0 ? "right" : g_lens.fade[1] <= 0 ? "left" : "left or right",
                ViewWeaponName() ? ViewWeaponName() : "?", g_lens.mag, g_lens.view.fov_y);
        }
    }
}

// The backend, before the eyes: the lens's own view.
static void LensBegin(void)
{
    float *globals = (float *)GFX(GFX_r_viewOrgFwd);
    BE_SetTarget(TGT_LENS);
    g_projEye = -1;
    SetupViewParms(g_vp, &g_lens.view);
    memcpy(globals, g_lens.view.vieworg, 3 * sizeof(float));
    memcpy(globals + 3, g_lens.view.viewaxis[0], 3 * sizeof(float));
    Proxy_SetLensPass(1);
}

typedef struct { float x, y, z, rhw; DWORD col; } reticle_t;
static void ReticleBar(reticle_t *o, float x0, float y0, float x1, float y1)
{
    static const int k[6] = { 0, 1, 2, 0, 2, 3 };
    float x[4], y[4];
    int i;
    x[0] = x[3] = x0; x[1] = x[2] = x1; y[0] = y[1] = y0; y[2] = y[3] = y1;
    for (i = 0; i < 6; i++) { o[i].x = x[k[i]] - 0.5f; o[i].y = y[k[i]] - 0.5f; o[i].z = 0; o[i].rhw = 1; o[i].col = 0xff000000; }
}

static int VehicleLanding(float at[3]);   // vehicle.h

// ... and its end: the reticle over it. Its sizes are as seen in the scope (tangents).
static void LensEnd(void)
{
    IDirect3DStateBlock9 *sb;
    IDirect3DSurface9 *rt = NULL, *want = g_lensMS ? g_lensMS : g_lensSurf;
    reticle_t o[48];
    DWORD cull;
    float s = 0.5f * g_hudH / (g_lens.tanV * g_lens.mag), cx = 0.5f * g_hudW, cy = 0.5f * g_hudH, w, thin;
    float mark[3];
    int n = 0, i, k;
    Proxy_SetLensPass(0);
    IDirect3DDevice9Ex_GetRenderTarget(g_dev, 0, &rt);
    if (rt) IDirect3DSurface9_Release(rt);
    if (rt == want && (sb = MadeDrawBegin(&cull)) != NULL) {
        thin = max(1.0f, 0.0009f * s);
        w = max(2.0f, 0.0065f * s);
        if (g_lens.binoc) {   // a small open cross: the spotted place is in its middle
            const float in = 0.012f * s, out = 0.05f * s;
            ReticleBar(o, cx - out, cy - thin, cx - in, cy + thin); n = 6;
            ReticleBar(o + n, cx + in, cy - thin, cx + out, cy + thin); n += 6;
            ReticleBar(o + n, cx - thin, cy - out, cx + thin, cy - in); n += 6;
            ReticleBar(o + n, cx - thin, cy + in, cx + thin, cy + out); n += 6;
            if (VehicleLanding(mark)) {   // in a tank: a square where its shell would land now, round the cross once the turret is there
                float d[3], f, x, y, h = 0.06f * s, t = max(1.0f, 0.0012f * s);
                for (i = 0; i < 3; i++) d[i] = mark[i] - g_lens.view.vieworg[i];
                f = Dot(d, g_lens.view.viewaxis[0]);
                if (f > 1) {
                    x = cx - Dot(d, g_lens.view.viewaxis[1]) / f * 0.5f * g_hudW / g_lens.tanH;
                    y = cy - Dot(d, g_lens.view.viewaxis[2]) / f * 0.5f * g_hudH / g_lens.tanV;
                    if (x > -h && x < g_hudW + h && y > -h && y < g_hudH + h) {
                        k = n;
                        ReticleBar(o + n, x - h, y - h, x + h, y - h + 2 * t); n += 6;
                        ReticleBar(o + n, x - h, y + h - 2 * t, x + h, y + h); n += 6;
                        ReticleBar(o + n, x - h, y - h, x - h + 2 * t, y + h); n += 6;
                        ReticleBar(o + n, x + h - 2 * t, y - h, x + h, y + h); n += 6;
                        for (; k < n; k++) o[k].col = D3DCOLOR_XRGB((int)(255 * cfg.crossColor[0]), (int)(255 * cfg.crossColor[1]), (int)(255 * cfg.crossColor[2]));
                    }
                }
            }
        } else if (g_lens.cross) {
            ReticleBar(o, 0, cy - thin, (float)g_hudW, cy + thin); n = 6;
            ReticleBar(o + n, cx - thin, 0, cx + thin, (float)g_hudH); n += 6;
        } else {
            const float gap = 0.05f * s, tip = 0.018f * s;
            ReticleBar(o, 0, cy - w, cx - gap, cy + w); n = 6;
            ReticleBar(o + n, cx + gap, cy - w, (float)g_hudW, cy + w); n += 6;
            ReticleBar(o + n, cx - w, cy + tip, cx + w, (float)g_hudH); n += 6;
            o[n] = o[n - 6]; o[n + 1] = o[n - 5]; o[n + 2] = o[n - 6];   // the post's point: the aim
            o[n + 2].x = cx - 0.5f; o[n + 2].y = cy - 0.5f;
            n += 3;
        }
        IDirect3DDevice9Ex_SetRenderState(g_dev, D3DRS_ZENABLE, D3DZB_FALSE);
        IDirect3DDevice9Ex_DrawPrimitiveUP(g_dev, D3DPT_TRIANGLELIST, n / 3, o, sizeof(o[0]));
        EyeDrawEnd(sb, cull);
    }
    if (g_lensMS) IDirect3DDevice9Ex_StretchRect(g_dev, g_lensMS, NULL, g_lensSurf, NULL, D3DTEXF_NONE);
}

// At the end of an eye's view: the glass.
static void DrawLens(int eye)
{
    typedef struct { float x, y, z, rhw; DWORD col; float u, v; } glass_t;
    static glass_t at[LENS_RINGS + 1][LENS_SIDES + 1], o[LENS_RINGS * LENS_SIDES * 6];
    const float box = cfg.lensEyebox * cfg.worldScale;
    float d[3], side[2];
    IDirect3DStateBlock9 *sb;
    IDirect3DDevice9Ex *dev = g_dev;
    DWORD cull;
    int i, j, m, n = 0;
    if (!g_lens.on || g_lens.fade[eye] <= 0 || g_mode != MODE_VR) return;
    for (i = 0; i < 3; i++) d[i] = g_lens.eye[eye][i] - g_lens.c[eye][i];
    side[0] = Dot(d, g_lens.ax[1]) / box; side[1] = Dot(d, g_lens.ax[2]) / box;
    for (i = 0; i <= LENS_RINGS; i++) for (j = 0; j <= LENS_SIDES; j++) {
        glass_t *g = &at[i][j];
        float p[3], l, u, q = (float)i / LENS_RINGS, y, z, k;
        DWORD c;
        LensPoint(eye, 6.2831853f * j / LENS_SIDES, q, p);
        if (!EyePoint(p, &g->x) || !LensDir(eye, p, &l, &u)) return;
        g->u = 0.5f - 0.5f * l / (g_lens.mag * g_lens.tanH);
        g->v = 0.5f - 0.5f * u / (g_lens.mag * g_lens.tanV);
        for (m = 0; m < 3; m++) d[m] = p[m] - g_lens.c[eye][m];
        y = Dot(d, g_lens.ax[1]) / g_lens.r + side[0];
        z = Dot(d, g_lens.ax[2]) / g_lens.r + side[1];
        k = (1.2f - sqrtf(y * y + z * z)) / 0.35f;   // the dark edge, coming in from the side the eye goes to
        k = k < 0 ? 0 : k > 1 ? 1 : k;
        c = (DWORD)(k * k * (3 - 2 * k) * g_lens.fade[eye] * 255);
        g->col = 0xff000000 | c << 16 | c << 8 | c;
    }
    for (i = 0; i < LENS_RINGS; i++) for (j = 0; j < LENS_SIDES; j++) {
        o[n++] = at[i][j]; o[n++] = at[i + 1][j]; o[n++] = at[i + 1][j + 1];
        o[n++] = at[i][j]; o[n++] = at[i + 1][j + 1]; o[n++] = at[i][j + 1];
    }
    if (!(sb = EyeDrawBegin(eye, &cull))) return;
    IDirect3DDevice9Ex_SetFVF(dev, D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    IDirect3DDevice9Ex_SetTexture(dev, 0, (IDirect3DBaseTexture9 *)g_lensTex);
    IDirect3DDevice9Ex_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    IDirect3DDevice9Ex_SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    IDirect3DDevice9Ex_SetTextureStageState(dev, 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    IDirect3DDevice9Ex_SetTextureStageState(dev, 0, D3DTSS_TEXCOORDINDEX, 0);
    IDirect3DDevice9Ex_SetTextureStageState(dev, 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    IDirect3DDevice9Ex_SetSamplerState(dev, 0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice9Ex_SetSamplerState(dev, 0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice9Ex_SetSamplerState(dev, 0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice9Ex_SetSamplerState(dev, 0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    IDirect3DDevice9Ex_SetSamplerState(dev, 0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    IDirect3DDevice9Ex_SetSamplerState(dev, 0, D3DSAMP_SRGBTEXTURE, FALSE);
    IDirect3DDevice9Ex_DrawPrimitiveUP(dev, D3DPT_TRIANGLELIST, n / 3, o, sizeof(o[0]));
    EyeDrawEnd(sb, cull);
}
