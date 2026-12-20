# Exit Wound 0.8.0

## Firing replay

In **Gameplay**, choose **When someone dies** and enable **Show your character**. The new **Firing replay** dropdown controls a 0.48-second side shot before the selected camera. Hold-to-slow stretches it with the rest of the scene.

| Mode | What you see |
| --- | --- |
| Auto (default) | Live firing takes priority. Otherwise the camera shows captured third-person upper-body motion or a small recoil movement when no usable samples exist. |
| Recorded only | Uses live firing or captured motion. Skips the close-up if neither is available. |
| Off | Keeps the previous camera sequence. |

Exit Wound samples nine upper-body rotations for up to 225 ms after a third-person trigger press. It blends motion relative to the first sample into the current pose. First-person arms cannot supply a matching third-person clip. The feature does not recreate muzzle flashes, sound, shell ejection or the original weapon animation track.

A new press, a reload, a weapon switch or a blocked camera can end the close-up early. It requires a recent player gun hit with a matching equipped weapon and a compatible skeleton. Power armor, predicted shots in flight and quick realtime VATS bypass it. True Third Person still forces the free camera. Follow-up fire may be unavailable in that mode.

## Compatibility checks

The plugin never sends a synthetic firing event. RecoilJiggle 0.7.9 can use the standard firing tag for a recoil pulse. Modern Weapon Behavior 3.1.0 checks the tag in its sighted bolt handler. A graph input may be ignored or routed differently by different weapons. This build avoids that dependency.

For an in-game comparison, use a single-projectile semi-automatic gun, a full magazine, **Any kill** at 100% and a clear space beside the player. Compare Off and Auto under identical conditions. One tap should cost the same ammunition, play the same number of reports and cause the same number of impacts in both runs. Check reload and bolt timing and try a second press during the close-up. Test first and third person separately. Restore the chance setting afterward.

## Build

Extract the source at the repository root including the hidden .github folder and commit. The Windows workflow builds the plugin and runs the portable tests. The **ExitWound** artifact contains the files for the mod manager. The source archive itself is not installable as a mod. The replay needs in-game validation with your animation and camera mods.

Cinematic killcams for Fallout 4 (runtime 1.11.240, F4SE 0.7.9), as a native F4SE plugin: no scripts, no
plugin file, no records to conflict with.

When you kill something, the world drops into slow motion and the camera takes over. The camera
(Cameras page -> **Camera**):

- **Bullet flight (else circling)** (default): the camera **retraces your shot**: it leaves your muzzle, flies the bullet's path,
  pulls up beside the victim and circles them as they go down. Melee kills, explosions and close kills
  skip the flight and go straight to the circling shot.
- **Circling**: no bullet flight, only the circling shot around the victim.
- **Death close-up**: close and low in front of the victim, tilted, slowly pushing in and following the
  body through its death animation. Made for death animation mods.
- **Random**: a different style for each kill, from the ones you turn on.
- **Over your shoulder**: just behind and beside your head; you in the foreground, the victim beyond.
- **Camera distance**: how far shots stand back, and the furthest the overview may go, so nothing looks
  too far out. **Camera shake**: handheld, idle sway (a slow wandering drift), impact, or handheld + impact.
- **Third person during VATS** (optional): realtime VATS, Fallout's VATS or both; back to first person after.
- **Smooth VATS camera** (optional, Compatibility page): in third person during realtime VATS the view follows with a
  delay instead of snapping each time the view lock or Gun Fu turns you onto a new target; the camera turns
  around you by the same amount, so you stay in frame.
- **Realtime VATS killcams**: full, quick (back to the fight sooner, Gun Fu keeps flowing) or last enemy only.
- **Overview**: nothing is followed. A wide shot from the side and above with **you and the victim both
  in frame**, standing still apart from a slow drift while the kill plays out. Indoors it tries smaller
  shots until one fits; if there's no room at all, it circles the victim instead.

Everything is set in-game: Pause menu -> Mod Config -> **Exit Wound**. Changes apply when you close the menu.

- **Gameplay** sets triggers, camera timing, controls and replay.
- **Slow motion** sets playback speeds, hold input and the return to gameplay.
- **Cameras** selects the angle and framing.
- **Visuals** controls lens movement, shake, bars and the HUD.
- **Compatibility** covers VATS and third-person options.
- **Advanced** adjusts the remaining limits, camera distances and kill conditions.

## What it does

- **Every kind of kill**: guns (every shot, including automatic fire and shotguns), melee and fists,
  grenades, mines and explosions. Each can be turned off.
- **Start on the killing shot** (optional): the killcam starts the moment you fire, when the shot should
  kill, and the camera leaves with the bullet. Predicted from the target's health and the damage your recent
  hits with that gun did (armour and perks included); a wrong guess ends the killcam at once.
  **Follow the projectile** (separate switch, killing shot only): the camera chases the real projectile you
  fired, rolling with it, until it hits, then circles the victim. Bullets that don't fly (hitscan, or beams like Spitfire's
  tracers, which turn every bullet into a beam) have nothing to chase: the bullet flight is used instead.
  With a ballistics mod (**Weapons of Fate** and the like: bullets that really fly, at their own speed) the
  killcam waits for the real bullet, and the bullet flight takes as long as it does (up to 4 seconds,
  with a full shot after it). While the bullet is in the air the game slows further (**Bullet in the air speed**, 1% by
  default, Slow motion page) so you can watch it fly, and comes back to the shot speed the moment it hits.
- **VATS Unchained's limb selection** (with a VATS Unchained that has the `VATSUnchained_SetOverlayHidden`
  export): closed by VATS Unchained itself during killcams and brought back after. Stock VATS Unchained:
  its menu is hidden like any other overlay.
- **The camera you had** is kept and checked: third person orbit and zoom, and your view direction, put back
  when leaving a free-camera killcam.
- **When**: a chance for any kill, and separate (higher) chances for sneak kills, critical kills,
  **headshot kills** and the **last enemy of a fight** (or **Last enemy only**: a killcam ends every fight). The highest one that fits is used. Cooldown between killcams, closest and
  furthest kill distance.
- **First and third person.** Not in Fallout's own VATS (it has its own killcam).
- **Bullet flight**: starts at your camera, flies along the bullet's real direction (taken from the hit),
  with a bullet roll that fades out, then eases into the circling shot. The camera stops on whichever side
  of the victim it can actually see them from.
- **Circling shot**: around the victim's body (it follows the ragdoll, smoothed so it doesn't shake),
  sized to the victim: close on a radroach, further back on a behemoth. The starting angle is picked
  with line-of-sight checks, so the camera doesn't start inside a wall.
- **Wall/ceiling camera** (optional): when there's a wall or ceiling near the victim, the camera is fixed
  to it like a security camera and turns to watch the kill. Rays from the victim look for walls and
  ceilings around and above them; higher spots, a comfortable distance and spots that see you too win.
  Walls only, ceilings only, or either. No wall or ceiling near (out in the open): the normal Camera is used.
- **Witness camera** (optional): the kill filmed from a nearby NPC who can see it (an enemy watching
  their friend go down scores highest, then anyone who also has you in view). **Over their shoulder**
  with a tilted, angled view, or **through their eyes**. The camera follows their head if they flinch or
  move. Nobody near can see it: the normal Camera is used. With the wall/ceiling camera also on, either one
  at random.
- **Use them** (wall/ceiling and witness cameras, 50% of kills): how often those two take the place of your Camera when they're
  possible, so the bullet flight and the circling shot still get their turn. Killcams started on the
  killing shot always fly with the bullet.
- **Keeps out of walls**: during moving shots the camera slides in front of walls and ceilings instead of
  going through them, and eases back out when they're gone (like Fallout's own third person camera).
- **Widescreen** (optional): cinematic black bars during killcams, with every HUD element and overlay
  hidden. Bar size as a picture shape (2.39:1, 2.00:1, 1.85:1), worked out from your screen's real shape:
  16:9, 16:10 (Steam Deck LCD/OLED at 1280x800, 1920x1200), 21:9, 32:9, 4:3. A screen already that wide
  gets no bars; or a custom height that's the same everywhere. The bars slide in and out (slide time of
  your choice) or appear at once. No ENB needed: Exit Wound draws them on its own small overlay
  (`Interface\ExitWoundBars.swf`), above the HUD and below the pause menu, only open while they're shown.
- **Focus on the wound**: the camera frames the body part that was hit and follows it as the body
  falls. Headshots frame the head (closer), arm and leg hits lean toward the limb. Uses each race's own
  body part data, so it works for any creature. With VATS Unchained, the part you selected is the one hit.
- **Hold to slow**: during a killcam, hold Jump (or Aim, Sprint, Sneak, Ready weapon) to slow time
  further; the camera move slows with it and the killcam lasts longer (up to 3x). Keyboard, mouse and
  controller use the bound action. Releasing the button restores the scene rate.
- **Slow motion** at the speed you pick (8% by default), easing back at the end.
- **The whole death** (Watch the death play out, on by default): at killcam slow motion a death animation
  would take minutes, so after the shot the game speeds up to 40% (your choice) and the camera stays on the
  victim until the body comes to rest, between 1.5 and 4 game seconds after the death (both your choice).
  Made with death animation mods in mind (Simple Death Reactions and the like). Quick realtime VATS
  killcams skip it.
- **Field of view moves** (subtle by default): the lens moves with the shot. Wide while flying with the
  bullet and a punch in as it hits, a slow push in while circling, a security camera zooming in on the kill,
  a long lens for the death close-up. Your field of view is put back exactly (or left alone if something
  else changes it meanwhile).
- **Stays on the body**: the camera frames the torso's own skeleton, so gore and severed limbs flying off
  don't pull it into empty air, and a limb that came off isn't followed.
- **Inside the level**: every camera spot needs a floor below it (and indoors a ceiling above it), so the
  camera isn't put out in the void beyond the walls or under the ground. No room at all around the victim:
  it films from along your shot, which is known to be clear.
- **Back to your view** (Glide, on by default): at the end the camera glides back to where you were looking
  (following you if you've moved) while the speed comes back, instead of cutting.
- **Your character is shown**: in first person the free camera may not draw your body (only floating
  arms), so the killcam switches to third person for the shot and back to first person after
  (**Show your character**, on by default). The camera takes over a few frames after the switch, once your
  third person body is drawn.

## It always gives everything back

The things that tend to go wrong with killcam mods are handled in code:

- **Game speed** is put back to exactly what it was before (not just 100%), so it works with Jet,
  VATS Unchained's realtime VATS and bullet-time mods. If another mod changes the speed during a killcam,
  Exit Wound stops touching it and leaves it to them.
- **HUD**: hidden by hiding the menus themselves, each one remembered and shown again. No console
  `ToggleMenus`, so the HUD can't be left hidden. Other mods' overlays (minimap, actor widgets, sneak
  vignette, floating subtitles) are hidden too (optional).
- **Your controls**: paused, kept by default (move, look and jump while the killcam plays: your third person camera
  is driven instead of the free camera), or kept only during realtime VATS like VATS Unchained.
  Paused controls use the game's own input layer and are given back. Fighting and sneaking stay
  on, so your weapon stays drawn and you stay crouched. The pause menu still works:
  opening it (or the Pip-Boy, or any menu) ends the killcam at once.
- **Camera**: switched with the game's own free camera toggle and toggled back. If something else takes
  the camera during a killcam, it's left with them.
- **Flying bodies**: in deep slow motion a dying body can get a ragdoll speed far beyond anything real,
  and then fly away when the speed comes back up. The victim's speed is measured during the killcam and
  for a moment after it; a dead body moving faster than any fall is slowed down to a calm drift.
- Loading a save, saving, or dying ends a killcam cleanly.

## Install

- Install the release zip with your mod manager (or extract into `Fallout 4\Data\`).
  Requires F4SE and Address Library for F4SE Plugins. MCM for the in-game menu (optional: without it,
  edit `Data\MCM\Config\ExitWound\settings.ini`).
- Replaces other killcam mods: don't run it together with Ranged Killcam or another killcam mod.

## Works with

- **B.H.O.P.**: your momentum carries on through the killcam (in the air you keep flying, in slow motion).
- **VATS Unchained**: Exit Wound asks it (through its `VATSUnchained_IsRealtimeActive` export) whether
  realtime VATS is on. Killcams can play during realtime VATS (setting "During realtime VATS"): time slows
  further. VATS Unchained sets its speed every frame but only owns it while it stays what it set, so after
  the killcam Exit Wound hands back 100%: realtime VATS takes its own slow motion up again the next frame
  and puts full speed back itself when it ends. Never stuck in slow motion, also if realtime VATS ended
  during the killcam. With Jet (or another slow motion) on before realtime VATS, that speed is handed back
  as it was. Safety net: once realtime VATS is off, a game still slowed 2 seconds later is put
  back to full speed. Its target labels count as an overlay (hidden during killcams,
  never mistaken for a menu; hidden again if realtime VATS is switched on mid-killcam). Its enemy/body-part highlight (VATS Unchained 1.2.5) is taken out of the shot during killcams and comes back on its own right after; realtime VATS carries on untouched. Its armed critical
  strikes aren't marked critical in the hit, so they're covered by their own chance: **Realtime VATS
  kill**. Its hotkeys and its VATS / Pip-Boy buttons are handled by its own input handler and may still
  work during a killcam: switching realtime VATS on or off then is handled (the speed still ends right). Fallout's own VATS never gets a killcam.
- **True Third Person**: it replaces the game's third person camera, so killcams always use the free camera
  with it installed ("keep moving" pauses your controls for the killcam instead; nothing else changes). In
  third person during realtime VATS, its camera doesn't turn with your character, so VATS Unchained's view
  lock (which turns your character) won't move the view: set `OnlyWhenRelaxed=1` in `TrueThirdPerson.ini`
  (the game's own camera while your gun is ready, which VATS always is) or turn off **Third person during
  VATS**. The log says so when it sees that combination.
- **DEF_UI, FallUI HUD, HUDFramework** and other HUD replacers: hidden like the vanilla HUD (Exit Wound
  hides the HUD menu itself, whatever HUDMenu.swf it uses; HUDFramework widgets live inside it). Overlays
  drawn outside the game's menus (ImGui tools such as DearModdingUI) can't be hidden.
- **ENB letterbox**: an ENB's own bars stay on all the time; Exit Wound's only show during killcams. Use
  one or the other.
- **Photo Mode / `tfc`**: untouched. Exit Wound only drives the free camera while its own killcam plays,
  and never starts one while the free camera is already in use.

## How it works (version-specific)

Built for runtime 1.11.240 with CommonLibF4.

- **Kills**: the game's hit event (what hit, from where, sneak, critical) and death event (who died, who
  killed them). The decision is made the frame after a death.
- **Camera**: the free camera state's rotation and position (virtuals 0x0C/0x0D), hooked once and only
  used while a killcam plays.
- **Camera rotation layout** is calibrated against the current first-person view.
- **Every frame** uses an F4SE permanent task. The plugin does not write event traces.
