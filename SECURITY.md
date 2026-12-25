# Security Policy

## Supported Versions

| Version | Supported | Notes |
| --- | --- | --- |
| `1.1.x` (and `main`) | Yes | Active bug-fix and security support (`v1.1.0`+) |
| `1.0.x` | No | Upgrade to the latest `1.1.x` release |
| `< 1.0.0` (including pre-1.0 `2.x`/`3.0.x` builds) | No | Upgrade to the latest `1.1.x` release |

## Reporting a Vulnerability

If you discover a security vulnerability in ToriGraph, **please do not open a public GitHub Issue**. Report it privately via GitHub Security Advisories:

- https://github.com/kzykshmz/ToriGraph/security/advisories/new

Please include:

- A clear description of the vulnerability and potential impact
- ToriGraph version, OS, and install method
- Minimal reproduction steps, proof-of-concept file, or script

For non-sensitive bugs or general issues, please open a GitHub Issue at:

- https://github.com/kzykshmz/ToriGraph/issues

## Security Model Summary

- **JSON-RPC 2.0 Automation Server (`PythonAutomationServer`)**:
  - **Interactive GUI safety**: Launching `ToriGraph.exe` normally does **not** expose an unsolicited network or RPC listener (`rpcServer->stop()` is enforced unless automation flags are explicitly requested).
  - **Explicit automation sessions** (`--headless`, `--run-python`, `--rpc-port`, `--rpc-pipe`, `--rpc-port-file`, or opening the in-app Python Automation Console):
    - Prefer a per-user local Named Pipe / Unix domain socket (`QLocalServer::UserAccessOption`).
    - When TCP is used, the server binds to loopback (`127.0.0.1` / `QHostAddress::LocalHost`) and requires a randomly generated 256-bit hex authentication token.
- **Auto-Updater (`AutoUpdater`)**:
  - **URL allow-list**: Enforces `AutoUpdater::isAllowedUpdateUrl`, allowing HTTPS only from GitHub release hosts (`api.github.com`, `github.com`, `objects.githubusercontent.com`, `release-assets.githubusercontent.com`, `codeload.github.com`). `file://` URLs and userinfo credentials in URLs are rejected; plaintext `http://` is restricted to loopback (`127.0.0.1`, `::1`, `localhost`) for automated tests and blocked in interactive GUI sessions.
  - **Integrity & signature verification**: Release downloads parse companion `SHA256SUMS.txt` / `<asset>.sha256` manifests (or release-body checksums), verify exact SHA-256 digests, and on Windows check Authenticode digital signatures (`WinVerifyTrust`) before running installers or extracted executables. Startup update checks are throttled to at most once every 24 hours.
- **Zero Telemetry**:
  - ToriGraph collects **no** telemetry, usage analytics, or automatic crash uploads. Outbound network traffic happens only when checking/downloading updates via GitHub Releases or opening external links.
- **Untrusted Input Files**:
  - Project and data files (`.sciprj`, `.sciprj.gz`, `.qti`, `.opju`, `.opj`, `.xlsx`, `.xlsm`, `.pptx`, CSV/ASCII) are parsed locally in-process. Exercise caution when opening untrusted files from external sources, particularly projects or tables containing scripts, formulas, or embedded objects.
