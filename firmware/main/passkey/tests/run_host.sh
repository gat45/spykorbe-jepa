#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cc -std=c17 -Wall -Wextra -Werror -I. minicbor.c tests/test_minicbor.c -o "$tmp/cbor"
"$tmp/cbor"
cc -std=c17 -Wall -Wextra -Werror -I. tests/test_policy.c -o "$tmp/policy"
"$tmp/policy"
echo "RTC policy OK"
python3 tests/test_partitions.py
cc -std=c17 -Wall -Wextra -Werror -I. -Itests/fake secure_store.c tests/test_secure_store.c -lcrypto -o "$tmp/secure"
"$tmp/secure"
cc -std=c17 -Wall -Wextra -Werror -Itests/fake tests/test_checkpoint.c -lz -o "$tmp/checkpoint"
(cd "$tmp" && ./checkpoint)
