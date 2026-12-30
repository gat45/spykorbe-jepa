#!/bin/sh
# Build-only, no flashing, erase, OTA or provisioning. On the existing SDK checkout.
set -eu
cd "$(dirname "$0")/../../.."
python3 main/passkey/tests/build_preflight.py
: "${BASE_DEFAULTS:?Provide the exact known-working S3-18 SDKCONFIG_DEFAULTS list, with Orbe/avatar enabled}"
BASE_DEFAULTS="${BASE_DEFAULTS}"
for variant in baseline passkey; do
    defaults="$BASE_DEFAULTS"
    if [ "$variant" = passkey ]; then
        defaults="$defaults;devices/sdkconfig.muse-waveshare-s3-18-passkey"
    fi
    idf.py -B "build-passkey-$variant" -D "SDKCONFIG=build-passkey-$variant/sdkconfig" \
      -D "SDKCONFIG_DEFAULTS=$defaults" build
    idf.py -B "build-passkey-$variant" size
done
# Inspect actual sdkconfig (MUSE_PASSKEY=y for passkey) and .map before accepting.
