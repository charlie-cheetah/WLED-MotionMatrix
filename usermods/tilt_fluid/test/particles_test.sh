#!/bin/bash
# PC test of the motion sensor in PS Ballpit and PS Box: the real particle system and the two real effects with the simulation in
# wled00/FXballs.h and a small stand-in for the rest of WLED.
#   bash particles_test.sh [folder for pictures]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
W="$HERE/../../../wled00"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
# copies, because next to the originals lies the real wled.h
cp "$W/FXballs.h" "$W/FXparticleSystem.h" "$W/FXparticleSystem.cpp" "$T/"
cp "$HERE/particles_wled.h" "$T/wled.h"
sed -n '/^static const float \*getMotionSensor/,/^  PS Ballpit/{/^\/\*$/d;/^  PS Ballpit/d;p}; /^void mode_particlepit/,/^}/p; /^void mode_particlebox/,/^}/p' "$W/FX.cpp" > "$T/effects.inc"
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-sanitize=alignment,shift -w -fpermissive -I"$T" "$HERE/${SRC:-particles_test.cpp}" "$T/FXparticleSystem.cpp" -o "$T/test"
"$T/test" "$@"
