# Contributing to DaliMaster Firmware

Thanks for your interest in improving DaliMaster! Contributions of all kinds are
welcome: bug reports, documentation, hardware notes, and code.

## Code of Conduct

This project follows the [Contributor Covenant](CODE_OF_CONDUCT.md). By
participating you are expected to uphold it.

## Ways to Contribute

- **Report bugs** using the issue templates (include board, ESP-IDF version, and
  logs).
- **Improve documentation** (wiring, board notes, troubleshooting).
- **Submit code** via pull requests.

## Development Setup

1. Install [PlatformIO](https://platformio.org/) (VS Code extension or CLI).
2. Clone the repository and open the folder.
3. Build: `pio run -e esp32-s3`
4. Flash: `pio run -e esp32-s3 -t upload`
5. Serial monitor (logs on UART0): `pio device monitor -b 115200`

See the [README](README.md) for hardware requirements and wiring.

## Branching & Commits

- Create a feature branch from `main`: `git checkout -b feat/short-description`.
- Use clear, imperative commit messages. [Conventional Commits](https://www.conventionalcommits.org/)
  are encouraged (e.g. `fix: correct DALI half-bit timing`).
- Keep pull requests focused; one logical change per PR.

## Pull Request Checklist

- [ ] The firmware builds cleanly (`pio run -e esp32-s3`).
- [ ] New configuration options are documented in `main/config.h` and the README.
- [ ] No secrets, personal Wi-Fi credentials, or private data are committed.
- [ ] You updated `CHANGELOG.md` under the *Unreleased* section.

## Coding Style

- C11, ESP-IDF conventions. Keep modules self-contained (one concern per file).
- Prefer `esp_err_t` return values and `ESP_LOG*` for diagnostics.
- DALI/IEC 62386 opcodes belong in `main/dali.h`.

## Hardware Changes

If your change targets a different board or DALI interface, document the GPIO
mapping and any timing differences. The reference target is documented in the
README; other targets are community-supported.

## License

By contributing, you agree that your contributions will be licensed under the
[Apache License 2.0](LICENSE).
