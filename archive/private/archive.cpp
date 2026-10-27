#include "archive.h"
#include "output.h"
#include "standard_arg_parser.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
using archive::output;
namespace fs = std::filesystem;

#pragma region helper declarations

struct source_path
{
    fs::path path;
    std::string display_name;
    // Set false if any destination failed, preventing -move from deleting
    // a source that was not fully archived.
    bool archived = true;
};

struct archive_target
{
    fs::path directory;
};

void append_regex_literal(std::string& expression, char ch);
std::string directive_pattern(char directive);
bool make_format_regex(const std::string& format, std::regex& result);
bool make_archive_name(const std::string& format, std::string& name);

bool is_within_directory(const fs::path& candidate, const fs::path& directory);

std::string to_lower(const std::string& value);

void print_help();

void parse_arguments(int argc, char** argv, arg_parse_cpp::arg_parser& parser);
bool resolve_args(const arg_parse_cpp::arg_parser& parser, std::string& format);
bool confirm_operation(bool move_sources, bool has_sources);
std::vector<source_path> resolve_source(const std::vector<std::string>& source_names);
bool resolve_target(const std::vector<std::string>& archive_directories, const std::string& format, bool create_new,
                    std::vector<archive_target>& result_targets, bool& all_targets_resolved);

void perform_copy(std::vector<source_path>& sources, const std::vector<archive_target>& targets, bool verbose);
void perform_rm(const std::vector<source_path>& sources, bool& operation_succeeded, bool verbose);

#pragma endregion

} // namespace

namespace archive
{
// Parse CLI arguments, resolve valid sources and archive roots, then copy
// each source to every selected destination. -move removes sources only
// after all destinations have been successfully populated.
int archive_cli(int argc, char** argv)
{
    arg_parse_cpp::standard_arg_parser parser;
    parse_arguments(argc, argv, parser);
    if (parser.has("-h"))
    {
        print_help();
        return 0;
    }

    std::string format;
    if (!resolve_args(parser, format))
    {
        return 1;
    }

    const std::vector<std::string> no_source_names;
    const std::vector<std::string>& source_names = parser.has("-p") ? parser.get("-p") : no_source_names;
    std::vector<source_path> sources = resolve_source(source_names);

    if (!confirm_operation(parser.has("-move"), !sources.empty()))
    {
        return 1;
    }

    // Resolve targets before copying so a missing root or matching folder
    // can be reported and skipped without creating the archive root.
    bool all_targets_resolved = false;
    std::vector<archive_target> targets;
    if (!resolve_target(parser.get("-ar"), format, parser.has("-new"), targets, all_targets_resolved))
    {
        return 1;
    }
    bool operation_succeeded = all_targets_resolved;

    // Success state is stored in source.archived.
    perform_copy(sources, targets, parser.has("-v"));

    // Remove sources only after every requested archive root was resolved.
    if (parser.has("-move"))
    {
        if (all_targets_resolved)
        {
            // Remove source if source.archived marked as true.
            perform_rm(sources, operation_succeeded, parser.has("-v"));
        }
        else
        {
            output::print_info("source removal skipped because not all archive target directories were resolved.\n");
        }
    }

    // rm may be skipped, so always check for single source path failure.
    for (const source_path& source : sources)
    {
        if (!source.archived)
        {
            operation_succeeded = false;
        }
    }

    output::print_info(operation_succeeded ? "Operation completed without errors.\n"
                                          : "Operation completed with errors.\n");
    return operation_succeeded ? 0 : 1;
}
} // namespace archive

namespace
{

std::string to_lower(const std::string& value)
{
    std::string result = value;
    // Only option names are passed here; paths and format values retain their casing.
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return result;
}

void print_help()
{
    output::print_bare("Usage: ar -ar <archive-dir>... [-p <source>...] [options]\n"
                       "Options:\n"
                       "  -ar <path>    Archive root directory (repeatable)\n"
                       "  -p <path>     Source file or directory (repeatable; optional values)\n"
                       "  -f <format>   strftime format for archive directories\n"
                       "  -new          Create a new archive directory\n"
                       "  -move         Remove sources after successful archiving\n"
                       "  -v            Show detailed output\n"
                       "  -h            Show this help and ignore all other arguments\n"
                       "\nType uppercase YES at the confirmation prompt to proceed.\n");
}

void parse_arguments(int argc, char** argv, arg_parse_cpp::arg_parser& parser)
{
    std::vector<std::string> tokens;
    tokens.reserve(argc > 1 ? static_cast<std::size_t>(argc - 1) : 0);
    for (int i = 1; i < argc; ++i)
    {
        std::string argument(argv[i]);
        if (parser.is_key(argument))
        {
            argument = to_lower(argument);
        }
        tokens.push_back(std::move(argument));
    }
    parser.parse(tokens);
}

bool confirm_operation(bool move_sources, bool has_sources)
{
    if (has_sources)
    {
        output::print_bare("This operation will archive the specified sources");
        if (move_sources)
        {
            output::print_bare(" and remove successfully archived sources");
        }
    }
    else
    {
        output::print_bare("This operation will create or resolve the archive target directories");
    }
    output::print_bare(".\nType YES to continue: ");
    std::cout << std::flush;

    std::string confirmation;
    if (!std::getline(std::cin, confirmation) || confirmation != "YES")
    {
        output::print_info("Operation cancelled.\n");
        return false;
    }
    return true;
}

#pragma region path and formats

constexpr char default_format[] = "ARCHIVE_%Y%m%dYMD_%H%M%SHMS";

// Append a literal filename character, escaping it if it has regex meaning.
void append_regex_literal(std::string& expression, char ch)
{
    constexpr char regex_special[] = R"(\.^$|()[]{}*+?)";
    if (std::string(regex_special).find(ch) != std::string::npos)
    {
        expression += '\\';
    }
    expression += ch;
}

// Map a supported strftime directive to the text shape it produces.
// The pattern is used to recognize existing archive directory names.
std::string directive_pattern(char directive)
{
    switch (directive)
    {
    case 'C':
    case 'd':
    case 'H':
    case 'I':
    case 'm':
    case 'M':
    case 'S':
    case 'U':
    case 'W':
    case 'V':
    case 'y':
        return "[0-9]{2}";
    case 'e':
        return "[ 0-9][0-9]";
    case 'w':
    case 'u':
        return "[0-9]";
    case 'j':
        return "[0-9]{3}";
    case 'Y':
    case 'G':
        return "[0-9]{4,}";
    case 'F':
        return "[0-9]{4}-[0-9]{2}-[0-9]{2}";
    case 'T':
        return "[0-9]{2}:[0-9]{2}:[0-9]{2}";
    case 'R':
        return "[0-9]{2}:[0-9]{2}";
    case 'D':
        return "[0-9]{2}/[0-9]{2}/[0-9]{2}";
    case 'a':
    case 'A':
    case 'b':
    case 'B':
    case 'h':
    case 'p':
    case 'Z':
        return "[A-Za-z]+";
    case 'z':
        return "(Z|[+-][0-9]{4})";
    case 's':
        return "[0-9]+";
    case 'n':
    case 't':
        return "[[:space:]]";
    case 'c':
    case 'x':
    case 'X':
    case 'r':
        return "[^/\\\\<>:\"|?*]+?";
    default:
        return {};
    }
}

// Convert a strftime format into a fully anchored regex so only directory
// names matching the entire requested format are considered archives.
bool make_format_regex(const std::string& format, std::regex& result)
{
    std::string expression = "^";
    std::size_t i = 0;
    char last_char = '\0';
    char current_char = '\0';
    while (i < format.size())
    {
        last_char = current_char;
        current_char = format[i++];
        if (current_char != '%')
        {
            append_regex_literal(expression, current_char);
            continue;
        }

        if (i == format.size())
        {
            return false;
        }

        last_char = current_char;
        current_char = format[i++];
        if (last_char == '%' && current_char == '%')
        {
            append_regex_literal(expression, '%');
            continue;
        }

        if (current_char == 'E' || current_char == 'O')
        {
            // E and O are strftime modifiers; the following character is
            // the actual conversion directive.
            last_char = current_char;
            if (i == format.size())
            {
                return false;
            }
            current_char = format[i++];
        }

        const std::string pattern = directive_pattern(current_char);
        if (pattern.empty())
        {
            return false;
        }
        expression += pattern;
    }

    expression += '$';
    try
    {
        result = std::regex(expression, std::regex::ECMAScript);
    }
    catch (const std::regex_error&)
    {
        return false;
    }
    return true;
}

// Format the current local time as one safe child directory name.
bool make_archive_name(const std::string& format, std::string& name)
{
    const std::time_t now = std::time(nullptr);
    std::tm local_time{};
    if (localtime_s(&local_time, &now) != 0)
    {
        return false;
    }

    std::ostringstream stream;
    stream << std::put_time(&local_time, format.c_str());
    if (!stream)
    {
        return false;
    }
    name = stream.str();

    // A format is user supplied; reject paths and Windows-invalid filename
    // characters so it cannot escape the selected archive root.
    const fs::path path(name);
    return !name.empty() && name != "." && name != ".." && !path.has_parent_path() && path.filename() == path &&
           name.find_first_of("<>:\"|?*") == std::string::npos;
}

// Return whether candidate is directory itself or one of its descendants.
bool is_within_directory(const fs::path& candidate, const fs::path& directory)
{
    std::error_code error;
    const fs::path relative = fs::relative(candidate, directory, error);
    if (error)
    {
        return false;
    }
    const auto first = relative.begin();
    return first == relative.end() || *first != "..";
}

#pragma endregion

#pragma region arg parsing
bool resolve_args(const arg_parse_cpp::arg_parser& parser, std::string& format)
{
    if (!parser.has("-ar") || parser.get("-ar").empty())
    {
        output::print_error("-ar must have at least one path.\n");
        return false;
    }

    format = default_format;
    if (parser.has("-f") && !parser.get("-f").empty() && !parser.get("-f").front().empty())
    {
        if (parser.get("-f").size() > 1)
        {
            output::print_error("-f accepts only one format string.\n");
            return false;
        }
        format = parser.get("-f").front();
    }
    else if (parser.has("-f") && parser.get("-f").size() > 1)
    {
        output::print_error("-f accepts only one format string.\n");
        return false;
    }

    return true;
}

#pragma endregion

#pragma region source path

std::vector<source_path> resolve_source(const std::vector<std::string>& source_names)
{
    std::vector<source_path> sources;
    for (const std::string& name : source_names)
    {
        const fs::path path(name);
        std::error_code error;
        if (!fs::exists(path, error) || error)
        {
            output::print_warning("source path does not exist: " + name + '\n');
            continue;
        }

        const fs::path canonical_path = fs::canonical(path, error);
        if (error)
        {
            output::print_warning("could not resolve source path " + name + ": " + error.message() + '\n');
            continue;
        }

        bool duplicate = false;
        for (const source_path& existing : sources)
        {
            error.clear();
            if (fs::equivalent(canonical_path, existing.path, error) && !error)
            {
                duplicate = true;
                break;
            }
        }
        if (duplicate)
        {
            output::print_info("duplicate source path skipped: " + name + '\n');
            continue;
        }

        // Destination names are based on the final component of each
        // source path; paths without one cannot be archived this way.
        if (canonical_path.filename().empty())
        {
            output::print_warning("source path has no filename and was skipped: " + name + '\n');
            continue;
        }
        sources.push_back({canonical_path, name, true});
    }

    if (sources.empty())
    {
        output::print_info("no valid source paths; proceeding with archive target creation only.\n");
    }
    return sources;
}

#pragma endregion

#pragma region archive target

// Resolve one destination for each -ar root. In -new mode create a child;
// otherwise choose the lexicographically greatest matching child directory.
bool resolve_target(const std::vector<std::string>& archive_directories, const std::string& format, bool create_new,
                    std::vector<archive_target>& result_targets, bool& all_targets_resolved)
{
    // === MAKE FORMAT REGEX ===
    result_targets.clear();
    all_targets_resolved = true;
    std::regex format_regex;
    if (!make_format_regex(format, format_regex))
    {
        output::print_error("-f contains an unsupported or invalid strftime directive.\n");
        all_targets_resolved = false;
        return false;
    }

    // === CREATE NEW FOLDER IF REQUESTED ===
    std::string new_name;
    // Use one timestamp for all roots so repeated -ar options receive the
    // same archive name even if processing crosses a clock boundary.
    if (create_new && !make_archive_name(format, new_name))
    {
        output::print_error("could not create an archive directory name from -f.\n");
        all_targets_resolved = false;
        return false;
    }

    std::vector<fs::path> canonical_archive_directories;
    for (const std::string& archive_directory : archive_directories)
    {
        const fs::path root(archive_directory);
        std::error_code error;
        if (!fs::is_directory(root, error))
        {
            output::print_warning("archive directory does not exist or is not a directory: " + root.string() + '\n');
            all_targets_resolved = false;
            continue;
        }

        const fs::path canonical_root = fs::canonical(root, error);
        if (error)
        {
            output::print_warning("could not resolve archive directory " + root.string() + ": " + error.message() +
                                  '\n');
            all_targets_resolved = false;
            continue;
        }

        bool duplicate = false;
        for (const fs::path& existing : canonical_archive_directories)
        {
            error.clear();
            if (fs::equivalent(canonical_root, existing, error) && !error)
            {
                duplicate = true;
                break;
            }
        }
        if (duplicate)
        {
            output::print_info("duplicate archive directory skipped: " + root.string() + '\n');
            continue;
        }
        canonical_archive_directories.push_back(canonical_root);

        if (create_new)
        {
            const fs::path target = root / new_name;
            error.clear();
            // Do not silently reuse an existing directory: -new asks for
            // a newly created archive destination.
            if (!fs::create_directory(target, error))
            {
                std::string warning = "could not create archive directory " + target.string();
                if (error)
                {
                    warning += ": " + error.message();
                }
                else
                {
                    warning += ": it already exists";
                }
                output::print_warning(warning + '\n');
                all_targets_resolved = false;
                continue;
            }

            result_targets.push_back({target});
            continue;
        }

        std::vector<std::string> matching_names;
        error.clear();
        fs::directory_iterator iterator(root, error);
        const fs::directory_iterator end;
        if (error)
        {
            output::print_warning("could not list archive directory " + root.string() + ": " + error.message() +
                                  '\n');
            all_targets_resolved = false;
            continue;
        }

        for (; iterator != end; iterator.increment(error))
        {
            if (error)
            {
                break;
            }
            std::error_code entry_error;
            if (iterator->is_directory(entry_error) && !entry_error)
            {
                const std::string name = iterator->path().filename().string();
                if (std::regex_match(name, format_regex))
                {
                    matching_names.push_back(name);
                }
            }
        }
        if (error)
        {
            output::print_warning("could not fully list archive directory " + root.string() + ": " + error.message() +
                                  '\n');
            all_targets_resolved = false;
            continue;
        }

        if (matching_names.empty())
        {
            output::print_warning("no archive directory matching -f was found in " + root.string() + '\n');
            all_targets_resolved = false;
            continue;
        }

        // Sort names rather than timestamps as specified by the CLI
        // contract; zero-padded time formats sort chronologically.
        std::sort(matching_names.begin(), matching_names.end());
        result_targets.push_back({root / matching_names.back()});
    }

    if (result_targets.empty())
    {
        output::print_error("could not resolve any archive target.\n");
        return false;
    }
    return true;
}

#pragma endregion

#pragma region real filesystem operations

void perform_copy(std::vector<source_path>& sources, const std::vector<archive_target>& targets, bool verbose)
{
    for (source_path& source : sources)
    {
        for (const archive_target& target : targets)
        {
            const fs::path destination = target.directory / source.path.filename();
            std::error_code error;
            if (fs::is_directory(source.path, error) && is_within_directory(target.directory, source.path))
            {
                output::print_warning("archive destination is inside source directory: " +
                                      target.directory.string() + '\n');
                source.archived = false;
                continue;
            }

            error.clear();
            if (fs::exists(destination, error) || error)
            {
                output::print_warning("destination already exists or cannot be checked: " + destination.string() +
                                      '\n');
                source.archived = false;
                continue;
            }

            error.clear();
            fs::copy(source.path, destination, fs::copy_options::recursive, error);
            if (error)
            {
                output::print_warning("could not archive " + source.display_name + " to " + destination.string() +
                                      ": " + error.message() + '\n');
                source.archived = false;
            }
            else if (verbose)
            {
                output::print_info("archived " + source.display_name + " to " + destination.string() + '\n');
            }
        }
    }
}

void perform_rm(const std::vector<source_path>& sources, bool& operation_succeeded, bool verbose)
{
    // A skipped or failed source makes the command report an unsuccessful
    // result even when other paths were archived successfully.
    for (const source_path& source : sources)
    {
        if (!source.archived)
        {
            output::print_info("source not removed because it was not archived to all target directories: " +
                               source.display_name + '\n');
            continue;
        }

        std::error_code error;
        fs::remove_all(source.path, error);
        if (error)
        {
            output::print_warning("archived but could not remove source " + source.display_name + ": " +
                                  error.message() + '\n');
            operation_succeeded = false;
        }
        else if (verbose)
        {
            output::print_info("removed source " + source.display_name + '\n');
        }
    }
}

#pragma endregion

} // namespace
