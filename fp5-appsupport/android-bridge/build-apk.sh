#!/usr/bin/env bash
# build-apk.sh - Kompiluje i podpisuje natywny FP5AppSupportBridge.apk przy uzyciu Android SDK
set -euo pipefail

DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
SDK="${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}"
BT="${SDK}/build-tools/35.0.0"
PLATFORM="${SDK}/platforms/android-35/android.jar"
OUT_APK="${DIR}/FP5AppSupportBridge.apk"
KEYSTORE="${DIR}/fp5-bridge-debug.jks"
BUILD="${DIR}/build"

rm -rf "$BUILD"
mkdir -p "$BUILD/res-compiled" "$BUILD/gen" "$BUILD/classes" "$BUILD/dex"

echo "[1/5] Kompilacja zasobow (aapt2)..."
"${BT}/aapt2" compile --dir "${DIR}/res" -o "${BUILD}/res.zip"
"${BT}/aapt2" link \
    -I "$PLATFORM" \
    --manifest "${DIR}/AndroidManifest.xml" \
    --java "${BUILD}/gen" \
    -o "${BUILD}/unsigned.apk" \
    "${BUILD}/res.zip"

echo "[2/5] Kompilacja kodu Java (javac -> Java 11 bytecode)..."
javac --release 11 \
    -cp "$PLATFORM" \
    -d "${BUILD}/classes" \
    $(find "${DIR}/src" "${BUILD}/gen" -name '*.java')

echo "[3/5] Konwersja klas do DEX (d8)..."
"${BT}/d8" \
    --min-api 29 \
    --lib "$PLATFORM" \
    --output "${BUILD}/dex" \
    $(find "${BUILD}/classes" -name '*.class')

echo "[4/5] Pakowanie classes.dex i wyrownanie (zipalign)..."
cp "${BUILD}/unsigned.apk" "${BUILD}/with-dex.apk"
(cd "${BUILD}/dex" && zip -q -u "${BUILD}/with-dex.apk" classes.dex)
"${BT}/zipalign" -f -p 4 "${BUILD}/with-dex.apk" "${BUILD}/aligned.apk"

echo "[5/5] Podpisywanie APK (apksigner)..."
if [ ! -f "$KEYSTORE" ]; then
    keytool -genkeypair \
        -keystore "$KEYSTORE" \
        -storepass fp5bridge \
        -keypass fp5bridge \
        -alias fp5bridge \
        -keyalg RSA \
        -keysize 2048 \
        -validity 10000 \
        -dname "CN=FP5 AppSupport Bridge, O=Fairphone5 SailfishOS, C=PL" >/dev/null 2>&1
fi

"${BT}/apksigner" sign \
    --ks "$KEYSTORE" \
    --ks-pass pass:fp5bridge \
    --key-pass pass:fp5bridge \
    --ks-key-alias fp5bridge \
    --out "$OUT_APK" \
    "${BUILD}/aligned.apk"

"${BT}/apksigner" verify --verbose "$OUT_APK"
ls -lh "$OUT_APK"
