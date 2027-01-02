// d3d9_proxy: the d3d9.dll next to CoD2SP_s.exe. The game and its renderer (gfx_d3d_x86_s.dll)
// import Direct3DCreate9 from "d3d9.dll", so this file is loaded instead of the system one.
//
// The headset images are D3D11 textures (OpenXR has no D3D9 binding) shared with the game's
// device, which only a D3D9Ex device can open. So Direct3DCreate9 hands the game an IDirect3D9Ex
// and CreateDevice makes a D3D9Ex device. D3D9Ex has no managed pool: managed resources are made
// in the default pool, textures as dynamic so the game can still lock them (D3D9Ex devices are
// never lost, so nothing has to be restored after a Reset).
//
// Hooks are vtable patches on the system's objects (one device per process).
#define _CRT_SECURE_NO_WARNINGS
#include <intrin.h>
#include "cod2_vr.h"
#include "controls.h"
#include <stdio.h>

typedef IDirect3D9 *(WINAPI *PFN_Direct3DCreate9)(UINT);
typedef HRESULT (WINAPI *PFN_Direct3DCreate9Ex)(UINT, IDirect3D9Ex **);

static HMODULE               g_sys;
static PFN_Direct3DCreate9   real_Create9;
static PFN_Direct3DCreate9Ex real_Create9Ex;
static FARPROC               real_perf[7];
static const char           *perfNames[7] = { "D3DPERF_BeginEvent", "D3DPERF_EndEvent", "D3DPERF_SetMarker",
                                              "D3DPERF_SetRegion", "D3DPERF_QueryRepeatFrame",
                                              "D3DPERF_SetOptions", "D3DPERF_GetStatus" };

IDirect3DDevice9Ex *g_dev;
IDirect3D9Ex       *g_d3d;
UINT                g_adapter;
int                 g_useEx = 1;     // [Proxy] D3D9Ex in cod2_vr.ini (0 = plain passthrough, no headset)

static void Patch(void **slot, void *hook, void **orig)
{
    DWORD old;
    if (*slot == hook) return;
    if (orig && !*orig) *orig = *slot;
    VirtualProtect(slot, sizeof(void *), PAGE_EXECUTE_READWRITE, &old);
    *slot = hook;
    VirtualProtect(slot, sizeof(void *), old, &old);
}

// ---------------------------------------------------------------------------
// Device: managed pool -> default pool
// ---------------------------------------------------------------------------
typedef HRESULT (STDMETHODCALLTYPE *PFN_CreateTexture)(IDirect3DDevice9 *, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture9 **, HANDLE *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_CreateVolumeTexture)(IDirect3DDevice9 *, UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DVolumeTexture9 **, HANDLE *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_CreateCubeTexture)(IDirect3DDevice9 *, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DCubeTexture9 **, HANDLE *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_CreateVertexBuffer)(IDirect3DDevice9 *, UINT, DWORD, DWORD, D3DPOOL, IDirect3DVertexBuffer9 **, HANDLE *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_CreateIndexBuffer)(IDirect3DDevice9 *, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DIndexBuffer9 **, HANDLE *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_Reset)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_DevPresent)(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
typedef HRESULT (STDMETHODCALLTYPE *PFN_ScPresent)(IDirect3DSwapChain9 *, const RECT *, const RECT *, HWND, const RGNDATA *, DWORD);
typedef HRESULT (STDMETHODCALLTYPE *PFN_CreateDevice)(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
typedef HRESULT (STDMETHODCALLTYPE *PFN_SetRenderState)(IDirect3DDevice9 *, D3DRENDERSTATETYPE, DWORD);
typedef HRESULT (STDMETHODCALLTYPE *PFN_SetViewport)(IDirect3DDevice9 *, const D3DVIEWPORT9 *);

static PFN_CreateTexture       o_CreateTexture;
static PFN_CreateVolumeTexture o_CreateVolumeTexture;
static PFN_CreateCubeTexture   o_CreateCubeTexture;
static PFN_CreateVertexBuffer  o_CreateVertexBuffer;
static PFN_CreateIndexBuffer   o_CreateIndexBuffer;
static PFN_Reset               o_Reset;
static PFN_DevPresent          o_DevPresent;
static PFN_ScPresent           o_ScPresent;
static PFN_CreateDevice        o_CreateDevice;
static PFN_SetRenderState      o_SetRenderState;
static PFN_SetViewport         o_SetViewport;
static int                     g_convFails;

static DWORD TexUsage(DWORD usage) { return (usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL)) ? usage : usage | D3DUSAGE_DYNAMIC; }

static void ConvFailed(const char *what, HRESULT hr, UINT w, UINT h, DWORD usage, D3DFORMAT fmt)
{
    if (g_convFails++ < 20) Log("%s %ux%u usage %08x format %d in the default pool failed (%08x)", what, w, h, usage, fmt, hr);
}

static HRESULT STDMETHODCALLTYPE hk_CreateTexture(IDirect3DDevice9 *d, UINT w, UINT h, UINT levels, DWORD usage,
                                                  D3DFORMAT fmt, D3DPOOL pool, IDirect3DTexture9 **out, HANDLE *share)
{
    HRESULT hr;
    if (pool != D3DPOOL_MANAGED) return o_CreateTexture(d, w, h, levels, usage, fmt, pool, out, share);
    hr = o_CreateTexture(d, w, h, levels, TexUsage(usage), fmt, D3DPOOL_DEFAULT, out, share);
    if (FAILED(hr)) ConvFailed("texture", hr, w, h, usage, fmt);
    return hr;
}

static HRESULT STDMETHODCALLTYPE hk_CreateVolumeTexture(IDirect3DDevice9 *d, UINT w, UINT h, UINT depth, UINT levels, DWORD usage,
                                                        D3DFORMAT fmt, D3DPOOL pool, IDirect3DVolumeTexture9 **out, HANDLE *share)
{
    HRESULT hr;
    if (pool != D3DPOOL_MANAGED) return o_CreateVolumeTexture(d, w, h, depth, levels, usage, fmt, pool, out, share);
    hr = o_CreateVolumeTexture(d, w, h, depth, levels, TexUsage(usage), fmt, D3DPOOL_DEFAULT, out, share);
    if (FAILED(hr)) ConvFailed("volume texture", hr, w, h, usage, fmt);
    return hr;
}

static HRESULT STDMETHODCALLTYPE hk_CreateCubeTexture(IDirect3DDevice9 *d, UINT size, UINT levels, DWORD usage,
                                                      D3DFORMAT fmt, D3DPOOL pool, IDirect3DCubeTexture9 **out, HANDLE *share)
{
    HRESULT hr;
    if (pool != D3DPOOL_MANAGED) return o_CreateCubeTexture(d, size, levels, usage, fmt, pool, out, share);
    hr = o_CreateCubeTexture(d, size, levels, TexUsage(usage), fmt, D3DPOOL_DEFAULT, out, share);
    if (FAILED(hr)) ConvFailed("cube texture", hr, size, size, usage, fmt);
    return hr;
}

static HRESULT STDMETHODCALLTYPE hk_CreateVertexBuffer(IDirect3DDevice9 *d, UINT len, DWORD usage, DWORD fvf, D3DPOOL pool,
                                                       IDirect3DVertexBuffer9 **out, HANDLE *share)
{
    HRESULT hr;
    if (pool != D3DPOOL_MANAGED) return o_CreateVertexBuffer(d, len, usage, fvf, pool, out, share);
    hr = o_CreateVertexBuffer(d, len, usage, fvf, D3DPOOL_DEFAULT, out, share);
    if (FAILED(hr)) ConvFailed("vertex buffer", hr, len, 1, usage, 0);
    return hr;
}

static HRESULT STDMETHODCALLTYPE hk_CreateIndexBuffer(IDirect3DDevice9 *d, UINT len, DWORD usage, D3DFORMAT fmt, D3DPOOL pool,
                                                      IDirect3DIndexBuffer9 **out, HANDLE *share)
{
    HRESULT hr;
    if (pool != D3DPOOL_MANAGED) return o_CreateIndexBuffer(d, len, usage, fmt, pool, out, share);
    hr = o_CreateIndexBuffer(d, len, usage, fmt, D3DPOOL_DEFAULT, out, share);
    if (FAILED(hr)) ConvFailed("index buffer", hr, len, 1, usage, fmt);
    return hr;
}

static HRESULT STDMETHODCALLTYPE hk_Reset(IDirect3DDevice9 *d, D3DPRESENT_PARAMETERS *pp)
{
    HRESULT hr = o_Reset(d, pp);
    Log("Reset %ux%u windowed %d: %08x", pp->BackBufferWidth, pp->BackBufferHeight, pp->Windowed, hr);
    if (SUCCEEDED(hr)) VR_DeviceReset(pp);
    return hr;
}

// The whole present runs on the mod's big stack (VR_RunOnBigStack): the mod's frame work, and the game's present with the
// driver and whatever else hooks it (the Steam overlay, recording and FPS overlays). The game's threads have 64 KB of stack.
static struct { IDirect3DDevice9 *d; IDirect3DSwapChain9 *sc; const RECT *s, *dst; HWND w; const RGNDATA *r; DWORD f; HRESULT hr; } g_pr;

static void DevPresentWork(void)
{
    VR_BeforePresent();
    g_pr.hr = o_DevPresent(g_pr.d, g_pr.s, g_pr.dst, g_pr.w, g_pr.r);
    VR_AfterPresent();
}

static void ScPresentWork(void)
{
    VR_BeforePresent();
    g_pr.hr = o_ScPresent(g_pr.sc, g_pr.s, g_pr.dst, g_pr.w, g_pr.r, g_pr.f);
    VR_AfterPresent();
}

// A present that comes back into these hooks while one is running (another program hooked into the present calling the
// device's present again) is passed straight to the original, without the mod's work: logged once, with the caller.
// One level only: the Steam overlay (gameoverlayrenderer.dll+7a464, a player's v1.0.4 log) calls the swap chain's Present
// from inside the present, and passing it on came back to the overlay again, without end (the stack overflowed). A
// present nested twice is answered D3D_OK without calling anything: the headset's images do not go through the window's
// present, only the monitor's copy can miss a frame.
static int g_presentDepth;
static LONG g_presentCut;

static void NestedPresent(const char *which, void *caller)
{
    static int logged;
    HMODULE m = NULL;
    char mod[MAX_PATH] = "?";
    if (logged++) return;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)caller, &m) && m)
        GetModuleFileNameA(m, mod, sizeof(mod));
    Log("present: %s called again inside a present, from %s+%lx (passed on once; deeper calls answered at once)", which,
        strrchr(mod, '\\') ? strrchr(mod, '\\') + 1 : mod, m ? (unsigned long)((BYTE *)caller - (BYTE *)m) : 0ul);
}

static HRESULT STDMETHODCALLTYPE hk_DevPresent(IDirect3DDevice9 *d, const RECT *s, const RECT *dst, HWND w, const RGNDATA *r)
{
    HRESULT hr;
    if (g_presentDepth >= 2) { if (InterlockedIncrement(&g_presentCut) == 1) Log("present: a present loop cut (the device's Present)"); return D3D_OK; }
    if (g_presentDepth) {
        NestedPresent("the device's Present", _ReturnAddress());
        g_presentDepth++;
        hr = o_DevPresent(d, s, dst, w, r);
        g_presentDepth--;
        return hr;
    }
    g_presentDepth++;
    g_pr.d = d; g_pr.s = s; g_pr.dst = dst; g_pr.w = w; g_pr.r = r;
    VR_RunOnBigStack(DevPresentWork);
    hr = g_pr.hr;
    g_presentDepth--;
    return hr;
}

static HRESULT STDMETHODCALLTYPE hk_ScPresent(IDirect3DSwapChain9 *sc, const RECT *s, const RECT *dst, HWND w, const RGNDATA *r, DWORD f)
{
    HRESULT hr;
    if (g_presentDepth >= 2) { if (InterlockedIncrement(&g_presentCut) == 1) Log("present: a present loop cut (the swap chain's Present)"); return D3D_OK; }
    if (g_presentDepth) {
        NestedPresent("the swap chain's Present", _ReturnAddress());
        g_presentDepth++;
        hr = o_ScPresent(sc, s, dst, w, r, f);
        g_presentDepth--;
        return hr;
    }
    g_presentDepth++;
    g_pr.sc = sc; g_pr.s = s; g_pr.dst = dst; g_pr.w = w; g_pr.r = r; g_pr.f = f;
    VR_RunOnBigStack(ScPresentWork);
    hr = g_pr.hr;
    g_presentDepth--;
    return hr;
}

// The gun drawn mirrored (a left-handed player's: Proxy_SetMirrorGun). A mirrored model's triangles wind the other way, so
// while the backend draws the view weapon its cull mode is flipped. The view weapon is what the renderer draws with the depth
// range 0 .. 0.2 (its RB_SetDepthRange 0x1003ec50, for entities with render flag 0x08 - the first-person weapon - sets the
// viewport's MaxZ to 0.2 and calls SetViewport), so the viewport tells when that pass starts and ends.
static int   g_mirrorGun, g_gunPass;
static float g_hullMin, g_gunMax;   // (Proxy_SetHullDepth)
static DWORD g_cullAsked = D3DCULL_CCW;   // what the renderer last set
static IDirect3DDevice9 *g_cullDev;

static DWORD FlipCull(DWORD c) { return c == D3DCULL_CW ? D3DCULL_CCW : c == D3DCULL_CCW ? D3DCULL_CW : c; }

static HRESULT STDMETHODCALLTYPE hk_SetRenderState(IDirect3DDevice9 *d, D3DRENDERSTATETYPE s, DWORD v)
{
    if (s == D3DRS_CULLMODE) {
        g_cullAsked = v;
        g_cullDev = d;
        if (g_mirrorGun && g_gunPass) v = FlipCull(v);
    }
    return o_SetRenderState(d, s, v);
}

static int g_gunInWorld;
void Proxy_SetGunInWorld(int on) { g_gunInWorld = on; }
void Proxy_SetHullDepth(float hullMin, float gunMax) { g_hullMin = hullMin; g_gunMax = gunMax; }

static HRESULT STDMETHODCALLTYPE hk_SetViewport(IDirect3DDevice9 *d, const D3DVIEWPORT9 *vp)
{
    int gun = vp && vp->MinZ == 0.0f && vp->MaxZ > 0.15f && vp->MaxZ < 0.25f;
    D3DVIEWPORT9 own;
    HRESULT hr;
    if (g_gunMax > 0 && vp && vp->MinZ == 0.0f && (gun || vp->MaxZ == 0.5f)) {
        own = *vp;
        if (gun) own.MaxZ = g_gunMax; else own.MinZ = g_hullMin;
        vp = &own;
    } else if (gun && g_gunInWorld) { own = *vp; own.MaxZ = 1.0f; vp = &own; }
    hr = o_SetViewport(d, vp);
    g_cullDev = d;
    if (gun != g_gunPass) {
        g_gunPass = gun;
        if (g_mirrorGun) o_SetRenderState(d, D3DRS_CULLMODE, gun ? FlipCull(g_cullAsked) : g_cullAsked);   // the pass's cull, at once
    }
    return hr;
}

typedef HRESULT (STDMETHODCALLTYPE *PFN_DIP)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
static PFN_DIP o_DrawIndexedPrimitive;
// The gun reloaded by hand has no inside: through the ejection port, slide back, one saw the world behind it. Its own
// surfaces (told from the arms' by their number of vertices, Proxy_SetTwoSidedGun) are drawn from both sides, so that the
// far wall of the slide closes the view. The arms keep their cull: a sleeve open near the eye must not show its inside.
static const int *g_twoSided;   // vertex counts, 0 at the end; NULL = off

typedef struct { DWORD rs[9], ts[6]; IDirect3DPixelShader9 *ps; } tintstate_t;

// A part to be taken blinks (Proxy_SetTint): its triangles once more over themselves, in one colour.
static const tintpart_t *g_tint;
static float g_tintAlpha;
static int   g_tintThrough;

static const struct { D3DRENDERSTATETYPE s; DWORD v; } g_tintRs[9] = {
    { D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_SRCBLEND, D3DBLEND_SRCALPHA }, { D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA },
    { D3DRS_BLENDOP, D3DBLENDOP_ADD }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL },
    { D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_TEXTUREFACTOR, 0 },
};
static const struct { DWORD stage; D3DTEXTURESTAGESTATETYPE s; DWORD v; } g_tintTs[6] = {
    { 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1 }, { 0, D3DTSS_COLORARG1, D3DTA_TFACTOR }, { 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1 },
    { 0, D3DTSS_ALPHAARG1, D3DTA_TFACTOR }, { 1, D3DTSS_COLOROP, D3DTOP_DISABLE }, { 1, D3DTSS_ALPHAOP, D3DTOP_DISABLE },
};

static int TintOn(IDirect3DDevice9 *d, float alpha, int through, tintstate_t *was)
{
    DWORD blend = 0;
    int i;
    IDirect3DDevice9_GetRenderState(d, D3DRS_ALPHABLENDENABLE, &blend);
    if (blend) return 0;   // a light's pass over the first one: once is enough
    was->ps = NULL;
    IDirect3DDevice9_GetPixelShader(d, &was->ps);
    for (i = 0; i < 9; i++) {
        D3DRENDERSTATETYPE s = g_tintRs[i].s;
        IDirect3DDevice9_GetRenderState(d, s, &was->rs[i]);
        o_SetRenderState(d, s, s == D3DRS_ZFUNC && through ? D3DCMP_ALWAYS : s == D3DRS_TEXTUREFACTOR ? (DWORD)(alpha * 255) << 24 | 0xffd010 : g_tintRs[i].v);
    }
    for (i = 0; i < 6; i++) {
        IDirect3DDevice9_GetTextureStageState(d, g_tintTs[i].stage, g_tintTs[i].s, &was->ts[i]);
        IDirect3DDevice9_SetTextureStageState(d, g_tintTs[i].stage, g_tintTs[i].s, g_tintTs[i].v);
    }
    IDirect3DDevice9_SetPixelShader(d, NULL);
    return 1;
}

static void TintOff(IDirect3DDevice9 *d, const tintstate_t *was)
{
    int i;
    for (i = 0; i < 9; i++) o_SetRenderState(d, g_tintRs[i].s, was->rs[i]);
    for (i = 0; i < 6; i++) IDirect3DDevice9_SetTextureStageState(d, g_tintTs[i].stage, g_tintTs[i].s, was->ts[i]);
    IDirect3DDevice9_SetPixelShader(d, was->ps);
    if (was->ps) IDirect3DPixelShader9_Release(was->ps);
}

static void Tint(IDirect3DDevice9 *d, D3DPRIMITIVETYPE type, INT base, UINT minV, UINT numV, UINT start, UINT prims)
{
    const tintpart_t *p;
    tintstate_t was;
    int begun = 0;
    if (type != D3DPT_TRIANGLELIST) return;
    for (p = g_tint; p->verts; p++) {
        if (p->verts != (int)numV || p->first + p->tris > (int)prims) continue;
        if (!begun && !TintOn(d, g_tintAlpha, g_tintThrough, &was)) return;
        begun = 1;
        o_DrawIndexedPrimitive(d, type, base, minV, numV, start + 3 * p->first, p->tris);
    }
    if (begun) TintOff(d, &was);
}

void Proxy_SetTint(const tintpart_t *parts, float alpha, int through)
{
    g_tintThrough = through;
    g_tintAlpha = alpha < 0 ? 0 : alpha > 1 ? 1 : alpha;
    g_tint = alpha > 0.01f ? parts : NULL;
}

// A cartridge, for the models that have none of their own: turned round x, its middle at 0, its texture that of one round seen from
// the side in the Mosin-Nagant's clip (viewmodel_kar98_ammo).
#define ROUND_RINGS 7
#define ROUND_SIDES 10
static int RoundMesh(IDirect3DDevice9 *d, UINT stride, BYTE *v, WORD *ix)
{
    static const float ring[ROUND_RINGS][4] = {   // x, radius, u, how much the normal leans forward
        { -1.31f, 0.01f, 0.99f, -1.0f }, { -1.31f, 0.17f, 0.99f, -0.2f }, { 0.30f, 0.16f, 0.36f, 0.05f }, { 0.48f, 0.115f, 0.30f, 0.3f },
        { 0.72f, 0.11f, 0.24f, 0.05f }, { 1.05f, 0.075f, 0.12f, 0.2f }, { 1.32f, 0.012f, 0.01f, 0.6f } };
    IDirect3DVertexDeclaration9 *decl = NULL;
    D3DVERTEXELEMENT9 e[MAXD3DDECLLENGTH + 1];
    UINT n = MAXD3DDECLLENGTH + 1, k;
    int i, j, c;
    if (stride > 128 || FAILED(IDirect3DDevice9_GetVertexDeclaration(d, &decl)) || !decl) return 0;
    if (FAILED(IDirect3DVertexDeclaration9_GetDeclaration(decl, e, &n))) n = 0;
    IDirect3DVertexDeclaration9_Release(decl);
    memset(v, 0, stride * ROUND_RINGS * (ROUND_SIDES + 1));
    for (k = 0; k + 1 < n; k++) {
        int size = e[k].Type <= D3DDECLTYPE_FLOAT4 ? e[k].Type + 1 : 0;
        if (e[k].Stream || e[k].Offset + (size ? size : 1) * 4 > (int)stride) continue;
        for (i = 0; i < ROUND_RINGS; i++) for (j = 0; j <= ROUND_SIDES; j++) {
            float a = 6.2831853f * j / ROUND_SIDES, co = cosf(a), si = sinf(a), s = sqrtf(1 - ring[i][3] * ring[i][3]), f[4] = { 0, 0, 0, 1 };
            BYTE *at = v + stride * (i * (ROUND_SIDES + 1) + j) + e[k].Offset;
            switch (e[k].Usage) {
            case D3DDECLUSAGE_POSITION: f[0] = ring[i][0]; f[1] = ring[i][1] * co; f[2] = ring[i][1] * si; break;
            case D3DDECLUSAGE_NORMAL: f[0] = ring[i][3]; f[1] = s * co; f[2] = s * si; break;
            case D3DDECLUSAGE_TANGENT: f[0] = -1; break;
            case D3DDECLUSAGE_BINORMAL: f[1] = -si; f[2] = co; break;
            case D3DDECLUSAGE_TEXCOORD:
                if (e[k].UsageIndex) continue;
                f[0] = ring[i][2]; f[1] = 0.15f + 0.045f * co;
                break;
            case D3DDECLUSAGE_COLOR: break;
            default: continue;
            }
            if (e[k].Type == D3DDECLTYPE_D3DCOLOR || e[k].Type == D3DDECLTYPE_UBYTE4N) *(DWORD *)at = 0xffffffff;
            else for (c = 0; c < size; c++) ((float *)at)[c] = e[k].Usage == D3DDECLUSAGE_COLOR ? 1.0f : f[c];
        }
    }
    for (i = 0; i < ROUND_RINGS - 1; i++) for (j = 0; j < ROUND_SIDES; j++) {
        WORD a = (WORD)(i * (ROUND_SIDES + 1) + j), b = (WORD)(a + ROUND_SIDES + 1);
        *ix++ = a; *ix++ = b; *ix++ = (WORD)(a + 1);
        *ix++ = (WORD)(a + 1); *ix++ = b; *ix++ = (WORD)(b + 1);
    }
    return n > 1;
}

static guncopies_t g_copies;
void Proxy_SetCopies(const guncopies_t *c)
{
    if (c) g_copies = *c;
    else g_copies.verts = 0;
}

// The vertex shader takes a one-bone surface from its bone's space: to the screen (c0..c3), to the world (c4..c6), to the eye (c8..c10).
static HRESULT Copies(IDirect3DDevice9 *d, D3DPRIMITIVETYPE type, INT base, UINT minV, UINT numV, UINT start, UINT prims)
{
    static BYTE mesh[128 * ROUND_RINGS * (ROUND_SIDES + 1)];
    static WORD ix[6 * (ROUND_RINGS - 1) * ROUND_SIDES];
    float was[11][4], c[11][4];
    IDirect3DVertexBuffer9 *vb = NULL;
    IDirect3DIndexBuffer9 *ib = NULL;
    UINT off = 0, stride = 0;
    HRESULT hr = D3D_OK;
    int i, r, j;
    if (!g_copies.skip) hr = o_DrawIndexedPrimitive(d, type, base, minV, numV, start, prims);
    if (g_copies.n <= 0 || FAILED(IDirect3DDevice9_GetVertexShaderConstantF(d, 0, was[0], 11))) return hr;
    if (g_copies.own) {
        IDirect3DDevice9_GetStreamSource(d, 0, &vb, &off, &stride);
        IDirect3DDevice9_GetIndices(d, &ib);
        if (!vb || !RoundMesh(d, stride, mesh, ix)) goto done;
    }
    for (i = 0; i < g_copies.n; i++) {
        memcpy(c, was, sizeof(c));
        for (r = 0; r < 11; r++) {
            if (r == 7) continue;
            for (j = 0; j < 4; j++)
                c[r][j] = was[r][0] * g_copies.m[i][0][j] + was[r][1] * g_copies.m[i][1][j] + was[r][2] * g_copies.m[i][2][j] + (j == 3 ? was[r][3] : 0);
        }
        IDirect3DDevice9_SetVertexShaderConstantF(d, 0, c[0], 11);
        if (g_copies.own) IDirect3DDevice9_DrawIndexedPrimitiveUP(d, D3DPT_TRIANGLELIST, 0, ROUND_RINGS * (ROUND_SIDES + 1), 2 * (ROUND_RINGS - 1) * ROUND_SIDES,
                                                                  ix, D3DFMT_INDEX16, mesh, stride);
        else o_DrawIndexedPrimitive(d, type, base, minV, numV, start, prims);
    }
    IDirect3DDevice9_SetVertexShaderConstantF(d, 0, was[0], 11);
done:
    if (g_copies.own) {   // (that call forgets them)
        IDirect3DDevice9_SetStreamSource(d, 0, vb, off, stride);
        IDirect3DDevice9_SetIndices(d, ib);
        if (vb) IDirect3DVertexBuffer9_Release(vb);
        if (ib) IDirect3DIndexBuffer9_Release(ib);
    }
    return hr;
}

// A part of the gun's surface that is no bone of its own, drawn back along the gun (Proxy_SetLever).
static const tintpart_t *g_lever;
static float g_leverPull;
void Proxy_SetLever(const tintpart_t *parts, float pull) { g_lever = pull > 0.01f ? parts : NULL; g_leverPull = pull; }

static HRESULT Lever(IDirect3DDevice9 *d, D3DPRIMITIVETYPE type, INT base, UINT minV, UINT numV, UINT start, UINT prims)
{
    const tintpart_t *p;
    float was[11][4], c[11][4];
    UINT from = 0;
    HRESULT hr = D3D_OK;
    int r;
    for (p = g_lever; p->verts; p++) {   // all the others
        if (p->first > (int)from) hr = o_DrawIndexedPrimitive(d, type, base, minV, numV, start + 3 * from, p->first - from);
        from = p->first + p->tris;
    }
    if (from < prims) hr = o_DrawIndexedPrimitive(d, type, base, minV, numV, start + 3 * from, prims - from);
    if (FAILED(IDirect3DDevice9_GetVertexShaderConstantF(d, 0, was[0], 11))) return hr;
    memcpy(c, was, sizeof(c));
    for (r = 0; r < 11; r++) if (r != 7) c[r][3] -= was[r][0] * g_leverPull;   // (Copies)
    IDirect3DDevice9_SetVertexShaderConstantF(d, 0, c[0], 11);
    for (p = g_lever; p->verts; p++) o_DrawIndexedPrimitive(d, type, base, minV, numV, start + 3 * p->first, p->tris);
    IDirect3DDevice9_SetVertexShaderConstantF(d, 0, was[0], 11);
    return hr;
}

static int IsLever(D3DPRIMITIVETYPE type, UINT numV, UINT prims)
{
    const tintpart_t *p = g_gunPass ? g_lever : NULL;
    if (!p || type != D3DPT_TRIANGLELIST || p->verts != (int)numV) return 0;
    while (p[1].verts) p++;
    return p->first + p->tris <= (int)prims;
}

#include "magmesh.h"

// The Kar98k's trigger and its guard, two bent strips of metal in the j_gun's frame: x, z along each; its middle at y = 0. Their
// texture is that of the receiver's edge (weapon_kar98_c).
#define GUARD_N 10
#define TRIGGER_N 5
#define STRIP_VERTS ((GUARD_N + TRIGGER_N) * 8)
#define STRIP_TRIS ((GUARD_N + TRIGGER_N - 2) * 8)
static int g_trigger;
void Proxy_SetTrigger(int verts) { g_trigger = verts; }

static void Trigger(IDirect3DDevice9 *d)
{
    static const float guard[GUARD_N][2] = { { -8.15f, -1.40f }, { -8.02f, -1.95f }, { -7.76f, -2.36f }, { -7.35f, -2.63f }, { -6.80f, -2.75f },
                                             { -6.10f, -2.75f }, { -5.56f, -2.60f }, { -5.22f, -2.26f }, { -5.04f, -1.78f }, { -4.92f, -1.15f } };
    static const float trigger[TRIGGER_N][2] = { { -6.60f, -1.15f }, { -6.66f, -1.50f }, { -6.68f, -1.80f }, { -6.62f, -2.08f }, { -6.46f, -2.34f } };
    static stripvert_t src[STRIP_VERTS];
    static WORD ix[STRIP_TRIS * 3];
    static int made;
    if (!made) {
        made = 1;
        StripMesh(guard, GUARD_N, 0.20f, 0.10f, src, ix, 0);
        StripMesh(trigger, TRIGGER_N, 0.10f, 0.13f, src + GUARD_N * 8, ix + (GUARD_N - 1) * 24, GUARD_N * 8);
    }
    DrawMesh(d, src, STRIP_VERTS, ix, STRIP_TRIS, 0, 0);
}

// A surface of the view weapon drawn smaller, about its bone (the binoculars, for the eyes' distance). Its bone's matrices as in Copies.
static int   g_scaleVerts;
static float g_scale = 1;
static const gunfront_t *g_fronts;
void Proxy_SetScale(int verts, float scale, const gunfront_t *fronts) { g_scaleVerts = verts; g_scale = scale; g_fronts = fronts; }

// A hollow part's front: the part once more, turned back to front and nearly flat on its own open edge. So its back closes it, whatever its outline.
#define FRONT_FLAT 0.05f

static HRESULT Scaled(IDirect3DDevice9 *d, D3DPRIMITIVETYPE type, INT base, UINT minV, UINT numV, UINT start, UINT prims)
{
    float was[11][4], c[11][4];
    const gunfront_t *f;
    HRESULT hr;
    int r, j;
    if (FAILED(IDirect3DDevice9_GetVertexShaderConstantF(d, 0, was[0], 11))) return o_DrawIndexedPrimitive(d, type, base, minV, numV, start, prims);
    memcpy(c, was, sizeof(c));
    for (r = 0; r < 11; r++) if (r != 7) for (j = 0; j < 3; j++) c[r][j] *= g_scale;
    IDirect3DDevice9_SetVertexShaderConstantF(d, 0, c[0], 11);
    o_SetRenderState(d, D3DRS_CULLMODE, D3DCULL_NONE);   // the inner walls of its tubes too
    hr = o_DrawIndexedPrimitive(d, type, base, minV, numV, start, prims);
    for (f = g_fronts; f && f->tris && type == D3DPT_TRIANGLELIST && f->first + f->tris <= (int)prims; f++) {
        if (f == g_fronts || f->x != f[-1].x) {
            for (r = 0; r < 11; r++) if (r != 7) {
                c[r][0] = -FRONT_FLAT * g_scale * was[r][0];
                c[r][3] = was[r][3] + (1 + FRONT_FLAT) * f->x * g_scale * was[r][0];
            }
            IDirect3DDevice9_SetVertexShaderConstantF(d, 0, c[0], 11);
        }
        o_DrawIndexedPrimitive(d, type, base, minV, numV, start + 3 * f->first, f->tris);
    }
    o_SetRenderState(d, D3DRS_CULLMODE, g_mirrorGun ? FlipCull(g_cullAsked) : g_cullAsked);
    IDirect3DDevice9_SetVertexShaderConstantF(d, 0, was[0], 11);
    return hr;
}

static int g_lensPass;
static HRESULT STDMETHODCALLTYPE hk_DrawIndexedPrimitive(IDirect3DDevice9 *d, D3DPRIMITIVETYPE type, INT base, UINT minV, UINT numV, UINT start, UINT prims)
{
    const int *n = g_gunPass ? g_twoSided : NULL;
    HRESULT hr;
    if (g_lensPass && g_gunPass) return D3D_OK;
    if (g_gunPass && g_scaleVerts && g_scaleVerts == (int)numV) return Scaled(d, type, base, minV, numV, start, prims);
    if (g_gunPass && g_trigger && g_trigger == (int)numV) Trigger(d);
    if (g_gunPass) MadeParts(d, (int)numV);
    if (g_gunPass && g_copies.verts && g_copies.verts == (int)numV) {
        o_SetRenderState(d, D3DRS_CULLMODE, D3DCULL_NONE);
        hr = Copies(d, type, base, minV, numV, start, prims);
        o_SetRenderState(d, D3DRS_CULLMODE, g_mirrorGun ? FlipCull(g_cullAsked) : g_cullAsked);
        return hr;
    }
    if (IsLever(type, numV, prims)) {
        o_SetRenderState(d, D3DRS_CULLMODE, D3DCULL_NONE);
        hr = Lever(d, type, base, minV, numV, start, prims);
        o_SetRenderState(d, D3DRS_CULLMODE, g_mirrorGun ? FlipCull(g_cullAsked) : g_cullAsked);
        return hr;
    }
    while (n && *n && *n != (int)numV) n++;
    if (!n || !*n || g_cullAsked == D3DCULL_NONE) {
        hr = o_DrawIndexedPrimitive(d, type, base, minV, numV, start, prims);
        if (n && *n && g_tint) Tint(d, type, base, minV, numV, start, prims);
        return hr;
    }
    o_SetRenderState(d, D3DRS_CULLMODE, D3DCULL_NONE);
    hr = o_DrawIndexedPrimitive(d, type, base, minV, numV, start, prims);
    if (g_tint) Tint(d, type, base, minV, numV, start, prims);
    o_SetRenderState(d, D3DRS_CULLMODE, g_mirrorGun ? FlipCull(g_cullAsked) : g_cullAsked);
    return hr;
}

void Proxy_SetLensPass(int on) { g_lensPass = on; }

void Proxy_SetTwoSidedGun(const int *verts) { g_twoSided = verts; }

void Proxy_SetMirrorGun(int on)
{
    if (on == g_mirrorGun) return;
    g_mirrorGun = on;
    if (g_gunPass && g_cullDev) o_SetRenderState(g_cullDev, D3DRS_CULLMODE, on ? FlipCull(g_cullAsked) : g_cullAsked);
}

void Proxy_HookSwapChain(IDirect3DSwapChain9 *sc)
{
    Patch((void **)&sc->lpVtbl->Present, (void *)hk_ScPresent, (void **)&o_ScPresent);
}

static void HookDevice(IDirect3DDevice9Ex *dev)
{
    IDirect3DDevice9ExVtbl *v = dev->lpVtbl;
    IDirect3DSwapChain9 *sc = NULL;
    Patch((void **)&v->CreateTexture, (void *)hk_CreateTexture, (void **)&o_CreateTexture);
    Patch((void **)&v->CreateVolumeTexture, (void *)hk_CreateVolumeTexture, (void **)&o_CreateVolumeTexture);
    Patch((void **)&v->CreateCubeTexture, (void *)hk_CreateCubeTexture, (void **)&o_CreateCubeTexture);
    Patch((void **)&v->CreateVertexBuffer, (void *)hk_CreateVertexBuffer, (void **)&o_CreateVertexBuffer);
    Patch((void **)&v->CreateIndexBuffer, (void *)hk_CreateIndexBuffer, (void **)&o_CreateIndexBuffer);
    Patch((void **)&v->Reset, (void *)hk_Reset, (void **)&o_Reset);
    Patch((void **)&v->Present, (void *)hk_DevPresent, (void **)&o_DevPresent);
    Patch((void **)&v->SetRenderState, (void *)hk_SetRenderState, (void **)&o_SetRenderState);
    Patch((void **)&v->SetViewport, (void *)hk_SetViewport, (void **)&o_SetViewport);
    Patch((void **)&v->DrawIndexedPrimitive, (void *)hk_DrawIndexedPrimitive, (void **)&o_DrawIndexedPrimitive);
    // RB_SwapBuffers presents through the swap chain (GetSwapChain(0) -> Present)
    if (SUCCEEDED(IDirect3DDevice9Ex_GetSwapChain(dev, 0, &sc)) && sc) {
        Proxy_HookSwapChain(sc);
        IDirect3DSwapChain9_Release(sc);
    }
}

static HRESULT STDMETHODCALLTYPE hk_CreateDevice(IDirect3D9 *self, UINT adapter, D3DDEVTYPE type, HWND focus, DWORD flags,
                                                 D3DPRESENT_PARAMETERS *pp, IDirect3DDevice9 **out)
{
    IDirect3DDevice9Ex *dev = NULL;
    D3DDISPLAYMODEEX mode = { sizeof(mode) };
    HRESULT hr;

    Log("CreateDevice adapter %u %ux%u windowed %d format %d flags %08x", adapter, pp->BackBufferWidth,
        pp->BackBufferHeight, pp->Windowed, pp->BackBufferFormat, flags);
    if (!pp->Windowed) {
        mode.Width = pp->BackBufferWidth;
        mode.Height = pp->BackBufferHeight;
        mode.RefreshRate = pp->FullScreen_RefreshRateInHz;
        mode.Format = pp->BackBufferFormat;
        mode.ScanLineOrdering = D3DSCANLINEORDERING_PROGRESSIVE;
    }
    hr = IDirect3D9Ex_CreateDeviceEx((IDirect3D9Ex *)self, adapter, type, focus, flags, pp, pp->Windowed ? NULL : &mode, &dev);
    Log("CreateDeviceEx: %08x", hr);
    if (FAILED(hr)) return hr;
    g_dev = dev;
    g_adapter = adapter;
    Controls_SetWindow(pp->hDeviceWindow ? pp->hDeviceWindow : focus);
    HookDevice(dev);
    *out = (IDirect3DDevice9 *)dev;
    VR_DeviceCreated(dev, pp);
    return hr;
}

// ---------------------------------------------------------------------------
// Exports
// ---------------------------------------------------------------------------
static int LoadSystemD3D9(void)
{
    char path[MAX_PATH];
    int i;
    if (g_sys) return 1;
    GetSystemDirectoryA(path, MAX_PATH);   // SysWOW64 for this 32-bit process
    strcat(path, "\\d3d9.dll");
    g_sys = LoadLibraryA(path);
    if (!g_sys) return 0;
    real_Create9 = (PFN_Direct3DCreate9)GetProcAddress(g_sys, "Direct3DCreate9");
    real_Create9Ex = (PFN_Direct3DCreate9Ex)GetProcAddress(g_sys, "Direct3DCreate9Ex");
    for (i = 0; i < 7; i++) real_perf[i] = GetProcAddress(g_sys, perfNames[i]);
    return real_Create9 != NULL;
}

IDirect3D9 *WINAPI Direct3DCreate9(UINT sdk)
{
    IDirect3D9Ex *ex = NULL;
    if (!LoadSystemD3D9()) return NULL;
    if (g_useEx && real_Create9Ex && SUCCEEDED(real_Create9Ex(sdk, &ex)) && ex) {
        Log("Direct3DCreate9(%u): D3D9Ex", sdk);
        g_d3d = ex;
        Patch((void **)&ex->lpVtbl->CreateDevice, (void *)hk_CreateDevice, (void **)&o_CreateDevice);
        return (IDirect3D9 *)ex;
    }
    Log("Direct3DCreate9(%u): plain D3D9 (no headset possible)", sdk);
    return real_Create9(sdk);
}

HRESULT WINAPI Direct3DCreate9Ex(UINT sdk, IDirect3D9Ex **out)
{
    if (!LoadSystemD3D9() || !real_Create9Ex) return D3DERR_NOTAVAILABLE;
    return real_Create9Ex(sdk, out);
}

int  WINAPI D3DPERF_BeginEvent(D3DCOLOR c, LPCWSTR n) { return real_perf[0] ? ((int (WINAPI *)(D3DCOLOR, LPCWSTR))real_perf[0])(c, n) : 0; }
int  WINAPI D3DPERF_EndEvent(void) { return real_perf[1] ? ((int (WINAPI *)(void))real_perf[1])() : 0; }
void WINAPI D3DPERF_SetMarker(D3DCOLOR c, LPCWSTR n) { if (real_perf[2]) ((void (WINAPI *)(D3DCOLOR, LPCWSTR))real_perf[2])(c, n); }
void WINAPI D3DPERF_SetRegion(D3DCOLOR c, LPCWSTR n) { if (real_perf[3]) ((void (WINAPI *)(D3DCOLOR, LPCWSTR))real_perf[3])(c, n); }
BOOL WINAPI D3DPERF_QueryRepeatFrame(void) { return real_perf[4] ? ((BOOL (WINAPI *)(void))real_perf[4])() : FALSE; }
void WINAPI D3DPERF_SetOptions(DWORD o) { if (real_perf[5]) ((void (WINAPI *)(DWORD))real_perf[5])(o); }
DWORD WINAPI D3DPERF_GetStatus(void) { return real_perf[6] ? ((DWORD (WINAPI *)(void))real_perf[6])() : 0; }

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        VR_ProcessAttach(inst);
    }
    return TRUE;
}
