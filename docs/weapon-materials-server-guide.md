# Applying server materials

[Russian translation](weapon-materials-server-guide.ru.md) | [API reference](weapon-materials-server-api.md) | [Authoring guide](weapon-materials-authoring.md)

Server material delivery requires AMX Mod X and the NextClientServerApi server module. Use the [API reference](weapon-materials-server-api.md) for the supported operations.

## Deliver and bind a material

1. Create a preset using the [preset format](weapon-materials-server-api.md#preset-format) and store it at `materials/my_server/skins.mat`.
2. Place the preset in the client's game directory. With the client disconnected, run `r_mat_presets materials/my_server/skins.mat` and inspect the console for loading errors or dropped materials. Check the referenced images separately against the [image limits](weapon-materials.md#file-and-image-limits).
3. Register the preset and each custom image with `ncl_upload_file` in `plugin_precache`. Both the server and client paths for `.mat`, `.png`, and `.tga` files must be under `materials/`. Shipped collection images are already installed with the client.
4. Bind the material to the weapon, then set instance parameters using finite float values.

In NextClient with shaders and materials enabled, the assigned material appears on the matching model texture. The preset texture name must match the model texture name.

## Diagnose a missing material

1. NextClient needs a working shader renderer and `r_studio_materials 1` to display materials. The `NCL_FEATURE_MATERIALS_V1` flag indicates that the client advertises support for materials. The server requires this flag for through-wall rendering.
2. Check that the preset arrived at the exact relative path passed to `ncl_mat_bind`.
3. Check the preset material name and the model's texture name. The material editor lists model textures.
4. Inspect the server module log for native argument errors and the client console for preset loading or manifest validation errors. After changing the preset, disconnect, run `r_mat_presets clear`, then load it with `r_mat_presets <preset.mat>`. Inspect the referenced images separately in the material editor.
5. Inspect the loaded client's bindings with the commands below.

Changes through `r_mat_bind`, `r_mat_param` and `r_mat_presets` arguments require a disconnected client. In a network game, explicit server instance parameters `uOccludedAmount` and `uOutlineWidth` activate fill and outline, as described in [material effects](material-effects.md).

| Command | Action |
|---|---|
| `r_mat_presets [file\|clear]` | List cached presets, load a preset, or clear cached presets and all client-side material bindings. |
| `r_mat_entities` | Print entity indices and model names from the next 64 rendered entities, suppressing duplicate indices. |
| `r_mat_bind` | List bindings; `(never drawn)` marks an index not requested by the renderer. |
| `r_mat_bind <entity> <preset> <material>` | Apply a local diagnostic binding. |
| `r_mat_bind <entity>` | Clear local bindings for that index. |
| `r_mat_param <entity> <name\|texture/name> <value>` | Set an instance parameter on all matching materials or one named texture. |

Console commands are intended for local checks. Their assignments take priority over server assignments for the same texture. A server parameter update can replace local changes. One entity can use materials for at most 16 distinct textures at once; remove unnecessary local bindings when this limit is reached. Use images and dumps to check which material is displayed; see [Studio diagnostics](renderer-diagnostics.md).

[Dissolve, noise and occluded effects](material-effects.md)

## Delivering a replacement base image

Set `uBaseTexture` to a PNG/TGA under `materials/` in a `studio` or `weapon_finish` preset and register that image with `ncl_upload_file` along with the preset. Use `uBaseUvMode: 0` for the model's original UV dimensions or `1` for the replacement image's dimensions. Bind the preset using the original MDL texture name, including `#` if present. These preset parameters require no new server command; see [base texture replacement](weapon-materials.md#base-texture-replacement) for transparency and fallback behavior.

## Player and weapon gloves

The optional `next_client_gloves.inc` in NextClientServerApi provides player defaults and per-weapon glove profiles over the material natives. A weapon profile takes priority; resetting it restores the current owner's default. The helper requires ReAPI with ReGameDLL and Fakemeta, and applies only the effective profile for the active weapon.

Use `ncl_gloves_set_player`, `ncl_gloves_set_weapon` and their matching reset stocks. The [glove API guide](https://github.com/CS-NextClient/NextClientServerApi/blob/main/docs/gloves.md) describes profile registration, resource delivery, lifecycle integration and the example plugin. Hand texture names must match each model; other plugins must not independently assign materials to the same hand textures.