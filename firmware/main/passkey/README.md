# SpykOrbe S3 1.8: USB FIDO2 (draft)

Upstream: https://github.com/bitandpin/esp-passkey (MIT, LICENSE included;
snapshot tree 913ff2c2ed92e455f6777edd2790bdbaef031ab7).
Production enrolment is not approved: hardware and conformance tests pending.

## Modes and storage
- Board: Waveshare ESP32-S3-Touch-AMOLED-1.8 (COM6), 16 MiB flash, 8 MiB PSRAM.
- Append the lab overlay after the existing board/Orbe configuration. Lab is
  intentionally unprotected and bars protected chips. Only test credentials.
- Protected overlay is opt-in and requires real secure boot, RELEASE flash
  encryption, a private signing key, hardware AES configured and a pre-existing
  read/write-protected HMAC_UP key block selected explicitly. No eFuse write,
  flash erase or firmware flash is performed here. Do not activate secure boot
  or encryption on the working board without a verified backup and migration
  plan. Existing default NVS is not reconfigured.
- HMAC peripheral derives a device-specific AES-256 key; protected namespace
  fido_sec uses authenticated AES-GCM for each NVS value (random nonce, tag,
  key-name AAD); no plaintext fallback. Lab namespace fido is separate.
  AES acceleration requested; physical hardware route and nonce entropy must
  be verified. SHA/EC implementation not replaced. This is not a secure element;
  authorized firmware can access live secrets. GCM does not prevent rollback
  or deletion of flash records. PIN retries fail closed if a PIN exists but
  counter is missing. No global NVS encryption migration.
- 52 KiB dedicated partition in an unused gap, all original offsets unchanged.
  16 resident credentials. A partition-table update is not an OTA operation.
  Owner wipe includes dedicated partition, but not a full hardware test.
- Wired serial `>passkey.mode` only. Requires mounted SD and a verified durable
  one-shot checkpoint; otherwise refuses. Delays planned restart until the
  neural worker is quiescent. No separate app or extra model loaded.
- Active mode owns USB OTG and uses existing display BSP. Shows operation and
  RP ID; fresh debounced BOOT press required, touch cannot approve. Assertions
  without UP rejected (some silent probing clients may be incompatible).
  Screen failure rejects the operation. AXP2101 VBUS polling exits when USB
  disappears; 30s mount / 5s detach and 10min max session. USB electrical
  self-powered VBUS conformance still requires board validation.
- Bootguard runs before authenticator. Existing functions resume on planned
  restart. Checkpoint restore waits for SD on retained RTC marker; SD unplug,
  corrupt/incompatible file or impossible topology fails closed for training.

## Persistence
The transition checkpoint streams worker-owned brain, both readouts, active
population readout including covariance (when ORB_RLS38 is enabled), cells,
currents, fired bits, JEPA, hardware/face predictors, normalizers and palier
state directly onto microSD. It validates metadata, length and CRC, fsyncs and
reads the temporary file back before renaming. No duplicate tensor/weights
buffer. On return rebuild deterministic topology and restore those raw bytes,
reset only temporal JEPA history across the offline gap. The consumed file is
retained as .prev for manual recovery; not an automatic crash-recovery guarantee
after restore. CRC is corruption detection, not authentication of the SD.
This does not serialize all C function-local experimental states (e.g. RLS13
probe), external files or volatile UI/audio, and does not change ORB_RLS38 mode.
Existing RLS38/JEPA algorithms and weight precision are not modified.

## Evidence and gates
See VALIDATION.md. Host tests are actual C code with platform shims (not silicon).
Full build, native device, heap and physical authentication remain blocked.
See INTEGRATION_PROJECTS.md for cross-repo integration.
