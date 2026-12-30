#!/bin/bash
# Starts NextClient through the Steam runtime. Steam has to be running.
# Arguments are passed to the game, e.g. ./nextclient.sh -windowed

find_runtime() {
    local steam_dir=$1 library runner line
    local folders="$steam_dir/steamapps/libraryfolders.vdf"
    local path_field='^[[:space:]]*"path"[[:space:]]+"(/[^"]+)"'
    local libraries=("$steam_dir")
    local runners=("$steam_dir/ubuntu12_32/steam-runtime/run.sh")

    # Steam installs the standalone runtime in a Steam library, possibly on another drive.
    if [[ ! -r $folders ]]; then
        folders="$steam_dir/config/libraryfolders.vdf"
    fi
    if [[ -f $folders && -r $folders ]]; then
        while IFS= read -r line; do
            if [[ $line =~ $path_field ]]; then
                libraries+=("${BASH_REMATCH[1]}")
            fi
        done < "$folders"
    fi

    for library in "${libraries[@]}"; do
        runners+=(
            "$library/steamapps/common/LegacySteamRuntime/steam-runtime/run.sh"
            "$library/steamapps/common/LegacySteamRuntime/run.sh"
            "$library/steamapps/common/SteamLinuxRuntime/steam-runtime/run.sh"
        )
    done

    for runner in "${runners[@]}"; do
        # SteamRT3 leaves an executable symlink that just runs the command on the host.
        if [[ -f $runner && -x $runner && $(readlink -f -- "$runner") != */legacy-run-stub.sh ]]; then
            printf '%s\n' "$runner"
            return 0
        fi
    done
    return 1
}

cd -- "$(dirname -- "$0")" || exit 1
if [[ ! -f hw.so ]]; then
    if [[ -f hw.dll || -f hl.exe || -f tier0.dll ]]; then
        echo "nextclient.sh: Found Windows game files, but no hw.so. Disable Proton and install the native Linux steam_legacy branch." >&2
    else
        echo "nextclient.sh: Missing hw.so. Copy the full native Linux Half-Life folder from the steam_legacy branch." >&2
    fi
    exit 1
fi

for steam_home in "$HOME" "$HOME/snap/steam/common"; do
    for steam_dir in "$steam_home/.steam/steam" "$steam_home/.steam/root" "$steam_home/.local/share/Steam"; do
        if STEAM_RUNTIME_RUN=$(find_runtime "$steam_dir"); then
            STEAM_HOME="$steam_home"
            break 2
        fi
    done
done

if [ -z "$STEAM_RUNTIME_RUN" ]; then
    echo "nextclient.sh: Steam runtime not found. Install the legacy Steam runtime (LegacySteamRuntime) or Steam Linux Runtime 1.0 (scout) in Steam." >&2
    exit 1
fi

# snap's Steam lives in its own HOME, steamclient.so looks for the running Steam there
export HOME="$STEAM_HOME"

# with SteamAppId set hw.so skips writing steam_appid.txt (10 for cstrike), and Steam
# hands out Half-Life auth tickets that servers reject as STEAM_ID_LAN
unset SteamAppId

# set by the snap VS Code terminal, hides the system locales
unset LOCPATH

# run.sh sets LD_LIBRARY_PATH itself. Restore the game directory before prepending it.
exec "$STEAM_RUNTIME_RUN" bash -c \
    'cd -- "$0" || exit 1
     export LD_LIBRARY_PATH="$PWD${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
     exec ./cstrike.exe "$@"' \
    "$PWD" "$@"
