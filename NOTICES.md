# Source and dependency notices

This is an unofficial modification. No endorsement by CrossPoint, FreeInk, Metalio, Espressif or headphone manufacturers is implied.

The original contributions to Metalio Readalong are available under the [MIT licence](LICENSE). The upstream code and dependencies retain their own licences.

- [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader/tree/1ba9ca2f70f12b910b11225a816d59416701f23f) is the upstream source for this fork. Its [MIT copyright and permission notice](licenses/CrossPoint-MIT.txt) is preserved. Readalong adds narration, timing and audio controls and changes the Plus build settings. Upstream dependencies retain their own terms.
- The build retrieves [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk/tree/54e6408b33e7374422c4a484d1d6b04ab279e851) with the submodules recorded by CrossPoint.
- The build retrieves unmodified headers and ESP32-S31 archives from [Espressif esp-adf-libs](https://github.com/espressif/esp-adf-libs/tree/d98cd582f0b7dc2b8fb187f898ad98c8dcb5f958). The [audio codec licence](https://github.com/espressif/esp-adf-libs/blob/d98cd582f0b7dc2b8fb187f898ad98c8dcb5f958/esp_audio_codec/LICENSE) and [extractor licence](https://github.com/espressif/esp-adf-libs/blob/d98cd582f0b7dc2b8fb187f898ad98c8dcb5f958/esp_extractor/LICENSE) restrict use to Espressif products. PlatformIO saves both licences in `.build/codecs/`. Running `python build.py` also copies them to `dist/`.

## Personal builds

This fork contains the CrossPoint source, its [third-party notices](licenses/README.md), upstream font assets and test books, plus the Readalong changes and host tools. The project does not distribute compiled Readalong firmware, Espressif codec archives, personal books or reader backups.

[CrossPoint's firmware notices](https://github.com/crosspoint-reader/crosspoint-reader/blob/1ba9ca2f70f12b910b11225a816d59416701f23f/licenses/README.md) describe the combined firmware as GPLv3 and identify outstanding questions for some dependencies. The added audio libraries have separate product restrictions. Compatibility for distributing the combined binary has not been established. Build for your own compatible device on your computer or in your own Codespace. The same restrictions apply in either environment.

Before distributing any compiled image, resolve those terms, review the [GPLv3 conditions](https://www.gnu.org/licenses/gpl-3.0.html), and arrange all required notices and corresponding source for the exact build. The two downloaded licence files alone do not cover the complete firmware.
