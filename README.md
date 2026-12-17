# QRcode

Zero-dependency C++17 QR Code generator (v1–v40, MIT License).

## Features
- Pure C++17 (`QRCode.h`, `QRCode.cpp`), Static & Shared (DLL)
- Auto-version selection (`qrcode::Code::encodeText` / `encodeBytes`) + backward-compatible `initText` / `initBytes`
- Built-in renderers: `toRgba()` (GPU texture ready), `toSvg()`, `toAscii()`
- Full bounds & capacity validation (v1–v40, UTF-8 safe)

## Build & Test (Waf)
```bash
python waf configure build
./build/test_qrcode
```
Options: `--shared`, `--debug`, `--no-tests`.
