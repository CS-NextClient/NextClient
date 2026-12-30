# Server control of the radar

[Russian version](radar-control.ru.md) | [Documentation](README.md) | [Testing with AMX Mod X](testing/radar-control.md)

The [AMX Mod X plugin guide](https://github.com/CS-NextClient/NextClientServerApi/blob/main/docs/radar.md) describes the `ncl_radar_*` functions in `next_client_api.inc` and includes Pawn examples. The NextClientServerApi module builds and sends the `ncl_radar_v1` messages.

The server controls map span, player and name visibility, player colors, sites, sprites, signal and cover per recipient. The advanced radar (`hud_radar_mode 1`) applies these changes without modifying saved settings. Signal loss, covers and individual marker or name visibility rules activate it even when the classic radar is selected. HUD visibility rules still apply.

## Radar support

The name `advanced_radar_v1` indicates support for all `ncl_radar_v1` commands. The client version does not determine radar support. A local map can work without server commands.

A compatible client uses the reliable NCLM channel. Clients that connect without verification follow these steps.

1. Before the `new` command, the client sends `DECLARE_VERSION_REQUEST` (opcode `0x03`) with a NUL-terminated NextClient version string, for example `2.6.0\0`. A third-party client that implements only radar can send `0.0.0\0` to leave version-based features disabled.
2. The module responds with `SERVER_HELLO` when sending server information. This message starts with the `svc_sendcvarvalue` byte (`0x39`) and the four bytes `ncla`, followed by opcode `0x01` and the module version string. Within the message, `0x00` is escaped as `^0`, `0xFF` as `^m`, and `^` as `^^`. An additional unescaped NUL terminates the message.
3. The client sends `SUPPORTED_FEATURES` (opcode `0x06`) with the list of names. For example, `advanced_radar_v1\0` advertises radar alone.

Both client messages start with the `clc_stringcmd` byte (`0x03`) and the four bytes `nclm`. The message size (little-endian `i32`), opcode (`u8`), and payload follow. The size includes the length field, opcode, and payload. The list consists of case-sensitive, NUL-terminated ASCII names without a separate count.

Whenever support changes, the client replaces the entire list. An empty payload (message size 5) withdraws all names. The server ignores unknown names and duplicates. An empty name or missing terminator invalidates the update.

Clients can advertise `materials_v1` and `advanced_radar_v1` independently. NextClient sends `materials_v1\0advanced_radar_v1\0` when its shader renderer is available and an empty list otherwise.

## ncl_radar_v1

Once the player has completed the first frame and the client API is ready, the server sends the initial snapshot to clients with `NCL_FEATURE_ADVANCED_RADAR_V1`. It uses the reliable variable-length user message `ncl_radar_v1` addressed to one player (`MSG_ONE`). Withdrawing the name stops delivery. Advertising it again starts a fresh snapshot.

The server registers asset keys with each recipient via `ncl_str_reg` before using them. A registered key is byte 255 followed by a `u16` string ID. The recipient can hold 2,048 registered strings, including material names. If a new key would exceed this limit or the map has no free string IDs, the server sends the key as a length-prefixed string instead. Previously registered keys retain their IDs. Material and weapon updates require registered names. If a full registry prevents an update, the server withdraws the affected assignment for that recipient until it can send a complete snapshot. An empty key is a single zero byte. Snapshot parts may span multiple frames.

Each message contains a 23-byte header followed by 1–169 body bytes. Fields are consecutive, little-endian. Integer types give signedness and bit width. `f32` is a finite IEEE 754 float. A position is three `f32` values in X, Y, Z order. Strings have a `u8` byte length, no terminator and no embedded zero. A label contains up to 96 bytes of valid UTF-8. The module accepts relative asset keys up to 51 characters from `a-z`, `0-9`, `_`, `-`, `.` and `/`.

| Header fields in order | Meaning |
|---|---|
| `type u8` | 1 for a snapshot, 2 for an update. |
| `context u32`, `round u32` | Positive counters. Increase the context after map, team or observer mode changes and send a new snapshot after the corresponding game messages. Start each map at round 1. |
| `base u32`, `revision u32` | Snapshots use base 0 and a positive revision. Updates use the accepted revision as base and increment it by one. Counters never wrap. |
| `part_index u16`, `part_count u16`, `body_size u16` | Send contiguous parts starting at zero. Only the index changes. The assembled body contains 1–65535 bytes in up to 1024 nonempty parts. |

A snapshot contains a policy, a `u16` group count and that many goal groups, a `u16` sprite count and that many sprites, then a cover. Omitted goal types use local data. Types and sprite IDs must be unique within the snapshot. An update contains a `u16` operation count followed by that many `u8` opcodes and their records in order. The resulting state must fit a snapshot.

| Opcode | Record in wire order and behavior |
|---|---|
| 1 | Policy contains `names u8`, `flags u8`, then optional `min f32` (bit 0) and `max f32` (bit 1). Bits 2 and 3 encode the signal mode. Value 0 restores normal reception, 1 hides players and 2 replaces the map with interference. Bit 4 allows the local marker only in modes 1 and 2. Bit 5 appends a `u8` count after the span fields followed by four-byte records `slot, red, green, blue`. Slots are unique and start at 1. The list replaces all previous colors. Omitting it clears them. Bit 6 adds the same table for categories 0, 1 and 2. Bit 7 adds the player position list in operation 7 format. If bit 7 (`0x80`) of `names` is set, the policy ends with a `u8` count and that many records `slot u8, visibility u8` after the position list, if present. Slots are unique and start at 1. In `visibility`, bits 0–1 control the marker and bits 2–3 control the name. For each pair, 0 means inherit, 1 means hide and 2 means show. Value 3 is invalid. The remaining bits are zero. The server includes only slots with at least one individual rule. All lists replace their previous values and omitted lists are cleared. The low seven bits of `names` select the default name setting. Value 0 uses the local preference, 1 hides names and 2 shows them. Only permitted player markers can have names. Positive bounds limit the visible span in world units across the shorter side of both map views. Equal bounds fix the span. If the full map exceeds the maximum, the view follows the player or camera. |
| 2 | A goal group contains `type u16`, `source u8`. Source 0 restores local data. Source 1 adds `count u16` and points with `id u32`, position and label. IDs are nonzero and unique within the group. Type 1 replaces static bomb sites only. An empty list hides them. Unknown types use the same format and are skipped. |
| 3 | A sprite contains `id u32`, asset, position, `units u8`, `width f32`, `height f32`, `layer u8`, `priority i16`, `lifetime u8`. ID and key are required. Dimensions are positive full lengths. Units 0 use map units and rotation. Units 1 use fractions of the shorter side and keep the image upright. Layers 0 and 1 draw below and above regular markers respectively. Draw in ascending priority and then ID within a layer. Clip to the radar shape by default. |
| 4 | `id u32` removes a sprite. Repeating a removal is valid. |
| 5 | `enabled u8` selects the cover. Zero removes it. Values 1 and 2 add three RGB bytes, 3 and 4 add four RGBA bytes, followed by the asset string and `lifetime u8`. Values 2 and 4 preserve the rim. The sprite is centered over the fill, scaled uniformly to fill and clipped. |
| 6 | Sprite `id u32`, change mask `u8` from 1 to 3, then position for bit 0 and `yaw f32` in degrees for bit 1. The entity index stays on the server. |
| 7 | Player count `u8`, then slot `u8` and position for each player. Includes living opponents revealed by general visibility and living teammates or opponents revealed by an individual rule. Replaces the previous list. Zero clears it. |

The key selects a `sprites/<key>.spr`. Missing assets are skipped. For both sprite types, `lifetime` bit 0 limits the effect to the current round. Bit 1 appends a positive `fps f32` immediately after `lifetime`. Bit 2 adds `frame u16` instead of fps. For map sprites only, bit 3 pins to the edge and bit 4 adds `yaw f32` after the animation fields. Bit 5 requires bit 3 and adds a positive `pin_scale f32` after the optional yaw, defaulting to 1. Bits 6 and 7 encode `playback` for both sprites and covers. Values 1 and 2 require a positive rate and append a nonzero `u32` playback ID. Value 3 is invalid. A repeated snapshot with the same ID preserves the start time. Missing frames fall back to frame zero. The module defaults to 10 frames per second and omits the field for `fps=0`. Animation uses the game clock. Frame groups use their own intervals.

Send a snapshot or increment the round by one in an update, removing round-only images and cover before applying operations. An empty update is valid only for this transition. A mid-round respawn or video reset preserves server state.

The client publishes a complete valid transfer atomically. It ignores retired contexts, older rounds and revisions and repeated updates. A snapshot can repeat the current revision. On a gap, invalid field, inconsistent parts or three seconds without the next part, the client retains the last valid state for the current recipient and requests `radar_req resync <context> <revision>`. Without a valid snapshot the pair is `0 0`. The client skips updates until a new snapshot arrives and retries after three seconds. On reconnect, the client waits for the server to send the initial snapshot.
