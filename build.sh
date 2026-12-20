#!/bin/bash
# Builds ds5pad.sprx in WSL. Needs the ps3dev toolchain with PSL1GHT.
. "$HOME/ps3work/env.sh"; export PATH=$PS3DEV/bin:$PS3DEV/ppu/bin:$PATH
S=$(cd "$(dirname "$0")" && pwd); W=$HOME/ps3work/ds5pad; rm -rf "$W"; mkdir -p "$W"
cp -r "$S/source" "$W/"; cp "$HOME/ps3work/psl1ght-src/templates/vsh-plugin/Makefile" "$W/"
sed -i 's/^LIBS.*/LIBS := -llv2 -lio -lusb -lvsh -lgcc/' "$W/Makefile"
make -C "$W" 2>&1 | tail -40; [ -s "$W/ds5pad.sprx" ] || exit 1
prxgen check "$W/ds5pad.prx"; cp "$W/ds5pad.sprx" "$S/"; ls -la "$S/ds5pad.sprx"
