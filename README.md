[简体中文](README.zh-CN.md) | English

# ar

`ar` is a Windows command-line utility for copying files and directories into timestamped archive folders. It can reuse the latest matching folder or create a new one, and can optionally remove sources after a successful archive operation.

## Features

- Archive multiple files or directories to multiple archive roots.
- Match archive folders with supported `strftime`-style formats.
- Create a new timestamped folder with `-new`.
- Remove sources with `-move` only after all requested copies of each source succeed.
- List matching archive folders with `arls` and summarize their contents with `arstat`.
- Require interactive confirmation before filesystem changes.

## Requirements

- Windows x64
- [xmake](https://xmake.io/) 2.8.9 or later
- LLVM/Clang C++ compiler

The project uses C++23 and xmake's LLVM toolchain.

## Build

Build all targets from the repository root:

```powershell
xmake
```

Or build individual executable targets:

```powershell
xmake build main_ar
xmake build main_arls
xmake build main_arstat
```

The targets produce `ar.exe`, `arls.exe`, and `arstat.exe`. Run the following examples from the directory containing the built executables.

## `ar` — archive files

```text
ar -ar <archive-dir>... [-p <source>...] [options]
```

Without `-p`, `ar` only resolves or creates archive target folders. When sources are provided, they are copied to the selected targets.

| Option | Description |
| --- | --- |
| `-ar <path>` | Archive root directory. Repeat to use multiple roots. |
| `-p <path>` | Source file or directory. Repeat to archive multiple sources; optional. |
| `-f <format>` | Supported `strftime`-style archive folder format. Defaults to `ARCHIVE_%Y%m%dYMD_%H%M%SHMS`. |
| `-new` | Create a new archive folder under each archive root. |
| `-move` | Remove each successfully archived source after all requested archive targets are resolved. |
| `-v` | Print a message for each successful copy and source removal. |
| `-h` | Print help and ignore all other arguments. |

Option names are case-insensitive; path and format values retain their original case.

Examples:

```powershell
# Copy a directory into the latest matching archive folder.
.\ar.exe -ar "D:\Archives" -p "D:\Work\Reports"

# Create a new folder with a custom format and show detailed output.
.\ar.exe -ar "D:\Archives" -p "D:\Work\Reports" -f "ARCHIVE_%Y%m%d" -new -v

# Archive multiple sources to multiple roots, then remove fully copied sources.
.\ar.exe -ar "D:\Archives" "E:\Backup" -p "D:\Work\report.txt" "D:\Work\images" -move
```

## `arls` — list archive folders

`arls` lists matching direct child directories. The same functionality is exposed as `archive::archive_ls_cli` in [`archive/public/archive_ls.h`](archive/public/archive_ls.h).

```powershell
.\arls.exe -ar "D:\Archives" -f "ARCHIVE_%Y%m%d"
```

| Option | Description |
| --- | --- |
| `-ar <path>` | Directory to search; repeatable. Only direct child directories are checked. |
| `-o <value>` | `all` prints all results; a positive integer limits output; `c` or `count` prints only the number of matches. Defaults to `all`; values at or below zero print nothing. |
| `-t <type>` | `base` prints directory names, `abs` absolute paths, and `relative` paths relative to the current working directory. Defaults to `base`. |
| `-sep <string>` | Separator between paths; defaults to a newline. |
| `-sort <order>` | `asc` sorts ascending and `desc` descending alphabetically. Defaults to `asc`. |
| `-f <format>` | `strftime`-style format used to match archive directory names; defaults to the archive CLI's format. |
| `-h` | Print help and ignore all other arguments. |

## `arstat` — summarize archive contents

`arstat` reports file counts and sizes for matching archive directories, grouped by lowercase file extension. By default it scans only each matched directory and its immediate entries; pass `-r` to include descendants recursively. Extensionless files are grouped as `noextension`; directories are grouped as `directory`. This functionality is also exposed as `archive::archive_stat_cli` in [`archive/public/archive_stat.h`](archive/public/archive_stat.h).

```powershell
.\arstat.exe -ar "D:\Archives" -o all
```

| Option | Description |
| --- | --- |
| `-ar <path>` | Archive root directory to search; repeatable. |
| `-r` | Recursively inspect directories inside each matching archive folder. |
| `-sizeu <unit>` | Size display unit: `auto`, `B`, `KB`, `MB`, `GB`, `TB`, `PB`, or `EB`. Defaults to `auto`; units use binary (1024-based) scaling. |
| `-o <value>` | Number of archive results, `all`, `c`, or `count`. Defaults to `1`; values at or below zero print nothing. |
| `-f <format>` | `strftime`-style format used to match archive directory names; defaults to the archive CLI's format. |
| `-h` | Print help and ignore all other arguments. |

By default, `arstat` selects the last matching archive directories in ascending path order. Count mode prints only the number of matching archive paths. Reports show file and directory counts, total file size, and per-type count and size shares. Count shares use the total number of files and directories; size shares use the total file size. Directories have no file size and contribute zero to size shares.

## Archive behavior (`ar`)

- Before resolving archive targets or changing the filesystem, `ar` asks for confirmation. Enter the exact uppercase text `YES` to continue; any other input cancels the operation. The read-only `arls` and `arstat` commands do not prompt for confirmation.
- Without `-new`, each archive root uses its lexicographically greatest child directory whose name matches the supplied format. With `-new`, a child directory named from the current local time is created; an existing name is not reused.
- The `-f` option accepts only the `strftime` directives implemented by the program; unsupported directives are reported as errors.
- Copies are recursive. Duplicate source and archive-root paths are skipped, and copying a directory into itself or one of its descendants is refused.
- With `-move`, a source is removed only if all archive roots were resolved and every copy of that source succeeded. A copy failure for another source does not prevent a fully copied source from being removed.

## Development

See [`AGENTS.md`](AGENTS.md) for project architecture, coding conventions, and validation commands.
