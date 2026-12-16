#!/usr/bin/env bash
# Build APK không cần Gradle: aapt2 + javac + d8 + apksigner (Android SDK build-tools 35).
# Ra: build/xe-xich.apk   Ký bằng khoá debug ~/.android/debug.keystore (tự tạo lần đầu).
set -euo pipefail
cd "$(dirname "$0")"
SDK=${ANDROID_HOME:-$HOME/Android/Sdk}
BT=$SDK/build-tools/35.0.0
JAR=$SDK/platforms/android-35/android.jar
rm -rf build; mkdir -p build/classes build/dex
"$BT/aapt2" compile --dir res -o build/res.zip
"$BT/aapt2" link -I "$JAR" --manifest AndroidManifest.xml -o build/base.apk build/res.zip --auto-add-overlay
javac -source 17 -target 17 -nowarn -encoding UTF-8 -cp "$JAR" -d build/classes $(find src -name '*.java')
"$BT/d8" --release --min-api 24 --lib "$JAR" --output build/dex $(find build/classes -name '*.class')
cp build/base.apk build/unsigned.apk
(cd build/dex && zip -q ../unsigned.apk classes.dex)
"$BT/zipalign" -f 4 build/unsigned.apk build/aligned.apk
KS=$HOME/.android/debug.keystore
[ -f "$KS" ] || { mkdir -p "$(dirname "$KS")"; keytool -genkeypair -keystore "$KS" -storepass android -keypass android \
  -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US" >/dev/null 2>&1; }
"$BT/apksigner" sign --ks "$KS" --ks-pass pass:android --out build/xe-xich.apk build/aligned.apk
rm -rf build/classes build/dex build/*.zip build/base.apk build/unsigned.apk build/aligned.apk build/*.idsig
ls -l build/xe-xich.apk
