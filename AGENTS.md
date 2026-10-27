# Project Guidelines

## Architecture

- `archive/` implements the archive CLI and filesystem operations.
- `arg_parse_cpp/` provides the reusable argument parser.
- `main/` contains the executable entry point; the binary target is named `ar`.
- Keep reusable parser behavior in `arg_parse_cpp` and archive-specific behavior in `archive`.

## Code Style

- Use C++23 and follow the repository's `.clang-format` configuration.
- Keep option names case-insensitive while preserving the original case of path and format values.
- Preserve the explicit confirmation requirement before filesystem changes; only the exact input `YES` proceeds.
- Use the existing `std::error_code` handling and user-facing warning conventions for filesystem operations.

## Build and Validation

- The project targets Windows x64 and uses the LLVM/Clang toolchain through xmake.
- Build all targets with `xmake`, or build the executable target with `xmake build main`.
- Run a focused syntax check for the archive implementation with:

  ```powershell
  clang++ -fsyntax-only -Qunused-arguments -m64 -std=c++23 -Iarchive\public -Iarg_parse_cpp\public -fexceptions -fcxx-exceptions -finput-charset=UTF-8 -fexec-charset=UTF-8 -DNDEBUG archive\private\archive.cpp
  ```

- No test target is currently configured in the project.
