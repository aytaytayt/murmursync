# Metalio Readalong

Read an EPUB while listening to its audiobook on the **Metalio E-Ink 4 Plus (ESP32-S31)**. This unofficial fork of [CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader) plays on the speaker or Bluetooth headphones. Playback works offline.

With a matching word index, pages follow the narration. A manual turn seeks to the first word starting on the new page. Bookmarks and resume follow the spoken text across changes to font, margins or orientation. The display stays still between page turns. There is no word highlighting.

## Check your reader first

This update is for an **existing, working CrossPoint installation** with **Settings → System → SD Card Firmware Update**. Confirm the exact model, chip and [partition layout](https://github.com/crosspoint-reader/crosspoint-reader/blob/ac4b53bf0c11d88a259e849bb05a0d73096ab9f7/partitions.csv) with your current firmware provider. The target has 16 MiB of flash and two 6.25 MiB application slots at `0x10000` and `0x650000`.

- Stop if the model, layout or recovery procedure is uncertain. This guide does not cover first installation from stock, other Metalio models or repartitioning.
- Back up your books, settings and reader-specific data. Keep a known-good app image and recovery instructions for this exact reader. The SD updater writes to the other slot and can overwrite data left there by older software.
- This repository supplies source. Build your own update locally. [Dependency and redistribution notes](NOTICES.md) explain why compiled firmware is excluded.

## Build the update

Use Ubuntu 24.04 on x86-64 Linux or Ubuntu under WSL 2. On Windows, run the commands in Ubuntu. Keep the source in the Linux home directory, for example `~/metalio-readalong`. Avoid building on a Windows-mounted drive.

1. [Download the source ZIP](https://github.com/aytaytayt/metalio-readalong/archive/refs/heads/main.zip), extract it, and open a terminal in the folder containing `build.py`. You can also clone the repository.
2. Install the build tools, create an isolated Python environment and run the build.

```bash
sudo apt update
sudo apt install -y git build-essential python3-venv curl ca-certificates xz-utils libfreetype6 libcairo2
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r requirements.txt
python build.py
```

The first build downloads CrossPoint, its SDK, the audio libraries and the PlatformIO toolchain. Allow at least 20 GB of free space. The script runs host tests, compiles only the Plus target, and checks the image size, chip, board tag, segments, checksum, embedded hash and read-along markers. It never writes to a reader. If memory runs low, try `python build.py -j 2`.

3. After a successful build, check the output using the filename and SHA-256 printed by the script.

```bash
(cd dist && sha256sum -c *.bin.sha256)
```

Use the **exact** `metalio-eink4-plus-readalong-<hash>.bin` from the successful run. A failed build can leave earlier files in `dist/`. The checksum checks file integrity. It cannot confirm that a device is compatible.

## Install from the SD card

1. Charge the reader and keep power stable. Copy the verified `.bin` to the root of its SD card. In WSL, run `explorer.exe dist` to open the output folder in Windows. Safely eject the card and put it in the reader.
2. Open **Settings → System → SD Card Firmware Update**. Select the exact app filename and check the confirmation. Cancel if any check fails. Never substitute a full-flash dump, bootloader, partition table or factory image.
3. Confirm once. Leave power and the card connected until the update and restart finish. The version string can match upstream. Open a [prepared book](BOOKS.md) and check that **Audiobook** appears in the reader menu.
4. Start playback at low volume. Let two pages turn, turn back manually, pause, change the font and resume. Add a bookmark and reopen it after rotating the display. Check the words you hear against the page. Also try a normal EPUB without narration.

**Recovery.** If the reader still boots, use the same SD menu with the known-good compatible app you saved. If it cannot boot, follow the recovery procedure supplied for your own model and firmware. Installing an upstream update can remove read-along support. Keep your original book files and backups.

## Read and listen

[Preparing a book](BOOKS.md) covers file names, the timestamp format and the optional word index. You supply the matching recordings and timing data.

- Open the EPUB. In the reader menu choose **More → Audiobook** in Toolbar mode or **Audiobook** in List mode. Select **Play on speaker** or **AirPods / Bluetooth**. Use **Pair headphones** for a new headset. Once connected, select **Play on headphones**. Headset media buttons depend on the Bluetooth module and headset.
- On a narrated page or in the Audiobook menu, double-click Power to start. After playback starts, a single press takes over the normal short-press action to pause or resume. Hold Power for more than 400 ms to sleep. Other screens keep their normal controls.
- Tap the centre while playing to pause and open the controls. Use **More → Toggle Bookmark** in Toolbar mode or **Toggle Bookmark** in List mode to save or remove a marker. Use **Bookmarks** to return.
- Without a usable word index the reader follows chapter starts. The same chapter mode works with MP3 or raw PCM.

## Development

The `main` branch contains the Metalio changes in the full [CrossPoint source](README.crosspoint.md). It is based on [the tested Plus revision](https://github.com/crosspoint-reader/crosspoint-reader/tree/ac4b53bf0c11d88a259e849bb05a0d73096ab9f7). Use `main` for Readalong. The `develop` branch is the upstream snapshot from when the fork was created.

For a repeatable SD update from a ZIP or clone, [build.py](build.py) fetches that base and its pinned SDK in a temporary directory, applies [readalong.patch](readalong.patch), and verifies the [Espressif downloads](codecs.sha256). This isolates the release build from local edits. PlatformIO keeps its package cache.

### Editing the firmware

Edit the source under `src/` or `lib/` as usual. The release builder only picks up your edits after you refresh the patch. From a Git clone on Linux or WSL, stage the intended firmware changes, including new files, and run the following from the repository root.

```bash
git diff --cached --binary --abbrev=7 ac4b53bf0c11d88a259e849bb05a0d73096ab9f7 -- lib src test platformio.ini > readalong.patch
python build.py --test-only
```

Review and commit `readalong.patch` alongside the matching source. The command covers the firmware paths currently modified by Readalong. Include any new firmware paths you introduce. Use [CrossPoint's optional development requirements](requirements-crosspoint.txt) only for additional upstream tooling.

Run `python3 build.py --test-only` with Git, Python 3.12 and g++ on Linux to check the patch and run the host simulations without PlatformIO. Tests generate their own sample data. They simulate storage, audio output and layout. They cannot verify a physical display, Bluetooth latency, audio decoding on the chip or the SD update itself.

Before changing dependencies, review the patch against the new source, update hashes and notices, and retest the app size, SD installation, rollback and playback on the exact board. When reporting a problem, include the model, build revision and steps. Keep device dumps, serial numbers, Bluetooth addresses, personal files and books private.

## Licence

The original contributions to Metalio Readalong are available under the [MIT licence](LICENSE). See [source and dependency notices](NOTICES.md) for CrossPoint, third-party components and compiled firmware.
