#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

test_root="$(mktemp -d /tmp/codboz-portmaster-launcher.XXXXXX)"
trap 'rm -rf -- "$test_root"' EXIT

xdg_data="$test_root/xdg"
control_dir="$xdg_data/PortMaster"
storage="$test_root/storage"
game_dir="$storage/ports/codboz"
mkdir -p "$control_dir/utils" "$game_dir/assets"

printf 'directory=%q\n' "${storage#/}" > "$control_dir/control.txt"
cat >> "$control_dir/control.txt" <<'CONTROL'
GPTOKEYB2=true
get_controls() { :; }
pm_platform_helper() { :; }
sleep() { :; }
pm_message() { [ -z "${MESSAGE_RESULT:-}" ] || printf 'message\n' >> "$MESSAGE_RESULT"; }
pm_finish() { [ -z "${FINISH_RESULT:-}" ] || printf 'finish\n' >> "$FINISH_RESULT"; }
CONTROL
cat > "$control_dir/utils/patcher.txt" <<'PATCHER'
printf '%s\n' "$PATCHER_FILE" > "$PATCHER_RESULT"
PATCHER

cp packaging/ports/codboz/codboz/config.defaults.txt "$game_dir/config.defaults.txt"
printf 'test\n' > "$game_dir/VERSION"
cat > "$game_dir/codboz_setup" <<'SETUP'
#!/bin/sh
exit 0
SETUP
cat > "$game_dir/codboz.armhf" <<'LOADER'
#!/bin/sh
printf '%s\n' "$SDL_GAMECONTROLLERCONFIG" "$@" > "$LOADER_RESULT"
LOADER
: > "$game_dir/codboz_apk_extract"

run_launcher() {
  XDG_DATA_HOME="$xdg_data" bash packaging/ports/codboz/CODBOZ.sh >/dev/null 2>&1
}

patcher_result="$test_root/patcher.txt"
message_result="$test_root/message.txt"
finish_result="$test_root/finish.txt"
if PATCHER_RESULT="$patcher_result" MESSAGE_RESULT="$message_result" \
  FINISH_RESULT="$finish_result" run_launcher; then
  echo "launcher unexpectedly succeeded after setup produced no game data" >&2
  exit 1
fi
grep -qx "$game_dir/codboz_setup" "$patcher_result"
grep -qx 'message' "$message_result"
grep -qx 'finish' "$finish_result"
cmp "$game_dir/config.defaults.txt" "$game_dir/config.txt"

existing_config="$test_root/existing-config.txt"
printf 'multiplayer_server=192.168.178.37\nmultiplayer_proxy=0' > "$existing_config"
cp "$existing_config" "$game_dir/config.txt"
for name in boz.s3e.unpacked blackops_etc.dz blackops_gles1.dz; do
  printf 'game-data\n' > "$game_dir/assets/$name"
done

loader_result="$test_root/loader.txt"
LOADER_RESULT="$loader_result" sdl_controllerconfig='custom-controller-mapping' \
  DISPLAY_WIDTH=640 DISPLAY_HEIGHT=480 run_launcher
cmp "$existing_config" "$game_dir/config.txt"
test -x "$game_dir/codboz.armhf"
test -d "$game_dir/savedata-home"
sed -n '1p' "$loader_result" | grep -qx 'custom-controller-mapping'
sed -n '2,$p' "$loader_result" | tr '\n' ' ' |
  grep -qx -- "--root $game_dir --display-size 640x480 --run $game_dir/assets/boz.s3e.unpacked "

echo "PortMaster launcher tests passed"
