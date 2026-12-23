# Testing server control of the radar with AMX Mod X

[Russian version](radar-control.ru.md) | [Radar control protocol](../radar-control.md) | [Testing](README.md)

## Setup

The [NextClientServerApi module](https://github.com/CS-NextClient/NextClientServerApi/blob/main/docs/radar.md) provides the `ncl_radar_*` natives in `next_client_api.inc`. Its test plugin `test_nextclient_api.amxx` registers the commands below. The client loads the stock `iunknown` and `zerogxplode` sprites directly. The plugin delivers `radar/sample` via `ncl_upload_file` in `plugin_precache` without consuming server model slots.

The module sends the file list for `ncl_upload_file` only to clients that report NextClient 2.4.0 or later. A client that reports an earlier version and advertises `advanced_radar_v1` receives radar commands and can use sprites already installed locally.

## Test plugin commands

Run `nc_radar <slot> <operation> [arguments]` in the server console. Slot 0 applies the change to everyone and to the defaults for late joins. A connected player slot applies it only to that recipient. Changing team or observer mode restores the current defaults for that player. All state expires on map change. The module supports 8 sites and 64 sprites per recipient. IDs are positive integers up to 2147483647.

`nc_radar alloc` takes no player slot. It calls `ncl_radar_alloc_sprite_id()` and prints the ID reserved for the test plugin until the map changes. A return value of 0 means no ID is available. Only the owner can use `ncl_radar_set_sprite` or `ncl_radar_remove_sprite` with this ID. Any plugin can call `ncl_radar_reset` to remove all sprites for the selected recipients. The ID stays reserved. Manually chosen IDs remain shared.

| Operation and arguments | Result |
|---|---|
| `status` | Shows whether the connected player in the specified slot has the `NCL_FEATURE_ADVANCED_RADAR_V1` flag. |
| `policy names min max` | Replace all three settings. Names use 0 for local, 1 for hidden and 2 for shown. A zero bound removes that limit. |
| `signal mode [show_self]` | 0 restores normal operation, 1 hides players, 2 replaces the map with interference. In either loss mode, `show_self=1` shows the living recipient’s marker. It is hidden by default. |
| `color player [red green blue]` | Set a visible player’s marker color with 0–255 channels. Omit RGB to reset the color. The module clears the override when that player disconnects. |
| `teamcolor team [red green blue]` | Set the color for self (0), Terrorists (1) or Counter-Terrorists (2). Omit RGB to reset. Individual colors override category colors. The self color applies to the followed player or free camera. |
| `enemies show` | Use 1 for living opponents including those outside the potentially visible set (PVS), 0 for normal visibility. Individual marker rules still apply. |
| `player slot [show]` | 1 reveals the specified living teammate or opponent, including outside the PVS. 0 hides their marker. Omitting `show` restores general visibility rules. |
| `name slot [show]` | 1 shows the specified player's name on a visible marker within the map view, 0 hides it. Omitting `show` restores the general name mode. |
| `site id x y z label` | Add or replace one server site. The first switches to the server list. Use `-` for a small gold disc instead of a letter at the same position. |
| `sites clear`, `sites local` | Clear the list and hide all sites, or restore local sites. |
| `sprite id asset x y z units width height layer priority lifetime [fps] [frame] [entity] [follow] [pin_to_edge] [pin_scale] [playback]` | Add or replace one image. See the field values below. |
| `remove id` | Remove the specified image if present. |
| `cover red green blue asset lifetime [keep_border] [alpha] [fps] [frame] [playback]` | RGB cover with an optional sprite. Use `-` to omit the sprite. `keep_border=1` preserves the rim. Alpha affects only the fill, from transparent (0) to opaque (255). Defaults are `keep_border=0` and `alpha=255`. |
| `cover` | Remove the cover. |
| `reset` | Restore local settings and sites, remove individual visibility rules, all images and the cover. |

## Player and name visibility

For `player` and `name`, the target slot must belong to a connected player. These individual rules take precedence over the `enemies` and `policy` settings. Hiding a player also removes their normal marker, trail, last known position and death marker from the advanced radar. A name rule does not reveal a hidden player. The recipient's own marker and the currently followed player's marker follow self-marker rules and remain nameless. The module clears individual rules for a target when that player disconnects.

In this example, recipient 1 sees living player 2 and their name, even though the general show-enemies and show-names settings are disabled. Recipient 1 cannot see player 3's marker. Slots 1, 2 and 3 must be occupied by connected players. The last three commands restore general visibility rules for both targets.

```text
nc_radar 1 enemies 0
nc_radar 1 policy 1 0 0
nc_radar 1 player 2 1
nc_radar 1 name 2 1
nc_radar 1 player 3 0
nc_radar 1 name 2
nc_radar 1 player 2
nc_radar 1 player 3
```

## Sprites and entity tracking

With `units=0`, width and height are in map units and the image rotates with the map. With `units=1`, both dimensions are fractions of the shorter side of the radar and the image stays upright. Layer 0 draws below ordinary markers and layer 1 above them. In each layer the client draws images in ascending order of `priority` (−32768 to 32767), then by ID.

The command accepts `lifetime=0` to keep the sprite across rounds or `lifetime=1` to remove it at the next round. The [ncl_radar_v1 message](../radar-control.md#ncl_radar_v1) stores this choice in bit 0 and uses the other bits for additional settings.

Use `fps=0` and a zero-based `frame` to hold a frame. Set `entity` to an existing entity index. Choose `follow=1` for position, `follow=2` for yaw only at the given origin or `follow=3` for both. Leave both entity and follow at zero for a static sprite. With `pin_to_edge=1`, a sprite outside the radar has its center on the circular or square rim. The entire sprite remains visible across the rim. The positive finite multiplier `pin_scale` defaults to 1.0. It affects both dimensions only while pinned.

For positive frame rates, `playback` selects looping (0), playing once and holding the last frame (1), or playing once and hiding the sprite (2). The fill and border remain visible. Setting the sprite again restarts one-shot playback.

Sprite 12 stays at the specified position and turns with entity 2. Sprite 13 uses the file supplied by the test plugin. Entity 2 must exist.

```text
nc_radar 1 teamcolor 0 255 208 36
nc_radar 1 enemies 1
nc_radar 1 sprite 12 zerogxplode 128 256 32 1 0.1 0.1 1 0 0 0 2 2 2 1
nc_radar 1 sprite 13 radar/sample 128 256 32 1 0.1 0.1 1 0 0 0 0 0 0 1
```

## Signal loss and cover

Both loss modes show the no-signal icon and team border. They hide other players, names, trails, last known positions, deaths and the observer camera. Mode 1 keeps the map, objectives and server sprites. With `show_self=1` the local marker follows the player on the map. Mode 2 and a missing map use interference, with the optional marker in the center. Spectators do not see it. Rounds, span and name changes preserve the signal. Signal loss and an opaque fill suspend delivery of additional player positions.

The cover overlays the current signal. Translucent fills reveal underlying layers. The cover controls the border until removed.

```text
nc_radar 1 color 1 255 208 36
nc_radar 1 signal 1 1
nc_radar 1 signal 2 1
nc_radar 1 cover 25 61 95 - 0 1 128
nc_radar 1 cover
nc_radar 1 signal 0
nc_radar 1 color 1
```

## Map span and sites

The following commands limit the span, hide names, replace the local sites with a single B, place a screen-aligned icon above ordinary markers and cover the radar for the rest of the round. The coordinates are examples. Substitute positions from the current map.

```text
nc_radar 0 policy 1 0 2048
nc_radar 0 sites clear
nc_radar 0 site 1 128 256 32 B
nc_radar 0 sprite 7 iunknown 128 256 32 1 0.1 0.1 1 0 0
nc_radar 0 sprite 8 zerogxplode 480 640 32 1 0.3 0.3 1 0 0 10
nc_radar 0 cover 16 24 32 - 1
```

## Check the client state

On the client, `radar_control_dump` prints the accepted context, revision, round, recovery flag, name mode, span limits, site and image counts and the cover, signal and cover border settings. Context 0 means no active snapshot. A site count of -1 selects local sites. The client can receive changes while the cover is active. `self` indicates permission to show the local marker during signal loss. `alpha` and `fps` describe the cover.

With the map unavailable and a normal signal, verify that an individual visibility rule alone leaves HUD text in place. Enable a cover or signal loss. When an image appears in the corner, the text should move clear of it. Repeat with and without the scope.
