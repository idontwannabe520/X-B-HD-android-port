# X-Blades HD for Android (source)

An unofficial port of the PC version of X-Blades HD (GOG) to 64-bit Android, made by static recompilation: the game's x86 code is translated to C and compiled for ARM. It is not an emulator.

**This repository has no game files, no game code and no APK.** It has only the tools that do the translation and the code written for the port. You need your own copy of the game.

> **Get the game:** [X-Blades HD on GOG](https://www.gog.com/en/game/xblades_hd). The port only works with this version.

**It is not a ready-made build kit.** Some steps are still done by hand and are not described in full. It is here for people who want to read it or work on it.

## Status

The game is playable on an iQOO Neo 8 Pro (Dimensity 9200+), close to 60 FPS at 1080p with 4x antialiasing. Other phones have not been tested.

| Part | State |
| --- | --- |
| Levels, saves, sound, touch controls, gamepad | Working |
| Launcher with graphics, sound, control and file settings | Working |
| Choosing your own game folder on the phone | Tested on the PC build only |
| Converting the cutscenes on the phone | Decoder checked against ffmpeg on all 19 videos; the phone's encoder is untested |

## How it works

- `tools/disc.py` finds the functions in `xblades.exe` and the two FMOD libraries. `tools/lift.py` turns them into C. `tools/regcache.py` makes that C faster.
- `rt/` replaces Windows: memory, files, threads, input, sound and Direct3D 9 calls.
- Direct3D 9 goes to Vulkan through dxvk-native, with the changes in `patches/`.
- `rt/theora.c` decodes the original cutscenes. `rt/conv.c` converts them once with the phone's video encoder.

## What you would need

- [X-Blades HD from GOG](https://www.gog.com/en/game/xblades_hd). `xblades.exe` must be 4,586,328 bytes; other versions will not work.
- Linux, clang, Python 3 with `pefile`, `capstone` and Pillow, Android NDK r27d, and the Android build tools
- dxvk-native `native-1.9.2b` with `patches/dxvk_android.patch`, and the SDL2 headers
- An arm64 phone with Android 11 or newer and Vulkan 1.1

`@PORT@` in `ndk.cross` stands for the folder you build in. `pkg/mkapk.py` reads your own signing key from the folder in `KEYDIR`.

## License and legal

The code in this repository is under the MIT license (`LICENSE`), except the dxvk-native patch. The license does not cover the game or anything made from its files.

X-Blades belongs to its owners, including TopWare Interactive and Gaijin Entertainment. This project is not made, approved or supported by them.

Do not share anything made from the game's files. That includes the translated code in `gen/` and `genr/`, and any APK built from it.

`patches/dxvk_android.patch` changes dxvk-native, which has its own license (`patches/DXVK-LICENSE.txt`).

The port was written with Claude, an AI assistant by Anthropic.
