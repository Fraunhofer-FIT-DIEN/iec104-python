# AGENTS.md — iec104-python

## 🚨 CRITICAL: AVOID THESE MISTAKES
- **Public API Source**: The `.pyi` file is a mirror; the **C++ bindings are the source of truth**: `src/python.cpp` is the entry, each class has its binding file (`*Py.cpp`, see below). Add new public API in C++, then update the `.pyi` stub and regenerate `tests/module_surface.json` (`python tests/test_module_surface.py --update`).
- **Type Stubs**: Any change to a C++ binding signature **MUST** be mirrored in `c104/__init__.pyi`.
- **Build System**: This is CMake + setuptools. Submodules (`depends/`) are **mandatory**; run `git submodule update --init` first.
- **Source Registration**: New C++ files must be added to `c104_SOURCES` in `CMakeLists.txt` for both the module and the `c104_tests` target.
- **Package Name**: The pip package is `c104`, while the repo is `iec104-python`.
- **Standards texts**: `docs/standards/` holds copyrighted IEC/DIN texts for local reference. Never commit it and never quote it at length.
- **Interoperability list**: `docs/source/interoperability.rst` is generated; edit `tests/interoperability.py` and run `python tests/interoperability.py --write`.
- **Type and callback overviews**: `docs/source/python/types.rst` and `callbacks.rst` are generated from the module; after a change of a type, a callback or its docstring edit `tests/doc_tables.py` and run `python tests/doc_tables.py --write`.

## Project Structure & Architecture
The `c104` package wraps `lib60870-C` (+ mbedtls) via pybind11.

| Path | Purpose |
|------|----------|
| `c104/` | Python package: re-exports `_c104` C++ extension and configures logging; `config.py` saves and loads servers and clients as YAML (pure Python, PyYAML optional). A new setting of Server, Client, Connection, Station or Point must be added to the tables at the top of `config.py`. |
| `src/` | C++ core and bindings: `python.cpp` (module entry), `Client`, `Server` (+ `ServerFile.cpp` file transfer), `ProtocolParameters`, `object/` (Station, DataPoint, DateTime, FileInfo, `information/` classes), `transformer/` (codec, type and cause rules), `remote/` (Connection + `ConnectionFile.cpp`, `ConnectionRedundancy.cpp`, TransportSecurity, `message/`), `module/` (GIL, callbacks, threads), `mbedtls/` (settings added to the mbedtls configuration and its mutex functions, mbedtls is built with `MBEDTLS_THREADING_C`). |
| `depends/` | Git submodules: `lib60870`, `mbedtls`, `pybind11`, `catch`. |
| `tests/` | Verification: Python scripts and C++ Catch2 tests. |
| `bin/` | Build & tool scripts (Linux/Windows/Docs). |
| `docs/` | Documentation source (Sphinx/Breathe/Doxygen). |

**Logic Flow**: `Client` $\to$ `Connection` $\to$ `Station` $\to$ `Point`. `Server` $\to$ `Station`.
**GIL**: Handled via `ScopedGilAcquire`/`ScopedGilRelease` in `src/module/`.

**Binding files**: one per class family, registered from `src/python.cpp` via `src/bindings.h`: `ClientPy.cpp`,
`ServerPy.cpp` (also `FileInfo`), `ProtocolParametersPy.cpp`, `enumsPy.cpp`, `numbersPy.cpp`, `object/DataPointPy.cpp`,
`object/DateTimePy.cpp`, `object/InformationPy.cpp`, `object/StationPy.cpp`, `remote/ConnectionPy.cpp`,
`remote/TransportSecurityPy.cpp`, `remote/message/BatchPy.cpp`, `remote/message/IncomingMessagePy.cpp`.

**Planning**: the v3 work follows `V3-INTEGRATION-PLAN.md` in the repository root, a local planning file that is not
versioned; its Progress section lists every ticket with its commit.

## Build & Verification

### Build Commands
- **Submodules**: `git submodule update --init`
- **Linux/Windows (Wheel)**: `python3 -m pip wheel .`
- **Windows (MSVC/Pyd)**: Use `cmake -G "Visual Studio 17 2022" -B cmake-build-release ...`
- **Python Version**: $\ge 3.9, <= 3.15$ (Free-threaded 3.13t supported).

### Testing
- **C++ Tests**: `tests/test_*.cpp`, built as `c104_tests` (Catch2). Run `./c104_tests` from inside the build directory (some tests use relative paths) or via `ctest`. Loopback tests bind fixed ports (mostly 26xxx in C++, 25xxx in Python); give new tests unused ports.
- **Python Tests**: `tests/test_pyi_*.py` (API and loopback per feature), `tests/test_pyi_config.py` (`c104/config.py`, the pure Python module for YAML configuration files; its YAML tests are skipped without PyYAML), `tests/test_interoperability.py` (clause 9 evidence), `tests/test_module_surface.py` (binding surface snapshot), `tests/test_stub_sync.py` (`c104/__init__.pyi` against the compiled module: names, setters, parameters, defaults, types, docstrings), `tests/test_tutorials.py` (runs the scripts of `examples/tutorials`, which the pages in `docs/source/tutorials` include; change script, page and test together), `tests/test_pyi_scenarios.py` (the scenarios of the former hand-run scripts `server.py`, `client.py`, `test.py`, `loop.py`, with checks), plus the older `test_c104.py`. Run all with `python -m unittest discover -s tests -p 'test*.py'`.
- **Sanitizers**: `bin/sanitize-check-wsl.sh <repo> all` (ASan, UBSan, TSan). The full TSan run stops at known lib60870 races (`tls_mbedtls.c`, redundancy groups in `cs104_slave.c`).
- **Coverage**: `bin/coverage-check.sh` (WSL) counts the C++ lines run by `c104_tests` and by the Python suite against the instrumented module together; lambda header lines and pybind11 registration lines (`.def...(`, `&Class::member`) are left out, because gcov counts them as 0 although they run; gate 95 % (`C104_COVERAGE_THRESHOLD`).

## Standards
- **Python**: Black (`line-length=120`), `py39-py315`.
- **C++**: `CMAKE_CXX_STANDARD 20`, clang-format (pre-commit hook).
- **CI**: GitHub Actions $\to$ PyPI (via trusted publishing).
- **License**: GPLv3.
