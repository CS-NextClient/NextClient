#!/bin/bash
set -euo pipefail

root=$(mktemp -d)
trap 'rm -rf -- "$root"' EXIT
game="$root/Half Life"
mkdir -p "$game"
cp "$(dirname "$0")/../linux/nextclient.sh" "$game/"
touch "$game/hw.so"

cat > "$game/cstrike.exe" <<'EOF'
#!/bin/bash
set -eu
[[ $PWD == "$game" && $HOME == "$expected_home" ]]
[[ $LD_LIBRARY_PATH == "$game:$expected_runtime:/inherited" ]]
[[ ! -v SteamAppId && ! -v LOCPATH ]]
[[ $# == 3 && $1 == -windowed && $2 == "two words" && $3 == '*' ]]
echo "game reached"
EOF
chmod +x "$game/cstrike.exe" "$game/nextclient.sh"

make_runtime() {
    export expected_runtime="$1"
    mkdir -p "$(dirname "$1")"
    cat > "$1" <<'EOF'
#!/bin/bash
export LD_LIBRARY_PATH="$0:$LD_LIBRARY_PATH"
cd /
exec "$@"
EOF
    chmod +x "$1"
}

make_stub() {
    mkdir -p "$1/ubuntu12_32/steam-runtime"
    printf '#!/bin/bash\nexit 99\n' > "$1/ubuntu12_32/legacy-run-stub.sh"
    chmod +x "$1/ubuntu12_32/legacy-run-stub.sh"
    ln -s ../legacy-run-stub.sh "$1/ubuntu12_32/steam-runtime/run.sh"
}

check_launch() {
    echo "Checking $expected_runtime"
    local output
    output=$("$game/nextclient.sh" -windowed "two words" '*' 2>&1)
    [[ $output == "game reached" ]]
}

check_error() {
    local message
    echo "Checking error for $1"
    if message=$("$game/nextclient.sh" -windowed "two words" '*' 2>&1); then
        echo "Unexpected success" >&2
        exit 1
    fi
    [[ $message == *"$1"* ]] || { echo "Unexpected error: $message" >&2; exit 1; }
}

cd "$root"
export game SteamAppId=10 LOCPATH=/unused LD_LIBRARY_PATH=/inherited
export HOME="$root/old" expected_home="$root/old"
make_runtime "$HOME/.steam/steam/ubuntu12_32/steam-runtime/run.sh"
check_launch

export HOME="$root/new" expected_home="$root/new"
steam="$HOME/.local/share/Steam"
make_stub "$steam"
check_error "LegacySteamRuntime"
make_runtime "$steam/steamapps/common/LegacySteamRuntime/run.sh"
check_launch
make_runtime "$steam/steamapps/common/LegacySteamRuntime/steam-runtime/run.sh"
check_launch

export HOME="$root/snap-user" expected_home="$root/snap-user/snap/steam/common"
steam="$expected_home/.steam/steam"
make_stub "$steam"
mkdir -p "$steam/steamapps"
library="$root/Second library"
printf '"libraryfolders"\n{\n\t"1"\n\t{\n\t\t"path"\t\t"%s"\n\t}\n}\n' "$library" > "$steam/steamapps/libraryfolders.vdf"
make_runtime "$library/steamapps/common/SteamLinuxRuntime/steam-runtime/run.sh"
check_launch
make_runtime "$library/steamapps/common/LegacySteamRuntime/steam-runtime/run.sh"
check_launch
mkdir -p "$steam/config"
mv "$steam/steamapps/libraryfolders.vdf" "$steam/config/libraryfolders.vdf"
check_launch

mv "$game/hw.so" "$game/hw.dll"
check_error "Windows"
mv "$game/hw.dll" "$game/hw.missing"
check_error "hw.so"
mv "$game/hw.missing" "$game/hw.so"

# Preserve the loader's diagnostic and exit status without adding launcher warnings.
cat > "$game/cstrike.exe" <<'EOF'
#!/bin/bash
echo "libexample.so: cannot open shared object file" >&2
exit 127
EOF
status=0
"$game/nextclient.sh" 2>"$root/stderr" || status=$?
[[ $status == 127 && $(<"$root/stderr") == "libexample.so: cannot open shared object file" ]]
