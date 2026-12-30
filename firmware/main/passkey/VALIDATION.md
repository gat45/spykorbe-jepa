# Validation 2026-12-30

Base: 995ac145b145aee9c0f0a22c61b21523e8e75abf
Target: feature/s3-18-esp-passkey (not main)

Actual host execution:
```
$ sh firmware/main/passkey/tests/run_host.sh
all tests passed
RTC policy OK
partition geometry OK
AES-GCM host backend: round trip, AAD, altered tag, nonce, counters, gates
checkpoint: 200/2000, covariance and JEPA exact; corruption/abort rejected
```
Secure-store test compiles production C with NVS/PSA/eFuse shims and OpenSSL
AES-GCM. It does NOT prove hardware AES or actual eFuse. The checkpoint tests
compile the actual checkpoint implementation using simulated model structures,
a zlib CRC shim and temporary files. They are NOT full JEPA or RLS accuracy tests.

Remote source audit: existing firmware references absent
`firmware/components/muse/avatar/vivant.h` and `conscience.h` at base.
No stub fabricated. The build toolchain is also absent on this execution host.
Direct GitHub clone of ESP-IDF failed with TLS certificate error; no verification
bypass. Hardware COM6 unavailable. Full firmware build and flash not executed.

## Acceptance matrix
- P0: complete source closure (missing headers), full ESP-IDF 6.0.3 build,
  both signed app sizes below 4 MiB, bootguard/OTA recovery and secure boot
  provisioning with private signing key. BLOCKED.
- P0: hardware HMAC/AES, PIN retries and interrupted writes, raw flash
  replay/deletion, correct owner wipe, entropy and CTAP full conformance.
  IMPLEMENTED PARTLY; physical validation and independent security audit pending.
- P0: checkpoint model bytes and covariance exact on actual 200/2000 RLS38,
  JEPA score before/after, interruption at every write/rename and recovery
  from previous state. Host boundary tests pass; hardware pending.
- P1: AMOLED RP display safe on both panel variants, physical fresh BOOT,
  VBUS detach, fallback on invalid display or key. Implementation, not tested.
- P1: USB HID/Serial-JTAG handover, iOS/Android/Windows browser registration
  and authentication, no UP bypass, power-bank/battery behavior. Pending.
- P1: RAM constant. Compare builds at same commit/flags/weights/SD and
  same population, randomize ABBA. Capture IDF map static IRAM/DRAM/PSRAM,
  min free and largest internal/DMA block and PSRAM during boot, TTS,
  BLE/Wi-Fi, SD and normal inference. No dynamic FIDO buffer in normal mode,
  but added RTC/static control state and dependency/flash overhead exist.
  Strict zero RAM cannot be certified without those measurements.
- P1: preservation of all existing functions (voice, TTS, SD, Engram/MoE,
  local learning, Wi-Fi/BLE and OTA). Not simulated as physical hardware.

No fuse changes, no device flash and no main merge.

## Supplemental host test using actual model sources
Unlike the boundary test above, test_checkpoint_real_rls.c compiles the repository's
unchanged cortex.h, pop.h, model.h, rls.h and bleu_jepa.h with ORB_RLS38=1.
The only platform shims are timing, logging, CRC, storage fixture and external
conversation notification. For each of 200 and 2000 neurons:
- train 200 deterministic steps (actual LIF population, RLS38 and JEPA);
- write real checkpoint; advance 100 further steps and record the full OrbNet,
  cells and current CRC; restore; re-run the same 100 steps;
- compare full OrbNet including covariance bit for bit and verify cells/current CRC;
- compare the entire real BleuJepa object bit-for-bit immediately at restore
  except hist=0, intentionally avoiding cross-offline-interval temporal training.
```
real RLS38/LIF: 200 neurons, 100 continuation steps, net/covariance/cells/current EXACT; JEPA weights/stats exact at restore
real RLS38/LIF: 2000 neurons, 100 continuation steps, net/covariance/cells/current EXACT; JEPA weights/stats exact at restore
```
Host result demonstrates the actual model's checkpoint continuity, not physical
ESP32 precision, JEPA predictive score or RAM equivalence.
