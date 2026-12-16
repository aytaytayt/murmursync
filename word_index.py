"""Create or verify Metalio word indexes from matching EPUB, M4B and timestamp files."""

import argparse
from bisect import bisect_left
from decimal import Decimal, InvalidOperation
import hashlib
import json
from pathlib import Path
import posixpath
import re
import struct
import subprocess
import tempfile
from urllib.parse import unquote
import xml.etree.ElementTree as ET
from zipfile import ZipFile, BadZipFile


# Numeric punctuation stays inside numbers. A hyphen after a decimal starts a new word.
TOKEN = re.compile(r"\d+(?:[.,]\d+)+|[^\W_]+(?:['\u2019-][^\W_]+)*")
TAGS = {"body", "section", "div", "p", "em", "i", "strong", "b", "span",
        "h1", "h2", "h3", "h4", "h5", "h6"}
MAX_MS = 0xffffffff // 16


def require(ok, detail):
    if not ok:
        raise ValueError(detail)


def timings(path, *, chapters=False):
    raw = path.read_bytes()
    require(not chapters or len(raw) <= 8192, f"Chapter timing file exceeds 8 KiB: {path}")
    text = raw.decode("ascii").replace("\r\n", "\n")
    lines = text.removesuffix("\n").split("\n")
    require(all(line.isdigit() for line in lines), f"Invalid timestamps in {path}")
    times = list(map(int, lines))
    require(times[-1] <= MAX_MS and all(x < y for x, y in zip(times, times[1:])),
            f"Expected strictly increasing milliseconds up to {MAX_MS} in {path}")
    return times


def bodies(epub):
    with ZipFile(epub) as book:
        require("META-INF/container.xml" in book.namelist(), "Missing EPUB container.xml")
        container = ET.fromstring(book.read("META-INF/container.xml"))
        roots = container.findall("./{*}rootfiles/{*}rootfile")
        require(len(roots) == 1 and roots[0].get("media-type") == "application/oebps-package+xml"
                and roots[0].get("full-path"), "Expected a single EPUB package declaration")
        opf = roots[0].attrib["full-path"]
        package = ET.fromstring(book.read(opf))
        files = {i.attrib["id"]: i.attrib["href"] for i in package.findall("./{*}manifest/{*}item")}
        for ref in package.findall("./{*}spine/{*}itemref"):
            require(ref.get("linear", "yes") == "yes", "Nonlinear spine entries are unsupported")
            href = unquote(files[ref.attrib["idref"]])
            path = posixpath.normpath(posixpath.join(posixpath.dirname(opf), href))
            body = ET.fromstring(book.read(path)).find("{*}body")
            require(body is not None, f"Missing body in {path}")
            for node in body.iter():
                tag = node.tag.rsplit("}", 1)[-1]
                require(tag in TAGS and not {"hidden", "style"}.intersection(node.attrib),
                        f"Unsupported markup in {path} at <{tag}>")
            # Offsets are Unicode code points, including source whitespace and inline tails.
            yield "".join(body.itertext())


def millis(seconds):
    return int((Decimal(seconds) * 1000).to_integral_value())


def probe(audio):
    output = subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "a", "-show_entries",
        "format=format_name,duration:chapter=start_time,end_time:stream=codec_name,profile,sample_rate,channels",
        "-of", "json", str(audio.resolve())
    ])
    info = json.loads(output)
    require("mp4" in info["format"]["format_name"].split(","), "Expected an MP4 container for M4B")
    streams = info["streams"]
    require(len(streams) == 1, "Expected a single audio stream")
    stream = streams[0]
    require(stream["codec_name"] == "aac" and stream.get("profile") == "LC"
            and 8000 <= int(stream["sample_rate"]) <= 48000 and stream["channels"] in (1, 2),
            "Use AAC-LC, mono or stereo, 8000–48000 Hz")
    return millis(info["format"]["duration"]), info.get("chapters", [])


def checksum(data, value=2166136261):
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return value


def fingerprint(epub):
    value = 2166136261
    for path in (epub, epub.with_suffix(".m4b")):
        size = path.stat().st_size
        require(512 <= size <= 0xffffffff, f"Unsupported size for {path}")
        with path.open("rb") as stream:
            head = stream.read(512)
            stream.seek(-512, 2)
            value = checksum(struct.pack("<I", size) + head + stream.read(), value)
    return value


def encode(epub):
    require(epub.suffix.lower() == ".epub", "Pass an EPUB file")
    sections = timings(epub.with_suffix(".timings"), chapters=True)
    require(sections[0] == 0 and len(sections) <= 512, "Use 1–512 chapters starting at 0 ms")
    starts = timings(epub.with_suffix(".words.timings"))
    duration, tracks = probe(epub.with_suffix(".m4b"))
    require(max(sections[-1], starts[-1]) < duration <= MAX_MS, "Cues or duration outside playback range")
    ends = sections[1:] + [duration]
    if tracks:
        require(sections == [millis(t["start_time"]) for t in tracks]
                and ends == [millis(t["end_time"]) for t in tracks], "M4B chapter boundaries differ from .timings")

    directory, payload = bytearray(), bytearray()
    texts = iter(bodies(epub))
    for i, (start, end) in enumerate(zip(sections, ends), 1):
        text = next(texts, None)
        require(text is not None, f"Missing EPUB spine entry {i}")
        require(len(text) <= 65535, f"Entry {i} exceeds 65535 code points")
        offsets = [w.start() for w in TOKEN.finditer(text)]
        times = starts[bisect_left(starts, start):bisect_left(starts, end)]
        require(0 < len(times) == len(offsets) <= 4096,
                f"Entry {i} has {len(offsets)} words and {len(times)} cues, expected equal counts in 1–4096")
        cues = b"".join(struct.pack("<IH", t * 16, c) for t, c in zip(times, offsets, strict=True))
        directory.extend(struct.pack("<4I", start * 16, 16 + 16 * len(sections) + len(payload),
                                     len(times), checksum(cues)))
        payload.extend(cues)
    require(next(texts, None) is None, "More EPUB spine entries than chapter starts")
    header = struct.pack("<4sIII", b"MWI1", len(sections), fingerprint(epub), checksum(directory))
    return header + directory + payload


def process(epub, check=False, force=False):
    result = encode(epub)
    path = epub.with_suffix(".words.idx")
    if check:
        require(path.read_bytes() == result, f"Stale index {path}")
    elif not path.exists() or path.read_bytes() != result:
        require(force or not path.exists(), f"{path} exists. Back it up and use --force to replace it.")
        with tempfile.TemporaryDirectory(dir=path.parent) as scratch:
            temp = Path(scratch) / path.name
            temp.write_bytes(result)
            require(temp.read_bytes() == result, f"Incomplete write to {temp}")
            temp.replace(path)
    print(f"{path.name}   {len(result):,} B   SHA-256 {hashlib.sha256(result).hexdigest()}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="Compare existing indexes without writing")
    mode.add_argument("--force", action="store_true", help="Replace differing indexes after validation")
    parser.add_argument("epubs", nargs="+", type=Path)
    args = parser.parse_args()
    for epub in args.epubs:
        try:
            process(epub, args.check, args.force)
        except (OSError, ValueError, KeyError, InvalidOperation, ET.ParseError, BadZipFile,
                subprocess.CalledProcessError) as exc:
            parser.exit(1, f"{epub}: {exc}\n")


if __name__ == "__main__":
    main()
