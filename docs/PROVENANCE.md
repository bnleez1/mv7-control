# Provenance and compatibility

MV7 Control is an independent Qt/C++ implementation for controlling an original Shure MV7 from Linux. OpenAI Codex assisted with the initial implementation, test suite, and documentation.

## What informed the implementation

- The Windows and macOS MOTIV Mix 1.10.1.31 installers were inspected offline. Static inspection of their InstallBuilder payloads corroborated the original MV7 HID translator and the command formats for gain, mute, headphone volume, monitor mix, EQ, limiter, compressor, and LED behavior.
- Chaz Schlarp’s [MV7 protocol notes](https://github.com/schlarpc/shure-mv7-firmware-re/blob/main/hid-protocol.md) document the HID transport. The [DSP payload tables](https://github.com/schlarpc/shure-mv7-firmware-re/blob/main/web/index.html) are the source for the fixed monitor mix, auto gain, and voicing parameters. The project uses ordinary, fixed-format audio and panel commands.
- The app starts from the Omarchy desktop app scaffold, including its theme and translation code. The project and the relevant scaffold and protocol contributions carry the MIT notices collected in [LICENSE](../LICENSE).

This repository distributes MV7 Control source code, tests, documentation, and its own artwork. Shure installers, firmware, extracted resources, and proprietary application code are outside the distribution. The README image uses simulated settings.

## Trademarks and dependencies

Shure and MOTIV are marks of Shure Incorporated. Product names, including MV7, identify compatible hardware or the software studied for interoperability. The project is independent and has no affiliation with Shure. [Shure trademark notice](https://www.shure.com/en-ASIA/legal/trademarks)

The MIT license applies to the code and included material covered by the repository’s copyright notices. Qt and libudev are installed separately and retain their upstream terms. Review those terms when redistributing binaries. [Qt open-source licensing](https://www.qt.io/development/open-source-lgpl-obligations) · [systemd licensing](https://github.com/systemd/systemd/blob/main/LICENSES/README.md)

Interoperability rules and software terms vary by jurisdiction. Check the terms and laws that apply before inspecting or redistributing third-party material. Contributions should describe independently implemented behavior and include only material the contributor is entitled to share under its stated terms.

## Verification reported so far

| Evidence | Status |
| --- | --- |
| USB identity and HID descriptor | Original MV7, VID:PID `14ed:1012`, USB interface 3 |
| Live device | On Omarchy, firmware package 1.2.19 connected and returned settings |
| Automated tests | Cover command framing, UI behavior, confirmed and rejected writes, and disconnects using a simulated MV7 |
| Broader firmware and hardware compatibility | Coverage is limited to the observations above |
