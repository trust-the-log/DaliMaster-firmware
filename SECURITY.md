# Security Policy

## Supported Versions

| Version | Supported |
| ------- | --------- |
| 1.0.x   | Yes       |
| < 1.0   | No        |

## Reporting a Vulnerability

Please **do not** open public issues for security vulnerabilities.

Report vulnerabilities privately through GitHub's
**[Private vulnerability reporting](https://docs.github.com/en/code-security/security-advisories/guidance-on-reporting-and-writing-information-about-vulnerabilities/privately-reporting-a-security-vulnerability)**
feature: open the **Security** tab of this repository and click
**"Report a vulnerability"**.

You will receive an acknowledgement as soon as the report is reviewed. Please
allow reasonable time for a fix before any public disclosure.

## Security Considerations for This Firmware

This firmware is designed for use on a **trusted local network / DALI segment**.
Be aware of the following:

- **Configuration access point.** On first boot the device exposes a Wi-Fi
  access point (`DALI-Setup`) protected by a **default password** (`dali1234`).
  This is intended only for initial setup. **Change the access-point credentials
  before deploying on any shared or production network.**
- **Unauthenticated control link.** The binary protocol over USB-CDC and
  TCP (port `7000`) has **no authentication or encryption**. Anyone with network
  access to the device can issue DALI commands. Run the device on an isolated /
  trusted network segment and do not expose port 7000 to the internet.
- **OTA updates.** Firmware updates (protocol and HTTP) are **not signed**.
  Perform updates only from a trusted host on a trusted network.
- **Physical access.** Stored Wi-Fi credentials are kept in NVS in plaintext, as
  is standard for ESP-IDF; physical access to the flash should be considered
  equivalent to credential access.

Hardening suggestions (TLS for the control link, signed OTA, per-device
credentials) are tracked in the project roadmap and contributions are welcome.
