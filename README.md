# MurmurSync

MurmurSync turns the pages of your **Metalio E-Ink 4 Plus** as you listen to an audiobook. When you reopen the book, the reader finds the word you last heard.

This unofficial [CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader) firmware supports only the **Plus model with the ESP32-S31 chip**.

[Use the reader](#use-the-reader) · [Install MurmurSync](#install-murmursync) · [Build the update](#build-the-update) · [Development](#development)

## What you can do

- **Read hands-free.** The screen shows the next page as the narrator reaches it. The text stays still between turns, without word highlighting.
- **Skip ahead or go back.** When you turn a page, the recording jumps to the first spoken word on that page.
- **Keep your place.** Change the font, margins or screen orientation. MurmurSync finds your place in the new layout. Bookmarks take you back to the word you saved.
- **Listen offline.** Use the built-in speaker or Bluetooth headphones. You can still read ordinary EPUBs without audio.
- **Airpods.** Click the stem to pause and play.

## Use the reader

If this is your first time, [install MurmurSync](#install-murmursync) before you open a narrated book.

### Put a book on the reader

You need an EPUB, a recording of the same edition and a list of word start times. **You supply the word times.** MurmurSync does not transcribe recordings. The [book guide](BOOKS.md) shows an example and covers M4B, MP3 and raw PCM audio.

1. Put `Book.epub`, `Book.m4b` and `Book.words.timings` in one folder on your computer. Replace `Book` with the same title in each filename.
2. Run the [book preparation tool](BOOKS.md#generate-and-check-the-index) once. It creates `Book.words.idx`, which connects each word to the recording.
3. Copy **only the files in this table** into one folder on the reader’s SD card. Keep `Book.words.timings` on your computer.

| File on the reader | What it contains |
| --- | --- |
| `Book.epub` | The text you read |
| `Book.m4b` | The audiobook you hear |
| `Book.words.idx` | The word index that keeps them in sync |

### Start listening

Open the EPUB and choose **More → Audiobook** in the reader menu. In List mode, choose **Audiobook** directly. Select **Volume** and start at a low setting.

- **Speaker.** Choose **Play on speaker**.
- **New headphones.** Put your headphones in pairing mode. Choose **Pair headphones** in the Audiobook menu and select your headphones. When the menu returns, choose **Play on headphones**.
- **Saved headphones.** Choose **AirPods / Bluetooth** to reconnect and play. If your headphones are already connected, choose **Play on headphones**.

Tap the centre of the page to pause and open the controls.

| To do this | Use this control |
| --- | --- |
| Start from the page or the Audiobook menu | Double-click **Power**. |
| Pause or resume after playback starts | Press **Power** once. |
| Move backwards or forwards | Turn a page as usual. If you paused the audio, it stays paused. |
| Save or remove a bookmark | Choose **More → Toggle Bookmark** in the toolbar or **Toggle Bookmark** in List mode. |
| Return to a bookmark | Open **Bookmarks** and select the entry. |
| Put the reader to sleep | Hold **Power** for more than 0.4 seconds. |

If **Audiobook** is missing, check the three filenames and [verify the index](BOOKS.md#check-playback). The reader opens the EPUB on its own if it cannot match the audio and index.

## Install MurmurSync

**Check your model first.** This pre-release is for the **Metalio E-Ink 4 Plus (ESP32-S31)** only. Back up your books and settings. Charge the reader and keep a working copy of your current firmware and its recovery instructions. Stop if you cannot confirm the model or how to restore it.

**[Download MurmurSync for the Plus (.bin, 6.5 MB)](https://github.com/aytaytayt/murmursync/releases/download/2.1.0-murmursync.1/murmursync-metalio-eink4-plus.bin)** · [Release notes and checksum](https://github.com/aytaytayt/murmursync/releases/tag/2.1.0-murmursync.1)

You only need the `.bin` file to install the update. This pre-release has passed software checks. It still needs testing on a physical Plus. [Check the download](#check-the-download), then choose **one** method below.

### Install from the SD card

Use this method if your Plus already runs CrossPoint and has **SD Card Firmware Update**. The SD update keeps the current startup software and [storage layout](#how-it-works). Confirm that your layout matches before you start.

1. Copy the verified `.bin` to the top level of the SD card, outside any folders. Safely eject the card and put it back in the reader.
2. Open **Settings → System → SD Card Firmware Update**. Select the file you copied. Check the filename and confirm once.
3. Leave the power and card connected until the reader restarts. The update writes to the other app slot and can replace an older copy of your firmware.

### Install with the CrossPoint website

The website also replaces the bootloader and partition table. These control how the reader starts and where it stores data. Only use this method if you know how to recover your reader over USB.

1. Open the [CrossPoint installer](https://crosspointreader.com/install) in Chrome or Edge on a computer. Select **Metalio → Metalio E-INK4 Plus**.
2. Open **Advanced options → Custom .bin**. Choose the verified MurmurSync file.
3. Connect the reader with a USB data cable. Select **Flash**, choose the reader and follow the website’s instructions. Leave the cable connected until the installer finishes.

After either method, open a prepared book and check that **Audiobook** appears. The version number can match CrossPoint. If the reader still starts but you need to go back, use the SD menu with your saved compatible app. Otherwise, follow the recovery instructions for your model.

### Check the download

A checksum tells you whether your copy matches the original. Open a terminal in the download folder. Run the command for your computer and compare the result with the SHA-256 on the release page. Ignore capitalisation. If the values differ, stop and download the file again.

| Computer | Command |
| --- | --- |
| Windows PowerShell | `Get-FileHash .\murmursync-metalio-eink4-plus.bin` |
| macOS | `shasum -a 256 murmursync-metalio-eink4-plus.bin` |
| Linux | `sha256sum murmursync-metalio-eink4-plus.bin` |

## Build the update

You can skip this section if you downloaded the pre-release. A build from `main` includes the latest changes, which may have had less testing.

1. [Open MurmurSync in GitHub Codespaces](https://codespaces.new/aytaytayt/murmursync). Sign in, create a codespace on `main` and wait for setup.
2. Run `python build.py` in the terminal. The first build downloads the tools and takes several minutes.
3. Wait for **SD update ready**. Open `dist` in the file explorer. Right-click the exact `.bin` file the command printed and choose **Download**.
4. [Check the download](#check-the-download) using your file’s name and the SHA-256 from **your build**. Then follow the [installation steps](#install-murmursync).
5. [Delete the codespace](https://github.com/codespaces) when you finish. [GitHub usage limits and charges](https://docs.github.com/en/billing/concepts/product-billing/github-codespaces) can apply.

## How it works

The [index tool](word_index.py) reads the EPUB in order and matches each word to a start time in milliseconds. It checks the word count and timing order. It cannot tell whether the narrator read a different sentence. You only need one timing file for the whole book.

The reader maps the words to the pages in your current layout. The audio position tells it which page to show. Within a section it starts each page turn about 0.44 seconds early so the e-ink screen has time to refresh. The next section opens at its indexed start. Headphone and screen delays can vary.

MurmurSync stores a word position for each bookmark and for resume. When you change the layout, the reader finds the page that contains that word.

The [Plus layout](partitions.csv) uses 16 MiB of flash with two 6.25 MiB app slots at `0x10000` and `0x650000`.

## Development

- [Build locally on Linux or WSL](docs/contributing/getting-started.md#murmursync). Run `python build.py` for the checked app or `pio run -e metalio_eink4_plus` for the CrossPoint target.
- Run `python build.py --test-only` for the [reader simulations](test/readalong) and remote button tests. [GitHub Actions](.github/workflows/ci.yml) tests and builds the Plus firmware on pushes to `main` and pull requests.
- On a Plus, check two automatic turns, a manual turn, a font change, a bookmark after rotation, speaker and Bluetooth playback, and an ordinary EPUB. Report the model, source revision and steps. Keep personal books and device data private.
- [Merge CrossPoint changes](docs/contributing/getting-started.md#merge-crosspoint-changes) from the Plus branch. The reader checks this fork for stable updates. It skips pre-releases, so install this one manually.

## License

The [MIT license](LICENSE) covers the original MurmurSync contributions. CrossPoint and third-party components keep their own terms. See the [firmware and dependency notices](NOTICES.md) and the [release license file](https://github.com/aytaytayt/murmursync/releases/download/2.1.0-murmursync.1/LICENSE).
