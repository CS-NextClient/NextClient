# NextClient

A modification of the Counter-Strike 1.6 client. It ships replacement libraries alongside the stock game and patches Valve's engine (`hw.dll` on Windows, `hw.so` on Linux) at run time rather than replacing it. A Steam copy of the game is required.

## Directory instructions

Read the applicable directory `AGENTS.md` files when changing or reviewing a subsystem, including when Codex starts in the repository root. Start with the module rules below and follow the links for the code involved.

- Radar: [client module](nextclient/client_mini/AGENTS.md) and [radar](nextclient/client_mini/src/hud/radar/AGENTS.md).
- Shader rendering: [engine module](nextclient/engine_mini/AGENTS.md) and [renderer](nextclient/engine_mini/src/graphics/render/AGENTS.md).

## Modules

| Path | Ships as | What it is |
|---|---|---|
| [`nextclient/launcher`](nextclient/launcher/AGENTS.md) | `cstrike.exe` | process entry point, updater, whole-process relaunch |
| [`nextclient/engine_mini`](nextclient/engine_mini/AGENTS.md) | `next_engine_mini.dll` | runtime detours and byte patches of the stock `hw.dll` |
| [`nextclient/client_mini`](nextclient/client_mini/AGENTS.md) | `cstrike/cl_dlls/client_mini.dll` | HUD, view, weapons, radar |
| [`nextclient/gameui`](nextclient/gameui/AGENTS.md) | `cstrike/cl_dlls/GameUI.dll` (Windows), `cstrike/cl_dlls/gameui.so` (Linux) | VGUI menus; CEF-backed HTML UI on Windows |
| `nextclient/filesystem_proxy` | `FileSystem_Proxy.dll` | filesystem interposer |
| `nextclient/steam_api_proxy` | `steam_api.dll` | Steam API interposer |
| [`nextclient/packages`](nextclient/packages/AGENTS.md) | static and interface libraries | shared code: `ncl_math`, `ncl_utils`, `ncl_gl`, `ncl_image`, `ncl_material`, `ncl_perf`, `ncl_studio`, `task_coro`, `data_*`, `hwid_collector`, `gameplay` |
| [`nextclient/nitro_api`](nextclient/nitro_api/AGENTS.md) | `nitro_api2.dll` | engine address and hook layer |
| [`nextclient/goldsrc_abi`](nextclient/goldsrc_abi/AGENTS.md) | headers only | clean-room declarations of the stock engine ABI, namespace `goldsrc` |
| `dep/ncl-hl1-source-sdk` | `vgui2.dll` (Windows), `vgui2.so` (Linux) | HL1 SDK fork: `tier1`, `tier2`, `vgui2`, `mathlib`, `cef`, HLTV |
| `assets/` | copied into the game directory | resources, schemes, localization, shaders |
| `test_support/plugins/` | test server plugins | AMX Mod X test fixtures: `nextclient_testlab`, `nextclient_materials_test` |
| `test_support/runtime/` | test runtime dependencies | DLLs copied to test output directories by CMake |

All native client modules are 32-bit (`x86-windows-static` on Windows, `x86-linux` on Linux), because the engine they load into is. Third-party dependencies come from the vendored `vcpkg/`, wired in by the `base` configure preset.

## Build

Tracked configure presets are `ninja`, `ninja-tests`, `ninja-profiler`, `ninja-profiler-tests`, `vs2022`, `vs2022-tests`, `vs2026` and `linux`. Each has a matching `-release` build preset; `ninja`, `vs2022`, `vs2026` and `linux` also have `-debug` build presets.

`CMakeUserPresets.json` is untracked and machine-local: that is where a developer adds custom presets carrying their own `NEXTCLIENT_INSTALL_DIR`. Select a preset supported by the available toolchain and configure it before building. Build directories come from the selected configure preset's `binaryDir`. The Ninja generator is Multi-Config, so every build names a configuration.

```bash
cmake --build --preset ninja-debug --target client_mini
```

- Build one target per command so its result and log can be checked separately.
- Locate CMake in the current environment; if it is unavailable on PATH, use the installed executable's
  full path. For Ninja builds with MSVC, initialize the x86 compiler environment using the installed
  Visual Studio tools (`vcvarsall.bat x86` or an x86 developer shell).
- `engine_mini` and `gameui` collect sources with `file(GLOB_RECURSE ...)` and no `CONFIGURE_DEPENDS`. A new `.cpp` is absent from the build until the configure step runs again; referencing its symbols before then causes an unresolved symbol at link time. `client_mini` lists its sources instead, so a new file has to be added to `nextclient/client_mini/CMakeLists.txt`.

## Deploy

Shared-library and executable output roots are `<binaryDir>/out/bin/<config>/` when tests, profiling or UNIX are enabled, and `<sourceDir>/out/bin/<config>/` otherwise. Windows client and GameUI DLLs add `cstrike/cl_dlls/` below that root. `engine_mini-tests`, `gameui-tests` and `nitro_api-tests` use `<binaryDir>/nextclient/<module>/tests/<config>/` instead. Static libraries use their target's archive output directory.

Building an individual module target does not install it into the game at `NEXTCLIENT_INSTALL_DIR`. `BUILD_ALL` exists only when `NEXTCLIENT_BUILD_TESTS=OFF`; it builds the shipping modules and invokes the shared installation recipe when `NEXTCLIENT_INSTALL_DIR` is set. The complete material LFS preflight runs before any destination change, including Linux VGUI backup. With `NEXTCLIENT_BUILD_TESTS=ON`, `engine_mini` is a static library for tests; use a non-test configuration to build its shipping DLL.

Deploy the affected providers and their consumers from one source snapshot, platform, build preset, configuration and profiling setting. Follow the changed interface through its consumers; monitor changes can include NitroApi, engine, client, GameUI and launcher. Include the matching Tracy runtime when profiling is enabled. Record a manifest of the complete prepared module/resource set with source/build identity, absolute paths, byte lengths and SHA-256 values; verify every copied file against that manifest. Complete the affected builds, checks and [actual shipping-factory smoke](docs/testing/installation-and-factory.md) before requesting application closure for installation, then copy the prepared files and verify their hashes.

Use the feature procedures for [monitoring](docs/testing/performance-monitor.md), [material editor scenes](docs/testing/material-editor-scene.md) and [Studio rendering](docs/testing/studio-rendering.md). Ownership and shutdown rules remain in the [NitroApi lifecycle](nextclient/nitro_api/AGENTS.md#frame-lifecycle), [monitor](nextclient/engine_mini/src/performance/AGENTS.md), [renderer](nextclient/engine_mini/src/graphics/render/AGENTS.md) and [GameUI material authoring](nextclient/gameui/AGENTS.md#material-authoring-ownership) guides.

## Tests and verification

```bash
cmake --build --preset vs2022-tests-release --target client_mini-tests
```

Test targets require `NEXTCLIENT_BUILD_TESTS=ON`, enabled by the tracked `vs2022-tests`, `ninja-tests` and `ninja-profiler-tests` presets or a local preset. Available targets are grouped below:

- Module tests: `client_mini-tests`, `engine_mini-tests`, `gameui-tests`, `drag-value-label-tests`, `material-preview-panel-tests`, `nitro_api-tests` and `ncl-entity-message-tests`.
- Shared package tests: `nitro_utils-tests` (Linux), `ncl_math-tests`, `ncl_studio-tests`, `data_types-tests`, `view-tests`, `crosshair-tests`, `key-binding-tests`, `settings_code-tests`, `ncl_image-tests` and `ncl_perf-tests`.
- Renderer and lifecycle tests: `renderer-lifecycle-tests`, `material-lifecycle-tests`, `performance-history-tests` and `preview-model-tests`.
- Offscreen GL tests: `radar-gl-tests`, `performance-gl-tests`, `studio-capture-gl-tests` and `scene-preview-gl-tests`.
- Conditional tests: `diagnostic-profiling-tests` and `profiling-connection-tests` additionally require `USE_PROFILER=ON`; `updater-test` requires Windows and `NEXT_LAUNCHER_ENABLE_UPDATER=ON`.

Build `verify-nitro-api-factory` for the real shared-provider check, or `nitro-api-factory-probe` for an explicit absolute provider path. Both targets are available outside test configurations and are excluded from ordinary shipping/install dependencies. With tests enabled, CTest registers `installation-preflight`, `nitro-api-shipping-factory` and `nitro-api-shipping-factory-missing-provider`; see the [installation/factory procedure](docs/testing/installation-and-factory.md) for executable commands and paths.

These tests run without the live engine. Keeping logic on that side makes it testable; offscreen GL tests additionally exercise rendering with their own context.

Do not launch the game to check a change. The loop is a build plus the unit tests; the developer runs the game and reports back. When something has to be observed at run time, add a console command that dumps the state rather than driving the game.

## Code review

Read the applicable directory rules and establish the comparison base before editing or reviewing. For a single commit, use its parent. For a branch, include all feature commits and exclude changes brought in from upstream. Keep the same base through the final check. Trace affected callers, owners and consumers outside the diff. Historical sessions explain why a constraint exists, but an unmerged feature or a superseded implementation is not a fact about the current checkout.

Cover these areas where the change touches them:

- **Lifetime and ordering:** initialization, reset, disconnect, normal and fatal shutdown;
  subscriptions, callbacks and work that can continue after cancellation.
- **ABI and NitroApi:** layout, pointer depth, calling conventions, public member offsets, hook IDs
  and the address-provider registration path.
- **Duplication and architecture:** ownership of state, existing STL/EASTL or package helpers,
  repeated policy and an API whose name no longer describes its behavior.
- **GL resources and state:** context lifetime, framebuffer selection, state restoration and draw
  order across the stock and replacement renderers.
- **Behavior:** actual recipients and timing of engine messages, observer modes, stale state,
  failure paths and preservation of stock callback contracts.
- **Project conventions:** apply the root and local conventions to the changed code. For C++,
  use the [style audit](#required-style-audit) to track this part of the review. Avoid unrelated style cleanup.
- **Verification:** tests that exercise the failure scenario, affected consumers, a current CMake
  graph and the distinction between compilation, installation and runtime observation.

After applying review fixes, make a separate pass over the final diff against the original base. For a convention violation, cite the line and the rule it violates. For each new helper method or class, check existing implementations and identify the behavior that requires separate code.

A behavioral finding identifies the trigger, the incorrect result and a precise code location, backed by the actual call path or a reproducing test. Separate confirmed defects from open questions; discard a candidate when the code proves its precondition cannot occur. Do not report a hypothetical guard or a preference as a demonstrated bug. State the checks performed and relevant coverage limits.

## Conventions

Read the [conventions reference](AGENTS.conventions.md) for documentation structure and language, naming, comments, declarations, code layout, and API design before editing or reviewing the relevant material.

### Required style audit

Review every file in the requested diff. Read new files in full and limit edits in existing files to the changed code. Check deletions, shaders, scripts, resources, documentation and other files outside the C++ checks separately.

For changes involving C++ sources or headers, run these commands from the repository root with Python 3.10 or later in a virtual environment. Set `BASE` to the comparison commit from [Code review](#code-review). For a committed snapshot, replace `--worktree` with `--head HEAD` in both runs.

```sh
python -m pip install -r tools/style_audit/requirements.txt
python tools/style_audit/audit.py --base "$BASE" --worktree
python tools/style_audit/audit.py --base "$BASE" --worktree --require-review
```

The audit reads [rules.json](tools/style_audit/rules.json) from the worktree or the selected commit. It defines file extensions, member group order, the manual checklist, rule descriptions and levels. Naming patterns match the entire name. A `required_pattern` flags a mismatch and a `flag_pattern` flags a match. Keep these settings consistent with the conventions reference. Any change to the file invalidates all review keys for that comparison.

Between runs, use `build/style-audit/report.json` to locate changed ranges, applicable instructions and findings. Work through `queue.jsonl` during the code review, including files without findings. Inspect parser gaps manually and resolve formatter suggestions against the readability rules. Preserve ABI and line endings. Append each reviewed file's queue record to `reviews.jsonl` in the same directory with a specific `note` describing the checks, fixes and any justified exceptions. Do not blanket-approve the queue.

Repeat the audit after edits. A changed file or rule invalidates the corresponding review. Before reporting completion, verify the expected file count and a successful `--require-review` run. Report the comparison commits, outstanding findings, exceptions and any checks that could not run. A passing audit only verifies the automated rules and the presence of review records.

### Project-wide rules

**Documentation.** Keep maintained guides, references, and test procedures under `docs/`, in English (`.md`) with Russian translations in matching `.ru.md` files. Root README files remain project entry points, and directory-specific `AGENTS.md` files stay beside their code. Use `.superpowers/` for design drafts, implementation plans, and session reports; that directory is ignored by Git. Keep procedures, references, and test cases separate, and link each translation to its counterpart. In human-facing Markdown documentation, keep each prose paragraph on one source line. Do not insert hard wraps at a fixed column width. Preserve structural and intentional line breaks in lists, tables, code, and diagrams.

**Interface versions.** NextClient ships its launcher and libraries as one build. Each consumer uses only the interface version provided by that build. Mixing libraries from different builds is unsupported. If a library does not expose the required interface, stop loading and report the library name and the required interface identifier. Falling back to another version or silently disabling the feature masks an incompatible installation. Compare a factory interface with the latest published release that contains it. If its ABI changes, allocate one new version for the next release and keep that number throughout development of that release. New interfaces start at `001`. Keep provider registrations, consumers, and maintained documentation consistent.

**Changes.** Keep them tightly scoped and format only the lines you touched, with the root `.clang-format`: the committed tree is not uniformly format-clean, so reformatting a whole file buries the change in noise. Prefer a deterministic fix to a defensive guard; a check that cannot fire is noise, and a state that cannot occur should fail loudly rather than be papered over.

**Commits.** Write a short, single-line subject beginning with a lowercase letter. Check the original request and any task report for a GitHub issue before committing. When the commit implements an issue from this repository, append `(#<number>)` to the subject.

## GitHub release notes

- Check recent releases and compare the relevant tags with the intended release revision. Write for players and AMX Mod X plugin authors. Describe visible changes, requirements and fixes. Omit internal protocols, capability negotiation and implementation details.
- Keep the established title, installation warning and installation link. Use `## EN` followed by `## RU`. In each language, use numbered lists under `### Features and changes` and `### Fixes` or `### Функции и изменения` and `### Исправления`.
- For a stable release following previews, start each list with changes since the last preview, without a separate label. Continue numbering under `**From <stable> to <preview>**` or `**От <stable> до <preview>**` for earlier changes. Use the actual comparison tags and list each change once.
- Write each language naturally. In Russian, avoid starting follow-up sentences with «Он» when describing software. Name the feature or combine the sentences. For additions to the cvar sandbox, simply list the new cvars.
- Link to practical guides in the reader's language. For server APIs, use [NextClientServerApi](https://github.com/CS-NextClient/NextClientServerApi) guides or documented Pawn functions in `next_client_api.inc`. Pin line links to a commit. Avoid links to wire formats and internal architecture.
- Proofread both versions independently, then check that the items, conditions, numbers, commands, contributor credits and issue or PR references match. Verify link destinations and the saved draft on GitHub.

## Traps

- Line endings are mixed across the tree. Preserve whatever a file already uses; never normalize a whole
  file, or the diff stops showing the change.
- `assets/cstrike/resource/nextclient_*.txt` are UTF-16 LE and the English one carries a double BOM.
  Use an editor or script that preserves UTF-16 LE, the existing BOM sequence and line endings.
  Verify these properties after saving.
- Engine facts (addresses, globals, function signatures) belong in NitroApi, which resolves them per
  build, not in a hardcoded copy next to the code that needs them.
- Player-facing resources, scheme entries and localization strings belong under `assets/`. Cvar defaults belong in their owning C++ tables; shipped configuration files serve intentional presets or user-facing workflows.
