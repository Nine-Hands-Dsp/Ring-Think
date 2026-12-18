#!/bin/bash
# Ring Think (NINE HANDS | DSP) - compilation locale VST3 + AU sous macOS (binaire universel)
# Prerequis : Xcode (ou Command Line Tools), CMake 3.22+ et Git. Premier lancement : telecharge JUCE 8.0.15.
set -e
cd "$(dirname "$0")"
cmake -S . -B build -G Xcode
cmake --build build --config Release --target RingThingSSB_VST3 RingThingSSB_AU
echo "Termine : build/RingThingSSB_artefacts/Release/VST3/Ring Think.vst3 et AU/Ring Think.component"
echo "Copiez-les dans /Library/Audio/Plug-Ins/VST3/ et /Library/Audio/Plug-Ins/Components/, puis : xattr -cr sur chacun."
