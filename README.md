# AquaWave

AquaWave — tool for analyzing and modulating signal files.

- **GUI** — visual editor for schemes (graphs): connecting audio processors ("arcs") — source, analyzer, demodulator, recorder, etc.
- **Console** — demodulation (`-dmd`) and modulation (`-mod`) of files from the command line.

## Requirements

- Windows 10/11, x64
- Microsoft Visual Studio 2022 (Professional or Community), toolset **v143**, Windows SDK 10.0
- Qt 5.14.2 (MSVC x64), default expected path: `C:\Qt\Qt5.14.2\5.14.2\msvc2017_64`
  - Qt 5.14.2 ships only `msvc2015_64` / `msvc2017_64` / `mingw73` (there is **no** `msvc2019_64`). MSVC 2017/2019/2022 are binary-compatible, so `msvc2017_64` is used for both Debug and Release.
- Intel oneAPI (DPC++/C++ Compiler + **TBB** + **IPP**) — required for **both** Debug and Release: the project links `ippsmt/ippcoremt/ippvmmt/tbb/libiomp5md` in every configuration.
- Qt VS Tools (for the MSBuild `.vcxproj` path; CMake drives moc/uic/rcc itself)

> The `.vcxproj` resolves Qt and oneAPI through the environment variables `QTDIR` and `ICPP_COMPILER17`. If you do not use the project's classic library layout, point `ICPP_COMPILER17` at a folder exposing `ipp\include`, `tbb\include`, and `...\lib\intel64_win\...` (a small junction tree can map a modern oneAPI install onto these paths).

## Build

### Option A — MSBuild (`AquaWave.sln`)

1. Run `build-x64-debug.bat`: the script configures the VS 2022 x64 environment (vcvars) and runs MSBuild.
2. Result:
   ```
   x64\Debug\AquaWave.exe
   ```
3. If VS 2022 is installed elsewhere, update the `VS_PATH` variable at the top of the script.

### Option B — CMake (IDE-agnostic: VS, Qt Creator, CI)

`CMakeLists.txt` builds the whole project and drives moc/uic/rcc via `AUTOMOC`/`AUTOUIC`/`AUTORCC` (no Qt VS Tools needed):

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 ^
    -DQTDIR="C:/Qt/Qt5.14.2/5.14.2/msvc2017_64" ^
    -DONEAPI_ROOT="C:/Program Files (x86)/Intel/oneAPI"
cmake --build build --config Debug
```

Result: `build\Debug\AquaWave.exe`. QWindowKit is built automatically via `add_subdirectory`.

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
CMakeLists.txt         — CMake build (Qt5 + oneAPI + QWindowKit via add_subdirectory)
build-x64-debug.bat    — Debug build + runtime deploy
deploy_qt_debug.bat    — deployment of Qt dependencies
```

> Note: Qt 5.14.2's `windeployqt` has a debug-suffix bug (looks for `Qt5Coredd.dll`) and copies nothing for debug builds. `build-x64-debug.bat` therefore deploys the debug runtime manually (Qt debug DLLs, `platforms\`, `styles\`, plus `tbb12.dll` and the QWindowKit DLLs).
