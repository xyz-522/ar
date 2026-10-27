[简体中文](README.zh-CN.md) | English

# ar

`ar` is a Windows command-line utility that copies files and directories into timestamped archive folders. It can reuse the latest matching archive folder or create a new one, and can optionally remove sources after a successful archive operation.

## Features

- Archive one or more source files or directories to one or more archive roots.
- Match existing archive folders using a supported `strftime`-style format.
- Create a new timestamped archive folder with `-new`.
- With `-move`, remove each source only after all archive roots are resolved and all copies of that source succeed.
- Show per-file copy and removal details with `-v`.
- Confirm operations interactively before making filesystem changes.
- Treat option names case-insensitively.

## Requirements

- Windows x64
- [xmake](https://xmake.io/) 2.8.9 or later
- LLVM/Clang C++ compiler

The project is configured for C++23 and uses xmake's LLVM toolchain.

## Build

From the repository root:

```powershell
xmake
```

To build only the executable target:

```powershell
xmake build main
```

The generated executable is named `ar.exe`.

## Usage

```text
ar -ar <archive-dir>... -p <source>... [options]
```

| Option | Description |
| --- | --- |
| `-ar <path>` | Archive root directory. Repeat to use multiple roots. |
| `-p <path>` | Source file or directory. Repeat to archive multiple sources. |
| `-f <format>` | Supported `strftime`-style archive folder format. Defaults to `ARCHIVE_%Y%m%dYMD_%H%M%SHMS`. |
| `-new` | Create a new archive folder under each archive root. |
| `-move` | Remove each successfully archived source after all requested archive targets have been resolved. |
| `-v` | Print a message for each successful copy and source removal. |
| `-h` | Print help and ignore all other arguments. |

Option names are case-insensitive; path and format values retain their original case.

### Examples

Copy a directory into the latest matching archive folder:

```powershell
.\ar.exe -ar "D:\Archives" -p "D:\Work\Reports"
```

Create a new archive folder using a custom format and show detailed output:

```powershell
.\ar.exe -ar "D:\Archives" -p "D:\Work\Reports" -f "ARCHIVE_%Y%m%d" -new -v
```

Archive multiple sources to multiple roots, then remove each source whose copies to all targets succeed:

```powershell
.\ar.exe -ar "D:\Archives" "E:\Backup" -p "D:\Work\report.txt" "D:\Work\images" -move
```

Display help regardless of other supplied arguments:

```powershell
.\ar.exe -h -this-option-is-ignored
```

## Confirmation and behavior

Before resolving archive targets or changing the filesystem, the program asks for confirmation. Enter the exact uppercase text `YES` to continue; any other input cancels the operation.

Without `-new`, each archive root uses its lexicographically greatest child directory whose name matches the supplied format. With `-new`, a child directory named from the current local time is created; an existing name is not reused. Only the `strftime` directives implemented by the program are supported; unsupported directives are reported as errors.

Copies are recursive. The program skips duplicate source and archive-root paths, and refuses to copy a directory into itself or one of its descendants. With `-move`, a source is removed only if all archive roots were resolved and every copy of that source succeeded. A copy failure for another source does not prevent a fully copied source from being removed.

## Development

See [AGENTS.md](AGENTS.md) for project architecture, coding conventions, and validation commands.
