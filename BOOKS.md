# Prepare a narrated book

You need **one timing file** on your computer. The reader uses the index generated from it. Use a DRM-free EPUB and a recording of the same edition that you have permission to use.

| File | Purpose | Copy to reader |
| --- | --- | --- |
| `Book.epub` | Text | Yes |
| `Book.m4b` | AAC-LC recording | Yes |
| `Book.words.timings` | One start time per spoken word | No |
| `Book.words.idx` | Generated word index | Yes |

Keep the files together with matching names. You may replace the M4B with an MP3 or raw PCM recording. Use only one recording.

## Prepare the word times

Write one absolute start time per line in `Book.words.timings`, in whole milliseconds from the beginning of the recording. Use ASCII digits in strictly increasing order. Leave out headers, labels, blank lines and the end time. Keep counting across chapters.

For example, if the EPUB contains “One blue bird.” followed by “It flew.” in the next chapter, the file might contain these five lines.

```text
250
820
1430
4250
4900
```

The first word starts 250 ms into the recording. The generator uses the EPUB's reading order to assign the first three times to one section and the last two to the next. It keeps matching embedded audio chapter starts, including any pause before the words. Without matching chapters, the first section starts at zero and each later section starts at its first word.

## Generate and check the index

1. Install [Python 3.10 or later](https://www.python.org/downloads/). For M4B or MP3, install [FFmpeg](https://ffmpeg.org/download.html) and check that `ffprobe -version` works in a terminal. On Ubuntu, run `sudo apt install ffmpeg`.
2. Open [word_index.py](word_index.py) on GitHub and choose **Download raw file**. Save it in the folder that contains the EPUB, recording and word times.
3. Open a terminal in that folder. Run the two commands below. Replace `Book.epub` with your filename. On Windows, use `py` in place of `python3`.

```bash
python3 word_index.py "Book.epub"
python3 word_index.py --check "Book.epub"
```

The first command creates `Book.words.idx` beside the EPUB. The second checks it without writing. Copy the **EPUB, recording and index** to the same folder on the reader. Keep the source timings on your computer.

**Upgrading an existing book.** Matching word indexes, saved positions and bookmarks still work. This firmware ignores `Book.timings` and has no chapter-only mode. Keep the old file if you still use older firmware. For a book that only had chapter times, supply word times and generate the index first.

`--check` compares the index byte for byte with what the generator would produce today. An older index with custom chapter pauses can show as stale if the recording has no matching chapter markers. You can keep that working index if the book and recording are unchanged.

## Check the inputs

- Use simple XHTML with 1–512 entries in the EPUB spine, the list of documents in reading order. Each entry needs 1–4,096 words and at most 65,535 Unicode code points including whitespace. Include spoken headings. Avoid silent covers, hidden text, generated content and complex styling.
- The [generator](word_index.py) counts letters and digits with internal apostrophes or hyphens. Numbers like `3.14` count as one word. Leave whitespace between adjacent words, including at paragraph boundaries. The tool checks counts and timing order. It cannot transcribe or detect every mismatch between text and speech.
- Compressed audio must be mono or stereo at 8–48 kHz, under 4 GiB and shorter than 74 h 33 min 55 s. MP3 seeks can take time. Raw `.pcm` must be headerless signed 16-bit little-endian mono at 16 kHz. If the audio has one chapter per spine entry, its starts must agree with the word times.
- After changing the text, audio or times, back up the index and rebuild with `python3 word_index.py --force "/path/to/Book.epub"`. Use a new filename for a different edition to avoid restoring an old position. Clearing the book cache removes saved playback progress.

## Check playback

Open **Audiobook** in the reader menu. Let two pages turn, turn back manually and listen for the first word on that page. Within a section, automatic turns start about 0.44 seconds early to allow for display refresh. The next section opens at its indexed start. Headphone and panel delays vary. Only page changes refresh the text.

Pause, save a bookmark, change the font, margins or orientation and resume. Check that reopening the bookmark returns you to the same spoken word. A manual turn while paused keeps playback paused.

If **Audiobook** is missing, check the filenames, firmware and recording format. A missing or mismatched index leaves the EPUB readable. If the reader cannot read a section after one retry, playback stops. Reopen the book to try again. If the problem continues, copy the three reader files to a temporary folder, add the original `Book.words.timings` and run `--check` on that copy.

[Use the reader](README.md#use-the-reader) · [Install MurmurSync](README.md#install-murmursync)
