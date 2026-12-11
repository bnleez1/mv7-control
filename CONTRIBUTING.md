# Contributing

For a bug report, include your Linux distribution, app version or commit, microphone model, firmware package, and the smallest steps that reproduce the issue. Remove device serial numbers, account details, and private paths from logs and screenshots. The [security policy](SECURITY.md) explains how to report a vulnerability privately.

Run `bin/test` before submitting a change. For a USB protocol change, identify the source of the mapping, describe any live hardware checks, and add a simulated-device regression test that exercises the affected behavior. Keep support bounded to identified hardware and ordinary microphone controls.

Submit code and other material you have permission to share under the repository’s [MIT License](LICENSE) or under clearly documented compatible terms. Preserve relevant attribution. Describe vendor behavior in your own words and use the [provenance notes](docs/PROVENANCE.md) to credit references. Keep vendor installers, firmware, extracted code, private logs, and USB captures containing identifiers out of issues and pull requests.
