#!/usr/bin/env bash
# sign.sh <file>: writes <file>.sig, as `modstore_sign sign` does, with the key in LIST_KEY.
set -euo pipefail
umask 077
key=$(mktemp)
trap 'rm -f "$key" "$1.raw"' EXIT
{ printf '\x30\x2e\x02\x01\x00\x30\x05\x06\x03\x2b\x65\x70\x04\x22\x04\x20'; printf %s "$LIST_KEY" | tr -d '[:space:]' | base64 -d; } > "$key"
openssl pkeyutl -sign -rawin -keyform DER -inkey "$key" -in "$1" -out "$1.raw"
{ base64 -w0 "$1.raw"; echo; } > "$1.sig"
