# Getting Started

## MurmurSync

Use x86-64 Ubuntu 24.04 or Ubuntu under WSL 2. Work in your Linux home directory. PlatformIO’s tools and caches used about 11 GB on our test computer. Allow extra space for downloads, source and build files. [GitHub Codespaces](../../README.md#build-the-update) runs the same build in your browser.

```bash
sudo apt update
sudo apt install -y git build-essential python3-venv curl ca-certificates xz-utils
git clone --depth 1 https://github.com/aytaytayt/murmursync.git
cd murmursync
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r requirements.txt
python build.py
```

You can also extract the [source ZIP](https://github.com/aytaytayt/murmursync/archive/refs/heads/main.zip) into an empty folder. Skip the clone and open a terminal beside `build.py` before creating the Python environment. The build still uses Git to fetch the SDK.

The script runs the tests and builds the Plus app. It checks the chip, board tag, size, segments, checksum, embedded hash and narration features. It prints the exact file and SHA-256. Older files can remain in `dist`. In WSL, run `explorer.exe dist` to open the folder in Windows. The script never connects to a reader. If memory runs low, use `python build.py -j 2`.

For a direct PlatformIO build, activate the same Python environment in a Git clone and run these commands.

```bash
git submodule update --init --recursive --depth 1
pio run -e metalio_eink4_plus
```

The Plus target prepares the [verified audio libraries](../../scripts/readalong-codecs.sha256) and writes `.pio/build/metalio_eink4_plus/firmware.bin`. Plain `pio run` selects a different board. Use `python build.py` for the checked file in `dist`. Use `python build.py --test-only` to run the host tests without PlatformIO or the audio downloads.

### Merge CrossPoint changes

Use `git pull --ff-only origin main` to update a clean MurmurSync checkout. For an upstream merge, use a full clone. Run `git fetch --unshallow origin` first if you cloned with `--depth 1`. Create a branch from `main` and add the upstream remote once.

```bash
git remote add upstream https://github.com/crosspoint-reader/crosspoint-reader.git
git fetch upstream
git merge upstream/feat-metalio-eink4plus
```

Resolve conflicts and review the changes. If CrossPoint updated the SDK, set `ZIP_SDK` in [build.py](../../build.py) to the revision from `git rev-parse :freeink-sdk`. Check the [dependency notices](../../NOTICES.md) and run the full build. For a release, [collect the notices](../../licenses/README.md#release-files) in the same checkout.

## Upstream CrossPoint

The rest of this page describes upstream CrossPoint development. MurmurSync uses Python 3.12 and PlatformIO 6.2.0 as described above.

## Prerequisites

- [pioarduino Core](https://github.com/pioarduino/platformio-core) (`pio`) or VS Code + [pioarduino IDE](https://github.com/pioarduino/pioarduino-vscode-ide), using the pinned core below
- Python 3.13 (matches CI)
- `clang-format` 21+ in your `PATH` (CI uses clang-format 21)
- USB-C cable
- A device matching the build profile for hardware testing

If `./bin/clang-format-fix` fails with either of these errors, install clang-format 21:

- `clang-format: No such file or directory`
- `.clang-format: error: unknown key 'AlignFunctionDeclarations'`

Examples:

```sh
# Debian/Ubuntu (try this first)
sudo apt-get update && sudo apt-get install -y clang-format-21

# If the package is unavailable, add LLVM apt repo and retry
wget https://apt.llvm.org/llvm.sh
chmod +x llvm.sh
sudo ./llvm.sh 21
sudo apt-get update
sudo apt-get install -y clang-format-21

# macOS (Homebrew)
brew install clang-format
```

Then verify:

```sh
clang-format-21 --version
```

The reported major version must be 21 or newer.

## Clone and initialize

```sh
git clone --recursive https://github.com/crosspoint-reader/crosspoint-reader
cd crosspoint-reader
```

If you already cloned without submodules:

```sh
git submodule update --init --recursive
```

Enable the repository-managed Git hooks (required once per clone):

```sh
git config core.hooksPath .githooks
chmod +x .githooks/pre-commit
```

## Build

With an existing compilation setup, run the selected profile directly:

```sh
pio run -e default
```

`pio run` also selects the C3 X3/X4 profile. Select an existing board environment
in `platformio.ini` for other devices; see [device profiles](./touch-and-ui.md#building-and-testing-on-other-devices).
Keep the installed tools, packages, and build caches. The setup commands below
apply only to a new environment or an identified missing or incompatible
dependency; they are not steps to repeat before each build.

## First-time toolchain setup

Use the pioarduino Core revision installed by
[CrossPoint CI](https://github.com/crosspoint-reader/crosspoint-reader/blob/1ba9ca2f70f12b910b11225a816d59416701f23f/.github/workflows/ci.yml), together with the platform pinned in
`platformio.ini`. On Linux or macOS, install the core in the ignored local
virtual environment:

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install --upgrade 'https://github.com/pioarduino/platformio-core/archive/refs/tags/v6.1.19.zip'
pio --version
```

On Windows, create the environment with `py -3.13 -m venv .venv` and activate
`.venv/Scripts/activate` in Git Bash, or `.venv\Scripts\Activate.ps1` in PowerShell.
Use this core in the IDE too; installing the IDE alone does not verify its core
version. CI also lists the Python dependencies needed for a fresh platform setup.

Profiles with `custom_sdkconfig`, including `default` and `sticky`, build a
nested core environment. Pin that core too before the first build, as CI does:

```sh
python -m pip install uv
pio pkg install -e default
uv pip install --python ~/.platformio/penv/bin/python 'pioarduino==6.1.19'
```

For the Metalio E-Ink4-Plus, use 6.2.0 in both commands.

Replace `default` with the selected profile. The nested Python path above uses
the default Linux/macOS PlatformIO directory; on Windows use
`~/.platformio/penv/Scripts/python.exe`, or the configured core directory.
Keep both core pins aligned with CI when updating the toolchain. After setup,
use the [normal build command](#build).

## Flash

```sh
pio run --target upload
```

## First checks before opening a PR

```sh
./bin/clang-format-fix
pio check --fail-on-defect low --fail-on-defect medium --fail-on-defect high
pio run
```

Development builds apply the Git version only to sources that use
`CROSSPOINT_VERSION`, so a branch/SHA change does not invalidate unrelated objects.

## What to read next

- [Architecture Overview](./architecture.md)
- [Development Workflow](./development-workflow.md)
- [Testing and Debugging](./testing-debugging.md)
