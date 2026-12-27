#!/bin/sh
# Signing the Android release APK locally.
#
#   tools/android/android-sign.sh keygen      make port/android/reg2-release.p12 and port/android/keystore.properties
#   tools/android/android-sign.sh sign [in.apk] [out.apk]
#                                    sign release/release-android/reG2-android-release-unsigned.apk (default)
#                                    -> release/release-android/reG2-android-release.apk, then verify it
#   tools/android/android-sign.sh info        the keystore's certificate fingerprint
#
# The keystore and its passwords are git-ignored and never leave this checkout: back them up, because an app signed
# with another key cannot update an installed one. tools/build-release.sh android signs by itself when the
# properties file is there (app/build.gradle.kts reads it); REG2_KEYSTORE and the three REG2_* password variables
# override it, as the CI does.
set -eu
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
FORK=$(dirname "$(dirname "$SCRIPT_DIR")")
TOOLS="$FORK/build/tools"
ANDROID="$FORK/port/android"
PROPS="$ANDROID/keystore.properties"
KEYSTORE="$ANDROID/reg2-release.p12"
ALIAS=reg2

# The JDK: $JAVA_HOME, the system's, else the one in build/tools/jdk21 (as tools/build-release.sh picks it).
if [ -n "${JAVA_HOME:-}" ] && [ -x "$JAVA_HOME/bin/keytool" ]; then
    KEYTOOL="$JAVA_HOME/bin/keytool"
elif command -v keytool >/dev/null 2>&1; then
    KEYTOOL=keytool
else
    JAVA_HOME="$TOOLS/jdk21"
    KEYTOOL="$JAVA_HOME/bin/keytool"
    export JAVA_HOME
fi

# apksigner from the newest build-tools: the checkout's own SDK (the one tools/build-release.sh builds with), the
# environment's, then the PATH.
find_apksigner() {
    IFS='
'
    for sdk in "$TOOLS/android-sdk" "${ANDROID_HOME:-}" "${ANDROID_SDK_ROOT:-}"; do
        [ -n "$sdk" ] && [ -d "$sdk/build-tools" ] || continue
        # One directory per line: the checkout's path has a space in it ("GTA 2") and a plain word split broke it.
        for dir in $(ls -d "$sdk"/build-tools/* 2>/dev/null | sort -Vr); do
            if [ -x "$dir/apksigner" ]; then
                unset IFS
                echo "$dir/apksigner"
                return 0
            fi
        done
    done
    unset IFS
    if p=$(command -v apksigner 2>/dev/null) && [ -x "$p" ]; then
        echo "$p"
        return 0
    fi
    echo "[android-sign] no apksigner: install the Android SDK's build-tools" >&2
    return 1
}

prop() {
    sed -n "s/^$1=//p" "$PROPS" | head -1
}

keygen() {
    if [ -e "$KEYSTORE" ] || [ -e "$PROPS" ]; then
        echo "[android-sign] $KEYSTORE or $PROPS already exists: refusing to overwrite the signing key" >&2
        echo "[android-sign] (move them away first if you really want a new key)" >&2
        exit 1
    fi
    password=$(od -An -N24 -tx1 /dev/urandom | tr -d ' \n')
    "$KEYTOOL" -genkeypair -v -keystore "$KEYSTORE" -storetype PKCS12 -alias "$ALIAS" \
        -keyalg RSA -keysize 4096 -validity 10000 \
        -dname "CN=reG2, O=reG2-3D, C=PL" \
        -storepass "$password" -keypass "$password" > /dev/null
    chmod 600 "$KEYSTORE"
    umask 077
    cat > "$PROPS" <<EOF
# Written by tools/android/android-sign.sh keygen. Git-ignored: keep it with the keystore, never commit it.
storeFile=reg2-release.p12
storePassword=$password
keyAlias=$ALIAS
keyPassword=$password
EOF
    chmod 600 "$PROPS"
    echo "[android-sign] $KEYSTORE (alias $ALIAS, RSA 4096, 10000 days)"
    echo "[android-sign] $PROPS holds the passwords — both are git-ignored"
    echo "[android-sign] BACK BOTH UP: an app signed with another key cannot update an installed one"
    info
}

info() {
    [ -f "$KEYSTORE" ] || { echo "[android-sign] no keystore at $KEYSTORE: run tools/android/android-sign.sh keygen" >&2; exit 1; }
    if [ -f "$PROPS" ]; then
        "$KEYTOOL" -list -v -keystore "$KEYSTORE" -alias "$(prop keyAlias)" -storepass "$(prop storePassword)" |
            grep -E "Alias name|Owner|Valid from|SHA256"
    else
        "$KEYTOOL" -list -v -keystore "$KEYSTORE" -alias "$ALIAS" | grep -E "Alias name|Owner|Valid from|SHA256"
    fi
}

sign() {
    in=${1:-$FORK/release/release-android/reG2-android-release-unsigned.apk}
    out=${2:-$FORK/release/release-android/reG2-android-release.apk}
    [ -f "$KEYSTORE" ] && [ -f "$PROPS" ] ||
        { echo "[android-sign] no keystore: run tools/android/android-sign.sh keygen first" >&2; exit 1; }
    [ -f "$in" ] ||
        { echo "[android-sign] no APK at $in (build it with tools/build-release.sh android)" >&2; exit 1; }
    SIGNER=$(find_apksigner)
    "$SIGNER" sign --ks "$KEYSTORE" --ks-key-alias "$(prop keyAlias)" --ks-pass "pass:$(prop storePassword)" \
        --key-pass "pass:$(prop keyPassword)" --out "$out" "$in"
    "$SIGNER" verify --print-certs "$out" | head -4
    ls -l "$out"
}

case "${1:-}" in
    keygen) keygen ;;
    sign) shift; sign "$@" ;;
    info) info ;;
    *)
        echo "usage: tools/android/android-sign.sh keygen | sign [in.apk] [out.apk] | info" >&2
        exit 2
        ;;
esac
