"""Build a local Metalio E-Ink 4 Plus SD update. Never connects to a device."""

import argparse
from functools import reduce
import hashlib
from operator import xor
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parent
UPSTREAM = "https://github.com/crosspoint-reader/crosspoint-reader.git"
REVISION = "ac4b53bf0c11d88a259e849bb05a0d73096ab9f7"
ADF = "d98cd582f0b7dc2b8fb187f898ad98c8dcb5f958"
BOARD = "metalio_eink4_plus"
SLOT_BYTES = 0x640000
MIN_APP_BYTES = 64 * 1024


def checkout(source):
    def git(*args):
        subprocess.run(["git", *args], cwd=source, check=True)

    source.mkdir()
    git("init", "-q")
    git("remote", "add", "origin", UPSTREAM)
    git("fetch", "--depth=1", "origin", REVISION)
    git("checkout", "-q", "--detach", REVISION)
    # The upstream tree pins the SDK and its nested submodules by commit.
    git("submodule", "update", "--init", "--depth=1", "--recursive", "--jobs=4")
    status = subprocess.check_output(["git", "submodule", "status", "--recursive"], cwd=source, text=True)
    if not status or any(not line.startswith(" ") for line in status.splitlines()):
        raise ValueError("Incomplete or mismatched SDK checkout")
    print(status, flush=True)
    git("apply", "--index", "--whitespace=error", str(ROOT / "readalong.patch"))
    git("diff", "--cached", "--check")


def codecs(dest):
    (dest / "include").mkdir(parents=True)
    for line in (ROOT / "codecs.sha256").read_text(encoding="ascii").splitlines():
        digest, path = line.split()
        url = f"https://raw.githubusercontent.com/espressif/esp-adf-libs/{ADF}/{path}"
        print(f"Verifying {path}", flush=True)
        with urlopen(url, timeout=90) as response:
            data = response.read()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f"Unexpected SHA-256 for {path}")
        name = Path(path).name
        if name == "LICENSE":
            target = dest / (path.split("/")[0] + ".LICENSE")
        elif name.endswith(".h"):
            target = dest / "include" / name
        else:
            target = dest / name
        with target.open("xb") as output:
            output.write(data)


def validate(image):
    if not MIN_APP_BYTES <= len(image) <= SLOT_BYTES:
        raise ValueError(f"Invalid app size ({len(image)} bytes)")
    if image[0] != 0xe9 or image[12:14] != b"\x20\x00" or image[23] != 1:
        raise ValueError("Expected an ESP32-S31 app with an appended hash")
    if hashlib.sha256(image[:-32]).digest() != image[-32:]:
        raise ValueError("App integrity check failed")
    # Match the segment bounds, padding and XOR checksum used by FirmwareFlasher.cpp.
    pos, checksum = 24, 0xef
    body_end = len(image) - 32
    if not image[1]:
        raise ValueError("No app segments")
    for _ in range(image[1]):
        if pos + 8 > body_end:
            raise ValueError("Missing segment header")
        size = int.from_bytes(image[pos + 4:pos + 8], "little")
        pos += 8
        if pos + size > body_end:
            raise ValueError("Invalid segment size")
        checksum = reduce(xor, memoryview(image)[pos:pos + size], checksum)
        pos += size
    if ((pos + 16) & ~15) != body_end or image[body_end - 1] != checksum:
        raise ValueError("Invalid app padding or checksum")
    tag = f"CROSSPOINT-BOARD-V1:{BOARD};".encode()
    if image.count(b"CROSSPOINT-BOARD-V1:") != 1 or tag not in image:
        raise ValueError("Missing or conflicting Metalio E-Ink 4 Plus board tag")
    if any(marker not in image for marker in (b"MWI1", b".words.idx", b"narration.bin")):
        raise ValueError("Missing read-along features")


def build(work, jobs):
    source = work / "crosspoint"
    checkout(source)
    subprocess.run([sys.executable, ROOT / "tests/run.py", source], check=True)
    subprocess.run([sys.executable, "test/test_remote_button_input.py"], cwd=source, check=True)
    if jobs is None:
        return

    libraries = work / "codecs"
    codecs(libraries)
    subprocess.run([sys.executable, "-m", "platformio", "run", "-e", BOARD, "-j", str(jobs)],
                   cwd=source, check=True)
    image = (source / ".pio/build" / BOARD / "firmware.bin").read_bytes()
    validate(image)
    digest = hashlib.sha256(image).hexdigest()
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    name = f"metalio-eink4-plus-readalong-{digest[:12]}.bin"
    for notice in libraries.glob("*.LICENSE"):
        shutil.copyfile(notice, dist / notice.name)
    (dist / name).write_bytes(image)
    (dist / (name + ".sha256")).write_text(f"{digest}  {name}\n", encoding="ascii")
    if (dist / name).read_bytes() != image:
        raise OSError("Unable to verify saved firmware")
    print(f"\nSD update built locally: {dist / name}")
    print(f"{len(image):,} bytes, {SLOT_BYTES - len(image):,} bytes free in the app slot")
    print(f"SHA-256 {digest}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--test-only", action="store_true", help="Fetch source and run host tests without PlatformIO")
    parser.add_argument("-j", "--jobs", type=int, default=4, help="Parallel compiler jobs (default 4)")
    args = parser.parse_args()
    if not sys.platform.startswith("linux") or args.jobs < 1:
        parser.error("Use Linux or WSL with at least one compiler job")
    if not args.test_only:
        try:
            import platformio
        except ImportError:
            parser.error("Activate your virtual environment and install requirements.txt")
        if platformio.__version__ != "6.2.0":
            parser.error("Use the PlatformIO version in requirements.txt")
    cache = ROOT / ".build"
    cache.mkdir(exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(dir=cache) as tmp:
            build(Path(tmp), None if args.test_only else args.jobs)
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"Build stopped: {exc}\n")


if __name__ == "__main__":
    main()
