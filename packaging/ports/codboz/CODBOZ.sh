#!/bin/bash

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source $controlfolder/control.txt
export PORT_32BIT="Y"
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR=/$directory/ports/codboz
cd $GAMEDIR
> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1
echo "Package $(cat VERSION), $DEVICE_NAME ($DEVICE_CPU, ${DEVICE_RAM} GB), $CFW_NAME $CFW_VERSION, kernel $(uname -r)"

# PortMaster updates overwrite packaged files, so the editable config is created once.
[ -f config.txt ] || cp config.defaults.txt config.txt

has_game_data() {
  [ -s assets/boz.s3e.unpacked ] && [ -s assets/blackops_etc.dz ] && [ -s assets/blackops_gles1.dz ]
}

if ! has_game_data; then
  export GAMEDIR
  export PATCHER_FILE="$GAMEDIR/codboz_setup"
  export PATCHER_GAME="Call of Duty: Black Ops Zombies"
  export PATCHER_TIME="10-30 minutes"
  chmod +x "$PATCHER_FILE" codboz_apk_extract
  source "$controlfolder/utils/patcher.txt"
  cd $GAMEDIR
fi
if ! has_game_data; then
  pm_message "Setup did not finish. Check ports/codboz/setup.log, then launch again."
  sleep 5
  pm_finish
  exit 1
fi

export HOME="$GAMEDIR/savedata-home"
mkdir -p "$HOME"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
chmod +x codboz.armhf

launch=(./codboz.armhf)
# SpruceOS on the Miyoo Flip has no /lib/ld-linux-armhf.so.3; its 32-bit loader and libraries are here.
spruce_armhf=/mnt/SDCARD/Persistent/.32bit_chroot/usr/lib
if [ ! -e /lib/ld-linux-armhf.so.3 ] && [ -x "$spruce_armhf/ld-linux-armhf.so.3" ]; then
  launch=(env SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-kmsdrm}" LD_LIBRARY_PATH="$spruce_armhf"
    "$spruce_armhf/ld-linux-armhf.so.3" --library-path "$spruce_armhf" ./codboz.armhf)
fi

$GPTOKEYB2 "codboz.armhf" &
pm_platform_helper "$GAMEDIR/codboz.armhf"
"${launch[@]}" --root "$GAMEDIR" --display-size "${DISPLAY_WIDTH}x${DISPLAY_HEIGHT}" --run "$GAMEDIR/assets/boz.s3e.unpacked"

pm_finish
