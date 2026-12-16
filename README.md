# Metalio Readalong

Read an EPUB while listening to its audiobook on the **Metalio E-Ink 4 Plus (ESP32-S31)**. This unofficial fork of [CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader) plays on the speaker or Bluetooth headphones. Playback works offline.

With a matching word index, pages follow the narration. A manual turn seeks to the first word starting on the new page. Bookmarks and resume follow the spoken text across changes to font, margins or orientation. The display stays still between page turns. There is no word highlighting.

## Check your reader first

This update is for an **existing, working CrossPoint installation** with **Settings → System → SD Card Firmware Update**. Confirm the exact model, chip and [partition layout](partitions.csv) with your current firmware provider. The target has 16 MiB of flash and two 6.25 MiB application slots at `0x10000` and `0x650000`.

- Stop if the model, layout or recovery procedure is uncertain. This guide does not cover first installation from stock, other Metalio models or repartitioning.
- Back up your books, settings and reader-specific data. Keep a known-good app image and recovery instructions for this exact reader. The SD updater writes to the other slot and can overwrite data left there by older software.
- This fork distributes [source only](NOTICES.md). A standard CrossPoint Metalio E-Ink 4 image targets a different chip. Use the Plus build below.

## Build the update

### In your browser

You can build the **6.5 MB** SD update in your own GitHub Codespace. This works from Windows, macOS or Linux without installing a compiler.

1. [Open Metalio Readalong in GitHub Codespaces](https://codespaces.new/aytaytayt/metalio-readalong). Sign in, create a codespace on `main` and wait for setup to finish.
2. In the terminal, run `python build.py`. The first build downloads the tools and can take several minutes.
3. After **SD update ready** appears, open `dist` in the file explorer. Right-click the exact `metalio-eink4-plus-readalong-<hash>.bin` it printed and choose **Download**. Keep the printed SHA-256 to verify your copy.
4. [Delete the codespace](https://github.com/codespaces) after downloading your file if you no longer need it. [GitHub usage limits and charges](https://docs.github.com/en/billing/concepts/product-billing/github-codespaces) can apply. Keep books and backups on your computer.

### On your computer

On x86-64 Ubuntu 24.04 or Ubuntu under WSL 2, work in your Linux home directory. PlatformIO's tools and caches used about 11 GB on our test system. Allow extra space for the source, downloads and build files.

```bash
sudo apt update
sudo apt install -y git build-essential python3-venv curl ca-certificates xz-utils
git clone --depth 1 https://github.com/aytaytayt/metalio-readalong.git
cd metalio-readalong
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r requirements.txt
python build.py
```

A [source ZIP](https://github.com/aytaytayt/metalio-readalong/archive/refs/heads/main.zip) also works. Instead of cloning, extract it into a fresh directory and open a terminal beside `build.py`. Git is still needed for the SDK.

Both routes run the same tests and check the size, chip, board tag, segments, checksum, embedded hash and Readalong features. The script never connects to a reader. If memory runs low, try `python build.py -j 2`. Use only the file printed by a successful run. Older files can remain in `dist`.

## Install from the SD card

Check the file against the printed SHA-256. Run `Get-FileHash` in PowerShell, `shasum -a 256` on macOS or `sha256sum` on Linux followed by the filename. Stop if the hashes differ.

1. Charge the reader and keep power stable. Copy the verified `.bin` to the root of its SD card. In WSL, run `explorer.exe dist` to open the output folder in Windows. Safely eject the card and put it in the reader.
2. Open **Settings → System → SD Card Firmware Update**. Select the exact app filename and check the confirmation. Cancel if any check fails. Never substitute a full-flash dump, bootloader, partition table or factory image.
3. Confirm once. Leave power and the card connected until the update and restart finish. The version string can match upstream. Open a [prepared book](BOOKS.md) and check that **Audiobook** appears in the reader menu.
4. Start playback at low volume. Let two pages turn, turn back manually, pause, change the font and resume. Add a bookmark and reopen it after rotating the display. Check the words you hear against the page. Also try a normal EPUB without narration.

This build checks the fork for online updates. While the fork has no published release, the reader reports no update. Use the SD card method above.

**Recovery.** If the reader still boots, use the same SD menu with the known-good compatible app you saved. If it cannot boot, follow the recovery procedure supplied for your own model and firmware. Installing an upstream update can remove read-along support. Keep your original book files and backups.

## Read and listen

[Prepare a book](BOOKS.md) on your computer with an EPUB, its recording and one `Book.words.timings` file. Run `python3 word_index.py "Book.epub"`. Copy only **`Book.epub`, `Book.m4b` and `Book.words.idx`** to the reader. MP3 or raw PCM can replace the M4B.

- Open the EPUB. In the reader menu choose **More → Audiobook** in Toolbar mode or **Audiobook** in List mode. Select **Play on speaker** or **AirPods / Bluetooth**. Use **Pair headphones** for a new headset. Once connected, select **Play on headphones**. Headset media buttons depend on the Bluetooth module and headset.
- On a narrated page or in the Audiobook menu, double-click Power to start. After playback starts, a single press takes over the normal short-press action to pause or resume. Hold Power for more than 400 ms to sleep. Other screens keep their normal controls.
- Tap the centre while playing to pause and open the controls. Use **More → Toggle Bookmark** in Toolbar mode or **Toggle Bookmark** in List mode to save or remove a marker. Use **Bookmarks** to return.
- Existing matching word indexes still work. This firmware ignores the old chapter file. Books without a valid index open as ordinary EPUBs.

## Development

Use `main` for Readalong. In a clean clone, run `git pull --ff-only origin main` to update it. With the Python environment above active, you can also use the [CrossPoint Plus](https://github.com/crosspoint-reader/crosspoint-reader/tree/feat-metalio-eink4plus) target directly.

```bash
git submodule update --init --recursive --depth 1
pio run -e metalio_eink4_plus
```

PlatformIO prepares the [verified audio libraries](scripts/readalong-codecs.sha256) for the Plus and writes `.pio/build/metalio_eink4_plus/firmware.bin`. Plain `pio run` selects CrossPoint's default board. Use `python build.py` for a checked SD update in `dist`.

Run `python build.py --test-only` for the [Readalong simulations](test/readalong) and remote button tests without downloading the audio libraries or installing PlatformIO. Host tests exercise timing, layout and controls. Check audio, Bluetooth, display refresh and SD installation on a real Plus. [GitHub Actions](.github/workflows/ci.yml) runs the same full build on changes to `main` and pull requests. The workflow publishes no firmware.

### Merging CrossPoint changes

Use a full clone for merging the [CrossPoint Plus branch](https://github.com/crosspoint-reader/crosspoint-reader/tree/feat-metalio-eink4plus). If you cloned with `--depth 1`, run `git fetch --unshallow origin` first. Work on a branch based on `main` and add the upstream remote once.

```bash
git remote add upstream https://github.com/crosspoint-reader/crosspoint-reader.git
git fetch upstream
git merge upstream/feat-metalio-eink4plus
```

Resolve any conflicts and review the Readalong changes. If CrossPoint changed `freeink-sdk`, set `ZIP_SDK` in [build.py](build.py) to the revision shown by `git rev-parse :freeink-sdk`. The build checks that ZIP downloads and clones use the same SDK. Update [dependency notices](NOTICES.md) and run the full build before sharing the changes.

When reporting an issue, include the model, revision and steps. Keep device dumps, serial numbers, Bluetooth addresses and books private.

## Licence

The original contributions to Metalio Readalong are available under the [MIT licence](LICENSE). See [source and dependency notices](NOTICES.md) for CrossPoint, third-party components and compiled firmware.
