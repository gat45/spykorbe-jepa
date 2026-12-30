# ESP32-S3 authentication - integration proposal

Status: draft, no real enrolment or deployment. One physical USB FIDO2 key;
each relying party has its own challenge and credential. No shared master key
or PIN is exported; no authentication token is sent to the LLM.

## Recovered project inventory (30 December 2026)

| Repository | Verified current role | Proposed path |
|---|---|---|
| https://github.com/gat45/spykorbe-jepa | S3 firmware, native device-authority/Noise and USB Passkey branch | Authenticator; keep Muse/Noise device identity independent |
| https://github.com/gat45/muse-spyke-orbe | SNN firmware for M5Stick and Waveshare 2.06; README has no FIDO integration | Optional future port only to USB-OTG S3 boards |
| https://github.com/gat45/spykorbe | Browser SNN / Orbe GENESIS | Optional WebAuthn gate for an authenticated backend, not inference |
| https://github.com/gat45/memellm | Private memory registry and GitHub issue protocol | Protect the owner's GitHub session using standard security-key support; do not replace GitHub tokens/permissions |
| https://github.com/gat45/cv-portfolio | Static GitHub Pages, encrypted vault | Never turn a client-only UI gate into access control; retain encrypted vault |
| https://github.com/gat45/cv-qr-secure-kit | AES-256-GCM/PBKDF2 static vault | Keep existing encryption; explore WebAuthn PRF only after browser and hardware compatibility validation, with explicit recovery |
| https://github.com/gat45/ui | NEXUS Glass Live GENESIS HTML prototype | Authenticated backend required before protecting remote actions |
| https://github.com/gat45/nexus-hexora | Android client has GmailOAuth.kt | Credential Manager / WebAuthn for own service if needed; Gmail OAuth remains independent |
| https://github.com/gat45/nexus | README only in inspected evidence | No target service verified |

Sources: repository README/tree and prior conversation recall. No evidence that
any of the last eight already implemented ESP32 FIDO2. Do not silently modify
their authentication or generate PRs against arbitrary repos. GitHub code index
coverage is incomplete. G-Shock BLE pairing passkeys are unrelated to WebAuthn.

## Contract for each future relying party

Use a maintained WebAuthn server library. Registration: HTTPS origin, exact RP ID,
server-generated one-time random challenge, verify clientDataJSON, attestation
and authenticator data; keep credential ID, COSE public key and counter on the
server. Login: verify the challenge, origin, RP ID hash, signature, user presence
and required user verification; enforce expiry and atomic challenge consumption.
Require PIN/UV for privileged operations, provide a recovery credential, and
bind resulting session to the application. No custom signature format, reusable
challenge, blanket RP ID, or shared private key. The screen displays the RP ID,
not the browser origin or entire signed transaction.

References:
- https://www.w3.org/TR/webauthn-3/
- https://fidoalliance.org/specifications/
- https://github.com/bitandpin/esp-passkey
