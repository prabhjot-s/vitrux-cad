# VitruxCAD

Native macOS (Qt 6 / C++20 / Apple Vision) loudspeaker engineering and acoustic simulation suite.

## Features

- **Drivers, Crossover & Room Tabs**
  - Multi-angle `.frd` / `.txt` / `.zma` and Klippel multi-column SPL parsing on a 48 pt/oct logarithmic frequency grid (5 Hz – 39.8 kHz), with Hilbert minimum-phase extraction and fractional-octave smoothing.
  - Nodal admittance crossover solver (`MNA` matrix solver) supporting passive RLC, parametric transfer functions, active IIR/biquad filters, Linkwitz transforms, FIR/linear-phase blocks, `vxl` library blocks, component snapping (`E12`/`E24`/`E48`), and `Tune block...`.
  - Real-time **6-pack charts**: SPL & Phase, Group Delay & Phase, CTA-2034 Spinorama (`ON`, `LW`, `ER`, `PIR`, `SP`, `ERDI`, `SPDI`), Filter Transfer, Directivity (Color Map / Polar / Waterfall), and Generator Impedance / EPDR.
  - In-room boundary reflections (floor, ceiling, side/front walls, toe-in) and listening-axis response simulation.
- **View & Analysis Dialogs**
  - **Optimizer (`⌘P`)**: Nelder-Mead simplex crossover optimizer targeting on-axis/LW/PIR/Sound Power/Preference Rating with minimum impedance, EPDR, gain, and linearity constraints plus Undo.
  - **Preference Rating**: Olive / CTA-2034 metrics (`AAD`, `NBD`, `SM`, `Slope`, `SL`, `LFX`, `LFQ`).
  - **Power Dissipation**: Component and driver thermal/electrical dissipation under Flat, Pink Noise, or M-Noise spectra.
  - **Impulse Response**: Windowed FFT IR/step/ETC preview and 16/24/32-bit WAV or TXT export.
  - **Parts List**: Instant BOM summary for inductors, capacitors, resistors, and drivers.
- **Standalone Acoustic Tools**
  - **Enclosure (`F3`)**: Thiele/Small database browser + Closed, Bass Reflex (`SBB4`, `SQB3`, `SC4`, `QB3`, `QC`), Passive Radiator, Double-Tuned, and Bandpass modeling.
  - **Screenshot / Image T/S Importer (`⌘⇧I`)**: Built-in Apple **Vision** OCR (`VNRecognizeTextRequest`) that extracts Thiele/Small parameters from datasheet screenshots, clipboard paste (`⌘V`), or drag-and-drop images, solves coupled unknowns, and populates Enclosure simulation directly.
  - **Diffraction (`F4`)**: Interactive 2D baffle editor with 72-ray edge diffraction, piston directivity, waveguide mimic, boundary reflections, and `.vxb` project support.
  - **Convert IR to FR (`F5`)**, **Merger (`F6`)**, **Calculator**, **Auxiliary (6 tabs)**, and **SPL Trace**.

## Building on macOS

Requires macOS 14.4+, Apple Clang (Xcode CLT), CMake ≥ 3.21, Ninja, and Qt 6 (`Widgets`, `Svg`, `Test`).

```bash
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-release -j8
ctest --test-dir build-release --output-on-failure
```

To package a self-contained macOS `.app` zip:

```bash
macdeployqt build-release/VituixCAD.app -verbose=1
codesign --force --deep --sign - build-release/VituixCAD.app
mkdir -p release
ditto -c -k --sequesterRsrc --keepParent build-release/VituixCAD.app release/VitruxCAD-macOS-arm64.zip
```
