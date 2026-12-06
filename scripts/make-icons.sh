#!/bin/sh
# U1: entity icons are bundled Material Design Icons converted to PNG
# (SVG does not render on BB10). 81x81, light grey #e8e8e8 on transparency,
# same as the tab icons. Requires docker (alpine + py3-cairosvg) and network.
# Run from the repo root: sh scripts/make-icons.sh
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT="$ROOT/app/assets/images/mdi"
COLOR=%23e8e8e8
icons="lightbulb power-socket-eu fan thermostat weather-partly-cloudy account
cctv cast gauge thermometer water-percent battery flash lightning-bolt
door-open motion-sensor water power-plug ethernet smoke-detector battery-alert
eye toggle-switch-outline brightness-5"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
for name in $icons; do
    curl -sf -o "$TMP/$name.svg" \
        "https://api.iconify.design/mdi/$name.svg?height=48&color=$COLOR" \
        || { echo "make-icons: no mdi:$name, skipped"; continue; }
    echo "$name"
done
cat > "$TMP/rast.py" <<'PYEOF'
import cairosvg, glob
for f in glob.glob("/t/*.svg"):
    cairosvg.svg2png(url=f, write_to=f[:-4] + ".png",
                     output_width=81, output_height=81)
PYEOF
sg docker -c "docker run --rm -v $TMP:/t alpine sh -c 'apk add --quiet --no-cache py3-cairosvg >/dev/null && python3 /t/rast.py'"
for f in "$TMP"/*.png; do
    cp "$f" "$OUT/$(basename "$f")"
done
ls "$OUT" | wc -l
