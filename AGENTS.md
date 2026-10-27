# Project Guidelines

## Architecture

- `archive/` implements archive operations and the shared CLI functionality.
- `arg_parse_cpp/` provides the reusable argument parser.
- `main_ar/`, `main_arls/`, and `main_arstat/` define the `ar`, `arls`, and `arstat` executable entry points.
- Keep parser behavior in `arg_parse_cpp` and archive-specific behavior in `archive`.

## Code Style and Conventions

- Use C++23 and follow `.clang-format`.
- Option names are case-insensitive; preserve the original case of path and format values.
- Require the exact input `YES` before making filesystem changes.
- Use `std::error_code` and the existing user-facing warning conventions for filesystem operations.

## Build and Validation

- The project uses the LLVM/Clang toolchain through xmake and targets Windows, macOS, and Linux.
- Run `xmake` to build all targets, or build an executable with `xmake build main_ar`, `xmake build main_arls`, or `xmake build main_arstat`.
- Run the focused syntax check for the archive implementation (PowerShell):

  ```powershell
  clang++ -fsyntax-only -Qunused-arguments -m64 -std=c++23 -Iarchive\public -Iarg_parse_cpp\public -fexceptions -fcxx-exceptions -finput-charset=UTF-8 -fexec-charset=UTF-8 -DNDEBUG archive\private\archive.cpp
  ```

- No test target is currently configured.
