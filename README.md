# Dovahmon

Capture, store and summon rideable dragons. ESP-less SKSE plugin for Skyrim SE (1.5.97), AE (1.6.x, 1.7.x) and VR (1.4.15), all with the same DLL.

## Requirements

- SKSE64 and Address Library for SKSE Plugins, or SKSEVR and VR Address Library for SKSEVR (0.194.0 or newer)
- Dawnguard and Dragonborn (included in SE, AE and VR)
- The latest [Microsoft Visual C++ Redistributable (x64)](https://aka.ms/vc14/vc_redist.x64.exe)

## Use

Press **K** (`iMenuKey` in `Dovahmon.ini`) to open the menu. It only shows the options that apply:

| Option | What it does |
| --- | --- |
| Capture *name* | Takes the friendly dragon under the crosshair, or the nearest one within `fCaptureRange`. Unique, quest and conjured dragons are refused. |
| Summon Dragon | Pick a stored dragon. It lands about 1000 units away and is tamed through vanilla Bend Will, so you can ride it right away. Outdoors only, one at a time. |
| Recall *name* | Sends the summoned dragon back from anywhere, indoors included (not while you ride it). It stays in your collection. |
| Release Dragon | Removes a stored dragon from the collection for good (10 slots). |

In VR the menu opens with the same keyboard key; there is no controller button for it.

Settings live in `Dovahmon.ini`. If SKSE Menu Framework is installed (optional), the **Dovahmon > Settings** page edits them in game. Changes apply at once and are saved back to the INI.

How it behaves:

- **Bend Will:** a summoned dragon follows vanilla rules. After an in-game hour of taming it flies off but stays friendly; summon it again to call it back. Capture and Recall first release the dragon from the vanilla tame quest cleanly, so Bend Will keeps working.
- **Protected dragons:** unique, essential and quest dragons (Paarthurnax, Mirmulnir, modded quest bosses...) are refused, and so are conjured ones. The exact reason goes to `Dovahmon.log`. `bAllowUniqueCapture = true` lifts this for unique and quest dragons, at your own risk: capturing one can break its quest for good. Conjured dragons are always refused.
- **Mission dragons:** a wild dragon that an active quest is after (a bounty, a Companions or Blades dragon hunt, a mod's quest) is refused until that quest is over, because the quest waits for its death. The other way round isn't covered: the Blades' hunt may later pick a lair whose dragon you already captured. `setstage FreeformSkyHavenTempleB 20` in the console counts it as slain.
- **Where you can summon:** Skyrim, Solstheim, Blackreach, the Forgotten Vale, the Soul Cairn, Apocrypha and open modded worldspaces. Not in interiors, caves, walled cities, Skuldafn or Sovngarde, and not in Apocrypha while Miraak's last quest is running, because a dragon dying there would break that fight.
- **Where you can ride:** Bend Will doesn't work in Blackreach, the Forgotten Vale and the Soul Cairn, so a dragon summoned there fights for you but can't be ridden.
- **Modded worldspaces:** any modded exterior works unless its flags mark it as a small world, a cave (fixed dimensions) or a walled part of another worldspace. The first summon there adds it to vanilla's allowed-worldspace list for this save, so you can ride there too.
- **What gets removed:** captured dragons placed by a plugin are only disabled. Spawned (0xFF) dragons are deleted.
- **When a summoned dragon falls** (`Dovahmon.ini`):
  - `bPermadeath = true` (default): it is mortal. If it dies it leaves your collection for good, and its corpse keeps its soul and loot.
  - `bPermadeath = false`: it can't die and carries no items. Beaten, it faints, is recalled, and rests for `fDefeatCooldownSeconds` (default 120) before it can be summoned again. The Summon list shows the time left. Waiting or sleeping shortens it, like a shout cooldown.

## Build

Needs xmake, MSVC (Visual Studio 2026) and the Creation Kit's Papyrus compiler. One DLL covers SE, AE and VR. Run it from PowerShell: under Git Bash, xmake picks MinGW unless you pass `-p windows`.

```powershell
git submodule update --init
xmake f -p windows -m releasedbg -y
xmake
```

The build compiles `scripts/Source/DovahmonUtil.psc` and copies everything into the MO2 mod folder `F:\Facti\mods\Dovahmon`. Both paths are set at the top of `after_build` in `xmake.lua`; any path that doesn't exist is skipped.

## Install

In MO2, enable the **Dovahmon** mod (or install these files into `Data`):

```
SKSE/Plugins/Dovahmon.dll
SKSE/Plugins/Dovahmon.ini
Scripts/DovahmonUtil.pex
```

The collection is saved in the SKSE co-save. Before uninstalling, recall your summoned dragon.

## License

Copyright (C) 2026 hasaryo

[GPL-3.0-or-later](LICENSE), as required by [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG), which is statically linked.
