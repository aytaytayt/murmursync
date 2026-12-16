# Source and dependency notices

MurmurSync is an unofficial fork. The project claims no endorsement from CrossPoint, FreeInk, Metalio, Espressif or headphone manufacturers.

The [MIT license](LICENSE) covers the original MurmurSync contributions. Each upstream project keeps its own license.

- [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader/tree/1ba9ca2f70f12b910b11225a816d59416701f23f) supplies the reader software. MurmurSync adds audiobook controls, word timing and audio playback to the Plus build. The repository retains the [CrossPoint MIT notice](licenses/CrossPoint-MIT.txt) and [third-party notices](licenses/README.md).
- The build retrieves [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk/tree/54e6408b33e7374422c4a484d1d6b04ab279e851) with the submodules that the SDK records.
- The Plus build uses unmodified headers and ESP32-S31 libraries from [Espressif esp-adf-libs](https://github.com/espressif/esp-adf-libs/tree/d98cd582f0b7dc2b8fb187f898ad98c8dcb5f958). The [audio codec license](https://github.com/espressif/esp-adf-libs/blob/d98cd582f0b7dc2b8fb187f898ad98c8dcb5f958/esp_audio_codec/LICENSE) and [extractor license](https://github.com/espressif/esp-adf-libs/blob/d98cd582f0b7dc2b8fb187f898ad98c8dcb5f958/esp_extractor/LICENSE) restrict use to Espressif products. PlatformIO saves both licenses in `.build/codecs/`. Running `python build.py` also copies them to `dist/`.

## Firmware releases

The [MurmurSync releases](https://github.com/aytaytayt/murmursync/releases) provide the Plus firmware, its SHA-256 checksum and a separate `LICENSE` file. Use the source for the release tag that matches your download. The release license lists the exact source revision, SDK revision and dependencies. The [build guide](docs/contributing/getting-started.md#murmursync) explains how to fetch the SDK and libraries that GitHub omits from its source ZIP.

[CrossPoint’s firmware notices](https://github.com/crosspoint-reader/crosspoint-reader/blob/1ba9ca2f70f12b910b11225a816d59416701f23f/licenses/README.md) describe the combined executable as GPLv3 because it includes wolfSSL. They also identify open questions about some dependencies. The Espressif audio components carry the separate terms above. The MIT license for original contributions does not change those terms.

Before redistributing a build, review the [GPLv3 conditions](licenses/GPL-3.0.txt), the component licenses and any permissions that apply to your distribution. Include the required notices and provide the corresponding source for the exact build.
