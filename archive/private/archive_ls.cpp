#include "archive_ls.h"
#include "format_util.h"
#include "output.h"
#include "standard_arg_parser.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iostream>
#include <limits>
#include <regex>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace archive
{

    namespace
    {
        using archive::format_util;
        using archive::output;
        namespace fs = std::filesystem;

        enum class output_type
        {
            all,
            count,
            limited
        };

        struct options
        {
            output_type type = output_type::all;
            std::uint64_t limit = 0;
            std::string path_type = "base";
            std::string separator = "\n";
            bool descending = false;
            std::string format = format_util::default_format;
        };

        struct flush_output
        {
            ~flush_output() { std::cout.flush(); }
        };

        void print_help()
        {
            output::print_bare("Usage: archive_ls -ar <archive-dir>... [options]\n"
                               "Options:\n"
                               "  -ar <path>    Directory to search (repeatable)\n"
                               "  -o <value>    Number of results, all, c, or count (default: all)\n"
                               "  -t <type>     Output type: base, abs, or relative (default: base)\n"
                               "  -sep <text>   Separator between paths (default: newline)\n"
                               "  -sort <order> Sort order: asc or desc (default: asc)\n"
                               "  -f <format>   strftime format for archive directories\n"
                               "  -h            Show this help and ignore all other arguments\n");
        }

        bool is_integer(const std::string& value)
        {
            if (value.empty())
            {
                return false;
            }
            std::size_t index = value.front() == '-' || value.front() == '+' ? 1 : 0;
            if (index == value.size())
            {
                return false;
            }
            for (; index < value.size(); ++index)
            {
                if (value[index] < '0' || value[index] > '9')
                {
                    return false;
                }
            }
            return true;
        }

        std::uint64_t positive_limit(const std::string& value)
        {
            std::size_t index = value.front() == '+' ? 1 : 0;
            std::uint64_t result = 0;
            for (; index < value.size(); ++index)
            {
                const std::uint64_t digit = static_cast<std::uint64_t>(value[index] - '0');
                if (result > (std::numeric_limits<std::uint64_t>::max() - digit) / 10)
                {
                    return std::numeric_limits<std::uint64_t>::max();
                }
                result = result * 10 + digit;
            }
            return result;
        }

        void parse_arguments(int argc, char** argv, arg_parse_cpp::arg_parser& parser)
        {
            std::vector<std::string> tokens;
            tokens.reserve(argc > 1 ? static_cast<std::size_t>(argc - 1) : 0);
            // The parser treats tokens starting with '-' as keys, so preserve negative integers after -o as values.
            bool expects_output_value = false;
            for (int i = 1; i < argc; ++i)
            {
                std::string argument(argv[i]);
                if (parser.is_key(argument) && expects_output_value && is_integer(argument))
                {
                    tokens.push_back(std::move(argument));
                    expects_output_value = false;
                    continue;
                }
                if (parser.is_key(argument))
                {
                    argument = format_util::to_lower(argument);
                    expects_output_value = argument == "-o";
                }
                else
                {
                    expects_output_value = false;
                }
                tokens.push_back(std::move(argument));
            }
            parser.parse(tokens);
        }

        bool get_single_value(const arg_parse_cpp::arg_parser& parser, const std::string& key,
                              const std::string*& value)
        {
            if (!parser.has(key))
            {
                return true;
            }
            const std::vector<std::string>& values = parser.get(key);
            if (values.size() != 1)
            {
                output::print_error(key + " accepts exactly one value.\n");
                return false;
            }
            value = &values.front();
            return true;
        }

        bool resolve_options(const arg_parse_cpp::arg_parser& parser, options& result,
                            const std::vector<std::string>*& archive_directories)
        {
            if (!parser.has("-ar") || parser.get("-ar").empty())
            {
                output::print_error("-ar must have at least one path.\n");
                return false;
            }
            archive_directories = &parser.get("-ar");

            const std::string* value = nullptr;
            if (!get_single_value(parser, "-o", value))
            {
                return false;
            }
            if (value != nullptr)
            {
                const std::string lowered = format_util::to_lower(*value);
                if (lowered == "all")
                {
                    result.type = output_type::all;
                }
                else if (lowered == "c" || lowered == "count")
                {
                    result.type = output_type::count;
                }
                else
                {
                    if (!is_integer(*value))
                    {
                        output::print_error("-o must be an integer, all, c, or count.\n");
                        return false;
                    }
                    const bool negative = value->front() == '-';
                    result.limit = negative ? 0 : positive_limit(*value);
                    result.type = output_type::limited;
                }
            }

            value = nullptr;
            if (!get_single_value(parser, "-t", value))
            {
                return false;
            }
            if (value != nullptr)
            {
                result.path_type = format_util::to_lower(*value);
                if (result.path_type != "base" && result.path_type != "abs" && result.path_type != "relative")
                {
                    output::print_error("-t must be base, abs, or relative.\n");
                    return false;
                }
            }

            value = nullptr;
            if (!get_single_value(parser, "-sep", value))
            {
                return false;
            }
            if (value != nullptr)
            {
                result.separator = *value;
            }

            value = nullptr;
            if (!get_single_value(parser, "-sort", value))
            {
                return false;
            }
            if (value != nullptr)
            {
                const std::string order = format_util::to_lower(*value);
                if (order != "asc" && order != "desc")
                {
                    output::print_error("-sort must be asc or desc.\n");
                    return false;
                }
                result.descending = order == "desc";
            }

            value = nullptr;
            if (!get_single_value(parser, "-f", value))
            {
                return false;
            }
            if (value != nullptr && !value->empty())
            {
                result.format = *value;
            }
            return true;
        }

        bool collect_archive_paths(const std::vector<std::string>& archive_directories, const options& settings,
                                   std::vector<fs::path>& archive_paths)
        {
            std::regex format_regex;
            if (!format_util::make_format_regex(settings.format, format_regex))
            {
                output::print_error("-f contains an unsupported or invalid strftime directive.\n");
                return false;
            }

            bool succeeded = true;
            for (const std::string& archive_directory : archive_directories)
            {
                const fs::path root(archive_directory);
                std::error_code error;
                if (!fs::is_directory(root, error))
                {
                    output::print_warning("Archive directory does not exist or is not a directory: " + root.string() +
                                          '\n');
                    succeeded = false;
                    continue;
                }

                fs::directory_iterator iterator(root, error);
                const fs::directory_iterator end;
                if (error)
                {
                    output::print_warning("Could not list archive directory " + root.string() + ": " +
                                          error.message() + '\n');
                    succeeded = false;
                    continue;
                }

                for (; iterator != end; iterator.increment(error))
                {
                    if (error)
                    {
                        break;
                    }
                    std::error_code entry_error;
                    if (iterator->is_directory(entry_error) && !entry_error &&
                        std::regex_match(iterator->path().filename().string(), format_regex))
                    {
                        archive_paths.push_back(iterator->path());
                    }
                }
                if (error)
                {
                    output::print_warning("Could not fully list archive directory " + root.string() + ": " +
                                          error.message() + '\n');
                    succeeded = false;
                }
            }
            return succeeded;
        }

        bool make_display_paths(const std::vector<fs::path>& archive_paths, const options& settings,
                                std::vector<std::string>& display_paths)
        {
            std::error_code error;
            fs::path working_directory;
            if (settings.path_type != "base")
            {
                working_directory = fs::current_path(error);
                if (error)
                {
                    output::print_error("Could not resolve the current working directory: " + error.message() + '\n');
                    return false;
                }
            }

            bool succeeded = true;
            for (const fs::path& path : archive_paths)
            {
                if (settings.path_type == "base")
                {
                    display_paths.push_back(path.filename().string());
                }
                else if (settings.path_type == "abs")
                {
                    error.clear();
                    const fs::path absolute_path = fs::absolute(path, error);
                    if (error)
                    {
                        output::print_warning("Could not resolve absolute archive path " + path.string() + ": " +
                                              error.message() + '\n');
                        succeeded = false;
                        continue;
                    }
                    display_paths.push_back(absolute_path.string());
                }
                else
                {
                    error.clear();
                    const fs::path relative_path = fs::relative(path, working_directory, error);
                    if (error)
                    {
                        output::print_warning("Could not resolve relative archive path " + path.string() + ": " +
                                              error.message() + '\n');
                        succeeded = false;
                        continue;
                    }
                    display_paths.push_back(relative_path.string());
                }
            }
            return succeeded;
        }

        void print_results(std::vector<std::string>& paths, const options& settings)
        {
            if (settings.type == output_type::limited && settings.limit == 0)
            {
                return;
            }

            if (settings.descending)
            {
                std::sort(paths.begin(), paths.end(), std::greater<>());
            }
            else
            {
                std::sort(paths.begin(), paths.end());
            }

            const std::uint64_t output_count =
                settings.type == output_type::all ? static_cast<std::uint64_t>(paths.size()) : settings.limit;
            const std::size_t count = output_count < paths.size() ? static_cast<std::size_t>(output_count) : paths.size();
            const std::size_t first = paths.size() - count;
            for (std::size_t i = 0; i < count; ++i)
            {
                if (i != 0)
                {
                    output::print_bare(settings.separator);
                }
                output::print_bare(paths[first + i]);
            }
        }

    } // namespace

    int archive_ls_cli(int argc, char** argv)
    {
        const flush_output flush_on_exit;
        arg_parse_cpp::standard_arg_parser parser;
        parse_arguments(argc, argv, parser);
        if (parser.has("-h"))
        {
            print_help();
            return 0;
        }

        options settings;
        const std::vector<std::string>* archive_directories = nullptr;
        if (!resolve_options(parser, settings, archive_directories))
        {
            output::print_error("Failed to parse arguments.\n");
            return 1;
        }
        if (settings.type == output_type::limited && settings.limit == 0)
        {
            return 0;
        }

        std::vector<fs::path> archive_paths;
        const bool collection_succeeded = collect_archive_paths(*archive_directories, settings, archive_paths);
        if (settings.type == output_type::count)
        {
            output::print_bare(std::to_string(archive_paths.size()) + '\n');
            return collection_succeeded ? 0 : 1;
        }

        std::vector<std::string> display_paths;
        const bool conversion_succeeded = make_display_paths(archive_paths, settings, display_paths);
        print_results(display_paths, settings);
        return collection_succeeded && conversion_succeeded ? 0 : 1;
    }

} // namespace archive
