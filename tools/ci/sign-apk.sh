#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Aligns, signs and checks a release APK (docs/BUILDING.md, "Signing").
#
# Usage: tools/ci/sign-apk.sh <unsigned.apk> <signed.apk>
#
# With ANDROID_KEYSTORE_BASE64, ANDROID_KEYSTORE_PASSWORD and
# ANDROID_KEY_ALIAS set, the project's key is used. Without them a key is made
# for this one build; such an APK cannot replace one signed with another key.
# Prints "key=project" or "key=temporary" to $GITHUB_OUTPUT when that is set.

set -euo pipefail

unsigned="${1:?unsigned APK}"
signed="${2:?signed APK}"
tools="$(find "${ANDROID_HOME:?}/build-tools" -mindepth 1 -maxdepth 1 -type d | sort -V | tail -n 1)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
umask 077

if [[ -n "${ANDROID_KEYSTORE_BASE64:-}" ]]; then
    key=project
    base64 --decode <<< "$ANDROID_KEYSTORE_BASE64" > "$work/key"
    alias="${ANDROID_KEY_ALIAS:?}"
    export KEY_PASSWORD="${ANDROID_KEYSTORE_PASSWORD:?}"
else
    key=temporary
    alias=temporary
    KEY_PASSWORD="$(head -c 24 /dev/urandom | base64)"
    export KEY_PASSWORD
    keytool -genkeypair -keystore "$work/key" -storetype PKCS12 -alias "$alias" \
        -storepass:env KEY_PASSWORD -keyalg RSA -keysize 3072 -validity 365 \
        -dname "CN=Akroa temporary build key" 2> /dev/null
fi

"$tools/zipalign" -f -P 16 4 "$unsigned" "$work/aligned.apk"
"$tools/apksigner" sign --ks "$work/key" --ks-key-alias "$alias" \
    --ks-pass env:KEY_PASSWORD --out "$signed" "$work/aligned.apk"
rm -f "$signed.idsig"

echo "Signed with the $key key:"
"$tools/apksigner" verify --print-certs "$signed" | grep -i 'SHA-256 digest'
badging="$("$tools/aapt" dump badging "$signed")"
grep -E '^(package|sdkVersion|targetSdkVersion)' <<< "$badging"
if grep -q 'application-debuggable' <<< "$badging"; then
    echo "::error::$signed is debuggable"
    exit 1
fi
if [[ -n "${GITHUB_OUTPUT:-}" ]]; then
    echo "key=$key" >> "$GITHUB_OUTPUT"
fi
