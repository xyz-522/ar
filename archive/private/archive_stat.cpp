#include "archive_stat.h"
#include "format_util.h"
#include "output.h"
#include "standard_arg_parser.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <limits>
#include <map>
#include <regex>
#include <sstream>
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
            output_type type = output_type::limited;
            std::uint64_t limit = 1;
            std::string size_unit = "auto";
            std::string format = format_util::default_format;
        };

        struct type_stat
        {
            std::uint64_t count = 0;
            long double bytes = 0;
        };

        struct archive_stat
        {
            fs::path path;
            std::map<std::string, type_stat> types;
            std::uint64_t file_count = 0;
            std::uint64_t directory_count = 0;
            long double total_bytes = 0;
        };

        struct size_unit
        {
            const char* name;
            long double bytes;
        };

        constexpr size_unit size_units[] = {{"B", 1},
                                            {"KB", 1024.0L},
                                            {"MB", 1024.0L * 1024.0L},
                                            {"GB", 1024.0L * 1024.0L * 1024.0L},
                                            {"TB", 1024.0L * 1024.0L * 1024.0L * 1024.0L},
                                            {"PB", 1024.0L * 1024.0L * 1024.0L * 1024.0L * 1024.0L},
                                            {"EB", 1024.0L * 1024.0L * 1024.0L * 1024.0L * 1024.0L * 1024.0L}};

        void print_help()
        {
            output::print_bare("Usage: arstat -ar <archive-dir>... [options]\n"
                               "Options:\n"
                               "  -ar <path>     Archive root directory (repeatable)\n"
                               "  -sizeu <unit>  Size unit: auto, B, KB, MB, GB, TB, PB, or EB (default: auto)\n"
                               "  -o <value>     Number of archive results, all, c, or count (default: 1)\n"
                               "  -f <format>    strftime format for archive directories\n"
                               "  -h             Show this help and ignore all other arguments\n"
                               "Files are grouped by lowercase extension; extensionless files use noextension,\n"
                               "and directories use directory. Reports include counts and size shares.\n");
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
                    result.type = output_type::limited;
                    result.limit = value->front() == '-' ? 0 : positive_limit(*value);
                }
            }

            value = nullptr;
            if (!get_single_value(parser, "-sizeu", value))
            {
                return false;
            }
            if (value != nullptr)
            {
                result.size_unit = format_util::to_lower(*value);
                if (result.size_unit != "auto" && result.size_unit != "b" && result.size_unit != "kb" &&
                    result.size_unit != "mb" && result.size_unit != "gb" && result.size_unit != "tb" &&
                    result.size_unit != "pb" && result.size_unit != "eb")
                {
                    output::print_error("-sizeu must be auto, B, KB, MB, GB, TB, PB, or EB.\n");
                    return false;
                }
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

            archive_directories = parser.has("-ar") ? &parser.get("-ar") : nullptr;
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
            std::sort(archive_paths.begin(), archive_paths.end());
            return succeeded;
        }

        void add_directory(archive_stat& stats)
        {
            ++stats.directory_count;
            ++stats.types["directory"].count;
        }

        bool add_file(const fs::directory_entry& entry, archive_stat& stats)
        {
            std::error_code error;
            const std::uintmax_t bytes = entry.file_size(error);
            if (error)
            {
                output::print_warning("Could not get file size for " + entry.path().string() + ": " + error.message() +
                                      '\n');
                return false;
            }

            std::string extension = entry.path().extension().string();
            if (extension.empty())
            {
                extension = "noextension";
            }
            else
            {
                extension = format_util::to_lower(extension);
            }
            type_stat& type = stats.types[extension];
            ++type.count;
            type.bytes += static_cast<long double>(bytes);
            ++stats.file_count;
            stats.total_bytes += static_cast<long double>(bytes);
            return true;
        }

        bool collect_contents(archive_stat& stats)
        {
            std::error_code error;
            fs::recursive_directory_iterator iterator(stats.path, error);
            const fs::recursive_directory_iterator end;
            if (error)
            {
                output::print_warning("Could not inspect archive directory " + stats.path.string() + ": " +
                                      error.message() + '\n');
                return false;
            }

            bool succeeded = true;
            while (iterator != end)
            {
                std::error_code entry_error;
                if (iterator->is_directory(entry_error))
                {
                    if (entry_error)
                    {
                        output::print_warning("Could not inspect " + iterator->path().string() + ": " +
                                              entry_error.message() + '\n');
                        succeeded = false;
                    }
                    else
                    {
                        add_directory(stats);
                    }
                }
                else if (!entry_error && iterator->is_regular_file(entry_error))
                {
                    if (entry_error || !add_file(*iterator, stats))
                    {
                        succeeded = false;
                    }
                }
                else if (entry_error)
                {
                    output::print_warning("Could not inspect " + iterator->path().string() + ": " +
                                          entry_error.message() + '\n');
                    succeeded = false;
                }

                iterator.increment(error);
                if (error)
                {
                    output::print_warning("Could not fully inspect archive directory " + stats.path.string() + ": " +
                                          error.message() + '\n');
                    succeeded = false;
                    break;
                }
            }
            return succeeded;
        }

        const size_unit& select_unit(const std::string& requested, long double total_bytes)
        {
            if (requested != "auto")
            {
                for (const size_unit& unit : size_units)
                {
                    if (requested == format_util::to_lower(unit.name))
                    {
                        return unit;
                    }
                }
            }
            const long double absolute_bytes = total_bytes < 0 ? -total_bytes : total_bytes;
            std::size_t index = 0;
            while (index + 1 < std::size(size_units) && absolute_bytes >= size_units[index + 1].bytes)
            {
                ++index;
            }
            return size_units[index];
        }

        std::string format_size(long double bytes, const size_unit& unit)
        {
            std::ostringstream stream;
            stream << std::fixed << std::setprecision(2) << bytes / unit.bytes << ' ' << unit.name;
            return stream.str();
        }

        std::string format_percentage(long double part, long double total)
        {
            const long double percentage = total == 0 ? 0 : part * 100 / total;
            std::ostringstream stream;
            stream << std::fixed << std::setprecision(2) << percentage << '%';
            return stream.str();
        }

        bool collect_stats(const std::vector<fs::path>& archive_paths, const options& settings,
                           std::vector<archive_stat>& results)
        {
            bool succeeded = true;
            for (const fs::path& path : archive_paths)
            {
                archive_stat stats;
                stats.path = path;
                if (!collect_contents(stats))
                {
                    succeeded = false;
                }
                results.push_back(std::move(stats));
            }
            return succeeded;
        }

        void print_stats(const archive_stat& stats, const options& settings)
        {
            const size_unit& unit = select_unit(settings.size_unit, stats.total_bytes);
            const std::uint64_t total_items = stats.file_count + stats.directory_count;
            output::print_bare("Archive: " + stats.path.string() + '\n');
            output::print_bare("Files: " + std::to_string(stats.file_count) + ", directories: " +
                               std::to_string(stats.directory_count) + ", total size: " +
                               format_size(stats.total_bytes, unit) + "\n");
            output::print_bare("Type | Count | Count share | Size | Size share\n");
            for (const auto& [type_name, type] : stats.types)
            {
                output::print_bare(type_name + " | " + std::to_string(type.count) + " | " +
                                   format_percentage(static_cast<long double>(type.count),
                                                     static_cast<long double>(total_items)) +
                                   " | " + format_size(type.bytes, unit) + " | " +
                                   format_percentage(type.bytes, stats.total_bytes) + '\n');
            }
        }

    } // namespace

    int archive_stat_cli(int argc, char** argv)
    {
        const output::flush_guard flush_on_exit;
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
        if (archive_directories == nullptr || archive_directories->empty())
        {
            output::print_error("-ar must have at least one path.\n");
            return 1;
        }

        std::vector<fs::path> archive_paths;
        bool succeeded = collect_archive_paths(*archive_directories, settings, archive_paths);
        if (settings.type == output_type::count)
        {
            output::print_bare(std::to_string(archive_paths.size()) + '\n');
            return succeeded ? 0 : 1;
        }

        if (settings.type == output_type::limited && archive_paths.size() > settings.limit)
        {
            archive_paths.erase(archive_paths.begin(),
                                archive_paths.end() - static_cast<std::ptrdiff_t>(settings.limit));
        }

        std::vector<archive_stat> stats;
        if (!collect_stats(archive_paths, settings, stats))
        {
            succeeded = false;
        }
        for (const archive_stat& item : stats)
        {
            print_stats(item, settings);
        }
        return succeeded ? 0 : 1;
    }

} // namespace archive
