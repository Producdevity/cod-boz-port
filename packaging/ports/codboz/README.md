## Notes

Thanks to Ideaworks3D and Activision for the original Android release.

The package contains no game data. Copy the Android 1.0.11 APK from your own Android device to `ports/codboz/apk/game.apk` (SHA-256 `359ee68b6e0a3a66e921ec9b955b290dedb93135fd3c20904bc1bb6f47b5499d`). Connect to Wi-Fi before the first launch: it unpacks the APK and downloads the game's resource archives. The log is `ports/codboz/setup.log`.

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

For Local Wi-Fi, one device hosts and the others join from the Local Wi-Fi menu.
No server is needed.

Play Online uses the settings in `ports/codboz/config.txt`:

```text
multiplayer_server=boz-online.xubi.org
multiplayer_proxy=0
voice_chat=1
player_name=JeKaleVader
```

| Setting | Value |
| ------- | ----- |
| `multiplayer_server` | Server for Play Online. The default is also used by the PS Vita port, so you can play with Vita players. Everyone in a match must use the same server. Leave it empty to turn Play Online off. |
| `multiplayer_proxy` | Must be `0`. `1` turns Play Online off. |
| `voice_chat` | `1` plays the voices of other players and records yours if the device has a microphone. Most Linux handhelds need a supported USB microphone or audio adapter for that. `0` turns both off. |
| `player_name` | Up to 13 letters, numbers, spaces, hyphens, underscores or periods. |

Updates keep your `config.txt`.

## Compile

```shell
git clone --recursive https://github.com/Producdevity/cod-boz-port
cd cod-boz-port
scripts/build-docker.sh
```
