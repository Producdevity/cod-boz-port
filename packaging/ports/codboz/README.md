## Notes

Thanks to Ideaworks3D and Activision for the original Android release.

The package holds no game data. Copy the Android 1.0.11 APK from your own Android device to `ports/codboz/apk/game.apk` (SHA-256 `359ee68b6e0a3a66e921ec9b955b290dedb93135fd3c20904bc1bb6f47b5499d`). The first launch unpacks it and downloads the resource archives the game downloads on Android, so connect to Wi-Fi first. Progress is in `ports/codboz/setup.log`.

To install without internet, also copy `blackops_etc.dz` and `blackops_gles1.dz` to `ports/codboz/apk/`. Setup checks them and downloads only an archive that is missing or fails its checksum.

Tested on an RG35XX H (muOS) and an RG40XX H (KNULLI).

## Controls

Press Select to switch between cursor mode and game mode.

| Button      | Action          |
| ----------- | --------------- |
| Left Stick  | Move            |
| Right Stick | Look            |
| D-Pad Down  | Crouch / prone  |
| A           | Action / sprint |
| B           | Reload          |
| X           | Melee           |
| Y           | Grenade         |
| L1 / L2     | Aim             |
| R1 / R2     | Fire            |
| Start       | Pause           |

## Multiplayer

Local Wi-Fi does not use a server. One device hosts and the others join from
the Local Wi-Fi menu.

Play Online uses the settings in `ports/codboz/config.txt`:

```text
multiplayer_server=boz-online.xubi.org
multiplayer_proxy=0
voice_chat=1
player_name=JeKaleVader
```

New installations default to `boz-online.xubi.org`, the server used by the PS
Vita port, so Play Online supports cross-play without additional setup. Existing
`config.txt` files are preserved during updates. Everyone in a match must use the
same server. Leave `multiplayer_proxy=0`. Clear `multiplayer_server` to disable
Play Online. Local Wi-Fi will continue to work.

Voice chat defaults to on so remote players can be heard. The game also attempts
to open a microphone when `voice_chat=1`, but most Linux handhelds do not expose
an ALSA capture device. Voice input on those systems requires a supported USB
microphone or audio adapter. Set `voice_chat=0` to disable both playback and
capture.

The default player name is `JeKaleVader`. `player_name` accepts up to 13 letters,
numbers, spaces, hyphens, underscores or periods.

## Compile

```shell
git clone --recursive https://github.com/Producdevity/cod-boz-port
cd cod-boz-port
scripts/build-docker.sh
```
