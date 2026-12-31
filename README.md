# COD BOZ PortMaster Loader

ARMHF loader that runs the Android version of Call of Duty: Black Ops Zombies on PortMaster devices. Work in progress.

This repository contains the loader, a tool that extracts the APK on first launch, and packaging scripts. It contains no game data.

<img width="4032" height="3024" alt="IMG_2626" src="https://github.com/user-attachments/assets/8aa8945d-daa2-4a0d-8188-a21527c667aa" />

## Game Data

Copy the APK from your own Android device to:

```text
ports/codboz/apk/game.apk
```

On first launch, PortMaster's patcher runs `ports/codboz/codboz_setup`, which fills `ports/codboz/assets` in three steps:

1. Extract the Marmalade program and the music from the APK.
2. Decompress `boz.s3e` to `boz.s3e.unpacked`.
3. Read the address of the game's download server from `boz.s3e.unpacked` and download the `.dz` archives.

To install without internet, copy `blackops_etc.dz` and `blackops_gles1.dz` to `ports/codboz/apk/` next to the APK. Setup moves them into `ports/codboz/assets`, checks their SHA-256, and downloads only an archive that is missing or fails the check.

The expected APK version is `1.0.11` with SHA-256:

```text
359ee68b6e0a3a66e921ec9b955b290dedb93135fd3c20904bc1bb6f47b5499d
```

## Layout

- `src/`: loader and runtime source.
- `include/`: headers.
- `tools/apk_extract/`: APK extractor for the first launch.
- `third_party/lzma/`: public-domain LZMA SDK decoder used by the extractor.
- `packaging/`: PortMaster launcher files.
- `scripts/`: build and deployment helpers.
- `build/`: generated output.
- `Dockerfile`: ARMHF build environment.

## Build

```bash
git submodule update --init
scripts/build-docker.sh
```

This builds the loader and the APK extractor, runs the ARM test, and creates `build/codboz.zip` and the
package folder `build/package/ports/codboz/`.

The loader logs `COD BOZ port version <release> (<commit>)` at startup, and the
package carries the same text in `codboz/VERSION`. Set `PORT_RELEASE` in the
`Makefile` in each release commit.

Host checks, which need `clang-format` and `shellcheck`:

```sh
make check
make test-host-sanitize
```

Install [pre-commit](https://pre-commit.com) and run `pre-commit install` once. It formats and lints each commit;
`pre-commit run --all-files` checks the whole repository.

## Multiplayer

Local Wi-Fi works without a server. Play Online uses `config.txt` in the port directory:

```text
multiplayer_server=boz-online.xubi.org
voice_chat=1
player_name=JeKaleVader
```

| Setting | Value |
| ------- | ----- |
| `multiplayer_server` | Server for Play Online. The default is also used by the PS Vita port and by Android and iOS players, so you can play with them. Everyone in a match must use the same server. Leave it empty to turn Play Online off. |
| `voice_chat` | `1` plays the voices of other players and records yours if the device has a microphone. Most Linux handhelds need a supported USB microphone or audio adapter for that. `0` turns both off. It does not work with iOS players. |
| `player_name` | Up to 13 letters, numbers, spaces, hyphens, underscores or periods. |

Updates keep your `config.txt`.

To host your own server, see [`cod-boz-online`](https://github.com/Producdevity/cod-boz-online).

## Deploy

Build first, then run the script for the firmware on the device. `<ssh-host>` is the device's hostname or
IP address.

```bash
scripts/deploy-muos.sh <ssh-host>
scripts/deploy-knulli.sh <ssh-host>
scripts/deploy-darkos.sh <ssh-host>
scripts/deploy-rocknix.sh <ssh-host>
scripts/deploy-amberelec.sh <ssh-host>
scripts/deploy-spruce.sh <ssh-host>
```

| Firmware | Default folder | Other folders |
| -------- | -------------- | ------------- |
| muOS | `/mnt/mmc` | `--sdcard` (`/mnt/sdcard`) |
| KNULLI | `/userdata/roms` | `--share` (`/media/SHARE/roms`), `--roms` (`/roms`) |
| dArkOS, ArkOS | `/roms` | `--roms2` (`/roms2`) |
| ROCKNIX, AmberELEC | `/storage/roms` | |
| SpruceOS | `/mnt/SDCARD/Roms/PORTS` | |

Every script also accepts `--root PATH`.

PortMaster does not officially support SpruceOS. Whether the port runs there depends on the device and the
SpruceOS version.
