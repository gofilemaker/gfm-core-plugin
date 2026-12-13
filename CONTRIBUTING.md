# Contributing to gFM Core

Thank you for helping! Bug reports, ideas and pull requests are welcome.

## Issues

- **Bugs:** please add the output of `GFM ( "Core.Info" )`, your FileMaker product and version, the operating system, the call you made, the expected and the actual result (including the error JSON) and the steps to reproduce.
- **Never** post customer data, credentials or license keys.
- **Security problems:** do not open an issue – see [SECURITY.md](SECURITY.md).

## Pull requests

- **Developer Certificate of Origin:** every commit needs a sign-off line (`git commit -s`), which confirms the [DCO 1.1](https://developercertificate.org/): you wrote the change or have the right to contribute it under the project's license.
- **Tests:** the unit tests must pass (`tools/build-mac.sh tests` on macOS, see the README for CMake), and `cargo test` for changes to an engine. Add tests for new behaviour. Name the platforms and FileMaker versions you tested on.
- **New functions:** describe the call, parameters, result and errors in the pull request; the documentation sources will move into this repository.
- **No third-party code:** do not copy code, texts or examples from other (commercial) plug-ins.
- **No secrets, no third-party data** in code, tests or examples – use synthetic test data.
- **Language:** existing code comments are German; new contributions may use English.

## Forks

Forks are welcome under the license. A fork that is distributed needs its own name, plug-in ID, bundle ID and settings folder – see [TRADEMARKS.md](TRADEMARKS.md).
