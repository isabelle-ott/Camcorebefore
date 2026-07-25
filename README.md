# CamCore

CamCore is a C++17 project for building and validating a bounded Linux camera
capture and multimedia runtime.

## Build And Test

The first configuration downloads GoogleTest through CMake `FetchContent`.
Run the following commands from the repository root:

```bash
cmake -S . -B build-ninja -G Ninja -DBUILD_TESTING=ON
cmake --build build-ninja
ctest --test-dir build-ninja --output-on-failure
```

The root `Makefile` provides shortcuts for the same workflow:

- `make` configures and builds the project.
- `make test` configures, builds, and runs the tests.
- `make clean` removes compiled targets from `build-ninja`.
- `make help` lists the available shortcuts.

## Doctor Contract

The versioned JSON fields and probe status semantics are documented in
[`docs/doctor_contract.md`](docs/doctor_contract.md). Tests enforce the required
field names, field types, and allowed probe status values.
