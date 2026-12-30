#!/bin/sh
# Builds and runs the tests of versions, wake times, briefings, asking an AI and
# the MCP server with g++.
# Needs ArduinoJson, which `pio run` (or `pio pkg install`) downloads.
set -e
cd "$(dirname "$0")/../.."
JSON="${JSON:-.pio/libdeps/ezread/ArduinoJson/src}"
mkdir -p build-host
"${CXX:-g++}" -std=gnu++17 -O1 -g -Wall -Wextra -Wno-maybe-uninitialized -fsanitize=address,undefined -fno-sanitize-recover=undefined \
  -DHOST_TEST -Isrc -isystem "$JSON" test/host/logic_test.cpp src/release.cpp src/schedule.cpp src/briefing.cpp src/ask.cpp src/mcp.cpp src/inbox.cpp -o build-host/logic_test
build-host/logic_test
