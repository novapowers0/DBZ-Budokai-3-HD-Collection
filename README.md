<p align="center"><img src="docs/logo.png" alt="Dragon Ball Z Budokai 3 HD Recomp" width="480"></p>

# DBZ Budokai 3 HD Collection

<p align="center"><strong>Windows x64 · What-If stories · Modding Kit</strong></p>

English · [Español](README_ES.md)

A native port of *Dragon Ball Z: Budokai 3 HD Collection* (Xbox 360), built with the [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk). It statically recompiles the original PowerPC code and adds a launcher, a mod system and new ways to play. You'll need your own legal copy of the original game; its files are not included.

**[Download](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/releases/latest)** · [Install](#install-and-update) · [Complete save](#complete-save) · [What's new in 1.5.8](RELEASE_NOTES_v1.5.8.md)

## Highlights in 1.5.8

| Play | Discover | Create |
| --- | --- | --- |
| Browse the classic fighter wheel in local matches and bring up to two companions into Hero Mode. | Try Another Road from Dragon HUB and download Future Gohan through the What-If story **La mano en la nuca**. | Use **Image colours** and **Voices** in the optional Modding Kit. |

## Install and update

| | What to do |
| --- | --- |
| **First time on Windows** | Extract the whole Windows ZIP from **Assets**. Open `dbz3.exe`, select your Xbox 360 ISO or extracted Budokai 3 files and press **PLAY**. |
| **Updating** | Close the game and launcher. Back up your saves, settings and mods, then extract the whole new ZIP over the game so the executable and DLLs are updated together. |
| **Linux and Mac** | Check **Assets** for Linux amd64 (**beta**, Vulkan) and Apple Silicon (**experimental**) builds. |

[Folder layouts and backup steps](RELEASE_README.md#install-and-update) · [Linux guide](docs/LINUX.md)

## Complete save

From **Home**, open **100% save** beside **PLAY**. Using the complete save **replaces your original Budokai 3 progress**. The launcher backs up your save first. Open the same option and choose **Restore my save** to go back to the save from before the last unlock. If the two unlock files are missing, extract `mods_nativos/partida_100` again from the corrected game ZIP. [Unlock and restore guide](RELEASE_README.md#complete-save)

## What you can play

Go past the last row of the game's main menu to reach **Dragon HUB**. Find **Survivors**, **Dragon Rogue**, **Hero Mode** and **Tag Team** (all **beta**), along with **Dragon Tactics**, **Dragon World** and **Infinite World** (**experimental**). **Another Road** (**beta**) needs its own download when available in the launcher. **Online** (**beta**) requires the same version on both PCs. [Mode guide](docs/jugador/MODOS_Y_RETOS.md) · [Release notes and known limits](RELEASE_NOTES_v1.5.8.md)

## Mods and Modding Kit

Open **Nova’s Mods** in the launcher to browse downloads. If prompted, place your read-only access file next to `dbz3.exe`. Use the **Mods** tab to manage what you install. To make your own, extract the optional 1.5.8 Kit over the installed game and run `DBZ3_ModKit.bat`. It includes portable Python. [Modding Kit quick guide](docs/02_mods/KIT_GUIA_RAPIDA_EN.md)

## Help and documentation

- If the game cannot start, check the selected Budokai 3 files and region. If files are missing or mixed across releases, extract the full ZIP again. [Install guide](RELEASE_README.md#install-and-update) · [Required files](baserom.md)
- For bug reports, include your version, operating system, game region, steps to reproduce and the newest file in `logs/` after reviewing it. [Issues](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/issues)
- Generate the recompiled source locally from your own `.xex`. [Documentation index](docs/README.md) · [Build guide](docs/05_build/COMO_COMPILAR.md) · [ReXGlue SDK patches](patches/README.md) · [Changelog](CHANGELOG.md)

## Credits and support

- **🇮🇹⚠ 𝐒𝐏𝐈𝐃𝐄𝐑 ⚠🇮🇹** — *Infinite World* decompilation used to port the map, missions, minigames and animations.
- **@ArielPVB** — models for Guldo, Jeice, Burter, Zarbon (both forms), Dodoria and Android 19 in the optional character pack.
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) — static recompilation tools and runtime, derived from [Xenia](https://xenia.jp).
- [DBZ Burst Limit Recompiled](https://github.com/iExplosiveRage/DBZ-Burst-Limit-Recompiled) by **iExplosiveRage** — inspiration and SDK improvements for the quick menu, FPS panel, live video settings and FSR, adapted from the `burstlimit` branch of [iExplosiveRage/rexglue-sdk](https://github.com/iExplosiveRage/rexglue-sdk).
- [WistfulHopes/DBZ1](https://github.com/WistfulHopes/DBZ1) — SDK API reference.
- The Budokai modding community — tools, reference lists, models and Infinite World ports used by the character pack. **[SSGPrinceVegeta](https://x.com/SSGPrinceVegeta)** — HD texture pack.
- [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB) — controller mappings.
- **NovaPowers** — launcher, mod system and tools.

[Support the project on Ko-fi](https://ko-fi.com/novapowers). Support is optional; the port is free.

Copyright (c) 2026 **NovaPowers** · [MIT License](https://github.com/novapowers0/DBZ-Budokai-3-HD-Collection/blob/master/LICENSE). Unofficial, non-commercial project for research and preservation. Not affiliated with or endorsed by any Dragon Ball rights holder.
