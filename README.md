![Call of Duty 2 VR](docs/images/banner.jpg)

# CALL OF DUTY 2 VR

**English** | [Português](README.pt-BR.md)

A PC VR mod for the **Call of Duty 2 single player campaign** (`CoD2SP_s.exe` 1.3). Play the 2005 game in your
headset: you look around and move with your own body, the gun is in your hand, you aim with the controller and you see
the HUD and menus on a floating screen. From the makers of the
[Call of Duty 1 VR mod](https://github.com/lambda-gab/cod1-vr).

> **Disclaimer:** unofficial fan project, not affiliated with or endorsed by Activision. Call of Duty is a
> trademark of Activision Publishing, Inc. A legitimate copy of the game is required; no game code or game files
> are included or distributed (the optional packs are generated on your PC from your own copy).

> [!WARNING]
> **This project is in development.** Bugs and visual glitches can happen. Please report them on
> [Discord](https://discord.gg/SRsK2x5Tn).

## Support the developer

> [!TIP]
> **Would you like to help the dev? $2 keeps the Claude Pro plan running.**
>
> Every ported game is and always will be free for everyone. Your support pays for the AI plan and lets me spend a
> few hours of my day bringing joy to gamers.
>
> [**Support on Patreon**](https://www.patreon.com/cw/LambdaGab)

### Patreon supporters

<table>
  <tr>
    <td valign="middle"><img src="docs/images/supporters/master.png" width="64" alt="Master"></td>
    <td valign="middle"><b>Dmitriy Melnikov</b><br>Master</td>
  </tr>
</table>

## Requirements

- Call of Duty 2 for PC, single player, **version 1.3** (`CoD2SP_s.exe`).
- A PC VR headset with controllers (tested with a Quest 3 through Virtual Desktop; Air Link and other PC VR
  headsets should work too).
- A **32-bit** OpenXR runtime: Virtual Desktop (VDXR), Oculus/Meta, or SteamVR (its 32-bit OpenXR runtime comes
  with the **SteamVR beta**: Steam > SteamVR > Properties > Betas). The game is a 32-bit program.

> [!NOTE]
> **Tested with the Quest 3.** If you have a problem with another headset, please
> [open an issue](https://github.com/lambda-gab/cod2-vr/issues) so I can look into it.

## Installation

> [!IMPORTANT]
> **VR does not start, or the game opens as two flat images side by side?** Save a **diagnostic report**
> (launcher > ABOUT > "Problem starting in VR?") and send it on [Discord](https://discord.gg/SRsK2x5Tn).

### Easiest: the installer (recommended)

1. Download `CoD2-VR-Setup.exe` from the [latest release](https://github.com/lambda-gab/cod2-vr/releases/latest).
2. Run it. It finds the game folder (or lets you pick it with **Change...**) and checks that the game is version 1.3.
3. Choose whether to create a desktop shortcut and press **INSTALL**.
4. Connect the headset and start the game with the **Call of Duty 2 VR** launcher (the shortcut, or
   `Call of Duty 2 VR.exe` in the game folder).

Run the installer again to update or uninstall. Your settings are kept on updates.

### Manual

1. Extract `cod2-vr-manual-install.zip` from the [latest release](https://github.com/lambda-gab/cod2-vr/releases/latest).
2. Copy `d3d9.dll`, `openxr_loader.dll`, `cod2_vr.ini`, `supporters.ini` and `Call of Duty 2 VR.exe` to the game
   folder (where `CoD2SP_s.exe` is).
3. Connect the headset, start `Call of Duty 2 VR.exe` and press PLAY.

To uninstall, delete those five files (and `main\zz_cod2vr.iwd` / `main\zz_cod2vr_font.iwd` if the launcher made
them).

## Controls

Your hands are empty until you take something. Weapons and grenades are taken from your body with either hand's grip. The
hand that takes a weapon becomes the one that fires, and has it as long as its grip stays closed:

| Put the hand here and press the grip | You take |
|---|---|
| Over the right shoulder (hand behind the head) | Weapon 1 |
| Over the left shoulder | Weapon 2 |
| Behind you, at the lower back | Frag grenade: pull its pin with the other hand (the fuse starts), throw it by opening your hand |
| At the left hip | Smoke grenade (the same) |
| At the right hip | Binoculars: held while the grip is. Bring them to your eyes to look through them; that hand's trigger marks the target for the artillery |

Every zone can be changed in the launcher (CONTROLS). Reaching a zone gives a light vibration.

| Control | Action |
|---|---|
| Gun hand's trigger | Fire. The shots leave the gun's muzzle along the barrel |
| Grip of either hand at something to use or pick up | Use it (a weapon on a table, a switch, explosives to plant). A weapon takes the place of the one at that hand's shoulder; the other one stays |
| Gun hand's grip elsewhere, the hands empty | Use / pick up where you look |
| Free hand's grip on the gun's handguard | Hold the gun with both hands (steadier, less recoil) |
| Free hand's trigger, with the hand on something to use | Use it |
| Grip on a fixed machine gun (MG), from behind it | Hold it, by its pistol grip for instance, and put the other hand under the feed (where the magazine goes) to aim with both. The trigger of a hand that holds it fires. Open your hands, or push the move stick, to let go of it |
| Open the grip that holds the gun | Let go of it: it falls, or flies if the hand was moving. The hand that closes its grip on it in the air catches it and fires from then on; on the ground, the gun goes to your back. At a shoulder, it is put there |
| Open the grip that holds the binoculars or a grenade with its pin in | The same: it falls or flies, either hand can catch it, and on the ground it goes back to its place on your body. Without its pin, the grenade is thrown for good |
| Open one grip of a gun held with both hands | The gun stays in the other hand |
| Swing the gun into an enemy | Melee: any part of the gun, muzzle or stock |
| Back of the free hand turned to your eyes | Objectives, like looking at a watch |
| Left stick | Move (where you look) |
| Right stick | Turn (45° snap); up / down changes stance |
| A / B | Jump / reload |
| X / Y | Grenade / next weapon. Hold Y and press A: switch weapon 1 and 2 |
| Left stick click | Recenter (stand up straight); hold: objectives |
| Right stick click | Go prone |
| Menu | Game menu |

- A gun in the left hand is mirrored.
- The menus, the sticks and the A / B / X / Y buttons stay as the dominant hand has them, whichever hand fires.
- Crouch for real and the soldier crouches. Stand up straight and click the left stick to recenter.
- The trigger (or A) skips the campaign's movies and starts a mission as soon as it has loaded.
- The controllers vibrate when you fire, get hit and reach a holster.

In menus, point with the right hand: trigger clicks, B goes back, A confirms.

## Settings

### The launcher

The launcher has the settings most players want, saved as soon as you change them:

- **GRAPHICS:** headset resolution (with the size per eye), antialiasing (MSAA), texture filtering (anisotropic),
  texture quality, a modern text font, brightness, and post-processing (sharpening, colour style, bloom).
- **VR:** movement (continuous, or Blink / Shift jumps, beta), comfort vignette, camera shake, snap or smooth turning,
  roomscale, physical crouch, menus fixed or following the head, what of the HUD stays on screen, subtitle size,
  the soldier's arms (shown, beta, or hidden), crosshair style, colour and opacity, grenade trajectory, melee by
  swinging the gun, the scope (looked through, or the original full-screen zoom), two-hand steadiness and recoil, objectives on the hand, and vibration strength for shots, hits
  and holsters.
- **CONTROLS:** what each body zone holds, each button's action and shortcut, the dominant hand, which stick moves
  you, with profiles.

Rows marked *Coming soon* are options of the Call of Duty 1 VR mod that are not in this mod yet.

With the Steam version of the game, PLAY starts it through Steam.

Its choices go to `%APPDATA%\CoD2-VR\settings.ini` and take precedence over `cod2_vr.ini`.

### cod2_vr.ini

Everything else is in `cod2_vr.ini`, in the game folder, with a comment on each setting. If the game is under
`Program Files`, open the editor (Notepad) as administrator to save it. The most used ones:

- `[Controllers]` `WeaponOffset*`: gun position in the hand; `MuzzleDistance`: where the shots leave the gun;
  `FireFromGun`: shots from the muzzle (1) or from the eye (0).
- `[Controllers]` `Crosshair`, `CrosshairColor`, `CrosshairOpacity`, `CrosshairSize`, `SwingMelee`, `MeleeSpeed`.
- `[Holsters]`: what each body zone holds and the zones' heights.
- `[VR]` `RenderScale`, `RoomScale`, `WorldScale`, `FxAlways` (effects and decals drawn wherever the gun points).
- `[Comfort]`: the vignette, `ShakeKeep`, `WeaponCamera` (the reload animation moving the view), `SkipInvertMenu`.
- `[HUD]`: the floating screens, `HudMode`, `MenuFollowsHead`, the objectives on the hand, the compass on the forearm
  (`ArmCompass`).
- `[Buttons]`: each button's command (`+cmd` is held while pressed, `a|b` runs `a` on press and `b` on release).

The log is `cod2_vr.log` (under `Program Files` it lands in `%LOCALAPPDATA%\VirtualStore\...`).

## Manual reload progress

Each criterion counts for a third of the percentage:

- **Reload**: the gestures, the magazine, the bolt and the hands.
- **Display**: the rounds left and the parts that blink.
- **Sound**: the sounds of the reload, played as the gesture is made.

<!-- progress -->
**Total: `████████████████████` 100%**

| Category | Progress |
|---|---|
| Pistols | `████████████████████` 100% |
| Submachine guns | `████████████████████` 100% |
| Magazine rifles | `████████████████████` 100% |
| Light machine guns | `████████████████████` 100% |
| Bolt action rifles | `████████████████████` 100% |
| M1 Garand | `████████████████████` 100% |
| Rocket launchers | `████████████████████` 100% |

### Pistols

| Weapon | Progress | Reload | Display | Sound |
|---|---|:-:|:-:|:-:|
| TT-30 | `████████` 100% | ✅ | ✅ | ✅ |
| Colt M1911 | `████████` 100% | ✅ | ✅ | ✅ |
| Luger P08 | `████████` 100% | ✅ | ✅ | ✅ |
| Webley | `████████` 100% | ✅ | ✅ | ✅ |

### Submachine guns

| Weapon | Progress | Reload | Display | Sound |
|---|---|:-:|:-:|:-:|
| MP40 | `████████` 100% | ✅ | ✅ | ✅ |
| MP44 | `████████` 100% | ✅ | ✅ | ✅ |
| Sten | `████████` 100% | ✅ | ✅ | ✅ |
| Thompson | `████████` 100% | ✅ | ✅ | ✅ |
| PPSh-41 | `████████` 100% | ✅ | ✅ | ✅ |
| PPS-42 | `████████` 100% | ✅ | ✅ | ✅ |

### Magazine rifles

| Weapon | Progress | Reload | Display | Sound |
|---|---|:-:|:-:|:-:|
| Gewehr 43 | `████████` 100% | ✅ | ✅ | ✅ |
| Gewehr 43 (scoped) | `████████` 100% | ✅ | ✅ | ✅ |
| SVT-40 | `████████` 100% | ✅ | ✅ | ✅ |
| M1 Carbine | `████████` 100% | ✅ | ✅ | ✅ |

### Light machine guns

| Weapon | Progress | Reload | Display | Sound |
|---|---|:-:|:-:|:-:|
| BAR | `████████` 100% | ✅ | ✅ | ✅ |
| Bren | `████████` 100% | ✅ | ✅ | ✅ |

### Bolt action rifles

| Weapon | Progress | Reload | Display | Sound |
|---|---|:-:|:-:|:-:|
| Kar98k | `████████` 100% | ✅ | ✅ | ✅ |
| Kar98k (scoped) | `████████` 100% | ✅ | ✅ | ✅ |
| Lee-Enfield | `████████` 100% | ✅ | ✅ | ✅ |
| Lee-Enfield (scoped) | `████████` 100% | ✅ | ✅ | ✅ |
| Mosin-Nagant | `████████` 100% | ✅ | ✅ | ✅ |
| Mosin-Nagant (scoped) | `████████` 100% | ✅ | ✅ | ✅ |
| Springfield | `████████` 100% | ✅ | ✅ | ✅ |

### M1 Garand

| Weapon | Progress | Reload | Display | Sound |
|---|---|:-:|:-:|:-:|
| M1 Garand | `████████` 100% | ✅ | ✅ | ✅ |

### Rocket launchers

| Weapon | Progress | Reload | Display | Sound |
|---|---|:-:|:-:|:-:|
| Panzerschreck | `████████` 100% | ✅ | ✅ | ✅ |
<!-- /progress -->

## To do (Extro96's fork)

Extro's list, started on 27 December 2026. The "Note" lines come from reading the code, not from trying it in the game.

### Manual reload

Note: it is in `main` since 30 December 2026, for every weapon the campaign gives (see the progress above).

- [x] Turn the manual reload on / off
  - [x] Bolt action is a separate setting, right below it
  - Note: on by default. Launcher, "Manual reload" (`[ManualReload] Enabled` in `cod2_vr.ini`). The bolt action rifles have
    their own line below it (`BoltAction`), also on by default: either one can be on without the other.
- [x] Highlight the moving parts of the weapons when a reload is needed (maybe with the same blinking yellow as the
      objectives?)
  - [x] The blinking is an option of its own, which can be turned on / off
- [x] Taking the magazine out and looking into it shows how many rounds are left
  - [x] Add grab points on the base of the magazines to take them out (careful with the MP40, I think)
  - [x] On bolt action rifles, the bolt has to be pulled back
    - [x] This does not use up a round
  - [x] Letting go of the bolt or the magazine puts it back in the weapon without a reload
    - Note: on bolt action rifles, the bolt stays where it is let go.

### Weapons

- [x] Weapons with iron sights shoot too high compared with the sights
- [ ] Check whether the original recoil of the flat game is there on top of the recoil simulated for VR, and remove the original one
  - Note: the mod does keep the game's recoil (weapon and camera), and reduces it by 80% when the weapon is held with both hands
    (`UpdateTwoHandKick`, `proxy/cod2_vr.c`). No recoil specific to VR was found in the code: if the game's is removed, one will
    probably have to be made. To be confirmed in the game.
- [x] Adjust the rocket launchers
  - Note: the Panzerschreck, the only one the campaign gives.
- [x] Natural sniper aiming, as in standard VR games
  - Note: tried in the headset, not in a mission yet. Bring the eye to the scope: the zoomed picture is in its glass, nothing to
    press. Settings: `cod2_vr.ini`, `[Scope]`, `LensZoom` (magnification), `LensEyebox`, `LensReach`. The full-screen
    zoom is still there: launcher, "Scope" set to "Original".
- [x] A weapon picked up with the left or the right hand replaces the one on the matching shoulder

### Hands and grips

- [x] Have both hands free. A weapon dropped on the ground goes back to the player's back
  - Note: the weapon stays in the hand that still holds it. Let go by both, it goes straight to the back.
- [x] Grabbing a weapon from the back takes it by its grip: the hand that takes it keeps it and becomes the one that fires
  - Note: the shoulder of the weapon that is already in the other hand gives nothing. `[Holsters] TakeByHand=0` in
    `cod2_vr.ini` goes back to the dominant hand.
- [x] Switch between left-handed and right-handed on the fly by throwing the weapon in the air. The weapon goes back to the
      player's back if it touches the ground
  - The hand that catches the weapon becomes the one that fires. No direct pass from one hand to the other: only the throw, or
    the choice of the hand that takes the weapon from the back.
  - Note: on by default (`[Controllers] ThrowGun` in `cod2_vr.ini`). Open the grip while the hand goes up, close a grip on the
    weapon to catch it. `ThrowGunGravity` sets how fast it falls. Tried in the headset.
- [x] The hands are empty by default: a weapon is in a hand only while that hand is closed
  - Note: `[Controllers] GripHolds=0` in `cod2_vr.ini` goes back to a weapon that stays in the open hand. Tried in the
    headset.
  - The binoculars and a grenade with its pin in follow the same rule. Tried in the headset.
  - The training's potatoes are taken at the grenades' place, also beside their crates, and have no pin. Tried in the
    headset.
- [x] Vibrations of the grenade that match the crosshair's pulses, to tell the time left before it explodes once its pin is
      pulled: one when the pin comes out, then closer and closer together
- [x] Remove the binoculars' grab point on the chest
  - Note: they are at the right hip by default. The launcher's CONTROLS page can put them elsewhere, or on a button.
- [x] Binoculars held in the hand and looked through
  - Note: tried in the headset, but for a real artillery mission. Settings: `cod2_vr.ini`, `[Scope]`, `BinocularsZoom` (magnification),
    `BinocularsSteady`. The game's flat view is still there: `BinocularsInHand=0`.

### Turrets and vehicles

- [ ] Use of the fixed turrets
  - Note: tried once in the headset, then changed: you no longer have to stand in a set place, to be tried again. Close a grip on
    the gun from behind it to hold it, the other hand under the feed, where the magazine goes (the game's model shows none): the
    barrel turns around its mount, your view stays your own, and the trigger of a hand that holds it fires. Open your hands, or push
    the move stick, to let go of it. Setting: `cod2_vr.ini`, `[Turret] Enabled` (0 = as in the flat game).
- [x] Driving the tank (I think there is a mission)
  - Note: there are two, both British: "libya" and "88ridge". The move stick drives and steers the tank, the gun hand aims the
    turret (a mark shows where the shell will go, a dot where the turret is sent: `[Vehicles] Marks`), the trigger fires, A
    held turns the hull to the gun hand. The soldier's hands are drawn and the
    controllers shake (`[Vehicles] Hands`, `Rumble`); through the binoculars held at the eyes, the turret follows them.
  - Note: validated in the headset on the tank's test map, without a head-up display. The two missions are still to be played there.

### Options and comfort

- [x] Add a left-handed option if there is none yet
  - Note: it already exists. Launcher, CONTROLS page, "Dominant hand" (`RightHanded=0` in `[Controllers]`). The weapon
    goes to the left hand, drawn mirrored.
- [x] No head-up information any more: compass, ammo count, stance, grenades, weapon's name, health bar
  - Note: `[HUD] HudMode=5`, the default; launcher, "Messages
    only". Looking at the objectives does not bring them back. The crosshair (a setting of its own), the subtitles, the
    messages and the warnings stay.
- [x] Add the compass on the player's forearm (inner side)
  - Note: on the free arm, on by default. Launcher, "Forearm compass" (`[HUD] ArmCompass`);
    its size and place are `ArmCompassWidth`, `ArmCompassBack` and `ArmCompassOut`.
  - Note: very slight. Extro's guess, not checked yet: the model of the player's body.

## Releases

### v1.0.6

- **Scoped rifles and binoculars zoom for real:** while the game zooms in, its zoomed view is drawn behind the scope or
  binocular overlay, at your eyes, filling your sight (as the original scope of the Call of Duty 1 VR mod). With a scoped
  rifle, hold the free hand's trigger to zoom. Settings in `cod2_vr.ini` `[Scope]`: `Enabled`, `MaxFov`, `Width`,
  `Distance`, `Zoom` (extra magnification).
- **The DVD version is supported:** its `CoD2SP_s.exe` 1.3 has a rewritten header, so the mod and the setup did not
  recognise it. They now check the game's code itself.

### v1.0.5

- **The crash at start with the Steam version is fixed:** Steam's overlay DLL (loaded into every game Steam starts, even
  with the overlay turned off) called the game's present again from inside it, endlessly. The loop is now cut.
- **Binoculars as in the United Offensive VR mod:** while they are up they are aimed with your head (artillery spotting
  works where you look), and their view sits at your eyes, filling your sight.

### v1.0.4

- **Crash at start on some PCs:** a present called again from inside a present (another program hooked into it,
  such as an overlay) now goes straight to the game instead of looping until the game closes.
- **Better crash report:** if the game still closes with a stack overflow, the log lists the programs' modules found
  on the stack, which names the one causing the loop.

### v1.0.3

- **Crash at start on some PCs (Steam version, overlays):** the whole frame presentation, with the Steam overlay and
  any other overlay hooked into it, now runs on the mod's own big stack instead of the game's tiny one.
- **Crash report in the log:** if the game still closes, `cod2_vr.log` now says where (the module and the error), so
  a diagnostic report shows the cause.

### v1.0.2

- **SteamVR, second fix for the crash at start:** the threads the SteamVR runtime makes inside the game got the
  game's tiny default stack too. Every new thread of the game now gets at least 1 MB.

### v1.0.1

- **SteamVR no longer crashes the game at start** (Valve Index and other SteamVR headsets): the game gives each thread
  a very small stack and the SteamVR runtime ran out of it. The VR work now runs on a stack of its own.
- **The shots hit the crosshair**: the crosshair sits where the shots' line meets the world, at any distance, and
  with the gun held up to your eye the shots follow your eye's line along the gun.

### v1.0.0

The first release.

- Stereo rendering from each tracked eye, OpenXR (32-bit), head tracking with position, roomscale (optional).
- The gun in your dominant hand, aimed with the controller; the shots leave its muzzle along the barrel; a crosshair
  where they will hit (style, colour, opacity); two-handed hold.
- The soldier's arms follow your controllers (beta), or only the gun is shown; the gun is mirrored in the left hand.
- Weapons and grenades on your body: shoulders, lower back, left hip (smoke grenades), right hip (binoculars), chest, waist.
- Melee by swinging the gun; use and pick up with either hand; objectives on the back of your hand.
- Continuous movement or Blink / Shift jumps (beta), snap or smooth turning, physical crouch, ladders, head
  collision, comfort vignette, less camera shake, no view movement from the reload animation.
- HUD and menus on a floating screen, HUD modes, subtitle size, the supporters' panel beside the main menu.
- The training mission made for VR: no "aim down the sights" or "invert the mouse" prompts, the mannequin struck
  with the gun, the movies and briefings skipped with the trigger.
- Effects (smoke, fire) and decals no longer vanish when the gun points away.
- Launcher with GRAPHICS, VR, CONTROLS (profiles), MODS and ABOUT, a diagnostic report, and an installer.

## Changing the mod

Much of what looks odd in this fork was done on purpose, and often after another way had been tried in the headset.
Before changing how something plays or works, read its item in [docs/doorstop](docs/doorstop/README.md): what the mod
shall do and why, how the code does it, and the tests that validate it. It is managed with
[Doorstop](https://doorstop.readthedocs.io) (`pip install doorstop`, then `doorstop` to check it).

## Building

Visual Studio with the C++ tools (x86), and the Khronos OpenXR loader in `deps/openxr/`
(`openxr_loader_windows-<version>.zip` from
[OpenXR-SDK-Source releases](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases)).

- `proxy\build.bat` → `proxy\out\d3d9.dll`, `openxr_loader.dll`, `cod2_vr.ini`
- `launcher\build_launcher.bat` → `launcher\out\Call of Duty 2 VR.exe`
- `installer\build_setup.bat` → `installer\out\CoD2-VR-Setup.exe` (embeds the two above)

A version tag (`v1.0.0`) builds everything on GitHub Actions and publishes the release.

### Testing without a headset

`cod2_vr.ini`, `[Debug]` `FakeHeadset=1`: the whole headset path with made-up eyes, shown side by side on the monitor.

## Technical notes

How it was reverse engineered and how the stereo works: [docs/CoD2_VR_RE.md](docs/CoD2_VR_RE.md) (Portuguese).
`tools/` has the helpers used for it.
