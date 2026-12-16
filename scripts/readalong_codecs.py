"""Prepare the verified audio libraries for the Metalio Plus PlatformIO target."""

import hashlib
from pathlib import Path
from urllib.request import urlopen

Import("env")

ROOT = Path(env.subst("$PROJECT_DIR"))
ADF = "d98cd582f0b7dc2b8fb187f898ad98c8dcb5f958"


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


if not env.IsIntegrationDump() and not env.IsCleanTarget():
    codecs(ROOT / ".build/codecs")
