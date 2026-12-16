# Prepare a narrated book

Start with a DRM-free EPUB and a single recording of the same edition. Keep these files in the same folder with exactly matching names. Use a book you have permission to use.

| File | Purpose | Copy to reader |
| --- | --- | --- |
| `Book.epub` | Text | Yes |
| `Book.m4b` | AAC-LC recording | Yes |
| `Book.timings` | One chapter start per EPUB spine entry | Yes |
| `Book.words.timings` | One start per spoken word, supplied by you | No |
| `Book.words.idx` | Word index generated on your computer | Yes for word sync |

For chapter timing alone you need only the first three files. You may replace the M4B with an MP3 (constant or variable bitrate) or a headerless signed 16-bit little-endian mono PCM file at 16 kHz. Keep only one recording per book. Compressed tracks must be mono or stereo at 8–48 kHz, under 4 GiB and shorter than 74 h 33 min 55 s. Long MP3 seeks may take time.

## Make the timestamp files

Both timestamp files are plain ASCII text. Each line is one **absolute start time in whole milliseconds** from the start of the entire recording. Values must increase strictly. Omit headers, labels, blank lines and the end time.

For example, consider two EPUB spine entries containing exactly `One blue bird.` and `It flew.` with the second chapter starting at 4 seconds. The EPUB spine is the list of content documents in reading order. A cover or introduction in that list counts as an entry.

**Book.timings**

```text
0
4000
```

**Book.words.timings**

```text
250
820
1430
4250
4900
```

The first chapter must start at zero. Include at most 512 entries in 8 KiB. Chapter mode follows this file even if the M4B has its own chapter metadata.

## Generate a word index

Use Python 3.10 or later and FFmpeg's `ffprobe` on your PATH. On Ubuntu, run `sudo apt install ffmpeg`. The script uses only Python's standard library. Run these commands in the repository folder, substituting the path to your EPUB.

```bash
python3 word_index.py "/path/to/Book.epub"
python3 word_index.py --check "/path/to/Book.epub"
```

The generator requires the EPUB, M4B and both timestamp files. It checks the recording format, duration, chapter boundaries when present, and the number and order of cues. It does not transcribe speech or infer which word is spoken. Equal word counts cannot establish that the recording and text match.

- Use simple text-based XHTML with one narrated chapter per spine entry. Every entry needs 1–4,096 words and at most 65,535 Unicode code points, including whitespace. Include spoken headings. Avoid silent covers, hidden text, generated content and complex styling.
- The [tokenizer](word_index.py) counts runs of letters and digits, including internal apostrophes and hyphens. Decimal and grouped numbers such as `3.14` count as one. The tool counts source whitespace and joins inline text. Preserve whitespace between adjacent words, including at paragraph boundaries.
- The tool refuses to replace a differing index by default. After backing up the old file, use `python3 word_index.py --force "/path/to/Book.epub"` to rebuild. Regenerate after changing the text, recording or timestamps. Keep the originals on your computer.
- Copy the four reader files together and open the EPUB. If you replace an edition, use a new filename to avoid an old resume position. Clearing that book's cache also removes its saved playback position.

## Check playback

With an index, an automatic turn starts about 0.44 seconds early to allow the panel to refresh. Actual panel and headphone delays vary. A manual turn selects the first word starting on the page and keeps paused audio paused. When changing font, margins or orientation, pause first and resume after reflow. Only page changes refresh the text.

If **Audiobook** is missing, check the firmware, names, chapter count, timing file and audio format. If only chapters follow, confirm you used M4B and copied the new `.words.idx`. To verify the card, copy its four book files to a temporary folder on your computer. Put the original `Book.words.timings` in that folder too, then run `--check` on the copied EPUB. Missing, invalid or mismatched indexes and insufficient memory can cause chapter fallback.

[Back to installation](README.md)
