#!/bin/sh
# Builds build/habb.bar: host tests -> C++ view-model tests (host Qt 4, in the
# container) -> QML parse check -> qmake/make -> blackberry-nativepackager
# (Tengram's scripts/build-app.sh pattern). Fails on the first error.
#
# No credentials are bundled (C14): the .bar is a zip that travels, the token
# is entered once in the app's login form and stored on the phone only.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
IMAGE=${BB10_NDK_IMAGE:-yamsergey/bb10-ndk:0.6}
TESTIMAGE=habb-build:1

# dashboards are fetched at runtime over the websocket and cached on the phone;
# a stale bundled dashboards.json would only confuse, so it is not required
rm -f "$ROOT/app/assets/dashboards.json"

echo "== host tests (python) =="
python3 "$ROOT/tests/run-tests.py"
python3 "$ROOT/tests/test_qml_static.py"

# one-time: build the image with host Qt 4 for the C++ tests
if ! docker image inspect "$TESTIMAGE" >/dev/null 2>&1; then
	echo "== building $TESTIMAGE =="
	docker build -q -t "$TESTIMAGE" -f "$ROOT/Dockerfile.tests" "$ROOT"
fi

echo "== C++ view-model tests =="
# build/ is made on the host so its files do not end up owned by docker's root
mkdir -p "$ROOT/build"
docker run --rm -v "$ROOT:/src" -w /src "$TESTIMAGE" bash -c '
	set -eu
	g++ -I/usr/include/qt4 -I/usr/include/qt4/QtCore -Iapp/src \
		tests/test_dashboard.cpp app/src/dashboard.cpp \
		-lQtCore -o build/test_dashboard
	./build/test_dashboard
	g++ -I/usr/include/qt4 -I/usr/include/qt4/QtCore -Iapp/src \
		tests/test_settings.cpp app/src/settings.cpp app/src/dashboard.cpp \
		-lQtCore -o build/test_settings
	HOME=/tmp/habb-test-home ./build/test_settings
'

echo "== QML parse check (Qt 4.8) =="
docker run --rm -v "$ROOT:/src" -w /src "$IMAGE" bash -c '
	source /root/bbndk/bbndk-env_10_3_1_995.sh >/dev/null
	set -eu
	if lupdate app/assets/*.qml -ts /tmp/qml-check.ts 2>&1 | grep -A2 "error:"; then
		echo "build.sh: QML that Qt 4.8 cannot parse" >&2
		exit 1
	fi
	echo QML ok
'

# the packager reads the build id from this file and raises it on every package
[ -f "$ROOT/build/buildid.txt" ] || echo 1 >"$ROOT/build/buildid.txt"

# version.h: <versionNumber>.<buildId>, shown in the About sheet. habb.o is
# removed so make always recompiles it with the fresh id.
VER=$(sed -n 's/.*<versionNumber>\([^<]*\)<.*/\1/p' "$ROOT/app/bar-descriptor.xml")
BID=$(cat "$ROOT/build/buildid.txt")
printf '#define HABB_VERSION "%s.%s"\n' "$VER" "$BID" >"$ROOT/app/src/version.h"

echo "== qmake + make + package =="
docker run --rm -v "$ROOT:/src" -w /src "$IMAGE" bash -c '
	source /root/bbndk/bbndk-env_10_3_1_995.sh >/dev/null
	set -eu
	mkdir -p build/ui
	rm -f build/ui/obj/habb.o # always recompile with the fresh build id
	(cd build/ui && qmake -spec blackberry-armv7le-qcc CONFIG+=device ../../app/habb.pro && make -j"$(nproc)")
	cd app && blackberry-nativepackager -package ../build/habb.bar -buildIdFile ../build/buildid.txt \
		bar-descriptor.xml -configuration Device-Release
	rm -f assets/.assets.index
'
# A shared library links fine with undefined symbols, but the device dlopen
# dies with "Unresolved symbols" and the app never starts (happened once).
# The 64-bit host binutils read ARM ELF, so run nm on the .so right here.
if nm -D --undefined-only "$ROOT/build/ui/app/libhabb.so" \
        | grep -qE "HaClient|HaWs|Dash::"; then
    echo "build.sh: unresolved own-class symbols in libhabb.so:" >&2
    nm -D --undefined-only "$ROOT/build/ui/app/libhabb.so" | grep -E "HaClient|HaWs|HaApi|Dash::|Settings" >&2
    exit 1
fi

PKGVER=$(unzip -p "$ROOT/build/habb.bar" META-INF/MANIFEST.MF | sed -n 's/^Package-Version: //p')
HDRVER=$(sed -n 's/^#define HABB_VERSION "\(.*\)"$/\1/p' "$ROOT/app/src/version.h")
if [ "$PKGVER" != "$HDRVER" ]; then
	echo "build.sh: version mismatch: bar=$PKGVER version.h=$HDRVER" >&2
	exit 1
fi
echo "version ok: $PKGVER"
unzip -p "$ROOT/build/habb.bar" META-INF/MANIFEST.MF | grep -E '^Package-(Id|Version):'
