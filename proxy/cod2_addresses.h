// Call of Duty 2 single player 1.3 (CoD2SP_s.exe, PE timestamp 0x442ca3f7) and its renderer
// gfx_d3d_x86_s.dll (PE timestamp 0x4456a390). Found with REA + Ghidra and capstone; notes in
// ../docs/CoD2_VR_RE.md.
#pragma once

#define COD2SP_TIMESTAMP   0x442ca3f7u
#define GFXD3D_TIMESTAMP   0x4456a390u

// ---------------------------------------------------------------------------
// CoD2SP_s.exe (base 0x400000, no relocations: absolute addresses)
// ---------------------------------------------------------------------------
#define ADDR_re                    0x00617ab0   // refexport_t copy (0x6c pointers), filled by CL_InitRef 0x40da80
#define RE_SIZE                    0x1b0
#define ADDR_CL_InitRef_copy       0x0040db33   // rep movsd into ADDR_re
#define ADDR_SCR_UpdateScreen      0x0040fb00   // re.BeginFrame, SCR_DrawScreenField 0x40f9d0, re.EndFrame
#define ADDR_CG_DrawActive         0x004bfbf0   // fills cg.refdef and calls re.RenderScene
#define ADDR_CG_RenderScene_ret    0x004bfcd3   // return address of that call (the world view)
#define ADDR_cg_refdef             0x00f79138   // refdef_t of the world view
#define ADDR_intro_legal           0x00575ce4   // "unskippablecinematic legal\n", queued by Com_Init (0x42e7c7)
#define ADDR_intro_check           0x0042e7e0   // jne over the logo videos when com_introPlayed (75 67)
#define ADDR_cl_viewangles         0x00621584   // float[3]: pitch, yaw, roll (CL_AdjustAngles 0x409400, CL_MouseMove 0x409720)
#define ADDR_cvar_sensitivity      0x00617c64   // cvar_t*, value at +8
#define ADDR_Cbuf_AddText          0x0041afc0   // text in EAX (as the snd_restart call at 0x42753e)
#define ADDR_Sys_QueEvent          0x004500d0   // time in EAX (0 = now), then type, value, value2, ptrLength, ptr (cdecl);
                                                // string "Sys_QueEvent: overflow" 0x57a158; keys: type 1, key number, down
#define ADDR_cls_keyCatchers       0x00617f04   // KEYCATCH_UI = 8 sends the mouse to the UI
#define KEYCATCH_UI                8
#define ADDR_CL_MouseEvent         0x004096d0   // dx in EAX, dy in EDX (IN_MouseMove 0x44ef70)
#define ADDR_ui_cursorX            0x010fec3c   // UI cursor, 0..640 (UI_MouseEvent 0x4c6470)
#define ADDR_ui_cursorY            0x010fec40   // 0..480
#define ADDR_CL_CreateCmd          0x00409da0   // AdjustAngles, key/mouse moves, FinishMove
#define ADDR_CL_FinishMove         0x00409d00   // usercmd in EBX
#define ADDR_CL_FinishMove_call    0x00409e27
#define USERCMD_forwardmove        0x18         // signed char (CL_KeyMove 0x409688)
#define USERCMD_rightmove          0x19
#define USERCMD_buttons            0x04         // int
// The aim button: set by the client too while the weapon state is 0x13 / 0x14, the binoculars up (0x4095d2). In the move (0x50bd17) it
// gives pm_flags 0x100, the aimed walk, x 0.4 (0x508215). The binoculars stay up without it (0x4dd044 goes by the state).
#define BUTTON_ADS                 0x1000
#define PMF_PRONE                  0x1
// The view weapon. CG_AddViewWeapon (0x4b6d80, the only reader of cg_gun_x/y/z besides their
// registration: cvar_t* at 0xf569d4 / 0xf48b58 / 0xf56994) builds an entity on its stack -
// axis[3][3] at +0x14 (forward, left, up), origin at +0x3c - from the view, cg_gun_* and the
// weapon's own offsets, then calls 0x4b69b0(ps, 0xf78ea8, ?) with the entity in ESI. That
// function reads +0x14..+0x44 and hands them to the renderer (re+0x4c / re+0x50).
#define ADDR_CG_AddViewWeapon      0x004b6d80
#define ADDR_CG_AddPlayerWeapon    0x004b69b0
#define ADDR_CG_AddPlayerWeapon_call 0x004b6ecc   // the call in CG_AddViewWeapon (E8)
// Neither draws anything in a vehicle (eFlags 0x20000) unless the weapon's state (ps+0xb4) is one of the binoculars', 0x11 .. 0x16. The
// same test is in both: "test eax, 20000h / je drawn" (a9 00 00 02 00 74 18, drawn = the site + 0x1f), then the state is looked at. No jump
// lands inside it. [Vehicles] Hands goes round it (hk_VehicleView*). The driver may have no weapon at all (ps->weapon 0), and without one
// there is no model with arms: the binoculars' (pm_flags PMF_BINOCULARS -> 0x4dc660, the first weapon of type 3) is there on every map, so
// that flag is set in cg.predictedPlayerState for the time of the two calls that build and draw the view weapon (VehicleArmsAsk):
// its skeleton, every frame (0x4b6c80, EAX = ps, called at 0x4afcd2 and 0x4b0241), and CG_AddViewWeapon's whole (from 0x4b6d40, EBX = ps).
#define ADDR_CG_ViewWeaponSkel          0x004b6c80
#define ADDR_CG_ViewWeaponSkel_call1    0x004afcd2
#define ADDR_CG_ViewWeaponSkel_call2    0x004b0241
#define ADDR_CG_ViewWeapon              0x004b6d40
#define ADDR_CG_ViewWeapon_call         0x004b026f
#define ADDR_CG_AddViewWeapon_vehicle   0x004b6da0
#define ADDR_CG_AddPlayerWeapon_vehicle 0x004b6a21
#define VIEWENT_axis               0x14
#define VIEWENT_origin             0x3c
// CG_FireWeapon(cent, ?, kind): its error string "CG_FireWeapon: ent->weapon > BG_GetNumWeapons()" is at 0x580181
// (referenced as 0x580180 at 0x4b782d); called by CG_EntityEvent for EV_FIRE_WEAPON* (0x4bb00e ... 0x4bb0d9). It
// compares cent+0xa8 (the entity number) with cg.snap (0xf5bd28) + 0xb0 (the player's client number) to treat the
// player's own shot. Prologue 83 ec 10 53 55 (sub esp, 10h; push ebx; push ebp): 5 bytes to relocate for a detour.
#define ADDR_CG_FireWeapon         0x004b7800
#define ADDR_cg_snap               0x00f5bd28   // snapshot_t *
#define ADDR_cg_ps                 0x00f708e8   // cg.predictedPlayerState: CG_FireWeapon loads it for the player's own
                                                // shot (0x4b7878), CG_AddViewWeapon gets it as its first argument
#define PS_OFS_stats               0x10c        // int stats[]: MSG_ReadDeltaPlayerstate (0x43d810) writes "PS_STATS" there.
                                                // NOT health at [0]: 0 275 0 0 at full health on demolition (2026-10-29)
#define SNAP_OFS_clientNum         0xb0
#define CENT_OFS_number            0xa8         // word
// The game module (in the exe). g_entities from the "dodamage" script method (0x4efaf0): entity n at
// 0x1b15f00 + n * 0x1fc; G_Damage's default attacker 0x1c13b08 is entity 1022 (ENTITYNUM_WORLD).
#define ADDR_g_entities            0x01b15f00
#define GENTITY_SIZE               0x1fc
#define GENT_OFS_eType             0            // byte (the spawn of a turret, 0x51e533, writes ET_TURRET)
#define ET_TURRET                  8
#define CONTENTS_TURRET            0x200004     // 0x51e523
#define GENT_OFS_currentOrigin     0xdc         // float[3] (dodamage takes the source vector from it)
// The entity's box: the "istouching" script method (0x4ef100, its table entry at 0x56f078) makes absmin = currentOrigin
// + mins (+0xa8) and absmax = currentOrigin + maxs (+0xb4). contents at +0xc0 (the Quake 3 order: mins, maxs, contents,
// absmin, absmax, currentOrigin): trigger_use and trigger_use_touch (spawns 0x52cfd0 / 0x52cfe0 -> 0x52cde0) set it to
// 0x200000 at 0x52ce2c, the same CONTENTS_USABLE as CoD 1's; other writers set 0x40000000 (triggers), 0x2080 ...
// SV_Trace 0x44bf00 (the "physicstrace" script function 0x4f2680 and "bullettrace" 0x4f2230 call it; their table entries
// 0x5a5f08 / 0x5a5ee4): ESI = trace_t *results, EBX = start, EDI = end, then cdecl on the stack mins, maxs,
// passEntityNum (0x7ff = none), contentmask, and three ints (physicstrace 0, 0, 0; bullettrace 1, 0, 1); the caller pops
// 28 bytes. It clears the trace (0x24 bytes), sets fraction 1, traces the world with CM_BoxTrace 0x417640, then the
// entities. trace_t: +0 fraction, +4 normal[3], +0x10 surfaceFlags (surface type = >> 20 & 0x1f), +0x1c hit entity
// (u16: 0x7ff nothing, 0x7fe the world). Masks the game uses: physicstrace 0x820011, bullettrace 0x280e831 / 0x802831.
#define ADDR_SV_Trace              0x0044bf00
#define TRACE_SIZE                 0x24
#define ENTITYNUM_NONE             0x7ff
#define ENTITYNUM_WORLD            0x7fe
#define MASK_PHYSICS               0x820011
// The player's box and mask: the "drop to the floor" traces at 0x4e8317 / 0x4e838a pass the player's entity, mins
// 0x5a5bdc (-15 -15 0), maxs 0x5a5be8 (15 15 70) and the mask 0x281c011.
#define MASK_PLAYERSOLID           0x281c011
#define PLAYER_HEIGHT              70.0f
// Ladders: the surface flag "ladder" = 0x8 (the surface name table, entry 0x5a06b4: { name, 0, surfaceFlags, contents });
// on one the pmove sets pm_flags 0x20 (tested at 0x50b359 next to the bg_ladder_yawcap cvar 0x1c7f034; ps+0x64 vLadderVec).
#define SURF_LADDER                0x8
#define PMF_LADDER                 0x20
// SetClientOrigin 0x4e8890 (EAX = gentity, EDX = origin), as the "setorigin" script method (0x538410) calls it: the
// client's ps.origin (+0x14) = origin (z + 1), the teleport bit of ps.eFlags (+0x7c ^= 2), the entity's currentOrigin.
// playerState velocity is at +0x20 (netfield table: origin[0] +0x14, velocity[0] +0x20).
#define ADDR_SetClientOrigin       0x004e8890
// The key binding text: 0x4cdbf0 (ECX = command, ESI = out[256]; returns how many keys run it, writing "K1 or K2",
// KEY_OR 0x5816d4; none -> the localized KEY_UNBOUND 0x57e1b4). Called by the cgame's text parser for "[{cmd}]"
// (0x4a3769: it looks for "[{" 0x57e1c4 and "}]" 0x57e1c0) and its hint ownerdraws (0x4a8696 .. 0x4aa009).
// Prologue 81 ec 00 01 00 00 (sub esp, 100h): 6 bytes for a detour.
#define ADDR_KeyBindingText        0x004cdbf0
// The view weapon's DObj and skeleton (third session). weaponInfo 0xf48d80 + weapon * 0x1b8, its DObj at +0 (0x4b6c80
// updates its animation and calls DObjCalcSkel 0x472af0 on it each frame; CG_AddPlayerWeapon 0x4b69b0 gives it to
// re.AddRefEntityToScene, 0x4b6b11). DObj: +4 the skeleton, +0x18 the model count (byte), +0x1c the XModel pointers
// (0x4725f0, the bone lookup: parts = *xmodel, bone count = short [parts], names = *(u16 **)[parts + 4], script string
// ids). Skeleton: from +0x30, 0x20 bytes a bone: DObjAnimMat { quat x y z w, trans[3], transWeight = 2 / |q|^2 }
// (DObjCalcSkel writes 2 / sum of squares at +0x1c, 0x472d32; ConvertQuatToMat 0x420270 gives the convention), in the
// entity's frame (0x423430: world = origin + x axis0 + y axis1 + z axis2). Script strings: [0x8aed00] + id * 8 + 4.
#define ADDR_weaponInfo            0x00f48d80
// The offhand's events in the cgame (0x4bac04): 0xa5, its pin (0x4b8ae0: eax = weapon, ecx = entityState, number at +8:
// plays weaponInfo's pullbackSound, +0xdc), called at 0x4bb155; 0xa6, thrown (0x4b8b10, the same arguments), at 0x4bb168.
// CG_PlayEntitySoundAlias 0x4a34a0: eax = the sound, ebx = the entity's number.
#define ADDR_CG_OffhandPin         0x004b8ae0
#define ADDR_CG_OffhandPin_call    0x004bb155
#define ADDR_CG_OffhandThrow       0x004b8b10
#define ADDR_CG_OffhandThrow_call  0x004bb168
#define ADDR_CG_PlayEntitySound    0x004a34a0
#define WEAPONINFO_OFS_pullbackSound 0xdc
#define ADDR_FS_ReadFile           0x0041d800   // int (const char *path, void **buf), cdecl: the length, -1 = none; from the .iwd files too
#define ADDR_FS_FreeFile           0x0041d8c0   // void (void *buf), cdecl
#define ADDR_soundAliases          0x00745d30   // [1024], by name hash (0x4282e0): name +0, next +0xc
#define WEAPONINFO_SIZE            0x1b8
#define DOBJ_OFS_skel              0x04
#define DOBJ_OFS_numModels         0x18
#define DOBJ_OFS_models            0x1c
#define SKEL_OFS_mats              0x30
#define ADDR_scrMemTreeBuf         0x008aed00
// The view weapon's camera: 0x4af1f0 (no arguments) takes the view weapon's tag_camera bone (its script string id at
// 0x1c7f174, registered at 0x5071ff) and turns / moves cg.refdef's view by it (viewaxis 0xf7915c, vieworg 0xf79150): the
// reload and other animations move the camera. Called once per frame from the cgame's view code at 0x4af65b.
#define ADDR_CG_ViewModelCamera    0x004af1f0
// The script method table (name, function, developer; 12 bytes an entry): playerads at 0x570a04 (its function pointer at
// +4: 0x538a60, (scr_entref) cdecl, returns ps+0xb8 (the ADS fraction) through Scr_AddFloat 0x46ef10).
// Cinematics (the campaign's movie maps, movie_eastern ...: maps/_briefing.gsc plays cinematic("movie_*")): the handle of
// the one playing (-1 = none, 0 .. 15) and whether it may be skipped ("cinematic" sets 1 at 0x403010,
// "unskippablecinematic" 0 at 0x403020; the stop if skippable is 0x403070). The flat game skips it with the right mouse
// button (K_MOUSE2 = 201, K_MOUSE1 = 200 in the key name table at 0x59a0d8).
#define ADDR_cin_handle            0x005a4c1c
#define ADDR_cin_skippable         0x0059a0d0
// SCR_StopCinematic-like (no arguments): if skippable and a cinematic plays, CIN_StopCinematic 0x49dc40 (ecx = handle;
// its shutdown 0x49db20 puts back the client state and, in play, tells the server it finished: 0x4d9f00, so the movie
// map's changeLevel goes on, as at the movie's natural end), sounds stopped (0x444730), handle -1. The skip used here: a
// right mouse button sent as a key event (Sys_QueEvent) did not skip the movie.
#define ADDR_SCR_StopCinematic     0x00403070
#define K_MOUSE2                   201
#define ADDR_Scr_PlayerADS_slot    0x00570a08
#define ADDR_Scr_PlayerADS         0x00538a60
#define ADDR_Scr_AddFloat          0x0046ef10
#define ADDR_Scr_AddInt            0x0046eec0   // cdecl (int)
#define ADDR_Scr_GetConstString    0x0046e760   // eax = parameter index, returns its script string id (string at [0x8aed00] + id * 8 + 4)
// openmenu method: slot at 0x570a68 (name 0x570a64) -> 0x539000 (server command "popupopen %i"). A script menu's answer
// (the UI's scriptMenuResponse) is the client command "cmd mr <index> <response>" (0x4c8ea8), index = the menu's place in
// the client's 32 script menu names, u16 script string ids at 0x620e4a.
#define ADDR_Scr_OpenMenu_slot     0x00570a68
#define ADDR_Scr_OpenMenu          0x00539000
#define ADDR_cl_scriptMenus        0x00620e4a
// fx_cull (dvar pointer at 0x6ac7b0, default 1): the effects' draw loops (0x48bf76, 0x48c116) test each effect against the
// game's view (the aim) only while it is set; the CoD 1 mod's FxAlways sets it to 0 (the same dvar, the same cause).
#define ADDR_dvar_fx_cull          0x006ac7b0
// A sphere against the effects camera's frustum (edi = centre, [esp+4] = radius, esi = plane count; ret 4; 1 = outside):
// the planes are the game's view (the aim). Called for the impact marks / decals (CG_AddMarks 0x4ad710, at 0x4ad743) and
// in the effects code (0x4802e0, 0x482610, 0x48283d, 0x4841a0); 0x486e90 is the same against a second plane set (its
// count at camera + 0xf0), called at 0x48550b.
#define ADDR_FX_CullSphere         0x00486e30
#define ADDR_FX_CullSphere2        0x00486e90
// SEH_StringEd_GetString: eax = a localized string's reference ("MOSCOW_PLATFORM_TOGGLE_ADS"), returns its text or NULL.
// Prologue 83 EC 20 53 56 (sub esp, 20h; push ebx; push esi). 10 callers (the HUD's hint texts among them).
#define ADDR_SEH_StringEd_GetString 0x00498a20
// Bullet_Fire (eax = weaponParms: forward +0, right +0x0c, up +0x18, muzzleTrace +0x24 (the start: the player's eye);
// ebx = the attacker's gentity; cdecl, 2 arguments): the end is muzzleTrace + forward * 8192 with the spread along right /
// up (0x531210), traced by Bullet_Fire_Extended 0x531340 (mask 0x280e831). Called for the player's weapons at 0x531cf7
// (also 0x51af9f, AI, and 0x550c08, turrets).
// The fixed machine guns. Taking one (0x51db50) sets ps.eFlags 0x300 (0x100 prone, 0x200 crouched, both standing), viewlocked 1
// (2 as it fires) and viewlocked_entNum; each client frame 0x51b2b0 turns the gun to ps.viewangles and puts the player 34 units
// behind it. PM_UpdateViewAngles (0x50b239) clamps ps.viewangles to base +- range by changing delta_angles. The cgame (0x4aee10)
// puts refdef.vieworg at the gun's tag_player, and turns the player's own gun to refdefViewAngles (0x4ab0d0: its tag_aim).
// Turret_Fire 0x51ada0: the shot starts from that same tag_player, moved along ps.viewangles level with tag_flash. The use key
// takes the gun (an entity of eType 8, contents 0x200004, its box -32 -32 0 .. 32 32 56) and leaves it again.
#define EF_TURRET                  0x300
#define PS_OFS_delta_angles        0x54         // int[3], 65536 a turn
#define PS_OFS_viewangles          0xc4         // float[3]
#define PS_OFS_viewAngleClampBase  0xe8         // float[2]: pitch, yaw
#define PS_OFS_viewAngleClampRange 0xf0         // float[2]
#define PS_OFS_viewlocked_entNum   0x568
#define CENTITY_SIZE               0x184
#define CENT_OFS_eFlags            0xb0
#define ADDR_cg_predictedEntity    0x00f78ea8   // the player's own centity_t
#define ADDR_clientDObjIndex       0x0077f480   // short[], by entity number: 0 = none
#define ADDR_CG_DObjGetWorldTagPos 0x004abb20   // eax = the bone's name (script string), ecx = DObj; cdecl (centity, float out[3]); 1 = found
#define ADDR_tag_aim               0x01c7f146   // script string ids (u16), registered at 0x506fe8 ..
#define ADDR_tag_player            0x01c7f166
#define ADDR_CG_AddViewWeapon_turret 0x004b6d97 // test ah, 3 (ps.eFlags & EF_TURRET): no view weapon at a turret
#define ADDR_Turret_BulletFire_call 0x0051af9f  // its call of Bullet_Fire (ebx = the turret's gentity)
#define ADDR_Bullet_Fire           0x005312b0
#define ADDR_Bullet_Fire_call      0x00531cf7
#define MASK_SHOT                  0x0280e831
// The shot of a launcher 0x531a40 (edi = weaponParms, ebx = the attacker's gentity, cdecl: the spread): fire_rocket 0x527810
// from muzzleTrace at projectileSpeed (its mask 0x280e891), and the player is pushed back by 64 along it. Called for the
// player's weapons at 0x531d30. The weaponParms (0x531b90) are the gun's angles and offset the client sent (gclient +0x8644,
// +0x864c): from the hip the view's, while aimed (ps +0xb8 not 0) those of the flat game's view model.
#define ADDR_Rocket_Fire           0x00531a40
#define ADDR_Rocket_Fire_call      0x00531d30
#define MASK_MISSILE               0x0280e891
// The throw of a grenade 0x531990 (eax = weaponParms as above, the weapon's definition at +0x3c; cdecl: the thrower's
// gentity, the weapon's index): velocity = forward * projectileSpeed, + projectileSpeedUp upwards, from muzzleTrace; then
// the thrower's own velocity along it is added. The offhand throw calls it at 0x531d96 (0x531d12: a grenade as the weapon
// in use). fire_grenade 0x5275f0 takes what is left of ps->grenadeTimeLeft (+0x3c, ms) as its fuse, the whole fuseTime if
// that is 0. PM 0x4df5a0 counts it down in the hand with cookOffHold; at 0 the grenade goes off there.
#define ADDR_GrenadeThrow          0x00531990
#define ADDR_GrenadeThrow_call     0x00531d96
#define PS_OFS_grenadeTimeLeft     0x3c
#define PS_OFS_weaponstate         0xb4
#define WEAPSTATE_OFFHAND_HOLD     0x0e         // the pin pulled, the button still down
#define PS_OFS_ammoclip            0x318
// Picking a weapon up: 0x521170 (cdecl: the item's gentity, the player's, int *event, int touched; returns 0 = not taken),
// called at 0x521c2a from the item's touch / use 0x521ad0. With both slots full it puts down ps->weapon, the one in the
// hand (0x521394: 0x5220f0, which empties its slot), then gives the new one (0x531e30: the first empty slot, 1 then 2) and
// selects it (0x532060). A weapon the player has already gives its ammunition only. ps->weaponslots: a byte each, the
// weapon's index: [1] "primary", [2] "primaryb" ([0] none). The item: entity +0x158 = its weapon index (u16).
#define ADDR_Pickup_Weapon         0x00521170
#define ADDR_Pickup_Weapon_call    0x00521c2a
#define GENT_OFS_itemIndex         0x158
#define PS_OFS_weapons             0x518        // a bit per weapon
#define PS_OFS_weaponslots         0x528
#define WEAPDEF_OFS_clipIndex      0x1d0
#define ADDR_CG_ViewModelCamera_call 0x004af65b
#define PS_OFS_velocity            0x20
#define GENT_OFS_mins              0xa8
#define GENT_OFS_maxs              0xb4
#define GENT_OFS_contents          0xc0
#define CONTENTS_USABLE            0x200000
#define GENT_OFS_client            0xfc         // gclient_t * (its playerState origin at +0x14)
#define GENT_OFS_actor             0x100        // non-zero for AI (G_Damage reads hit location multipliers from it)
#define GENT_OFS_sentient          0x104        // sentient_t * (AI and the player; G_Damage counts axis kills from it)
#define SENTIENT_OFS_team          0x04         // int: 1 axis, 2 allies, 3 neutral (the script field "team", table at 0x570f48)
#define GENT_OFS_takedamage        0x111        // byte
#define GENT_OFS_health            0x13c        // int (G_Damage sets 0 / -999 on death)
// G_Damage(targ, inflictor, attacker, dir *, point *, damage, dflags, mod, hitLoc), cdecl, as dodamage calls it
// (0x4efc9a). MOD_MELEE = 7 (table at 0x5a95ac: MOD_UNKNOWN ...), hit locations: 2 head, 4 torso_upper (table of
// "none", "helmet", "head", "neck", "torso_upper", ...).
#define ADDR_G_Damage              0x00528050
#define MOD_MELEE                  7
#define HITLOC_HEAD                2
#define HITLOC_TORSO_UPPER         4
// Weapon definitions (bg_weaponDefs, shared by the game and the cgame: 317 uses as [n*4 + 0x1c64548]); their count is
// what CG_FireWeapon checks the weapon index against. Field offsets from the weapon file field table (0x5a7e..0x5a87:
// { name, offset, type } entries): weaponType +0x78 (0 bullet, 1 grenade, 2 projectile, 3 binoculars, names at 0x5a7e0c),
// cookOffHold +0x33c (qboolean). The SP grenades have cookOffHold 0 (weapons/sp/fraggrenade in iw_13.iwd): the throw
// follows the pin pull (holdFireTime 0.4) whether the button is still held or not; 1 holds the grenade until released.
#define ADDR_bg_weaponDefs         0x01c64548
#define ADDR_bg_numWeapons         0x01cbad9c
#define WEAPDEF_OFS_weaponType     0x78
#define WEAPDEF_OFS_cookOffHold    0x33c
#define WEAPTYPE_GRENADE           1
#define WEAPTYPE_BULLET            0
// spread, degrees (floats, same table): hipSpreadStandMin +0x28c, DuckedMin +0x290, ProneMin +0x294, Max +0x298,
// DuckedMax +0x29c, ProneMax +0x2a0, DecayRate +0x2a4, FireAdd +0x2a8, TurnAdd +0x2ac, MoveAdd +0x2b0, adsSpread +0x4bc.
// The M1 Garand (weapons/sp/m1garand): hip 2 .. 8 (+8 moving), ads 0.2.
#define WEAPDEF_OFS_hipSpreadStandMin 0x28c
#define WEAPDEF_OFS_hipSpreadMoveAdd  0x2b0
#define WEAPDEF_OFS_adsSpread      0x4bc
// Times (field type 7: seconds in the file, int milliseconds in memory - holdFireTime is "0.4" in the files), same table:
// dropTime +0x230, raiseTime +0x234, altDropTime +0x238, altRaiseTime +0x23c, quickDropTime +0x240, quickRaiseTime +0x244;
// adsTransInTime +0x2c0, adsTransOutTime +0x2c4. adsOverlayShader +0x274 (string: a scope's picture, empty on iron sights).
#define WEAPDEF_OFS_dropTime       0x230
// Grenades (same table): fuseTime +0x248 (ms), projectileSpeed +0x384 and projectileSpeedUp +0x388 (int, units per second;
// weapons/sp/fraggrenade: 940, 120, fuse 3.5 s).
#define WEAPDEF_OFS_fuseTime       0x248
#define WEAPDEF_OFS_projectileSpeed 0x384
#define WEAPDEF_OFS_projectileSpeedUp 0x388
#define WEAPDEF_OFS_adsTransInTime 0x2c0
#define WEAPDEF_OFS_adsOverlayShader 0x274
#define WEAPDEF_OFS_adsTransRate   0x588        // float x 2: 1 / those two times, worked out at the load; what the game goes by (seen: 0.002 for 500 ms)
// Recoil (floats, pitch min, pitch max, yaw min, yaw max each): adsGunKickPitchMin +0x480, adsViewKickPitchMin +0x4a0,
// hipGunKickPitchMin +0x4c8, hipViewKickPitchMin +0x4e8 (gun kick = the view model, view kick = the camera).
#define WEAPDEF_OFS_adsGunKick     0x480
#define WEAPDEF_OFS_adsViewKick    0x4a0
#define WEAPDEF_OFS_hipGunKick     0x4c8
#define WEAPDEF_OFS_hipViewKick    0x4e8
// The weapon the view model shows: BG_GetViewmodelWeaponIndex 0x4dc6a0 (EAX = ps), called by CG_AddViewWeapon (0x4b6dc1):
// ps+0xc & 0x20000 (binoculars up) -> the binoculars' index; ps+0xc & 0x10 -> ps+0xac; else ps+0xb0 (ps->weapon).
// The player's damage: the playerState netfield table (entries {name, offset, bits}, "damageEvent" at 0x56d210, its
// neighbours pm_flags +0xc and weapon +0xb0 match what is known) gives damageEvent +0xf8 (8 bits: changes at every
// hit), damageYaw +0xfc, damagePitch +0x100 (8 bits each: where it came from), damageCount +0x104 (7 bits: how much).
#define PS_OFS_damageEvent         0xf8
#define PS_OFS_damageCount         0x104
#define PS_OFS_pmFlags             0x0c
#define PMF_BINOCULARS             0x20000      // pm_flags: the binoculars are up (+binoculars; BG_GetViewmodelWeaponIndex)
#define PS_OFS_adsFrac             0xb8         // float: how far the weapon is in aim down the sights, 0 .. 1 (what playerads() returns)
#define PS_OFS_offhandWeapon       0xac
#define PS_OFS_weapon              0xb0
// The rounds (playerState, seen in PM_ReloadClip 0x4dd5b0 and PM_CheckForReload 0x4de370): ammo[128] +0x118 by the
// weapon's ammoIndex (+0x1c8), ammoclip[128] +0x318 by its clipIndex (+0x1d0); weapons[] follows at +0x518 (netfields).
// weaponstate +0xb4: 0 ready, 5..9 reloading. PM_StartReload (EAX = ps) is entered from two places only: the end of
// PM_CheckForReload (button, empty clip) and the fire code of an empty gun.
#define PS_OFS_ammo                0x118
#define PS_OFS_ammoclip            0x318
#define PS_OFS_weapons             0x518        // a bit a weapon
#define PS_OFS_weaponslots         0x528        // bytes: [1] primary, [2] primaryb
// weaponrechamber: a bit a weapon, set by its shot (0x4deaef) when weaponDef boltAction (+0x328) is, cleared by the game's own
// rechamber: 0x4dd700 (ESI = ps, a delta time pushed), called from PM_Weapon only. It returns 1 when it is the end of it.
#define PS_OFS_weaponrechamber     0x530
#define ADDR_PM_Rechamber          0x004dd700
#define ADDR_PM_Rechamber_call     0x004dfcb1
#define PS_OFS_eventSequence       0x80
#define PS_OFS_events              0x84         // [4], by the sequence
#define PS_OFS_eventParms          0x94
#define EV_EJECT_BRASS             0xa2         // (0x4dd799, as the bolt comes back)
#define WEAPDEF_OFS_ammoIndex      0x1c8
#define WEAPDEF_OFS_clipIndex      0x1d0
#define WEAPDEF_OFS_clipSize       0x1d8
#define ADDR_PM_StartReload        0x004dda60
#define ADDR_PM_StartReload_jmp    0x004de497
#define ADDR_PM_StartReload_call   0x004dec49
#define ADDR_BG_GetViewmodelWeaponIndex 0x004dc6a0
// The death screen: at the player's death the server sends "opendeadscreen <ui_deadquote>" (0x4e8f19, after the
// death's "time_slow"); the cgame's server command handler (0x4a6ad0) sets cg.deadScreenTime 0xf7966c = cg.time
// (0xf708dc) for it (0x4a6d3c) and 0 for "closedeadscreen" (0x4a6d5d); the quote is drawn by the cgame from that time
// (reader 0x4aa2a1, then ui_deadquote at 0x4aa2ee). The level's cgame starts with it 0.
#define ADDR_cg_deadScreenTime     0x00f7966c
#define ADDR_cvar_sv_running       0x00747f04   // cvar_t * (bool at +8): 1 while a level runs (registered at 0x42e0f6)
#define PS_OFS_origin              0x14        // playerState_t origin[3] (Quake 3 layout). Confirmed 2026-10-29 on demolition:
                                                // view z - origin z = 60.0 standing; the ps was 0x00f708e8 (cg.predictedPlayerState?)
// Seen in the same run: the game's view weapon origin is the view origin itself (0, 0, 0 from the view at rest):
// CoD2's view models are made with their origin at the eye.

// The game's HUD (compass.h). CG_OwnerDraw draws one piece of a HUD menu: edx, 13 arguments on the stack (x, y, w, h, the
// alignments, text x, y, the piece's number CG_*: ui/menudefinition.h, ...); its only call is in the menus' drawing.
#define ADDR_CG_OwnerDraw          0x004aa690
#define ADDR_CG_OwnerDraw_call     0x004c40bc
#define ADDR_dvar_hud_fade_compass 0x010438f0   // dvar_t * (float at +8): seconds, 0 = never fades (its menu is then never hidden)
#define ADDR_dvar_cg_hudCompassSize 0x01040c38  // dvar_t *: the dial grows upwards from the bottom of its rectangle
#define ADDR_cg_refdefViewYaw      0x00f79194   // cg.refdefViewAngles[1]: what the compass turns with
#define ADDR_Menus_FindByName      0x004c7ef0   // cdecl (displayContext *, name)
#define ADDR_cgDC                  0x00f48b60
#define MENU_OFS_flags             0xe8         // 4 = shown
#define ADDR_scrPlace_scaleX       0x00793940   // pixels for one HUD unit; the edges HORIZONTAL_ALIGN_LEFT / VERTICAL_ALIGN_TOP start from
#define ADDR_scrPlace_scaleY       0x00793944
#define ADDR_scrPlace_left         0x00793974
#define ADDR_scrPlace_top          0x00793978
#define CG_PLAYER_HEALTH           4
#define CG_PLAYER_AMMO_VALUE       5
#define CG_PLAYER_AMMO_BACKDROP    6
#define CG_PLAYER_STANCE           20
#define CG_PLAYER_AMMOCLIP_VALUE   70
#define CG_PLAYER_BAR_HEALTH       79
#define CG_PLAYER_WEAPON_NAME      81           // .. 83: the weapon's name, what is behind it, the fire mode
#define CG_PLAYER_WEAPON_MODE_ICON 83
#define CG_PLAYER_BAR_HEALTH_BACK  95
#define CG_OFFHAND_WEAPON_ICON_FRAG 100         // .. 107: the grenades: icons, counts, names, the one picked
#define CG_OFFHAND_WEAPON_SELECT_SMOKE 107
#define CG_PLAYER_COMPASS          84           // .. 88: the face, the back, the pointers, the soldiers, the tanks
#define CG_PLAYER_COMPASS_TANKS    88
#define CG_TANK_BODY_DIR           90           // the tank the player drives, seen from above: its hull, its barrel
#define CG_TANK_BARREL_DIR         91

// Vehicles (libya, 88ridge: the script's useby(level.player) on a "crusader_player"). While the player drives one: ps.eFlags
// (+0x7c) has 0x20000 (0x40000: the hull carries the view, 0x4aeb60, gone while +gostand is held; 0x80000: linked to one he does
// not drive; the fixed turrets are 0x300) and ps+0x568 is its entity (0x7ff none). The server (0x510d30) takes the usercmd's
// forwardmove as the throttle along the hull, rightmove as its steering and +gostand as "turn the hull to the view"; the turret
// (0x5102e0) goes at its own speed to the view's yaw and to what the view points at (0x5108e0: 10240 units, mask 0x280e891); its
// gun fires (button 1 -> "turret_fire" -> the script's fireturret, 0x514260) from tag_flash towards that point (vehicle +0x1bc, found
// again each server frame), at most 10 degrees off the barrel in yaw and in pitch each; with +0x19c set (the line from the hull to
// the muzzle is blocked) along the barrel, from +0x198 units behind the muzzle. No view weapon is drawn (0x4b6d80) but the binoculars.
#define GENT_OFS_vehicle           0x108        // its vehicle (0 = none)
#define VEH_OFS_reload             0x184        // int, <= 0: its gun is loaded (the script's isTurretReady, 0x51494f)
#define VEH_OFS_blockedBack        0x198        // float
#define VEH_OFS_blocked            0x19c        // int
#define PS_OFS_eFlags              0x7c
#define PS_OFS_vehicle             0x568
#define EF_VEHICLE                 0x20000
#define EF_VEHICLE_RIDER           0x80000
// CG_DObjGetWorldTag: eax = the bone's name (script string id), ecx = the entity's DObj; cdecl (centity, float out[3]: where it
// is in the world); 0 = no such bone. It works the skeleton out. The DObjs: 0x74c200 + index * 100, the index of entity n: short [0x77f480 + n * 2].
#define ADDR_CG_DObjGetWorldTag    0x004abb20
#define ADDR_cg_entities           0x00f7eb80
#define CENT_SIZE                  0x184
#define CENT_OFS_lerpAngles        0x154        // the place at +0x148
#define CENT_OFS_turretAngles      0x16c        // a turret nobody is at: its pitch and yaw on those angles (0x4ab1e0)
#define ADDR_dobjs                 0x0074c200
#define DOBJ_SIZE                  100
#define ADDR_cg_dobjIndex          0x0077f480
#define ADDR_tag_flash             0x01c7f14a   // u16 script string ids
#define ADDR_tag_body              0x01c7f16c
#define ADDR_tag_barrel            0x01c7f170
// A vehicle's sight, in the middle of the HUD (no arguments).
#define ADDR_CG_DrawVehicleReticle 0x004bd000
#define ADDR_CG_DrawVehicleReticle_call 0x004bd7ac
// The script's getKeyBinding() asks 0x4cdb30 (cdecl: command, char out[2][0x80]: the two keys' names, returns how many) and makes
// localized string references of them. Called at 0x4ecdaa there, and by the key binding text at 0x4cdbfe.
#define ADDR_Key_GetBindingNames   0x004cdb30
#define ADDR_Key_GetBindingNames_call 0x004ecdaa

// refexport_t offsets (re + offset)
#define RE_RegisterModel    0x008
#define RE_RegisterShader   0x010   // (name, ...): 80 callers
#define RE_ClearScene       0x048   // called by SCR_UpdateScreen after BeginFrame
#define RE_RenderScene      0x094   // void (refdef_t *)
#define RE_DrawStretchPic   0x0ac   // 0x10021560: command 0xf
#define RE_BeginFrame       0x0c0   // void (void)
#define RE_EndFrame         0x0c4   // void (void)
#define RE_ClearScreen      0x0e0   // (flags, color, depth, stencil) -> command

// ---------------------------------------------------------------------------
// gfx_d3d_x86_s.dll: preferred base 0x10000000, has relocations; every address below is
// converted with the module's real base at run time (GFX(addr)).
// ---------------------------------------------------------------------------
#define GFX_BASE                   0x10000000u
#define GFX_refexport              0x10748e00   // the table GetRefAPI returns
#define GFX_R_RenderScene          0x10025bf0
#define GFX_R_DrawStretchPic       0x10021560   // cdecl (x, y, w, h, s0, t0, s1, t1, const float *color, Material *): command 15
#define GFX_R_SetupViewParms       0x100259c0   // viewParms from the refdef (EBX = viewParms)
#define GFX_dvar_znearDepthhack    0x101ce678   // dvar_t *, its value at +8 (copied to viewParms +0x148 by R_SetupViewParms)
#define GFX_R_SetupProjection      0x1005bfe0   // (fov_x, fov_y, zNear), ESI = 4x4 matrix
#define GFX_R_SetupProjection_call 0x10025aa8   // the call inside R_SetupViewParms (checked at run time)
#define GFX_R_AddCmdSetViewport    0x10022050   // cdecl (x, y, w, h): command 13
#define GFX_RB_SetRenderTarget     0x1003ee80   // id in EAX
// The backend batches 2D quads; the viewport and render target handlers (commands 13 0x10032750, 14 0x10032530) first
// draw what is batched: if (tessA 0x1070bfd0 || tessB 0x1070bfe0) RB_EndTessSurface 0x1003ad10 (void, no register input).
#define GFX_RB_EndTessSurface      0x1003ad10
#define GFX_tess_pendingA          0x1070bfd0
#define GFX_tess_pendingB          0x1070bfe0
#define GFX_cmdTable               0x10190518   // backend command handlers, cdecl handler(ctx*), ctx = { BYTE *cur, int depth, BYTE *stack[] }
#define GFX_CMD_COUNT              34
#define GFX_CMD_SETVIEWPORT        13           // { u16 id, u16 size, int x, y, w, h }
#define GFX_dx_device              0x101d1bf8   // IDirect3DDevice9 *
#define GFX_dx_renderTargets       0x101d4820   // { image*, colorSurface, depthStencilSurface, int width, height } x 13
#define GFX_RT_FRAMEBUFFER         0            // 1 resolved_post_sun, 2 resolved_scene, 3 dynamic_shadows, 6 floatz,
                                                // 7 savedscreen, 8 blurred_screen, 9-10 glow, 11-12 pingpong
#define GFX_rb_currentTarget       0x10744c98   // RB_SetRenderTarget's current id (0xe = none)
#define GFX_rb_currentColor        0x10744ca8   // ... the colour surface it last bound
#define GFX_rb_currentDepth        0x10744cac   // ... the depth surface
#define GFX_vidWidth               0x101d4ca8
#define GFX_vidHeight              0x101d4cac
#define GFX_cvar_r_smp_backend     0x101ce698   // cvar_t* (value byte at +8); r_skipBackEnd is 0x101ce758
#define GFX_frontEndData           0x101da9e8   // frame data pointer: viewParms array, command lists
#define GFX_FE_viewParmsCount      0x169f3c
#define GFX_FE_viewParms           0x169f40
#define GFX_VIEWPARMS_SIZE         0x14c        // org[3], axis[3][3], viewport x,y,w,h (+0x30), view matrix (+0x48),
                                                // projection (+0x88), viewProj (+0xc8)
#define VIEWPARMS_OFS_proj         0x88
#define VIEWPARMS_OFS_viewProj     0xc8
// The depth of an eye's view, by the entity's render flags (the backend's surface list, 0x1002f8d0): the world has the view's projection
// (near plane r_znear, 4) in the range 0 .. 1; flag 0x10, the vehicle the player drives, the same in 0 .. 0.5; flag 8, the view weapon, the
// projection with its [14] = - the near plane of its own (r_znear_depthhack, 0.1, 0x1003e6a0) in 0 .. 0.2 (0x1003ec50 sets the ranges).
#define VIEWPARMS_OFS_gunNear      0x148
#define GFX_r_viewOrgFwd           0x101d4d04   // R_RenderScene's copy of vieworg and viewaxis[0]
#define GFX_cmdList                0x10366a38   // pointer to the frame's command buffer (used bytes at +0xc000)

// refdef_t (same order as Quake 3, fov in degrees)
typedef struct {
    int   x, y, width, height;
    float fov_x, fov_y;
    float vieworg[3];
    float viewaxis[3][3];   // forward, left, up
    int   time;             // +0x48
    float zNear;            // +0x4c, 0 = r_znear
    int   unk50;
    int   unk54;
} cod2_refdef_t;
