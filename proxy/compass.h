// The compass on the inner side of the free arm's forearm ([HUD] ArmCompass), and what a HUD mode leaves out of the game's HUD.
//
// The game draws each piece of its HUD (ui/hud.menu) through CG_OwnerDraw (0x4aa690: edx, then x, y, w, h, the two alignments, two
// text offsets, the piece's number, ... on the stack), called from one place. The compass's pieces are drawn there into a texture of
// their own (g_compSurf), larger than on the screen and turned with the head (the game's turns with its view, here the gun's), and
// that picture is laid on the arm at the end of each eye's view, against the view weapon's depth: the gun and the hands hide it.
// Included by cod2_vr.c.

#define COMP_MARGIN 10.0f    // HUD units (480 = the screen's height) left around the dial for the marks on its rim
#define COMP_PIXELS 560.0f   // how big its rectangle is drawn, at most: the dial is then about 300 pixels wide
#define COMP_DIAL   0.56f    // the dial's share of its rectangle (the marks of what is far lie outside it)

static float g_compUV[4];    // the compass's square in that texture: left, top, right, bottom (0 .. 1)
static float g_compDial = 0.5f;   // the dial's share of that square
static int   g_compFrame = -1000;   // g_frameNo when it was last drawn
static int   g_hudNow;       // the HUD mode shown now (UpdateHudMode)
static struct { int on; float p[4][3], alpha; } g_comp;   // its place this frame (world): top left, top right, bottom right, bottom left

static int ArmCompassOn(void) { return cfg.armCompass && g_mode == MODE_VR && g_compSurf; }

static void CallOwnerDraw(DWORD edxArg, const DWORD *a)
{
    DWORD fn = ADDR_CG_OwnerDraw;
    __asm {
        push esi
        mov esi, a
        mov ecx, 13
    next:
        push dword ptr [esi + ecx * 4 - 4]
        dec ecx
        jnz next
        mov edx, edxArg
        call fn
        add esp, 52
        pop esi
    }
}

// What tells how the player is doing: HUD_NO_STATE never shows it (the compass neither, below).
static int IsPlayerState(int id)
{
    return id == CG_PLAYER_HEALTH || id == CG_PLAYER_BAR_HEALTH || id == CG_PLAYER_BAR_HEALTH_BACK || id == CG_PLAYER_STANCE
        || id == CG_PLAYER_AMMO_VALUE || id == CG_PLAYER_AMMO_BACKDROP || id == CG_PLAYER_AMMOCLIP_VALUE
        || (id >= CG_PLAYER_WEAPON_NAME && id <= CG_PLAYER_WEAPON_MODE_ICON)
        || id == CG_TANK_BODY_DIR || id == CG_TANK_BARREL_DIR
        || (id >= CG_OFFHAND_WEAPON_ICON_FRAG && id <= CG_OFFHAND_WEAPON_SELECT_SMOKE);
}

static void __cdecl OwnerDraw(DWORD edxArg, const DWORD *a)
{
    int id = (int)a[8], arm, hud;
    float *yaw = (float *)ADDR_cg_refdefViewYaw, *fade, *size, yawWas, fadeWas, sizeWas;
    if (g_mode != MODE_VR) { CallOwnerDraw(edxArg, a); return; }
    if (g_hudNow == HUD_NO_STATE && IsPlayerState(id)) return;
    if (id < CG_PLAYER_COMPASS || id > CG_PLAYER_COMPASS_TANKS) { CallOwnerDraw(edxArg, a); return; }
    arm = ArmCompassOn();
    hud = g_hudNow == HUD_FULL || g_hudNow == HUD_COMPASS;
    if (!arm) { if (hud) CallOwnerDraw(edxArg, a); return; }
    fade = (float *)(MEM(DWORD, ADDR_dvar_hud_fade_compass) + 8);
    size = (float *)(MEM(DWORD, ADDR_dvar_cg_hudCompassSize) + 8);
    yawWas = *yaw; fadeWas = *fade; sizeWas = *size;
    *yaw = AngleNormalize180(BodyYaw(g_lastViewFwd) + g_headYawNow);   // up on the dial = where the eyes look
    {
        // at the top left of its texture; the game grows it upwards from the bottom of its rectangle
        const float *r = (const float *)a, sx = MEM(float, ADDR_scrPlace_scaleX), sy = MEM(float, ADDR_scrPlace_scaleY);
        float ox = MEM(float, ADDR_scrPlace_left), oy = MEM(float, ADDR_scrPlace_top), s = COMP_PIXELS / (r[3] * sy), most;
        DWORD b[13];
        most = (480.0f - 2 * COMP_MARGIN) / r[3];
        if (s > most) s = most;
        if (s < 1) s = 1;
        memcpy(b, a, sizeof(b));
        *(float *)&b[0] = COMP_MARGIN;
        *(float *)&b[1] = COMP_MARGIN + (s - 1) * r[3];
        b[4] = b[5] = 1;   // HORIZONTAL_ALIGN_LEFT, VERTICAL_ALIGN_TOP
        g_compUV[0] = ox / g_hudW;
        g_compUV[1] = oy / g_hudH;
        g_compUV[2] = (ox + (r[2] * s + 2 * COMP_MARGIN) * sx) / g_hudW;
        g_compUV[3] = (oy + (r[3] * s + 2 * COMP_MARGIN) * sy) / g_hudH;
        g_compDial = COMP_DIAL * r[2] * s / (r[2] * s + 2 * COMP_MARGIN);
        *fade = 0;   // never fades
        *size = s;
        Marker(TGT_COMP);
        CallOwnerDraw(edxArg, b);
        Marker(TGT_HUDK);
        if (g_compFrame == -1000) Log("compass: on the forearm, drawn %.1f times its size, %.0f x %.0f pixels", s, r[2] * s * sx, r[3] * s * sy);
        g_compFrame = g_frameNo;
    }
    if (hud) {
        *fade = 8.0f;   // on the screen as the game has it: gone 8 s after it last changed
        *size = 1.0f;
        CallOwnerDraw(edxArg, a);
    }
    *yaw = yawWas; *fade = fadeWas; *size = sizeWas;
}

static __declspec(naked) void hk_OwnerDraw(void)
{
    __asm {
        lea eax, [esp + 4]
        push eax
        push edx
        call OwnerDraw
        add esp, 8
        ret
    }
}

// The game hides its compass's menu when nothing has changed for a while: back, the arm shows it all the time.
static void KeepCompassMenu(void)
{
    static DWORD next;
    BYTE *menu;
    if (!ArmCompassOn() || g_frameNo - g_compFrame < 10 || GetTickCount() < next) return;
    next = GetTickCount() + 500;
    menu = ((BYTE *(__cdecl *)(void *, const char *))ADDR_Menus_FindByName)((void *)ADDR_cgDC, "Compass");
    if (menu) MEM(DWORD, menu + MENU_OFS_flags) |= 4;
}

// Where it lies this frame, from the forearm (world: the wrist, the elbow, the way out of the palm), for eyes at eye with up up.
static void PlaceCompass(const float wrist[3], const float elbow[3], const float palm[3], const float eye[3], const float up[3])
{
    float a[3], n[3], u[3], r[3], e[3], c[3], l, k, half = cfg.armCompassWidth * 0.5f / g_compDial * cfg.worldScale, cm = cfg.worldScale / 100.0f;
    int i;
    g_comp.on = 0;
    if (!ArmCompassOn() || g_frameNo - g_compFrame > 2) return;
    if (Controls_ObjectivesHeld() && g_hudNow != HUD_NO_STATE) return;   // on the screen then
    for (i = 0; i < 3; i++) a[i] = elbow[i] - wrist[i];
    if ((l = sqrtf(Dot(a, a))) < 0.1f) return;
    for (i = 0; i < 3; i++) a[i] /= l;
    k = Dot(palm, a);
    for (i = 0; i < 3; i++) n[i] = palm[i] - a[i] * k;
    if ((l = sqrtf(Dot(n, n))) < 0.1f) return;   // the palm turned along the arm: no telling
    for (i = 0; i < 3; i++) {
        n[i] /= l;
        c[i] = wrist[i] + (a[i] * cfg.armCompassBack + n[i] * cfg.armCompassOut) * cm;
        e[i] = eye[i] - c[i];
    }
    if ((l = sqrtf(Dot(e, e))) < 0.1f) return;
    g_comp.alpha = (Dot(n, e) / l - 0.15f) / 0.25f;   // turned away: gone before it is seen edge on
    if (g_comp.alpha <= 0) return;
    if (g_comp.alpha > 1) g_comp.alpha = 1;
    k = Dot(up, n);
    for (i = 0; i < 3; i++) u[i] = up[i] - n[i] * k;
    if ((l = sqrtf(Dot(u, u))) < 0.05f) return;
    for (i = 0; i < 3; i++) u[i] /= l;
    Cross(u, n, r);
    for (i = 0; i < 3; i++) {
        g_comp.p[0][i] = c[i] + (u[i] - r[i]) * half;
        g_comp.p[1][i] = c[i] + (u[i] + r[i]) * half;
        g_comp.p[2][i] = c[i] + (r[i] - u[i]) * half;
        g_comp.p[3][i] = c[i] - (u[i] + r[i]) * half;
    }
    g_comp.on = 1;
}

// At the end of an eye's view (the backend).
static void DrawCompass(int eye)
{
    static const int corner[6] = { 0, 1, 2, 0, 2, 3 };
    struct { float x, y, z, rhw; DWORD col; float u, v; } o[6];
    IDirect3DStateBlock9 *sb;
    IDirect3DDevice9Ex *d = g_dev;
    DWORD cull, c;
    int i;
    if (!g_comp.on || !g_compTex || g_mode != MODE_VR) return;
    c = (DWORD)(g_comp.alpha * 255);
    for (i = 0; i < 6; i++) {
        int k = corner[i];
        if (!EyePoint(g_comp.p[k], &o[i].x)) return;
        o[i].col = c << 24 | c << 16 | c << 8 | c;
        o[i].u = g_compUV[k == 1 || k == 2 ? 2 : 0];
        o[i].v = g_compUV[k >= 2 ? 3 : 1];
    }
    if (!(sb = EyeDrawBegin(eye, &cull))) return;
    // the texture's colours are already multiplied by its alpha, as the HUD's
    IDirect3DDevice9Ex_SetFVF(d, D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    IDirect3DDevice9Ex_SetTexture(d, 0, (IDirect3DBaseTexture9 *)g_compTex);
    IDirect3DDevice9Ex_SetTextureStageState(d, 0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    IDirect3DDevice9Ex_SetTextureStageState(d, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    IDirect3DDevice9Ex_SetTextureStageState(d, 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    IDirect3DDevice9Ex_SetTextureStageState(d, 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    IDirect3DDevice9Ex_SetTextureStageState(d, 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    IDirect3DDevice9Ex_SetTextureStageState(d, 0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    IDirect3DDevice9Ex_SetTextureStageState(d, 0, D3DTSS_TEXCOORDINDEX, 0);
    IDirect3DDevice9Ex_SetTextureStageState(d, 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    IDirect3DDevice9Ex_SetSamplerState(d, 0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice9Ex_SetSamplerState(d, 0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice9Ex_SetSamplerState(d, 0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    IDirect3DDevice9Ex_SetSamplerState(d, 0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    IDirect3DDevice9Ex_SetSamplerState(d, 0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    IDirect3DDevice9Ex_SetSamplerState(d, 0, D3DSAMP_SRGBTEXTURE, FALSE);
    IDirect3DDevice9Ex_SetRenderState(d, D3DRS_ALPHABLENDENABLE, TRUE);
    IDirect3DDevice9Ex_SetRenderState(d, D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
    IDirect3DDevice9Ex_SetRenderState(d, D3DRS_BLENDOP, D3DBLENDOP_ADD);
    IDirect3DDevice9Ex_SetRenderState(d, D3DRS_SRCBLEND, D3DBLEND_ONE);
    IDirect3DDevice9Ex_SetRenderState(d, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    IDirect3DDevice9Ex_SetRenderState(d, D3DRS_ZWRITEENABLE, FALSE);
    IDirect3DDevice9Ex_DrawPrimitiveUP(d, D3DPT_TRIANGLELIST, 2, o, sizeof(o[0]));
    EyeDrawEnd(sb, cull);
}
