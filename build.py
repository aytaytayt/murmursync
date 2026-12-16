"""Build a local Metalio E-Ink 4 Plus SD update. Never connects to a device."""

import argparse
from functools import reduce
import hashlib
from operator import xor
import os
from pathlib import Path
import shutil
import subprocess
import sys
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parent
# GitHub ZIPs omit submodules. Verify this fallback against the gitlink in every clone.
ZIP_SDK = "54e6408b33e7374422c4a484d1d6b04ab279e851"
ADF = "d98cd582f0b7dc2b8fb187f898ad98c8dcb5f958"
BOARD = "metalio_eink4_plus"
SLOT_BYTES = 0x640000
MIN_APP_BYTES = 64 * 1024


def prepare_sdk():
    sdk = ROOT / "freeink-sdk"

    def git(*args, cwd=ROOT):
        return subprocess.check_output(["git", *args], cwd=cwd, text=True).strip()

    if (ROOT / ".git").exists():
        pin = git("rev-parse", ":freeink-sdk")
        if pin != ZIP_SDK:
            raise ValueError(f"Set ZIP_SDK in build.py to the merged FreeInk revision {pin}")
        git("submodule", "update", "--init", "--depth=1", "--", "freeink-sdk")
    else:
        sdk.mkdir(exist_ok=True)
        if not (sdk / ".git").exists():
            if any(sdk.iterdir()):
                raise ValueError("Use a fresh source ZIP or a Git clone with submodules")
            git("init", "-q", cwd=sdk)
        if subprocess.run(["git", "rev-parse", "--verify", "--quiet", "HEAD"],
                          cwd=sdk, stdout=subprocess.DEVNULL).returncode:
            url = git("config", "-f", ".gitmodules", "--get", "submodule.freeink-sdk.url")
            git("fetch", "--depth=1", url, ZIP_SDK, cwd=sdk)
            git("checkout", "--detach", ZIP_SDK, cwd=sdk)
    if git("rev-parse", "HEAD", cwd=sdk) != ZIP_SDK:
        raise ValueError("FreeInk revision mismatch. Extract the source ZIP into a fresh directory.")
    git("submodule", "update", "--init", "--recursive", "--depth=1", cwd=sdk)


def codecs(dest):
    (dest / "include").mkdir(parents=True, exist_ok=True)
    for line in (ROOT / "scripts/readalong-codecs.sha256").read_text(encoding="ascii").splitlines():
        digest, path = line.split()
        name = Path(path).name
        if name == "LICENSE":
            target = dest / (path.split("/")[0] + ".LICENSE")
        elif name.endswith(".h"):
            target = dest / "include" / name
        else:
            target = dest / name
        if target.is_file() and hashlib.sha256(target.read_bytes()).hexdigest() == digest:
            continue
        url = f"https://raw.githubusercontent.com/espressif/esp-adf-libs/{ADF}/{path}"
        print(f"Verifying {path}", flush=True)
        with urlopen(url, timeout=90) as response:
            data = response.read()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f"Unexpected SHA-256 for {path}")
        target.write_bytes(data)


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


def build(jobs):
    prepare_sdk()
    for test in ("test/readalong/run.py", "test/test_remote_button_input.py"):
        subprocess.run([sys.executable, test], cwd=ROOT, check=True)
    if jobs is None:
        return

    libraries = ROOT / ".build/codecs"
    codecs(libraries)
    # Local defaults can request an upload or redirect the image to another directory.
    build_dir = ROOT / ".pio/build"
    subprocess.run([sys.executable, "-m", "platformio", "run", "-e", BOARD,
                    "-t", "buildprog", "-t", "size", "-j", str(jobs)],
                   cwd=ROOT, env={**os.environ, "PLATFORMIO_BUILD_DIR": str(build_dir)}, check=True)
    image = (build_dir / BOARD / "firmware.bin").read_bytes()
    validate(image)
    digest = hashlib.sha256(image).hexdigest()
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    name = f"metalio-eink4-plus-readalong-{digest[:12]}.bin"
    for notice in (libraries / "esp_audio_codec.LICENSE", libraries / "esp_extractor.LICENSE"):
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
    parser.add_argument("--test-only", action="store_true", help="Run host tests without PlatformIO or audio libraries")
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
    try:
        build(None if args.test_only else args.jobs)
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"Build stopped: {exc}\n")


if __name__ == "__main__":
    main()
