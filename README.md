# 🚗 CANDecoder

> A simple, fast, protocol-independent CAN bus data decoder written in standard C++11.

[![C++11](https://img.shields.io/badge/C%2B%2B-11-blue.svg)](https://en.cppreference.com/w/cpp/11)
[![Build](https://img.shields.io/badge/build-Make%20%7C%20CMake-green.svg)](https://cmake.org/)
[![Platform](https://img.shields.io/badge/platform-Linux%20%7C%20Windows%20%7C%20macOS-lightgrey.svg)](#)
[![Protocol](https://img.shields.io/badge/CAN-Protocol%20Independent-orange.svg)](#protocol-independence)
[![License](https://img.shields.io/badge/license-MIT-yellow.svg)](LICENSE)

---

## Demo

https://github.com/user-attachments/assets/107fc195-5cc9-4b93-baa7-4c792e69c8a4


## 📌 What is CANDecoder?

CANDecoder converts raw CAN bus data from an **ASC log file** into meaningful physical values using a **DBC database file**.

Raw CAN data may look like:

```text
ID     Data
256    10 27 00 00 00 00 00 00
```

A DBC describes what those bytes mean.

CANDecoder uses the DBC definitions to transform the raw frame into readable information such as:

```text
VehicleSpeed      → 40.0 km/h
EngineRPM         → 1250 rpm
EngineTemperature → 87.0 °C
```

The decoder is designed around the idea:

> **DBC = Definition**  
> **ASC = Raw Data**  
> **CANDecoder = Interpretation**

---

# ✨ Features

| Feature | Description |
|---|---|
| 📄 DBC Parsing | Reads message and signal definitions from DBC files |
| 📡 ASC Parsing | Reads CAN frames directly from ASC logs |
| 🔍 Automatic Validation | Checks whether the supplied DBC matches the ASC data |
| 🧩 Signal Decoding | Supports factor, offset, byte order and signal properties |
| 🔀 Multiplexing | Handles multiplexed CAN messages |
| 🚛 J1939 Support | Works with J1939 when correctly represented by the supplied DBC |
| 🔌 Protocol Independent | No hardcoded OBD2/J1939/CANopen decoding rules |
| 📊 Statistics | Displays frame, ID and decoding statistics |
| 💾 CSV Export | Saves decoded signals into CSV |
| 🌐 Local Web UI | Decode files through a browser |
| 🚀 Streaming Architecture | Designed for large CAN logs |
| 🧪 Test Support | Includes test cases for parser and decoder functionality |

---

# 🏗️ Architecture

CANDecoder uses a **streaming two-pass architecture**.

```text
             ┌──────────────┐
             │   DBC File   │
             └──────┬───────┘
                    │
                    ▼
             ┌──────────────┐
             │  DBC Parser  │
             └──────┬───────┘
                    │
                    │
┌──────────────┐    │    ┌──────────────┐
│  ASC File    │────┼───▶│ ASC Parser   │
└──────────────┘    │    └──────┬───────┘
                    │           │
                    ▼           ▼
             ┌──────────────────────┐
             │ Compatibility        │
             │ Validator             │
             └──────────┬───────────┘
                        │
                  PASS / WARNING /
                     REJECT
                        │
                        ▼
                ┌──────────────┐
                │    Decoder   │
                └──────┬───────┘
                       │
                       ▼
                ┌──────────────┐
                │ OutputWriter │
                └──────┬───────┘
                       │
                       ▼
                    output.csv
```

---

# 🔄 Decoding Workflow

### 1️⃣ Load DBC

The DBC parser reads:

- CAN message definitions
- CAN IDs
- DLC
- Signal positions
- Signal lengths
- Byte order
- Signed / unsigned information
- Factor
- Offset
- Multiplexing information

### 2️⃣ Read ASC

The ASC parser streams CAN frames from the input log.

There is no requirement to manually enter CAN frames.

### 3️⃣ Validate Compatibility

The decoder compares the CAN IDs and structure found in the ASC log against the supplied DBC.

The result can be:

```text
PASS
WARNING
REJECT
```

### 4️⃣ Decode

Matched messages are decoded according to their DBC signal definitions.

### 5️⃣ Export

Decoded values can be written to:

```text
output.csv
```

---

# ✅ Compatibility Validation

Using the wrong DBC can produce meaningless decoded values.

CANDecoder therefore performs a compatibility check before decoding.

### Example

```text
ASC CAN IDs      : 3
DBC CAN IDs      : 2
Matched IDs      : 2
Unknown IDs      : 1
Coverage         : 66.6667%

Status           : WARNING
```

### Validation states

#### 🟢 PASS

The supplied DBC provides strong coverage of the CAN data.

```text
Coverage: 100%

Status: PASS
```

#### 🟡 WARNING

The DBC partially matches the log.

```text
Coverage: 66.66%

Reason:
1 ASC CAN ID(s) are not defined in supplied DBC
```

#### 🔴 REJECT

The supplied DBC has extremely low compatibility with the log.

The decoder can refuse to continue when the input is structurally incompatible.

> Validation is heuristic. A raw CAN log cannot mathematically prove that a DBC is semantically correct.

---

# 🌐 Web UI

CANDecoder also provides a simple **local browser-based interface**.

```text
┌──────────────────────────────────────────────────┐
│                  CANDecoder                      │
├──────────────────────────────────────────────────┤
│                                                  │
│   DBC File                                       │
│   [ Select DBC File ]                            │
│                                                  │
│   ASC File                                       │
│   [ Select ASC File ]                            │
│                                                  │
│              [ 🚀 Decode ]                       │
│                                                  │
├──────────────────────────────────────────────────┤
│ Validation                                       │
│                                                  │
│   Frames      IDs       Matched      Coverage    │
│   20          5         5            100%        │
│                                                  │
├──────────────────────────────────────────────────┤
│ Decoded Signals                                  │
│                                                  │
│ Timestamp │ Message │ Signal │ Value │ Unit      │
│-----------│---------│--------│-------│-----------│
│ 0.001     │ Engine  │ RPM    │ 1250  │ rpm       │
│ 0.002     │ Engine  │ Temp   │ 87    │ °C        │
│                                                  │
│                 [ Download CSV ]                 │
└──────────────────────────────────────────────────┘
```

The UI is intentionally kept separate from the decoder core.

```text
                 CANDecoder Core
                      │
        ┌─────────────┴─────────────┐
        │                           │
        ▼                           ▼
       CLI                      Web UI
```

Both interfaces use the same parser, validator and decoder.

---

# 🛠️ Build

## Prerequisites (fresh Linux machine)

```bash
sudo apt update
sudo apt install -y g++ make cmake
```

- C++11 compiler (GCC / Clang)
- GNU Make
- CMake (>= 3.10)
- pthread (libc provides it; no extra install needed on Linux)

No third-party libraries need to be downloaded. The Web UI uses a small
built-in HTTP server (`src/UiHttpServer.cpp` + `include/UiHttpServer.h`)
that talks to the operating system's own socket API (WinSock on
Windows, POSIX sockets on Linux), so nothing extra needs to be
installed. See `CROSS_PLATFORM_BUILD.md` for details.

## Configure and build with CMake (recommended)

```bash
cmake -S . -B build
cmake --build build -j$(nproc)
```

This builds:

| Target          | What it is                                        |
|-----------------|---------------------------------------------------|
| `can_decoder`   | Command-line decoder                              |
| `can_decoder_ui`| Local web UI server (also copies `web/` into `build/`) |
| `test_decoder`  | Unit tests                                        |
| `golden_test`   | Golden / regression tests                         |

## Build with Make (alternative)

```bash
make              # builds can_decoder + can_decoder_tests
```

## Build on Windows

Requires **Windows 10 or later** and either Visual Studio
(the C++ workload) or MinGW-w64 (e.g. from MSYS2).

With Visual Studio generators (default):

```bash
cmake -S . -B build
cmake --build build --config Release
```

With MinGW-w64:

```bash
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build -j
```

This builds the same targets as on Linux. Executables are produced with
a `.exe` extension (e.g. `build/Release/can_decoder.exe` or
`build/can_decoder.exe`), and the Web UI target still copies the `web/`
folder next to itself.

## Run the decoder (CLI)

```bash
./build/can_decoder data/standard_can_01.dbc data/standard_can_01.asc output.csv
```

Or from a Make build:

```bash
./can_decoder data/standard_can_01.dbc data/standard_can_01.asc output.csv
```

## Run the tests

```bash
ctest --test-dir build --output-on-failure
```

Or run them directly:

```bash
./build/test_decoder
./build/golden_test
```

Or from a Make build:

```bash
make test
```

---

# 🔎 Validation Only

Run compatibility validation without generating a CSV:

```bash
./build/can_decoder --validate data/standard_can_01.dbc data/standard_can_01.asc
```

Example output:

```text
Validation Summary
------------------
ASC Frames       : 20
ASC Unique IDs   : 5
DBC Unique IDs   : 5
Matched IDs      : 5
Unknown IDs      : 0
Coverage         : 100%

Status           : PASS
```

---

# 🌐 Running the Web UI

Build the UI server with CMake (target already includes the CLI):

```bash
cmake -S . -B build
cmake --build build -j$(nproc)
```

The build automatically copies the `web/` folder into `build/web`
(CMake `POST_BUILD`), so no manual copy is needed.

Start the server (default port is `8080`):

```bash
./build/can_decoder_ui
```

To use a different port, pass it as the first argument:

```bash
./build/can_decoder_ui 8090
```

The server binds `0.0.0.0`, so it is reachable from other machines on
the same network via `http://<machine-ip>:<port>` as well as locally.

Open:

```text
http://localhost:8080
```

The page renders immediately. On load it checks `GET /health` and shows
a green "Connected to decoder server" banner on success, or a clear red
error banner if the server is unreachable - it never hangs on a blank or
endless loading screen.

Then:

```text
Select DBC
     ↓
Select ASC
     ↓
Click Decode
     ↓
Validation
     ↓
Decoded Signals
     ↓
Download CSV
```

> **Note:** The decoder core uses standard C++11. The optional Web UI uses the vendored single-header `httplib.h` library.

---

# 📊 Example Output

Example decoded CSV:

```csv
Timestamp,Message,Signal,RawValue,Value
0.001,VehicleData,VehicleSpeed,400,40
0.001,VehicleData,EngineRPM,1250,1250
0.002,VehicleData,VehicleSpeed,420,42
```

The CSV provides a convenient way to continue analysis using:

- Python
- Excel
- MATLAB
- Pandas
- Other data-analysis tools

---

# 🚛 Protocol Independence

CANDecoder does **not** contain hardcoded decoding logic for a specific protocol.

There is no:

```text
if OBD2
if J1939
if CANopen
```

style protocol-specific decoder.

Instead:

```text
DBC
 ↓
Message Definition
 ↓
Signal Definition
 ↓
Raw CAN Bytes
 ↓
Decoded Physical Value
```

Therefore, a correctly defined DBC can describe:

- Standard CAN
- Extended CAN
- OBD-related data
- J1939
- CANopen
- Proprietary CAN protocols

The DBC remains the source of truth.

---

# 📦 Project Structure

```text
CANDecoder/
│
├── src/
│   ├── DBCParser.*
│   ├── ASCParser.*
│   ├── Decoder.*
│   ├── CompatibilityValidator.*
│   ├── OutputWriter.*
│   └── ...
│
├── include/
│
├── tests/
│
├── data/
│   ├── standard_can_01.dbc / .asc
│   ├── test01.dbc / .asc
│   └── ...
│
├── web/
│   ├── index.html
│   ├── style.css
│   └── app.js
│
├── third_party/
│   └── httplib.h
│
├── CMakeLists.txt
├── Makefile
└── README.md
```

---

# 🧪 Testing

Run the test suite:

```bash
make test
```

The project includes tests covering parser, validation and decoding behaviour.

---

# ⚡ Large File Handling

CAN logs can contain millions of CAN frames.

Loading an entire ASC file into memory is inefficient.

CANDecoder therefore uses streaming processing:

```text
ASC File
   │
   ├── Pass 1 → Validation
   │
   └── Pass 2 → Decoding
                    │
                    ▼
                 CSV Output
```

This allows the decoder to process large logs without keeping the complete dataset in RAM.

---

# ⚠️ Current Limitations

The current implementation intentionally focuses on the core DBC decoding functionality.

- `VAL_`, `BA_` and `CM_` attributes have limited support
- Only CAN data frames (`d`) are decoded
- Compatibility validation is heuristic
- Raw CAN data alone cannot prove semantic correctness of a DBC
- The Web UI is currently designed for local use

---

# 🚀 Future Improvements

Potential future additions include:

```text
📈 Signal graphs
🔍 Advanced filtering
📡 Live CAN input
📂 Additional log formats
📊 More detailed statistics
🎛️ Better multiplexing visualization
💾 More export formats
🖥️ Improved desktop UI
```

---

# 🎯 Design Goals

CANDecoder is built around four principles:

```text
Simple
   ↓
Understandable C++ implementation
   ↓
Protocol independent
   ↓
Scalable for large CAN logs
```

The goal is not to hide the decoding process behind a library, but to keep the architecture understandable and reusable.

---

# 👨‍💻 Author

**Rushikesh Puri**

C++ Developer | Backend & Systems Programming

GitHub: [@rushikeshspuri](https://github.com/rushikeshspuri)

---

# ⭐ Support

If this project is useful to you, consider giving the repository a ⭐ on GitHub.
