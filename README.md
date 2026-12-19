# FovMenu for GTA V Enhanced and Legacy

Press **F7** in Story Mode to adjust your first-person field of view while you play. Set separate values for walking, driving, hipfire and aiming down sights (ADS), preview changes instantly, and pick up where you left off next time.

Each slider adds **−10° to +35°** to the game's vertical FOV. Set it to **0** to use the game's default for that camera.

**Hipfire** adjusts first-person aiming without looking down the sights. **ADS** adjusts aiming down sights, including the separate sight camera. Both settings apply on foot and default to zero when missing from an existing INI.

## Installation

1. Install [Script Hook V](https://www.dev-c.com/gtav/scripthookv/) and an ASI loader compatible with your edition of GTA V.
2. Extract the contents of `FovMenu.zip` into the folder containing `GTA5_Enhanced.exe` (Enhanced) or `GTA5.exe` (Legacy). The same ASI detects either edition automatically. If you're updating, keep your existing `FovMenu.ini` to preserve your settings.
3. Launch Story Mode, switch to first person, and press **F7**.

## Controls

- **F7** opens or closes the menu.
- **Up / Down** cycles through available cameras.
- **Left / Right** adjusts the selected FOV. Hold to keep adjusting.
- **Delete** resets the selected camera to its default.

Settings save automatically. To change the menu key, edit `ToggleMenu=F7` in `FovMenu.ini` and restart the game. Use F1–F24, A–Z, or 0–9.

If a slider is unavailable or only one ADS mode changes, check the detected edition and individual camera entries in FovMenu.log next to the ASI. A game update or another camera mod may prevent a match.

## Credits

- Alexander Blade for [Script Hook V](https://www.dev-c.com/gtav/scripthookv/).
- paulopatine for the camera research [GTAV.FirstPersonExtended](https://github.com/paulopatine/GTAV.FirstPersonExtended).
- [Rose](https://github.com/RoseTheFlower) for the [GTA V Enhanced FOV and Ultrawide](https://www.nexusmods.com/gta5enhanced/mods/26) mod that inspired this project.
