// Parts the game's view models lack, drawn with the surface of the gun's body (a part of d3d9_proxy.c): the rounds at the mouth of a
// magazine, between its lips, and the Bren's cocking handle in its slot. Each is a mesh made here, in the frame of the gun's bone
// (j_gun), with textures made here too: a gun's own have no brass.

typedef struct { float pos[3], normal[3], along[3], across[3], uv[2]; } stripvert_t;

// Along p (x, z), a strip of metal 2 * half wide across y, thick: 8 vertices a point, 8 triangles a step.
static void StripMesh(const float (*p)[2], int n, float half, float thick, stripvert_t *v, WORD *ix, int first)
{
    int i, k, e;
    for (i = 0; i < n; i++) {
        const float *a = p[i ? i - 1 : 0], *b = p[i < n - 1 ? i + 1 : i];
        float dx = b[0] - a[0], dz = b[1] - a[1], l = sqrtf(dx * dx + dz * dz);
        dx /= l; dz /= l;
        for (k = 0; k < 4; k++) for (e = 0; e < 2; e++) {   // the four faces, two edges each: in, left, out, right
            static const float side[4][2][2] = { { { -1, 1 }, { 1, 1 } }, { { 1, 1 }, { 1, -1 } }, { { 1, -1 }, { -1, -1 } }, { { -1, -1 }, { -1, 1 } } };
            stripvert_t *o = &v[(i * 4 + k) * 2 + e];
            float t = side[k][e][1] * thick / 2, m = k == 0 ? 1.0f : k == 2 ? -1.0f : 0;
            memset(o, 0, sizeof(*o));
            o->pos[0] = p[i][0] - dz * t; o->pos[1] = side[k][e][0] * half; o->pos[2] = p[i][1] + dx * t;
            o->normal[0] = -dz * m; o->normal[1] = k == 1 ? 1.0f : k == 3 ? -1.0f : 0; o->normal[2] = dx * m;
            o->along[0] = dx; o->along[2] = dz;
            o->across[0] = o->normal[1] * dz; o->across[1] = m; o->across[2] = -o->normal[1] * dx;
            o->uv[0] = 0.75f + 0.23f * i / (n - 1); o->uv[1] = e ? 0.132f : 0.116f;
            if (i < n - 1 && !e) {
                WORD c = (WORD)(first + (i * 4 + k) * 2), d = (WORD)(c + 8);
                *ix++ = c; *ix++ = (WORD)(c + 1); *ix++ = d; *ix++ = (WORD)(c + 1); *ix++ = (WORD)(d + 1); *ix++ = d;
            }
        }
    }
}

// ---- their textures: brass, copper | blued steel, black. One small picture each: its colour, its (flat) normals, its shine --------
#define MADE_W 64
#define MADE_H 16
#define U_BRASS 0.02f
#define U_COPPER 0.54f
#define V_ROUND 0.25f
#define V_STEEL 0.75f
static IDirect3DTexture9 *g_made[3];
static IDirect3DDevice9 *g_madeDev;

static int MadeTextures(IDirect3DDevice9 *d)
{
    int k, x, y, c;
    if (g_madeDev == d) return g_made[0] && g_made[1] && g_made[2];
    g_madeDev = d;
    memset(g_made, 0, sizeof(g_made));
    for (k = 0; k < 3; k++) {
        D3DLOCKED_RECT r;
        if (FAILED(o_CreateTexture(d, MADE_W, MADE_H, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_made[k], NULL))) { g_made[k] = NULL; break; }
        if (FAILED(IDirect3DTexture9_LockRect(g_made[k], 0, &r, NULL, 0))) break;
        for (y = 0; y < MADE_H; y++) for (x = 0; x < MADE_W; x++) {
            // r, g, b of the colour, then of the shine, how tight it is
            static const BYTE mat[4][7] = { { 168, 128, 62, 120, 96, 50, 120 }, { 146, 88, 56, 110, 74, 50, 120 }, { 52, 54, 58, 70, 72, 76, 90 }, { 9, 9, 10, 8, 8, 8, 40 } };
            const BYTE *m = mat[(y >= MADE_H / 2 ? 2 : 0) + (x >= MADE_W / 2)];
            int noise = (((x * 7919 + y * 104729) ^ (x * y * 31)) & 15) - 8;   // worn a little
            DWORD v = 0;
            if (k == 1) v = 0x80808080;
            else {
                for (c = 0; c < 3; c++) { int q = m[c + 3 * (k / 2)] * (100 + noise) / 100; v = v << 8 | (DWORD)(q > 255 ? 255 : q); }
                v |= (DWORD)(k ? m[6] : 255) << 24;
            }
            ((DWORD *)((BYTE *)r.pBits + y * r.Pitch))[x] = v;
        }
        IDirect3DTexture9_UnlockRect(g_made[k], 0);
    }
    Log("the made parts' textures: %s", g_made[0] && g_made[1] && g_made[2] ? "made" : "failed");
    return g_made[0] && g_made[1] && g_made[2];
}

// Which samplers of the pixel shader are the material's: its table of constants (the game compiles its shaders itself, with names).
static void MaterialSamplers(IDirect3DDevice9 *d, int at[3])
{
    static const char *const name[3] = { "colorMapSampler", "normalMapSampler", "specularMapSampler" };
    static DWORD code[8192];
    IDirect3DPixelShader9 *ps = NULL;
    UINT size = 0, i, n;
    int k;
    at[0] = at[1] = at[2] = -1;
    if (FAILED(IDirect3DDevice9_GetPixelShader(d, &ps)) || !ps) { at[0] = 0; return; }
    if (SUCCEEDED(IDirect3DPixelShader9_GetFunction(ps, NULL, &size)) && size <= sizeof(code) && SUCCEEDED(IDirect3DPixelShader9_GetFunction(ps, code, &size))) {
        n = size / 4;
        for (i = 1; i + 1 < n && (code[i] & 0xffff) == 0xfffe; i += 1 + (code[i] >> 16)) {
            const BYTE *t = (const BYTE *)&code[i + 2];
            UINT len = ((code[i] >> 16) - 1) * 4, count, info, j;
            if (code[i + 1] != MAKEFOURCC('C', 'T', 'A', 'B') || i + 2 + len / 4 > n || len < 28) continue;
            count = ((const DWORD *)t)[3]; info = ((const DWORD *)t)[4];
            for (j = 0; j < count && info + (j + 1) * 20 <= len; j++) {
                const BYTE *c = t + info + j * 20;
                DWORD str = *(const DWORD *)c;
                if (*(const WORD *)(c + 4) != 3 || str >= len) continue;   // D3DXRS_SAMPLER
                for (k = 0; k < 3; k++) if (!strncmp((const char *)t + str, name[k], len - str)) at[k] = *(const WORD *)(c + 6);
            }
        }
    }
    IDirect3DPixelShader9_Release(ps);
}

// ---- drawn ----------------------------------------------------------------------------------------------------------
#define MESH_VERTS 1400

// In place of a draw of the gun's body, with its shaders: src in that surface's space. made: with the textures above. tint: once more
// over itself, yellow.
static void DrawMesh(IDirect3DDevice9 *d, const stripvert_t *src, int nv, const WORD *ix, int nt, int made, float tint)
{
    static BYTE out[128 * MESH_VERTS];
    IDirect3DVertexDeclaration9 *decl = NULL;
    IDirect3DVertexBuffer9 *vb = NULL;
    IDirect3DIndexBuffer9 *ib = NULL;
    IDirect3DBaseTexture9 *was[3] = { NULL, NULL, NULL };
    D3DVERTEXELEMENT9 e[MAXD3DDECLLENGTH + 1];
    UINT n = MAXD3DDECLLENGTH + 1, k, off = 0, stride = 0;
    int i, c, at[3] = { -1, -1, -1 };
    tintstate_t ts;
    if (nv > MESH_VERTS || nt <= 0 || (made && !MadeTextures(d))) return;
    if (FAILED(IDirect3DDevice9_GetVertexDeclaration(d, &decl)) || !decl) return;
    if (FAILED(IDirect3DVertexDeclaration9_GetDeclaration(decl, e, &n))) n = 0;
    IDirect3DVertexDeclaration9_Release(decl);
    IDirect3DDevice9_GetStreamSource(d, 0, &vb, &off, &stride);
    IDirect3DDevice9_GetIndices(d, &ib);
    if (n > 1 && vb && stride && stride <= 128) {
        memset(out, 0, stride * nv);
        for (k = 0; k + 1 < n; k++) {
            int size = e[k].Type <= D3DDECLTYPE_FLOAT4 ? e[k].Type + 1 : 0;
            if (e[k].Stream || e[k].Offset + (size ? size : 1) * 4 > (int)stride) continue;
            for (i = 0; i < nv; i++) {
                float f[4] = { 0, 0, 0, 1 };
                BYTE *o = out + stride * i + e[k].Offset;
                switch (e[k].Usage) {
                case D3DDECLUSAGE_POSITION: memcpy(f, src[i].pos, 12); break;
                case D3DDECLUSAGE_NORMAL: memcpy(f, src[i].normal, 12); break;
                case D3DDECLUSAGE_TANGENT: memcpy(f, src[i].along, 12); break;
                case D3DDECLUSAGE_BINORMAL: memcpy(f, src[i].across, 12); break;
                case D3DDECLUSAGE_TEXCOORD: if (e[k].UsageIndex) continue; memcpy(f, src[i].uv, 8); break;
                case D3DDECLUSAGE_COLOR: break;
                default: continue;
                }
                if (e[k].Type == D3DDECLTYPE_D3DCOLOR || e[k].Type == D3DDECLTYPE_UBYTE4N) *(DWORD *)o = 0xffffffff;
                else for (c = 0; c < size; c++) ((float *)o)[c] = e[k].Usage == D3DDECLUSAGE_COLOR ? 1.0f : f[c];
            }
        }
        if (made) {
            MaterialSamplers(d, at);
            for (i = 0; i < 3; i++) if (at[i] >= 0) {
                IDirect3DDevice9_GetTexture(d, at[i], &was[i]);
                IDirect3DDevice9_SetTexture(d, at[i], (IDirect3DBaseTexture9 *)g_made[i]);
            }
        }
        o_SetRenderState(d, D3DRS_CULLMODE, D3DCULL_NONE);
        IDirect3DDevice9_DrawIndexedPrimitiveUP(d, D3DPT_TRIANGLELIST, 0, nv, nt, ix, D3DFMT_INDEX16, out, stride);
        if (tint > 0.01f && TintOn(d, tint, 0, &ts)) {
            IDirect3DDevice9_DrawIndexedPrimitiveUP(d, D3DPT_TRIANGLELIST, 0, nv, nt, ix, D3DFMT_INDEX16, out, stride);
            TintOff(d, &ts);
        }
        o_SetRenderState(d, D3DRS_CULLMODE, g_mirrorGun ? FlipCull(g_cullAsked) : g_cullAsked);
        for (i = 0; i < 3; i++) if (at[i] >= 0) {
            IDirect3DDevice9_SetTexture(d, at[i], was[i]);
            if (was[i]) IDirect3DBaseTexture9_Release(was[i]);
        }
        IDirect3DDevice9_SetStreamSource(d, 0, vb, off, stride);   // (that call forgets them)
        IDirect3DDevice9_SetIndices(d, ib);
    }
    if (vb) IDirect3DVertexBuffer9_Release(vb);
    if (ib) IDirect3DIndexBuffer9_Release(ib);
}

typedef struct { stripvert_t v[MESH_VERTS]; WORD ix[MESH_VERTS * 6]; int nv, nt; } mesh_t;

// p: x along, radius, u; turned round x.
#define LATHE_SIDES 14
static void Lathe(mesh_t *m, const float (*p)[3], int n, float vv)
{
    int i, j, e, k;
    for (i = 0; i + 1 < n; i++) {
        int first = m->nv;
        float t[2][2];   // the normal at each end: that of the step, or half way to its neighbour's where the corner is soft
        if (p[i + 1][0] == p[i][0] && p[i + 1][1] == p[i][1]) continue;
        if (first + 2 * (LATHE_SIDES + 1) > MESH_VERTS) return;
        for (e = 0; e < 2; e++) {
            float a[2] = { 0, 0 };
            for (k = 0; k < 2; k++) {
                int s = k ? (e ? i + 1 : i - 1) : i;
                float dx, dr, l;
                if (s < 0 || s + 1 >= n) continue;
                dx = p[s + 1][0] - p[s][0]; dr = p[s + 1][1] - p[s][1];
                if ((l = sqrtf(dx * dx + dr * dr)) < 1e-5f) continue;
                if (k && (-dr * a[0] + dx * a[1]) / l < 0.75f) continue;
                a[0] -= dr / l; a[1] += dx / l;
            }
            {
                float l = sqrtf(a[0] * a[0] + a[1] * a[1]);
                t[e][0] = a[0] / l; t[e][1] = a[1] / l;
            }
        }
        for (e = 0; e < 2; e++) for (j = 0; j <= LATHE_SIDES; j++) {
            stripvert_t *o = &m->v[m->nv++];
            float a = 6.2831853f * j / LATHE_SIDES, co = cosf(a), si = sinf(a);
            memset(o, 0, sizeof(*o));
            o->pos[0] = p[i + e][0]; o->pos[1] = p[i + e][1] * co; o->pos[2] = p[i + e][1] * si;
            o->normal[0] = t[e][0]; o->normal[1] = t[e][1] * co; o->normal[2] = t[e][1] * si;
            o->along[0] = t[e][1]; o->along[1] = -t[e][0] * co; o->along[2] = -t[e][0] * si;
            o->across[1] = -si; o->across[2] = co;
            o->uv[0] = p[i][2] + 0.02f + 0.4f * j / LATHE_SIDES; o->uv[1] = vv - 0.15f + 0.3f * e;
        }
        for (j = 0; j < LATHE_SIDES; j++) {
            WORD a = (WORD)(first + j), b = (WORD)(a + LATHE_SIDES + 1), *q = &m->ix[m->nt * 3];
            q[0] = a; q[1] = b; q[2] = (WORD)(a + 1); q[3] = (WORD)(a + 1); q[4] = b; q[5] = (WORD)(b + 1);
            m->nt += 2;
        }
    }
}

static void Strip(mesh_t *m, const float (*p)[2], int n, float half, float thick, float u)   // blued steel (u 0) or black
{
    int i;
    if (m->nv + n * 8 > MESH_VERTS) return;
    StripMesh(p, n, half, thick, &m->v[m->nv], &m->ix[m->nt * 3], m->nv);
    for (i = m->nv; i < m->nv + n * 8; i++) { m->v[i].uv[0] = u + 0.02f + 0.4f * (i & 7) / 8; m->v[i].uv[1] = V_STEEL + 0.1f * (i & 1); }
    m->nv += n * 8;
    m->nt += (n - 1) * 8;
}

// The vertices from first on, placed: r = where the mesh's x, y and z go, at.
static void Place(mesh_t *m, int first, const float r[3][3], const float at[3])
{
    int i, j, k;
    for (i = first; i < m->nv; i++) {
        float *f[4] = { m->v[i].pos, m->v[i].normal, m->v[i].along, m->v[i].across };
        for (k = 0; k < 4; k++) {
            float o[3];
            for (j = 0; j < 3; j++) o[j] = r[0][j] * f[k][0] + r[1][j] * f[k][1] + r[2][j] * f[k][2] + (k ? 0 : at[j]);
            memcpy(f[k], o, sizeof(o));
        }
    }
}

// Inches, as they are: the length, the rim, the case; where its shoulder begins and ends, its neck, where the case ends; the bullet,
// round-nosed or pointed.
static const struct { float len, rim, body, sh0, sh1, neck, end, bullet; int point; } g_rounds[] = {
    { 1.27f, 0.236f, 0.236f, 0.45f, 0.50f, 0.234f, 0.90f, 0.225f, 0 },     // CAL_45
    { 1.17f, 0.196f, 0.195f, 0.35f, 0.40f, 0.192f, 0.75f, 0.177f, 0 },     // CAL_9
    { 1.37f, 0.196f, 0.192f, 0.73f, 0.80f, 0.166f, 0.98f, 0.154f, 0 },     // CAL_762TT
    { 1.89f, 0.235f, 0.235f, 0.95f, 1.08f, 0.176f, 1.30f, 0.162f, 1 },     // CAL_792K
    { 1.68f, 0.180f, 0.178f, 0.60f, 0.65f, 0.170f, 1.29f, 0.154f, 0 },     // CAL_30C
    { 3.17f, 0.236f, 0.235f, 1.80f, 1.95f, 0.176f, 2.24f, 0.162f, 1 },     // CAL_792
    { 3.03f, 0.283f, 0.244f, 1.55f, 1.80f, 0.167f, 2.11f, 0.155f, 1 },     // CAL_762R
    { 3.34f, 0.236f, 0.235f, 1.95f, 2.10f, 0.169f, 2.49f, 0.154f, 1 },     // CAL_3006
    { 3.05f, 0.268f, 0.229f, 1.79f, 1.92f, 0.170f, 2.22f, 0.156f, 1 },     // CAL_303
};

static void Cartridge(mesh_t *m, int cal, float scale)   // its middle at 0, its bullet to +x
{
    float p[20][3];
    const float b = g_rounds[cal].bullet, rim = g_rounds[cal].rim, body = g_rounds[cal].body, end = g_rounds[cal].end, nose = g_rounds[cal].len - end;
    int n = 0, i;
#define RING(x, r, u) (p[n][0] = ((x) - 0.5f * g_rounds[cal].len) * scale, p[n][1] = (r) * scale, p[n][2] = (u), n++)
    RING(0.012f, 0.002f, U_COPPER);   // the primer
    RING(0.012f, 0.095f, U_BRASS);
    RING(0, 0.10f, U_BRASS);
    RING(0, rim - 0.012f, U_BRASS);
    RING(0.012f, rim, U_BRASS);
    RING(0.05f, rim, U_BRASS);
    RING(0.065f, body * 0.86f, U_BRASS);
    RING(0.09f, body * 0.86f, U_BRASS);
    RING(0.12f, body, U_BRASS);
    RING(g_rounds[cal].sh0, body * 0.97f, U_BRASS);
    RING(g_rounds[cal].sh1, g_rounds[cal].neck, U_BRASS);
    RING(end, g_rounds[cal].neck, U_BRASS);
    for (i = 0; i <= 5; i++) {
        float t = i / 5.0f, k = g_rounds[cal].point ? 0.25f : 0.35f, s = t < k ? 0 : (t - k) / (1 - k);
        RING(end + nose * t, g_rounds[cal].point ? b * (1 - 0.95f * powf(s, 1.7f)) : b * sqrtf(1 - 0.995f * s * s), U_COPPER);
    }
#undef RING
    Lathe(m, (const float (*)[3])p, n, V_ROUND);
}

static magtop_t g_magTop;
static mesh_t g_magMesh;
void Proxy_SetMagTop(const magtop_t *t)
{
    const magmouth_t *o;
    float x[3], y[3], z[3], l, r, side, drop, raked, m[3][3], at[3], hw;
    int i, k, first;
    if (!t || !t->mouth || !t->mouth->verts) { g_magTop.mouth = NULL; return; }
    g_magTop = *t;
    o = t->mouth;
    g_magMesh.nv = g_magMesh.nt = 0;
    for (l = 0, i = 0; i < 3; i++) l += o->fwd[i] * o->fwd[i];
    for (l = sqrtf(l), i = 0; i < 3; i++) x[i] = o->fwd[i] / l;
    for (i = 0; i < 3; i++) y[i] = o->up[(i + 1) % 3] * x[(i + 2) % 3] - o->up[(i + 2) % 3] * x[(i + 1) % 3];
    for (l = 0, i = 0; i < 3; i++) l += y[i] * y[i];
    for (l = sqrtf(l), i = 0; i < 3; i++) y[i] /= l;
    for (i = 0; i < 3; i++) z[i] = x[(i + 1) % 3] * y[(i + 2) % 3] - x[(i + 2) % 3] * y[(i + 1) % 3];
    memcpy(m[0], x, 12); memcpy(m[1], y, 12); memcpy(m[2], z, 12);
    hw = o->half;
    r = g_rounds[o->cal].body * o->scale;
    side = hw - 0.04f - r;   // two rows of rounds: how far each is from the middle
    side = side < 0 ? 0 : side > 0.85f * r ? 0.85f * r : side;
    drop = 2 * sqrtf(r * r - side * side);
    raked = (t->axis[0] * x[0] + t->axis[1] * x[1] + t->axis[2] * x[2]) / (t->axis[0] * z[0] + t->axis[1] * z[1] + t->axis[2] * z[2]);
    for (k = 0; k < 2 && k < t->rounds; k++) {
        float s = (t->rounds - k) & 1 ? side : -side, up = (k ? 0.7f * r - drop : 0.7f * r);
        first = g_magMesh.nv;
        Cartridge(&g_magMesh, o->cal, k && raked > 0.1f ? 0.9f * o->scale : o->scale);   // (a pistol's magazine is only just long enough)
        for (i = 0; i < 3; i++) at[i] = o->at[i] + y[i] * s + z[i] * up;
        if (k) for (i = 0; i < 3; i++) at[i] -= x[i] * 0.75f * drop * raked;   // the lower one follows a raked magazine: its tip came out of the front
        Place(&g_magMesh, first, (const float (*)[3])m, at);
    }
    {   // the lips, over the case
        const float back = -0.5f * g_rounds[o->cal].len * o->scale, len = 0.62f * g_rounds[o->cal].end * o->scale, in = hw - 0.02f;
        float a[5][2] = { { in, -0.12f }, { in, 0.75f * r }, { in - 0.10f * r, 1.15f * r }, { in - 0.32f * r, 1.42f * r }, { in - 0.62f * r, 1.55f * r } }, turn[3][3];
        for (k = 0; k < 2; k++) {
            float p[5][2];
            for (i = 0; i < 5; i++) { p[i][0] = k ? -a[i][0] : a[i][0]; p[i][1] = a[i][1]; }
            first = g_magMesh.nv;
            Strip(&g_magMesh, (const float (*)[2])p, 5, 0.5f * len, 0.04f, 0);
            memcpy(turn[0], y, 12);   // the strip's x is across the magazine, its width along it
            memcpy(turn[1], x, 12);
            memcpy(turn[2], z, 12);
            for (i = 0; i < 3; i++) at[i] = o->at[i] + x[i] * (back + 0.06f * o->scale + 0.5f * len);
            Place(&g_magMesh, first, (const float (*)[3])turn, at);
        }
    }
    {   // from the magazine's bone to the gun's
        float q[3][3];
        for (i = 0; i < 3; i++) { for (k = 0; k < 3; k++) q[k][i] = t->m[i][k]; at[i] = t->m[i][3]; }
        Place(&g_magMesh, 0, (const float (*)[3])q, at);
    }
}

// The Bren's: it stands out of the right side, in its slot below the magazine, and stays forward as the gun fires. at: forward.
static struct { int verts; float pull, tint, at[3], travel; } g_handle;
void Proxy_SetHandle(int verts, const float at[3], float travel, float pull, float tint)
{
    g_handle.verts = verts;
    if (!verts) return;
    memcpy(g_handle.at, at, sizeof(g_handle.at));
    g_handle.travel = travel;
    g_handle.pull = pull;
    g_handle.tint = tint;
}

static void Handle(IDirect3DDevice9 *d)
{
    static const float bar[8][3] = { { 0, 0.13f, 0 }, { 0.42f, 0.115f, 0 }, { 0.60f, 0.13f, 0 }, { 0.72f, 0.20f, 0 }, { 0.92f, 0.24f, 0 }, { 1.12f, 0.215f, 0 }, { 1.22f, 0.14f, 0 }, { 1.25f, 0.002f, 0 } };
    static const float flat[3][3] = { { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } };    // a strip along the gun, its width up, its face to the right
    static const float out[3][3] = { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } };
    static mesh_t slot, m;
    float p[2][2] = { { 0, 0 }, { 0, 0 } }, at[3], tint = g_handle.tint;
    slot.nv = slot.nt = 0;
    p[0][0] = -g_handle.travel - 0.75f; p[1][0] = 0.55f;
    Strip(&slot, (const float (*)[2])p, 2, 0.125f, 0.03f, 0.5f);
    Place(&slot, 0, flat, g_handle.at);
    DrawMesh(d, slot.v, slot.nv, slot.ix, slot.nt, 1, 0);
    m.nv = m.nt = 0;
    memcpy(at, g_handle.at, sizeof(at));
    at[0] -= g_handle.pull;
    at[1] -= 0.07f;
    p[0][0] = -0.75f; p[1][0] = 0.45f;   // the slide it is on
    Strip(&m, (const float (*)[2])p, 2, 0.17f, 0.12f, 0);
    Place(&m, 0, flat, at);
    slot.nv = m.nv;
    Lathe(&m, bar, 8, V_STEEL);
    Place(&m, slot.nv, out, at);
    DrawMesh(d, m.v, m.nv, m.ix, m.nt, 1, tint);
}

static void MadeParts(IDirect3DDevice9 *d, int verts)
{
    if (g_magTop.mouth && g_magTop.mouth->verts == verts) DrawMesh(d, g_magMesh.v, g_magMesh.nv, g_magMesh.ix, g_magMesh.nt, 1, 0);
    if (g_handle.verts == verts) Handle(d);
}
