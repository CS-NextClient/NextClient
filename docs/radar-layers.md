# Radar layers reference

[Russian version](radar-layers.ru.md) | [Verification procedure](testing/radar-layers.md) | [Acceptance cases](testing/radar-layer-cases.md)

## Getting started

With a map loaded, set `hud_radar_mode 1` and `hud_radar_map_mode 5`. The advanced radar shows a textured map and selects the player's layer when analysis is ready. Run `radar_layers_dump` to inspect analysis state and the selected layer. To adjust a particular map, see [Corrections](#corrections).

## Behavior

### Map modes and shared bounds

`hud_radar_map_mode 1` selects the authored overview, `6` generated flat layers, and `5` generated textured layers. With `hud_radar_fullmap 1`, holding TAB fits the active layer to the full-map view. Generated layers keep a common map position and scale when the active floor changes.

### Layer composition

Map brightness stays constant from the center to the rim. The radar outlines the selected floor and increases its contrast and color saturation. In openings, the radar shows the nearest floor above or below with reduced brightness and saturation. Use the correction file to hide unwanted areas.

### Automatic grouping

The radar separates substantial stacked floors while keeping ordinary terrain changes and small platforms with their surrounding area. A map with unusual geometry may need a correction. Use the dump and the acceptance cases to assess the result on an actual route.

### Drop platforms

In modes 5 and 6, amber polygons show the tops of drop platforms at their starting positions. The generator looks for a solid, self-returning `func_door` that moves down on contact above a player `trigger_teleport`. A named door also needs a matching `trigger_multiple` on top. The generator checks player clearance above each face and applies layer assignments and hidden regions. The polygons stay in place as the platforms move. They do not create floors or change the support used for layer selection.

### Active layer selection

The layer follows the local or observed player. A jump normally retains the current floor; movement onto another floor changes the selection. A free camera uses the floor below or the nearest available floor. Check stairs, falls, moving platforms, and observer changes on the target map.

### Player and other-layer markers

Player markers retain their usual opacity on all floors. An arrow points up or down for a player on another floor. When updates stop, the last known position can become a fading question mark. The radar never shows an unknown position. Death, disconnect, round changes, and observer changes reset the relevant marker history.

### Map smoothing

`hud_radar_map_smoothing 1` smooths generated-map edges, including the full-map view. Its default is `0`. Compare edges and rendering cost at the same zoom and rotation. Switching it preserves the prepared map and analysis.

### Background analysis

While layer analysis or imagery is pending, the radar uses the corresponding whole-map view when available. Markers retain ordinary styling until the layer is ready. The dump reports readiness and waiting reasons.

Map/video changes and leaving layered modes cancel pending preparation. Switching between flat and textured layer modes retains analysis. Results from a previous map must not replace the current map.

## Corrections

The radar reads `overviews/<map>_radar.txt` when the map changes. Place this file under `cstrike/overviews/` in a map archive or under `assets/cstrike/overviews/` in the client sources. Both `bomb_sites` and `layers` are optional and can appear in either order. The radar determines any omitted settings automatically. It reports a malformed file with its path and ignores the entire file. The dump command does not reload settings.

`bomb_sites` assigns one uppercase Latin letter per site, up to four, in ascending world X order. Ties follow BSP entity order. Several brushes with the same target name count as one site. For example, `de_inferno_radar.txt` only sets `bomb_sites "BA"`. If the count differs, the radar reports the mismatch and keeps the layer settings. Automatic labeling uses the letters in the target names when all sites are named. Otherwise it assigns A, B and subsequent letters by world X.

If the new file is absent, the radar still reads `<map>_layers.txt` with its original `radar_layers` block. To migrate, rename that block to `layers`, wrap it in `radar` and save it under the new filename. Move any custom letters from `radar_ab.txt` to `bomb_sites` in the corresponding map file. The client no longer reads the global list.

```text
radar
{
    bomb_sites "BA"
    layers
    {
        layer { name "Lower" min_z "-1" max_z "100" }
        layer { name "Upper" min_z "200" max_z "300" }
        region { layer "Upper" mins "0 0 0" maxs "128 128 128" }
        hide { mins "32 32 250" maxs "96 96 300" }
    }
}
```

### Format rules

Each block requires all shown fields, in any order: three for `layer`/`region`, two for `hide`. Unknown/repeated fields are errors. Numbers must be finite; vectors contain exactly three numbers. Names are nonempty and unique. Every minimum is strictly below its maximum. Height ranges are half-open `[min_z, max_z)` and cannot overlap. Regions are half-open on XYZ, reference a declared layer, and have no interior overlap with a region of another layer. Touching boundaries are allowed. Regions take precedence over height ranges; uncovered geometry retains automatic assignment. If a correction combines vertically overlapping floors into one layer, the client reports a conflict. Check that the image shows the intended rooms and passages.

`hide` removes an XYZ box from every layer image. Coordinates use the same lower-inclusive, upper-exclusive convention as layer-assignment regions. Hide regions can overlap. They affect only the image: floor selection, marker positions, and marker brightness are preserved. Existing overview sprites and whole-map top images do not use `hide`.

### Shipped corrections

`pixelhop_radar.txt` separates the spawn area, four course sectors and the long jump track into six layers. The first three sectors and the long jump track have explicit height ranges. The spawn area and the fourth sector keep their automatic assignments. Overlap warnings within the first two sectors are expected.

The correction for `kz_j2s_darktower` separates the courtyard, tower base, two sections of the climb, finish and roof. On `gbc_randomclimb2`, seven layers separate successive sections of the climb. The correction for `kz_darkness` keeps the course on one layer and hides the two black floors under the return triggers.

`bhop_colorhop` shows the colored sections on one layer with the roofs hidden. `bhop_ctm_volcanice` keeps the water, lava and static platforms on one layer. `bhop_worms` separates the upper course from the lower finish and hides the surfaces that cover the route. `bhop_tropic_h` combines the water surface and the bottom with the course. `fof_chillbhop` hides the roof strip across the route. Overlap warnings within manually assigned layers are expected.

`cs_mansion_radar.txt` assigns the upper floor and balcony at Z = 192 to a separate layer. The yard and ground floor stay together, and the roof keeps its own layer.

`de_dust2002_radar.txt` hides two strips of wall at Z = 48 outside the playable area. The corrections for `de_dust`, `de_dust2`, `de_dust2_snow` and `de_dust2_winter` remove exterior details that expand the overview bounds. The correction for `de_inferno_2x2` hides three isolated wall fragments beyond the end of the route.

`de_nuke_radar.txt` keeps the lower bombsite, side passages, catwalks and vents on one underground layer. The main floor and rooftops each have their own layer. Small rock and roof fragments that covered underground passages are hidden. Overlap warnings are expected where the catwalks cross the floor below and where structures overlap on the other two layers.

`de_torn_radar.txt` keeps both bombsites and the routes from both spawns on one layer. It hides the roofs over the passages to the temple and keeps the roof players can cross from CT spawn. The two floors near Terrorist spawn share the same outline, so overlap warnings for `Main` are expected.

`de_train_radar.txt` hides roof sections at Z = 160 and Z = 240 to expose the tracks, train cars and passages underneath. These display corrections preserve floor selection.

`fy_pool_day_radar.txt` hides the roof over the locker rooms at Z = 192 and the floor beneath the map at Z = -220. The pool bottom and the locker rooms remain visible. The correction preserves automatic layer selection.

The shipped `cs_assault_radar.txt` combines the map into one layer and hides the warehouse roof and overhead details within `(-688, 1616, 384)` to `(688, 2752, 1024)`. The warehouse interior and exterior structures remain visible. Players on the roof belong to the same layer as those inside. The manual overlap conflicts reported for this deliberate merge are expected.

The shipped `awp_assault_radar.txt` combines the map into one `Main` layer. This file contains no `hide` blocks. The manual overlap conflicts reported for this deliberate merge are expected.

The shipped `cs_747_radar.txt` assigns the terminal roof in the height range `[383, 385)` to a separate layer. The radar shows the roof when the player is on it, and shows the lower terminal floors in their own layer. Other heights use automatic layer assignment.

The settings for `cs_assault2001` separate the roof. On `cs_estate2`, `cs_mini_militia`, `cs_fat_mansion`, `cs_newmansion` and the corrected `cs_mansion*` variants, height ranges separate floors, tunnels or basements that otherwise share a layer.

The settings for `de_airninja`, `de_italy2`, `de_oc2`, `de_rns`, `de_rotterdam2` and `de_rust` separate overlapping levels. On `de_rotterdam2`, `de_train32`, `de_train_32`, `de_train_2x2` and `de_train_2x2_b`, hidden roof sections expose the passages below.

## `radar_layers_dump`

The command reports radar status. It does not analyze the map or generate images. Numbers use a decimal point and three fractional digits. Unavailable data is reported as `unavailable`.

| Fields | Meaning |
|---|---|
| `map`, `correction_path`, `analysis_ms`, `map_state` | Map, attempted correction path, build/correction duration in milliseconds; state `waiting`, `ready`, `failed`, or `unavailable` |
| `geometry_state`, `image_state`, `fallback`, `failure_reason` | Geometry and image status, use of the fallback map image, and the failure reason. Unavailable data is reported as `unavailable` |
| `bounds`, `layers` | Common retained geometry XY bounds after hides and layer count |
| `overlap_area_threshold`, `largest_overlap_area`, `significant_overlap_regions` | Projected area threshold, largest connected clear overlap area, and number of regions that justify layer separation |
| `reachability`, `collision_regions`, `connected_regions`, `valid_entry_points`, `excluded_surfaces`, `reachability_reason` | Collision filter state, free/connected region counts, usable entry count, excluded source surface count, and unavailable reason |
| `layer`, `name`, `height`, `area`, `mesh_surfaces` | Identifier, label, representative height, area of surfaces the player can stand on, mesh surface count |
| `heights`, `bounds`, `assignment_reason` on a layer line | Height range where the player can stand, layer XY bounds, and reasons for assigning surfaces to the layer |
| `transitions`, `transition`, `height`, `surfaces` | Count, lower/upper identifiers, boundary height, source surface identifiers |
| `manual_conflicts`, `manual_conflict` | Count and conflict messages |
| `active_layer`, `candidate_layer`, `candidate_since` | Selected/pending layer and confirmation start in client time; layer `-1` means absent |
| `source` | Last accepted entity index, `0` for camera, `-1` before a valid observation |
| `selection_reason` | `initial`, `unchanged`, `pending`, `confirmed`, `grounded`, `airborne`, `discontinuity`, `invalid`, `nearest`, or `unavailable` |
| `cache`, `cache_slot`, `layer`, `valid`, `last_frame` | Entry count, slot, layer, image validity, last-use HUD frame |

### Waiting reasons

During `waiting`, `analysis_ms=0.000` means no completed analysis is available. `capture_ms` measures data preparation, while `analysis_ms` measures the completed background calculation without waiting time. `waiting_reason="stage=analysis_worker state=scheduled"` means analysis is scheduled or running.

`preparation_attempts` counts readiness checks, `preparation_mode` records the last checked map mode, and `waiting_reason` explains what prevents preparation. `image_waiting_reason` explains what prevents image creation, such as unavailable world data, materials, or textures. `unchecked` means the relevant check has not been performed. A successful operation or reset clears the reason.

### Image geometry

Layer images preserve surface contours and texture alignment. They show accessible floors and nearby details, including boundaries set by manual corrections. Sky surfaces and roof undersides are hidden.

All layers share the same world bounds. The default image size is 1024 × 1024 pixels. For aspect ratios above 2:1 the renderer uses 2048 × 512, and above 8:1 it uses 4096 × 256. Tall maps swap the dimensions. To fit OpenGL limits the renderer can shorten the long side and extend the short side while keeping the pixel count unchanged.

Use the [acceptance cases](testing/radar-layer-cases.md) to assess the image. A successful diagnostic status alone does not establish visual correctness.
