# Installation and shipping factory checks

[Russian version](installation-and-factory.ru.md) | [Testing index](README.md)

Before installation, run the automated checks in temporary directories to verify the package and the prepared NitroApi library. After installation, use the manual check to test the listen server in the game.

## Installation preflight

Run from the repository root in a supported x86 build environment. The tracked Ninja presets use a named build configuration:

```powershell
cmake --preset ninja-tests
cmake --build --preset ninja-tests-release --target verify-nitro-api-factory
ctest --test-dir build/ninja-tests -C Release -R '^(installation-preflight|nitro-api-shipping-factory.*)$' --output-on-failure
```

The installation check must reject Git LFS pointers, a missing ReGameDLL library, a missing bot database or a missing radio recording before changing the destination. On Windows it must also reject a missing SDL2 runtime or license. With complete inputs, it must install the server library for the selected platform, keep existing game settings and install the profiling runtime when enabled. Repeated Linux installation must preserve the original VGUI backup.

A Windows shipping build packages SDL2 2.32.10 with a display-mode restoration patch. To verify the patch in the game, start from a desktop mode that differs from the saved Windows mode, enter exclusive fullscreen at a lower resolution, and check that switching away and quitting both restore the starting mode.

The checks use temporary destinations inside the build directory. They do not install the build into the developer's game. A passing preflight verifies those conditions; recovery from an operating-system copy failure requires separate evidence.

## Check the built NitroApi interface

Build `verify-nitro-api-factory`. It loads the prepared `nitro_api2.dll`, verifies the version returned by `NITRO_API_001`, and checks subscription and removal through `NITRO_FRAME_LIFECYCLE_001`. If the library or either interface is missing, the check reports an error.

The target is also available in shipping configurations:

```powershell
cmake --preset ninja
cmake --build --preset ninja-release --target verify-nitro-api-factory
cmake --preset ninja-profiler
cmake --build --preset ninja-profiler-release --target verify-nitro-api-factory
```

The prepared NitroApi library, runtime dependencies, and `manifest.sha256` are under `<binaryDir>/nextclient/nitro_api/factory-probe/<config>/`. The manifest identifies the prepared files. The verification target does not install them into the game.

To check a specific Windows build of `nitro_api2.dll`, pass its absolute path to the probe:

```powershell
$prepared = (Resolve-Path 'build/ninja/nextclient/nitro_api/factory-probe/Release').Path
& 'out/bin/Release/nitro-api-factory-probe.exe' (Join-Path $prepared 'nitro_api2.dll')
```

The normal Windows probe is `out/bin/Release/nitro-api-factory-probe.exe`; the profiling probe is under `build/ninja-profiler/out/bin/Release/`. Keep the NitroApi library with its matching runtime dependencies, including Tracy when profiling is enabled.

For Linux:

```bash
cmake --preset linux -DNEXTCLIENT_BUILD_TESTS=ON
cmake --build --preset linux-release --target verify-nitro-api-factory
ctest --test-dir build/linux -C Release -R '^(installation-preflight|nitro-api-shipping-factory.*)$' --output-on-failure
```

The Linux NitroApi library keeps the filename `nitro_api2.dll`. Direct probe execution requires its absolute path and the prepared dependency directory in `LD_LIBRARY_PATH` before startup.

The positive CTest case is `nitro-api-shipping-factory`; `nitro-api-shipping-factory-missing-provider` checks rejection of an unavailable NitroApi library. These checks establish the prepared library's interface availability. Live engine behavior, initialization, and shutdown require separate observation.

## Prepared and installed artifact identity

Build the changed libraries and the modules that use their interfaces from one revision. Use the same platform, preset, configuration, and profiling setting for the entire set. Record the prepared set with absolute paths, byte lengths, and SHA-256 values. Complete checks before installation, then compare every installed file against that manifest.

Compilation, prepared-library checks, installation, and game observations are separate results. Reuse valid checks for an unchanged source/build snapshot. Continue with the relevant [monitor](performance-monitor.md), [material scene](material-editor-scene.md), or [Studio](studio-rendering.md) procedure.

## Manual listen server check

Use a [separate game copy](../../README.md#installation) with the complete package. ReGameDLL enables bot support on listen servers automatically.

1. In **New Game**, select `de_dust2`, allow at least four players, enable two bots and select Hard difficulty. Join a team. On a map without a navigation file, let the bots finish analyzing the map and rejoin after the map reloads.
2. Run `game version`, `bot_difficulty`, `bot_quota` and `status` in the console. Expect ReGameDLL `5.30.0.814` (possibly with the `-dev` suffix), difficulty `2`, quota `2` and two bots alongside the host. Check that the bots move after freeze time.
3. Run `bot_kick` and check that the host remains alone. Run `bot_add_t` and `bot_add_ct` and confirm that each team gets one bot.
4. Disconnect, start another game with bots unchecked and join a team. Expect `bot_quota 0` and no bots.
