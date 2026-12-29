# SpykOrbe S3 1.8: experimental USB FIDO2 integration

Upstream: https://github.com/bitandpin/esp-passkey (MIT, LICENSE included;
snapshot tree 913ff2c2ed92e455f6777edd2790bdbaef031ab7). This is an
experimental port, not a certified authenticator. Never enrol real accounts
with this build. Normal board configuration is unchanged; only the additional
overlay enables this feature. Production use is deliberately rejected.

## Design and usage
- On the Waveshare ESP32-S3-Touch-AMOLED-1.8, append
  devices/sdkconfig.muse-waveshare-s3-18-passkey to the existing board defaults.
  Requires ESP-IDF >=5.5, USB OTG and the TinyUSB managed dependency.
- Use the normal wired serial console, send a line `>passkey.mode`.
  No wireless command, no AI-triggered command. Existing planned restart
  drains registered work. One-shot complemented RTC word, only on SW reset.
- USB mode starts before voice, UI, model, SD and network. USB HID owns the
  shared USB PHY until reboot. Press and release physical BOOT when requested.
  Initial mount deadline 30 seconds; detach grace 5 seconds; session maximum
  10 minutes (may interrupt a transaction at deadline). Unplug or reboot.
  No GPIO48 LED and no display UI in FIDO mode.
- Exact existing partition offsets and OTA slots preserved. fido_nvs occupies
  52 KiB previously unused; last 4 KiB remains reserved. **OTA does not
  rewrite partition tables.** Provision the new table through wired flashing
  only after backups; no erase-all. The profile refuses missing/wrong partition.
- Separate NVS, maximum 16 discoverable credentials. Owner wipe marks this
  partition for raw erasure. No automatic NVS erase on startup failure.
- Development only: secrets are not hardware-protected; no flash encryption,
  secure boot or eFuse changes are attempted. Production profile refuses mode.
  A production profile needs separate key provisioning, anti-rollback and
  signed firmware review, including existing default-NVS migration.

## RAM / regression
The original 2 x 7609-byte static CTAPHID buffers are allocated only in FIDO
mode; resident index and major CBOR record/auth scratch also allocated there.
Normal mode allocates no FIDO heap/tasks but enabled firmware still has small
static/RTC state and potentially linker/dependency overhead. No zero-RAM claim
until comparing identical builds' map, baseline boot, TTS minimum heap, PSRAM,
and feature-on/off ABBA on hardware. No JEPA/LIF/RLS/Engram/SD logic modified.
FIDO mode is mutually exclusive with those functions, not simultaneous.

## P0/P1 acceptance gates
- P0: secure boot/flash encryption/encrypted NVS/provisioning: BLOCKED (test only).
- P0: no real account; verify owner reset and interrupted wipe on hardware.
- P0: native USB handover/bootguard/rollback and normal USB restore: hardware pending.
- P0: measure application image fit in both 4 MiB OTA slots, no regressions.
- P1: measure normal RAM and FIDO mode heap, stack high-water marks.
- P1: exercise PIN retry power loss, reset, resident credential saturation,
  CTAP HID fuzz/error/cancel, register/authenticate on real test browser.
- P1: battery/self-powered VBUS detach, stale screen/visible presence prompt;
  no UI or conformance claim. Confirm GPIO0 wiring and button behavior.
- P1: JEPA/LIF/RLS/Engram persistence before/after planned restart, normal mode
  TTS/voice/BLE/WiFi/SD and battery. No physical tests in this environment.

## Host checks
From firmware/main/passkey:
```sh
cc -std=c17 -Wall -Wextra -Werror -I. minicbor.c tests/test_minicbor.c -o /tmp/fido-cbor && /tmp/fido-cbor
cc -std=c17 -Wall -Wextra -Werror -I. tests/test_policy.c -o /tmp/fido-policy && /tmp/fido-policy
python3 tests/test_partitions.py
```
