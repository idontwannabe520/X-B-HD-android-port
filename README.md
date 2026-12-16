# X-Blades HD for Android (source)

An unofficial port of the PC version of X-Blades HD (GOG) to 64-bit Android, made by static recompilation: the game's x86 code is translated to C and compiled for ARM. It is not an emulator.

**This repository has no game files, no game code and no APK.** It has only the tools that do the translation and the code written for the port. You need your own copy of the game.

> **Get the game:** [X-Blades HD on GOG](https://www.gog.com/en/game/xblades_hd). The port only works with this version.

**It is not a ready-made build kit.** Some steps are still done by hand and are not described in full. It is here for people who want to read it or work on it.

## Status

This source matches version 1.3.

| Phone | GPU driver | Result |
| --- | --- | --- |
| iQOO Neo 8 Pro (Dimensity 9200+) | Built-in | Playable, close to 60 FPS at 1080p with 4x antialiasing (version 0.13) |
| Samsung S22+ (Snapdragon 8 Gen 1) | Turnip (custom) | Works well (version 1.2) |
| Samsung S22+ (Snapdragon 8 Gen 1) | Built-in | Not usable: scrambled picture in 1.2 and 1.3 |

| Part | State |
| --- | --- |
| Levels, saves, sound, touch controls, gamepad | Working |
| Launcher with graphics, sound, control and file settings | Working |
| Choosing your own game folder on the phone | Working |
| Converting the cutscenes on the phone | Works on the S22+ (3 to 5 minutes for all 19) |
| Custom GPU drivers on Adreno phones | Working |

### Snapdragon phones

Use a Turnip driver. On the phone tested, the built-in Qualcomm driver scrambles the picture (blocks in the wrong place, white areas), and the cause is not known. Put a driver package (`.zip`, the adrenotools type that emulators use) on the phone and choose it under **Extras > GPU driver**. No driver is included here. If a custom driver does not start, the app goes back to the built-in one.

**Extras > Snapdragon mode** was added in 1.3 to work around this with the built-in driver. It did not help in any setting.

## How it works

- `tools/disc.py` finds the functions in `xblades.exe` and the two FMOD libraries. `tools/lift.py` turns them into C. `tools/regcache.py` makes that C faster.
- `rt/` replaces Windows: memory, files, threads, input, sound and Direct3D 9 calls.
- Direct3D 9 goes to Vulkan through dxvk-native, with the changes in `patches/`.
- Qualcomm's driver lacks the 16-bit "scaled" vertex formats the menus and videos use. The patch fetches them as normalized values and scales them back in the shader.
- `rt/driver.c` unpacks custom driver packages. libadrenotools loads them.
- `rt/theora.c` decodes the original cutscenes. `rt/conv.c` converts them once with the phone's video encoder.

## What you would need

- [X-Blades HD from GOG](https://www.gog.com/en/game/xblades_hd). `xblades.exe` must be 4,586,328 bytes; other versions will not work.
- Linux, clang, Python 3 with `pefile`, `capstone` and Pillow, Android NDK r27d, and the Android build tools
- dxvk-native `native-1.9.2b` with `patches/dxvk_android.patch`, and the SDL2 headers
- For custom drivers: [libadrenotools](https://github.com/bylaws/libadrenotools) (commit `8fae8ce`) in `third/adrenotools`, with [liblinkernsbypass](https://github.com/bylaws/liblinkernsbypass) (commit `aa39758`) in `third/adrenotools/nsbypass`. Build them with `make -f Makefile.ndk extra`
- An arm64 phone with Android 11 or newer and Vulkan 1.1

`@PORT@` in `ndk.cross` stands for the folder you build in. `pkg/mkapk.py` reads your own signing key from the folder in `KEYDIR`.

## License and legal

The code in this repository is under the MIT license (`LICENSE`), except the dxvk-native patch. The license does not cover the game or anything made from its files.

X-Blades belongs to its owners, including TopWare Interactive and Gaijin Entertainment. This project is not made, approved or supported by them.

Do not share anything made from the game's files. That includes the translated code in `gen/` and `genr/`, and any APK built from it.

`patches/dxvk_android.patch` changes dxvk-native, which has its own license (`patches/DXVK-LICENSE.txt`). libadrenotools and liblinkernsbypass are under the BSD 2-Clause license and are not included here.

The port was written with Claude, an AI assistant by Anthropic.
