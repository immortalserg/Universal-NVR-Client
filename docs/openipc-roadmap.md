# OpenIPC provider roadmap

Keep the existing Qt/QML and FFmpeg application and MIT license. Implement OpenIPC as a separate provider, without changing Reolink transport.

## Phase 1: Majestic
- Discover HTTP capabilities and RTSP endpoints; distinguish Majestic from Divinus.
- Read GET /api/v1/config.json and GET /api/v1/config.schema.json.
- Generate settings from the device schema; missing schema means read-only mode.
- Preserve unknown fields; validate types and limits; preview redacted minimal nested patches before POST /api/v1/config.
- Separate saving from pipeline reload; back up configuration and offer rollback after failed health checks.
- Reuse existing RTSP player and credential store. Never log passwords.

## Phase 2: Device administration
- Metrics, snapshots, day/night controls, logs, network and time settings.
- SSH and file access with explicit credentials and host-key verification.
- Firmware operations only after compatibility checks, backup and explicit confirmation.

## Phase 3: Divinus and remote access
- Verify Divinus endpoints independently on actual hardware.
- Investigate OpenIPC Cloud and supported authentication before implementation.

## References and licensing
- https://github.com/OpenIPC/dashboard/blob/main/docs/MAJESTIC.md
- https://github.com/OpenIPC/majestic-webui (MIT)
- https://github.com/OpenIPC/viewer
- https://github.com/OpenIPC/majestic/blob/master/LICENSE.md (separate restricted license)

Use documented API contracts; verify source licenses before copying code. Do not bundle Majestic firmware or binaries. Test against mock HTTP endpoints and physical cameras before enabling writes.
