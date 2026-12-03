#pragma once

// Fetches Steam avatars of other players on the server (not only friends) for the scoreboard, Linux.
//
// The CS 1.6 client shows a player's avatar with ISteamFriends::GetMediumFriendAvatar(*sid) and never
// calls RequestUserInformation, so it only sees avatars Steam already holds. Since about 18 Nov 2026
// Steam no longer fills that cache for players on the same server, so only friends' avatars show
// (https://github.com/ValveSoftware/halflife/issues/4043).
//
// On Windows steam_api_proxy wraps SteamFriends() for that. On Linux client.so and hw.so link Valve's
// libsteam_api.so directly and never go through the proxy, so here the avatar getters of the real
// ISteamFriends object are replaced in its vtable: they call the original and, when it returns 0
// ("nothing cached"), ask Steam once per user every 30 s to download the user's persona data.

// Call once Steam is initialized (HUD_Init and later). Safe to call again; does nothing on Windows.
void SteamAvatars_Init();
