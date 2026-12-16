"""Test the reader, word indexes and firmware validation in this checkout."""

import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from unittest.mock import patch
from zipfile import ZipFile

TESTS = Path(__file__).resolve().parent
ROOT = TESTS.parents[1]
sys.path.insert(0, str(ROOT))
import build
import word_index


def write_book(epub, entries):
    with ZipFile(epub, "w") as book:
        book.writestr("META-INF/container.xml", '<container><rootfiles><rootfile full-path="Text/book.opf" '
                      'media-type="application/oebps-package+xml"/></rootfiles></container>')
        manifest = "".join(f'<item id="id{i}" href="chapter%20{i}.xhtml" media-type="application/xhtml+xml"/>'
                           for i in range(len(entries)))
        spine = "".join(f'<itemref idref="id{i}"/>' for i in range(len(entries)))
        book.writestr("Text/book.opf", f'<package><manifest>{manifest}</manifest><spine>{spine}</spine></package>')
        for i, body in enumerate(entries):
            book.writestr(f"Text/chapter {i}.xhtml", f'<html><body>{body}</body></html>')


def expect_error(message, call):
    try:
        call()
    except ValueError as error:
        assert message in str(error), error
    else:
        raise AssertionError(f"Expected {message}")


def image_checks():
    def signed(data):
        return data + hashlib.sha256(data).digest()

    def fixture(board=b"metalio_eink4_plus", magic=b"MWI1"):
        header = bytearray(24)
        header[0], header[1], header[12], header[23] = 0xe9, 1, 0x20, 1
        text = b"CROSSPOINT-BOARD-V1:" + board + b";" + magic + b" .words.idx narration.bin"
        payload = text.ljust(65536, b"\0")
        checksum = 0xef
        for byte in payload:
            checksum ^= byte
        segment = bytes(4) + len(payload).to_bytes(4, "little") + payload
        return bytes(header) + segment + bytes(15) + bytes([checksum])

    app = fixture()
    build.validate(signed(app))
    expect_error("integrity", lambda: build.validate(signed(app)[:-1] + b"\0\0"))
    expect_error("ESP32-S31", lambda: build.validate(signed(b"\0" + app[1:])))
    expect_error("board tag", lambda: build.validate(signed(fixture(board=b"other"))))
    expect_error("read-along", lambda: build.validate(signed(fixture(magic=b"MWI0"))))
    expect_error("No app segments", lambda: build.validate(signed(app[:1] + b"\0" + app[2:])))
    expect_error("segment size", lambda: build.validate(signed(app[:28] + b"\xff" * 4 + app[32:])))
    expect_error("checksum", lambda: build.validate(signed(app[:-1] + bytes([app[-1] ^ 1]))))
    expect_error("app size", lambda: build.validate(signed(app[:65000])))
    expect_error("app size", lambda: build.validate(b"x" * (build.SLOT_BYTES + 1)))
    print("App size, chip, board tag, markers and hash checks passed.", flush=True)


def fixtures(work):
    media = work / "fixtures"
    media.mkdir()
    write_book(media / "audio.epub", ["<p>One</p>"] * 10)
    (media / "audio.words.timings").write_text("0\n9055\n16570\n26240\n35145\n43905\n54595\n62970\n71725\n80585\n")
    (media / "audio.pcm").write_bytes((bytes(range(256)) * 11249)[:1439760 * 2])
    word_index.process(media / "audio.epub")
    for ext in ("mp3", "m4b"):
        short = media / f"short-{ext}.epub"
        write_book(short, ["<p>One</p>", "<p>Two</p>"])
        short.with_suffix("." + ext).write_bytes(bytes(range(256)) * 2)
        short.with_suffix(".words.timings").write_text("0\n25\n")
        with patch.object(word_index, "probe", return_value=(44, [])):
            word_index.process(short)

    # Force word offsets at 0, 14, 22 and 38, plus a long chapter for the partial layout test.
    epub = media / "story.epub"
    first = "<p>Sunlight over meadows <em>constellations</em>. " + "lantern " * 320 + "</p>"
    final = "<p>The last lantern burned out.</p>"
    write_book(epub, [first, final])
    audio = epub.with_suffix(".m4b")
    audio.write_bytes(bytes(range(256)) * 8)
    info = {"streams": [{"codec_name": "aac", "profile": "LC", "sample_rate": "16000", "channels": 1}],
            "format": {"duration": "120", "format_name": "aac"}}
    with patch.object(subprocess, "check_output", return_value=json.dumps(info)):
        expect_error("MP4 container", lambda: word_index.probe(audio))
    info["format"]["format_name"] = "mov,mp4,m4a,3gp,3g2,mj2"
    with patch.object(subprocess, "check_output", return_value=json.dumps(info)):
        assert word_index.probe(audio) == (120000, [])
    words = epub.with_suffix(".words.timings")
    starts = [250, 3000, 5500, 6660] + [7500 + 280 * i for i in range(320)]
    starts += [100250, 101000, 105000, 111000, 118330]
    cues = "".join(f"{t}\n" for t in starts)
    words.write_text(cues)
    # Stub the audio metadata only. The C++ reader consumes the actual generated MWI1 data.
    with patch.object(word_index, "probe", return_value=(120000, [])):
        inferred = word_index.encode(epub)
        assert struct.unpack_from("<I", inferred, 16)[0] == 0
        assert struct.unpack_from("<I", inferred, 32)[0] == 100250 * 16
        with patch.object(word_index, "probe", return_value=(120000, [0, 100251])):
            expect_error("Audio chapter 2", lambda: word_index.process(epub))
        words.write_text(cues.rsplit("\n", 2)[0])
        expect_error("Too few", lambda: word_index.process(epub))
        words.write_text(cues + "118330\n")
        expect_error("strictly increasing", lambda: word_index.process(epub))
        words.write_text(cues + "119000\n")
        expect_error("words and", lambda: word_index.process(epub))
        words.write_text(cues + "120000\n")
        expect_error("outside playback range", lambda: word_index.process(epub))
        words.write_text(cues)
        word_index.process(epub)
        word_index.process(epub, check=True)
        original = audio.read_bytes()
        audio.write_bytes(original + b"x")
        expect_error("Stale index", lambda: word_index.process(epub, check=True))
        expect_error("--force", lambda: word_index.process(epub))
        audio.write_bytes(original)
        word_index.process(epub, check=True)
        with patch.object(word_index, "probe", return_value=(120000, [0, 100000])):
            word_index.process(epub, force=True)
            assert struct.unpack_from("<I", epub.with_suffix(".words.idx").read_bytes(), 32)[0] == 100000 * 16

        other = media / "extra.epub"
        with ZipFile(other, "w") as book:
            book.writestr("book.opf", "<package/>")
        expect_error("Missing EPUB container", lambda: list(word_index.bodies(other)))
        with ZipFile(other, "w") as book:
            book.writestr("META-INF/container.xml",
                          '<container><rootfiles><rootfile full-path="book.opf"/></rootfiles></container>')
        expect_error("package declaration", lambda: list(word_index.bodies(other)))
        write_book(other, ["<p>One</p>", "<div hidden='hidden'>Two</div>"])
        expect_error("Unsupported markup", lambda: list(word_index.bodies(other)))
        write_book(other, ["<p>Café <em>tea</em> 3.14</p>"])
        text, = word_index.bodies(other)
        assert [w.start() for w in word_index.TOKEN.finditer(text)] == [0, 5, 9]
    print("Word index generation, validation and stale media checks passed.", flush=True)


def run(source, work):
    image_checks()
    fixtures(work)
    reader = source / "src/activities/reader"
    board = source / "freeink-sdk/libs/hardware/BoardConfig/include"
    hal = source / "lib/hal"
    subprocess.run([sys.executable, TESTS / "layout.py", source], check=True, cwd=work)
    common = ["g++", "-std=c++20", "-DFREEINK_DEVICE_METALIO_EINK4_PLUS=1",
              f"-I{TESTS / 'stubs'}", f"-I{work}", f"-I{reader}", f"-I{hal}", f"-I{board}"]
    for unit in (reader / "Narration.cpp", hal / "HalBookAudio.cpp"):
        subprocess.run([*common, "-c", unit], check=True, cwd=work)
    for name in ("playback", "refresh", "words"):
        command = [*common, TESTS / f"{name}.cpp", "Narration.o", "HalBookAudio.o", "-o", work / name]
        if name == "words":
            command.append("-fno-access-control")
        subprocess.run(command, check=True, cwd=work)
        subprocess.run([work / name], check=True, cwd=work, timeout=90)


if __name__ == "__main__":
    if not __debug__:
        sys.exit("Run without Python optimisation so assertions stay active")
    with tempfile.TemporaryDirectory() as tmp:
        run(ROOT, Path(tmp))
