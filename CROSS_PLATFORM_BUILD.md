# Cross-Platform Build Guide (CANDecoder)

This document describes how to build and run the CANDecoder POC on
Windows and Linux with common C++ toolchains, and explains the small
platform-abstraction used only by the web UI.

---

## Supported operating systems

| OS      | Notes                                        |
|---------|----------------------------------------------|
| Windows | **Windows 10 / Windows 11** (required)       |
| Linux   | any modern distro with GCC/G++ and CMake     |

macOS is not officially tested, but the code only relies on POSIX
sockets, so it should build there too.

## Supported compilers (minimum)

* **Windows**
  * Visual Studio 2019 or newer (MSVC `v142`/`v143`, C++11 or later)
  * MinGW-w64 (GCC **8 or newer**, e.g. from MSYS2 or W64devkit)
    * The ancient standalone MinGW 6.3.0 from `C:\MinGW` is **not
      supported** for the UI; its bundled OS headers lack Windows 10
      APIs. Keep it only if you build just `can_decoder`/tests — for
      the full project use a modern toolchain.
* **Linux**
  * GCC/G++ 7 or newer (older may also work, not tested)
  * Clang with libstdc++ also works

Everything is written to **C++11**; no C++17/C++20 features are used.

## Dependencies

* [CMake](https://cmake.org/) >= 3.10
* A C++11 compiler (above)
* On Linux, the normal build tools (`g++`, `make`); `std::thread`
  support is handled automatically by CMake's `Threads` module.
* On Windows, no additional runtime libraries: the UI uses only
  WinSock2 (`ws2_32`), which is part of every Windows 10/11 install.
* **No third-party networking library is required anymore.** The
  previous `third_party/httplib.h` header is retained only as a record;
  it is no longer compiled. The UI now uses the built-in
  `MiniHttpServer`.

---

## Build commands

Fresh, clean build every time (delete `build/` first so old artifacts
never leak in).

> The project itself never launches PowerShell or any other shell: it is
> built with CMake and the executables are run directly. Any of the
> commands below can be typed in a normal Command Prompt (`cmd.exe`),
> and **PowerShell 7 / `pwsh.exe` is NOT required**.

### Windows — Visual Studio (MSVC)

```powershell
cmake -S . -B build
cmake --build build --config Release
```

Executables land in `build\Release\`. The web UI target automatically
copies the `web\` folder next to `can_decoder_ui.exe`, so you can run
it from anywhere.

### Windows — MinGW-w64 (e.g. MSYS2)

```powershell
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build -j
```

Executables land in `build\`.

To build a MinGW release build:

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

### Linux

```bash
cmake -S . -B build
cmake --build build -j        # or -j$(nproc)
```

Executables land in `build/`. The web UI target automatically copies
the `web/` folder next to `can_decoder_ui`.

The same `CMakeLists.txt` is used on both platforms — no editing is
required when switching operating systems.

---

## Targets produced

| Target           | Type       | Purpose                                  |
|------------------|------------|------------------------------------------|
| `can_decoder`    | executable | Command-line DBC/ASC decoder (unchanged) |
| `can_decoder_ui` | executable | Local web UI server (decoder + UI)       |
| `test_decoder`   | executable | Unit tests                               |
| `golden_test`    | executable | Golden/regression tests (independent reference values) |

---

## Run the decoder (CLI)

```bash
# Linux
./build/can_decoder data/standard_can_01.dbc data/standard_can_01.asc output.csv

# Windows (Visual Studio build)
build\Release\can_decoder.exe data\standard_can_01.dbc data\standard_can_01.asc output.csv

# Windows (MinGW build)
build\can_decoder.exe data\standard_can_01.dbc data\standard_can_01.asc output.csv
```

Validation-only (no CSV produced):

```bash
./build/can_decoder --validate data/standard_can_01.dbc data/standard_can_01.asc
```

## Run the tests

```bash
ctest --test-dir build --output-on-failure
```

or run the binaries directly:

```bash
./build/test_decoder
./build/golden_test
```

## Run the web UI

```bash
# Linux
./build/can_decoder_ui            # port 8080
./build/can_decoder_ui 9090       # custom port

# Windows (Visual Studio build)
build\Release\can_decoder_ui.exe

# Windows (MinGW build)
build\can_decoder_ui.exe
```

Then open `http://localhost:8080` in a browser:

1. the page loads `index.html` (+ `style.css` / `app.js`) from the
   `web/` folder copied next to the executable,
2. a `/health` check shows a clear “Connected to decoder server” or
   “cannot reach the decoder server” banner (never a silent blank page),
3. choose a `.dbc` file and a `.asc` file and press **Decode** —
   the request is a `multipart/form-data` POST to `/decode`,
4. the server runs the exact same decode pipeline as the CLI
   (DBCParser → ASCParser → CompatibilityValidator → Decoder →
   OutputWriter) and returns the CSV,
5. results are rendered as a table and can be downloaded as
   `output.csv`, with the run summary shown above the table.

Stop the server with **Ctrl+C**.

---

## Platform abstraction (the UI HTTP layer only)

The UI uses a deliberately small HTTP server, `MiniHttpServer`
(`include/UiHttpServer.h` + `src/UiHttpServer.cpp`), instead of a
third-party networking library.

* It implements only what the front-end needs: one static mount point
  (`web/`), `GET /health`, and `POST /decode` with
  `multipart/form-data` parsing (the DBC + ASC file upload).
* All OS differences are isolated in a short socket-helper block at the
  top of `src/UiHttpServer.cpp`:
  * **Windows** — `winsock2.h`/`ws2tcpip.h`, `WSAStartup()/WSACleanup()`,
    `SOCKET`, `closesocket()`, `recv()/send()`, linked with `ws2_32`.
  * **Linux/other** — `<sys/socket.h>` etc., `int` sockets, `close()`,
    `recv()/send()`.
  * Everything above that block is shared, portable C++11.
* Each incoming connection is served on its own `std::thread` (the
  accept loop never blocks). Threading is real `std::thread`/`std::mutex`
  support pulled in via CMake `find_package(Threads)` — no fake fixes.
* The decoder core and the front-end are untouched by this
  abstraction; only the HTTP server behind the UI was replaced.

## Known limitations

* The old standalone MinGW 6.3.0 at `C:\MinGW` cannot build the UI
  (its bundled headers predate the Windows 10 SDK). The decoder CLI
  and tests still compile there; for `can_decoder_ui` use a modern
  compiler (MSVC 2019+, or MinGW-w64 GCC 8+).
* `MiniHttpServer` is intentionally tiny: one request per connection,
  no TLS, no WebSockets, no chunked transfer encoding. That is all a
  localhost-only POC UI needs.
* Compatibility validation is heuristic (unchanged from the original
  design) — it cannot mathematically prove a DBC is correct.