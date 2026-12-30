#!/bin/sh
# Draws the main screens to pictures (.pbm) in build-host/, for a look by eye.
# Needs ArduinoJson, which `pio run` (or `pio pkg install`) downloads.
set -e
cd "$(dirname "$0")/../.."
JSON="${JSON:-.pio/libdeps/ezread/ArduinoJson/src}"
mkdir -p build-host
"${CXX:-g++}" -std=gnu++17 -O2 -DHOST_TEST -Itest/host/stub_ui -Isrc -isystem "$JSON" test/host/screens_test.cpp src/ui.cpp src/gfx.cpp src/fonts.cpp \
  src/layout.cpp src/briefing.cpp src/briefing_view.cpp src/portal_view.cpp src/schedule.cpp -o build-host/screens_test
for r in 1 0; do build-host/screens_test build-host test/host/samples/keeper.txt $r; done
