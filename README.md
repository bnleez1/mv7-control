# MV7 Control

MV7 Control is an independent Linux app for the **original Shure MV7** over USB (`14ed:1012`). It adjusts the microphone’s onboard settings and can be closed once they are set. Select **Shure MV7** as the input in your recording, streaming, or calling app.

![MV7 Control showing simulated microphone settings](docs/mv7-control.png)

MV7+, MV7i, and other microphone models are outside the supported device list. Use the MV7’s USB connection for onboard processing. XLR carries the microphone’s analog output. [Shure MV7 user guide](https://www.shure.com/en-US/docs/guide/MV7)

## Start the app

Build from source with CMake 3.21 or later, a C++17 compiler, Qt 6 (Base, Declarative, and SVG), and `pkg-config` with `libudev`. On Arch Linux and Omarchy, the relevant packages include `base-devel`, `cmake`, `pkgconf`, `qt6-base`, `qt6-declarative`, `qt6-svg`, and `systemd-libs`.

```bash
git clone https://github.com/bnleez1/mv7-control.git
cd mv7-control
bin/build
./build/mv7-control
```

### Allow USB control once

If the app reports that USB control needs permission, install the bundled rule from the project directory. It grants read and write access to the MV7 vendor HID interface to the active local session.

```bash
sudo install -Dm644 share/71-mv7-control.rules /etc/udev/rules.d/71-mv7-control.rules
sudo udevadm control --reload-rules
```

Unplug and reconnect the MV7. The app reads the microphone automatically or when you select **Refresh**. Run the app as your regular user. To revoke access, remove the installed `/etc/udev/rules.d/71-mv7-control.rules` file, reload the rules again, and reconnect the microphone.

To add MV7 Control to the desktop launcher, run `cmake --install build --prefix ~/.local` from the project directory.

## Controls

- **Microphone** has hardware mute and 0–36 dB input gain.
- **Headphone monitoring** has headphone volume, computer playback mute, and a 27-position blend between direct microphone monitoring and USB playback.
- **Voice processing** has EQ, a compressor, a limiter, an automatic gain ceiling, and near or far voicing with natural, dark, and bright tones.
- **Touch panel** has a live LED meter, night mode, and panel lock. **Identify** flashes the microphone’s LEDs.

The app shows the values returned by the microphone, verifies setting changes by reading them back, and listens for touch-panel notifications that the firmware sends. If a setting has no response, **Refresh** reads it again. If the firmware rejects a setting, the app reports that the change could not be confirmed.

| Key | Action |
| --- | --- |
| M | Toggle microphone mute |
| Space | Toggle mute when no individual control is focused |
| R | Refresh settings from the microphone |
| I | Identify the microphone |
| ? | Show or hide shortcuts |
| Q | Quit |

## How it works

The app talks directly to USB HID interface 3 on the original MV7. The app itself runs offline and has no telemetry, account sign-in, audio recording, or firmware updater. The [provenance notes](docs/PROVENANCE.md) explain which behavior was observed in MOTIV Mix, where the DSP values came from, and what has been verified on hardware.

## Verification

The original MV7 running package **1.2.19** has been observed connecting and returning its settings on Omarchy. The automated tests use a simulated microphone to exercise the UI and write readback. For a live check, confirm the firmware package in the footer, select **Identify** to flash the LEDs, and try a reversible setting. Refresh to confirm the setting and restore its original value.

```bash
bin/test
```

For an environment that blocks Unix socket creation, use `bin/test -R '^mv7-control_tests$'` to run the protocol, interface, theme-file, and translation tests. The full suite also checks Hyprland event handling over a local Unix socket.

## License and reporting

MV7 Control is released under the [MIT License](LICENSE). Third-party notices and trademark information are in the [provenance notes](docs/PROVENANCE.md). Shure does not sponsor or endorse this project.

Use [GitHub Issues](https://github.com/bnleez1/mv7-control/issues) for ordinary bugs and feature requests. Follow the [security policy](SECURITY.md) for vulnerabilities and the [contribution guide](CONTRIBUTING.md) when submitting a pull request.
