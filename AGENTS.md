# Project Guidelines

## Project Structure

- `archive/` contains archive operations and shared CLI implementations.
- `arg_parse_cpp/` contains the reusable argument parser.
- `main_ar/`, `main_arls/`, and `main_arstat/` define the `ar`, `arls`, and `arstat` executable entry points.
- Keep parser behavior in `arg_parse_cpp`; keep archive-specific behavior in `archive`.

## Implementation Conventions

- Use C++23 and follow `.clang-format`.
- Treat option names case-insensitively while preserving path and format value case.
- Require the exact input `YES` before filesystem changes.
- Handle filesystem errors with `std::error_code` and the existing user-facing warning conventions.

## Build and Checks

- Target Windows x64 with the LLVM/Clang toolchain configured by xmake.
- Build all targets with `xmake`, or build one executable with `xmake build main_ar`, `xmake build main_arls`, or `xmake build main_arstat`.
- Run this focused syntax check for `archive.cpp` when changing the archive implementation:

  ```powershell
  clang++ -fsyntax-only -Qunused-arguments -m64 -std=c++23 -Iarchive\public -Iarg_parse_cpp\public -fexceptions -fcxx-exceptions -finput-charset=UTF-8 -fexec-charset=UTF-8 -DNDEBUG archive\private\archive.cpp
  ```

- The project currently has no configured test target.
