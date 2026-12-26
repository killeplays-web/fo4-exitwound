# Exit Wound 0.9.1

Cinematic killcams for Fallout 4 (runtime 1.11.240, F4SE 0.7.9), as a native F4SE plugin.

## The killcam

On a confirmed kill, the view cuts straight to the enemy. It holds the same angle while
following the body and cuts back to gameplay when the scene ends.

**Camera → Wound camera** follows the struck body part from that same fixed angle.
If the part is missing or separates from the body, the camera follows the torso.
**Camera distance** adjusts both views. Wall and floor avoidance can move the camera
without turning it.

## Timing and controls

- **Dynamic death aftermath** watches the skeleton until the body settles or the time limit expires.
- **Keep moving** lets you walk and fire during the killcam.
- **Hold to slow** runs the scene at 30% speed while you hold Jump or another selected action.

## Settings

Open **Mod Config → Exit Wound**. Wound camera uses the existing `bFocusWound` setting.
New installs start with the normal enemy view. Older settings for bullet flight, prediction,
orbit, tilt, shake, zoom effects and the timing readout are ignored.

Distance filters, the recent hit window, player visibility and bar size and animation remain
available in the INI. Values in `Data/MCM/Settings/ExitWound.ini` override packaged defaults.

## Install

- Install the release zip with your mod manager (or extract into `Fallout 4\Data\`).
  Requires F4SE and Address Library for F4SE Plugins. MCM for the in-game menu (optional: without it,
  edit `Data\MCM\Config\ExitWound\settings.ini`).
- Replaces other killcam mods: don't run it together with Ranged Killcam or another killcam mod.

## Works with

- **B.H.O.P.**: your momentum carries on through the killcam (in the air you keep flying, in slow motion).
- **VATS Unchained RD 1.3.0** uses confirmed deaths during realtime VATS. When Gun Fu or manual targeting switches to another actor, the camera yields. Losing the lock alone leaves the scene running.
- **Target highlight** follows the overlay setting. On the recognized stock 1.3.0 build, Exit Wound temporarily changes one branch displacement in memory to use the mod's own highlight cleanup path. The original byte is restored on exit. No DLL file is edited. Unknown builds use available exports and menu visibility only, without direct target or ownership checks.
- **Slow motion** uses the live ownership flag on the recognized build. If VATS owned time, Exit Wound returns to 1x so VATS can resume its own speed. An external timer change ends Exit Wound's control. Other builds use the configured percentage as an estimate, reading the plugin INI, MCM defaults and MCM user settings in order.
- **True Third Person** no longer forces the free camera. **Keep moving** uses the third-person camera with gameplay controls. If the camera conflicts with view lock, set `OnlyWhenRelaxed=1` in `TrueThirdPerson.ini`. Extra VATS smoothing stays off when TTP controls the camera.
- **DEF_UI, FallUI HUD, HUDFramework** and other HUD replacers: hidden like the vanilla HUD (Exit Wound
  hides the HUD menu itself, whatever HUDMenu.swf it uses; HUDFramework widgets live inside it). Overlays
  drawn outside the game's menus (ImGui tools such as DearModdingUI) can't be hidden.
- **ENB letterbox**: an ENB's own bars stay on all the time; Exit Wound's only show during killcams. Use
  one or the other.
- **Photo Mode / `tfc`**: untouched. Exit Wound only drives the free camera while its own killcam plays,
  and never starts one while the free camera is already in use.

## How it works (version-specific)

Built for runtime 1.11.240 with CommonLibF4.

- **Kills**: the game's hit event (weapon, body part, sneak, critical) and death event (who died, who
  killed them). The decision is made the frame after a death.
- **Camera**: the third-person and free camera states' rotation and position (virtuals 0x0C/0x0D), hooked once and only
  used while a killcam plays.
- **Camera rotation layout** is calibrated against the current first-person view.
- **Every frame** uses an F4SE permanent task. The plugin does not write event traces.

## Build

Every push runs the Windows workflow, which builds the plugin and runs the camera and timing tests. Download
the **ExitWound** artifact and install it with your mod manager.
