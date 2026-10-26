#include "archive.h"
#include "standard_arg_parser.h"

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace
{
    namespace fs = std::filesystem;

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
        for (std::size_t i = 0; i < format.size(); ++i)
        {
            if (format[i] != '%')
            {
                append_regex_literal(expression, format[i]);
                continue;
            }

            if (++i == format.size())
            {
                return false;
            }

            if (format[i] == '%')
            {
                append_regex_literal(expression, '%');
                continue;
            }

            if (format[i] == 'E' || format[i] == 'O')
            {
                // E and O are strftime modifiers; the following character is
                // the actual conversion directive.
                if (++i == format.size())
                {
                    return false;
                }
            }

            const std::string pattern = directive_pattern(format[i]);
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
        return !name.empty() && name != "." && name != ".." &&
               !path.has_parent_path() && path.filename() == path &&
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

    struct archive_target
    {
        fs::path directory;
    };

    // Resolve one destination for each -ar root. In -new mode create a child;
    // otherwise choose the lexicographically greatest matching child directory.
    std::vector<archive_target> find_archive_targets(
        const std::vector<std::string>& archive_directories,
        const std::regex& format_regex,
        const std::string& format,
        bool create_new,
        bool& all_found)
    {
        std::vector<archive_target> targets;
        all_found = true;
        std::string new_name;
        // Use one timestamp for all roots so repeated -ar options receive the
        // same archive name even if processing crosses a clock boundary.
        if (create_new && !make_archive_name(format, new_name))
        {
            std::cerr << "Error: could not create an archive directory name from -f.\n";
            all_found = false;
            return targets;
        }

        for (const std::string& archive_directory : archive_directories)
        {
            const fs::path root(archive_directory);
            std::error_code error;
            if (!fs::is_directory(root, error))
            {
                std::cerr << "Warning: archive directory does not exist or is not a directory: "
                          << root.string() << '\n';
                all_found = false;
                continue;
            }

            if (create_new)
            {
                const fs::path target = root / new_name;
                error.clear();
                // Do not silently reuse an existing directory: -new asks for
                // a newly created archive destination.
                if (!fs::create_directory(target, error))
                {
                    std::cerr << "Warning: could not create archive directory "
                              << target.string();
                    if (error)
                    {
                        std::cerr << ": " << error.message();
                    }
                    else
                    {
                        std::cerr << ": it already exists";
                    }
                    std::cerr << '\n';
                    all_found = false;
                    continue;
                }

                targets.push_back({target});
                continue;
            }

            std::vector<std::string> matching_names;
            error.clear();
            fs::directory_iterator iterator(root, error);
            const fs::directory_iterator end;
            if (error)
            {
                std::cerr << "Warning: could not list archive directory "
                          << root.string() << ": " << error.message() << '\n';
                all_found = false;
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
                std::cerr << "Warning: could not fully list archive directory "
                          << root.string() << ": " << error.message() << '\n';
                all_found = false;
                continue;
            }

            if (matching_names.empty())
            {
                std::cerr << "Warning: no archive directory matching -f was found in "
                          << root.string() << '\n';
                all_found = false;
                continue;
            }

            // Sort names rather than timestamps as specified by the CLI
            // contract; zero-padded time formats sort chronologically.
            std::sort(matching_names.begin(), matching_names.end());
            targets.push_back({root / matching_names.back()});
        }

        return targets;
    }

    struct source_path
    {
        fs::path path;
        std::string display_name;
        // Set false if any destination failed, preventing -move from deleting
        // a source that was not fully archived.
        bool archived = true;
    };
}

namespace archive
{
    // Parse CLI arguments, resolve valid sources and archive roots, then copy
    // each source to every selected destination. -move removes sources only
    // after all destinations have been successfully populated.
    int archive_cli(int argc, char** argv)
    {
        // The parser expects arguments without the executable name.
        std::vector<std::string> tokens;
        tokens.reserve(argc > 1 ? static_cast<std::size_t>(argc - 1) : 0);
        for (int i = 1; i < argc; ++i)
        {
            tokens.emplace_back(argv[i]);
        }

        arg_parse_cpp::standard_arg_parser parser;
        parser.parse(tokens);

        if (!parser.has("-ar") || parser.get("-ar").empty() ||
            !parser.has("-p") || parser.get("-p").empty())
        {
            std::cerr << "Error: -ar and -p must each have at least one path.\n";
            return 1;
        }

        // An omitted or empty -f selects the documented default. Since the
        // parser stores multiple values, reject ambiguous format arguments.
        std::string format = default_format;
        if (parser.has("-f") && !parser.get("-f").empty() &&
            !parser.get("-f").front().empty())
        {
            if (parser.get("-f").size() > 1)
            {
                std::cerr << "Error: -f accepts only one format string.\n";
                return 1;
            }
            format = parser.get("-f").front();
        }
        else if (parser.has("-f") && parser.get("-f").size() > 1)
        {
            std::cerr << "Error: -f accepts only one format string.\n";
            return 1;
        }

        std::regex format_regex;
        if (!make_format_regex(format, format_regex))
        {
            std::cerr << "Error: -f contains an unsupported or invalid strftime directive.\n";
            return 1;
        }

        // Canonical paths allow aliases (for example, relative and absolute
        // spellings) of the same filesystem object to be detected.
        std::vector<source_path> sources;
        for (const std::string& name : parser.get("-p"))
        {
            const fs::path path(name);
            std::error_code error;
            if (!fs::exists(path, error) || error)
            {
                std::cerr << "Warning: source path does not exist: " << name << '\n';
                continue;
            }

            const fs::path canonical_path = fs::canonical(path, error);
            if (error)
            {
                std::cerr << "Warning: could not resolve source path " << name
                          << ": " << error.message() << '\n';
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
                std::cout << "Info: duplicate source path skipped: " << name << '\n';
                continue;
            }

            // Destination names are based on the final component of each
            // source path; paths without one cannot be archived this way.
            if (canonical_path.filename().empty())
            {
                std::cerr << "Warning: source path has no filename and was skipped: "
                          << name << '\n';
                continue;
            }
            sources.push_back({canonical_path, name, true});
        }

        if (sources.empty())
        {
            std::cerr << "Warning: no valid source paths to archive.\n";
            return 1;
        }

        // Resolve targets before copying so a missing root or matching folder
        // can be reported and skipped without creating the archive root.
        bool all_targets_found = false;
        const std::vector<archive_target> targets = find_archive_targets(
            parser.get("-ar"), format_regex, format, parser.has("-new"), all_targets_found);
        if (targets.empty())
        {
            return 1;
        }

        // Copy recursively so both files and directory trees can be archived.
        // Refuse to copy a directory into itself or one of its descendants,
        // which would otherwise recurse as the destination grows.
        for (source_path& source : sources)
        {
            for (const archive_target& target : targets)
            {
                const fs::path destination = target.directory / source.path.filename();
                std::error_code error;
                if (fs::is_directory(source.path, error) &&
                    is_within_directory(target.directory, source.path))
                {
                    std::cerr << "Warning: archive destination is inside source directory: "
                              << target.directory.string() << '\n';
                    source.archived = false;
                    continue;
                }

                error.clear();
                if (fs::exists(destination, error) || error)
                {
                    std::cerr << "Warning: destination already exists or cannot be checked: "
                              << destination.string() << '\n';
                    source.archived = false;
                    continue;
                }

                error.clear();
                fs::copy(source.path, destination, fs::copy_options::recursive, error);
                if (error)
                {
                    std::cerr << "Warning: could not archive " << source.display_name
                              << " to " << destination.string() << ": "
                              << error.message() << '\n';
                    source.archived = false;
                }
            }
        }

        // Treat -move as "copy all, then remove": preserve every source unless
        // all requested archive roots yielded a target and its copies succeed.
        if (parser.has("-move") && all_targets_found)
        {
            // A skipped or failed source makes the command report an unsuccessful
            // result even when other paths were archived successfully.
            for (const source_path& source : sources)
            {
                if (!source.archived)
                {
                    continue;
                }

                std::error_code error;
                fs::remove_all(source.path, error);
                if (error)
                {
                    std::cerr << "Warning: archived but could not remove source "
                              << source.display_name << ": " << error.message() << '\n';
                    all_targets_found = false;
                }
            }
        }

        for (const source_path& source : sources)
        {
            if (!source.archived)
            {
                all_targets_found = false;
            }
        }
        return all_targets_found ? 0 : 1;
    }
} // namespace archive
