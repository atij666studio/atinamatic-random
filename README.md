# AtiNAMatiC-Random

**One click, a whole new rig. Free and open source, by ATIJ STUDIO.**

![AtiNAMatiC-Random](docs/images/main.png)

AtiNAMatiC-Random picks an amp capture, a cab IR, a coherent tone and a pedalboard of effects for you,
chosen to suit your genre: from your own library (NAM incl. A2, GuitarML, AIDA-X captures, WAV cab and
space IRs) or straight from TONE3000. Standalone app, VST3, CLAP and AU.

- **Download:** [Releases](../../releases/latest) or the [website](https://atij666studio.github.io/atijstudio/plugins/atinamatic-random/)
- **Manual:** [docs/AtiNAMatiC-Random-Manual.md](docs/AtiNAMatiC-Random-Manual.md) (PDF on every release)
- **Changes:** [CHANGELOG.md](CHANGELOG.md)

| System | Formats |
|---|---|
| Windows 10/11 (64-bit) | VST3, CLAP, Standalone (ASIO) |
| macOS 10.15+ (Apple Silicon + Intel) | VST3, AU, CLAP, Standalone |
| Linux x86_64 (tar.gz + `install.sh`) | VST3, CLAP, Standalone |

The installers aren't code-signed: on Windows choose *More info > Run anyway*; on macOS open the
.pkg via *System Settings > Privacy & Security > Open Anyway*.

## Building

Needs CMake 3.24+ and a C++20 compiler (Visual Studio 2022, Xcode, or GCC/Clang). JUCE 8.0.4 and
clap-juce-extensions are downloaded by CMake if there's no `JUCE/` folder next to `CMakeLists.txt`.

```
# Windows (fills Installer/Bundle; -Installer also makes the Setup.exe with Inno Setup 6)
.\build.ps1 -NoInstall [-Installer]

# macOS / Linux
./build.sh
./package-mac.sh      # or ./package-linux.sh
```

Linux packages: `libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev libx11-dev
libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libxcomposite-dev libgl1-mesa-dev libcurl4-openssl-dev`.

**ASIO (optional, Windows standalone):** Steinberg's ASIO SDK can't be redistributed, so it isn't in
this repository. Download it from https://www.steinberg.net/asiosdk and pass
`-DASIO_SDK_PATH=<folder>` (or unpack it to `ThirdParty/ASIOSDK`).

**Smoke test:** configure with `-DRANDOM_BUILD_TESTS=ON` and run `RandomSmokeTest <library>`;
the library it expects is described at the top of `tests/RandomSmokeTest.cpp`.

Releases are built by GitHub Actions (`.github/workflows/build.yml`) when a `v*` tag is pushed.

## Licence

Copyright (c) 2026 ATIJ STUDIO. AtiNAMatiC-Random is free software under the
[GNU General Public License v3](LICENSE) or later. Third-party components keep their own
licences: see [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) (NeuralAmpModelerCore, RTNeural,
Eigen, nlohmann/json, JUCE, clap-juce-extensions).
