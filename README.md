# AquaWave

AquaWave — tool for analyzing and modulating signal files.

- **GUI** — visual editor for schemes (graphs): connecting audio processors ("arcs") — source, analyzer, demodulator, recorder, etc.
- **Console** — demodulation (`-dmd`) and modulation (`-mod`) of files from the command line.

## Requirements

- Windows 10/11, x64
- Microsoft Visual Studio 2022 (Professional or Community), toolset **v143**, Windows SDK 10.0
- Qt 5.14.2 (MSVC 2017, x64), default expected path: `C:\Qt\Qt5.14.2\5.14.2\msvc2017_64`
  - for release builds, Qt must also have `msvc2019_64` installed
- Intel OneAPI Compiler 17 (TBB / IPP) — release build only

## Build

1. Run `build-x64-debug.bat`: the script configures the VS 2022 x64 environment (vcvarsall) and runs MSBuild.
2. Result:
   ```
   x64\Debug\AquaWave.exe
   ```
3. If VS 2022 is installed elsewhere, update the `VS_PATH` variable at the top of the script.

## Deploying Qt / QWindowKit DLLs

The executable needs the Qt and QWindowKit runtime libraries next to it. Run:

```bat
deploy_qt_debug.bat
```

This runs `windeployqt`:

```
"C:\Qt\Qt5.14.2\5.14.2\msvc2017_64\bin\windeployqt.exe" --debug x64\Debug\AquaWave.exe
```

## Console mode

Full reference: `AquaWave.exe --help`.

### Commands

| Command | Purpose |
|---------|---------|
| `-dmd`  | demodulation of a signal file |
| `-mod`  | modulation of a data file |

### Common parameters

| Parameter | Description |
|-----------|-------------|
| `--type <Type>` | format: QPSK, QAM32, … |
| `--in <File>`  | input file (required) |
| `--out <File>` | output file (only `-mod`) |

### Demodulation (`-dmd`)

| Parameter | Required | Description |
|-----------|:--------:|-------------|
| `--file_fc <Hz>` / `--file_fs <Hz>` | no | carrier frequency and sample rate of the file (can be taken from the file name) |
| `--dmd_fc <Hz>` / `--dmd_sr <Hz>` | yes | carrier frequency and sample rate of the demodulator |
| `--pll <v>` / `--tll <v>` / `--eq <v>` | no | speed of the PLL / TLL / equalizer loops |
| `--eq_alg <AUTO\|MMA\|CMA\|LMS>` / `--eq_taps <n>` | no | equalizer algorithm and length |

### Modulation (`-mod`)

| Parameter | Description |
|-----------|-------------|
| `--sym_rate <Hz>` | symbol rate |
| `--noise <dB>` | noise level |
| `--out_size <bytes>` | size of the output file |

### Examples

```
AquaWave.exe -dmd --type QPSK --in "iDirect 11081.434200MHz 7000.000KHz.pcm" --dmd_fc 11081405991 --dmd_sr 297454

AquaWave.exe -mod --type QAM32 --in data.bin --out qam32.pcm --noise -30
```

### Test sets

- `ConsoleProcessing\DmdCcmTests.xml`
- `ConsoleProcessing\ModulateCcm.xml`

## Project structure (briefly)

```
sources/
  MainAquaWindow      — main window (tabs)
  AquaScheme          — scheme: graph, serialization, editor window
  Arks/               — the "arcs" themselves: File Source, Spectral Viewer, Demodulator, Selection Writer
  DSP Tools/          — DSP: FFT, resamplers, modulation/demodulation
  GUI/                — widgets, charts, backgrounds
  Utilities/          — helpers
AquaWave.vcxproj      — MSBuild project
build-x64-debug.bat   — Debug build
deploy_qt_debug.bat   — deployment of Qt dependencies
```
