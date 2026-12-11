# Security policy

Security reports are welcome for the current `main` branch. If you use an older commit, include its SHA and indicate whether the issue still appears on `main`.

Use [GitHub private vulnerability reporting](https://github.com/bnleez1/mv7-control/security/advisories/new) for flaws in MV7 Control. Include the affected app version or commit, Linux distribution, microphone model and firmware package, impact, and enough detail for the maintainer to investigate. Remove identifiers and credentials from diagnostic files. If the private form is unavailable, open a public issue asking for a private contact without including the vulnerability details.

Send issues in Shure firmware, hardware, or official software to [Shure Product Security](https://www.shure.com/en-US/about-us/security).

MV7 Control runs as a regular desktop user. Its optional udev rule grants the active local session access to the original MV7’s vendor interface. Firmware updates and raw HID command entry are outside this project’s scope.
