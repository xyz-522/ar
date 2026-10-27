#include "format_utils.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace archive
{

    namespace
    {
        void append_regex_literal(std::string& expression, char ch)
        {
            constexpr char regex_special[] = R"(\.^$|()[]{}*+?)";
            if (std::string(regex_special).find(ch) != std::string::npos)
            {
                expression += '\\';
            }
            expression += ch;
        }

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

        std::string format_utc_offset(std::chrono::seconds offset)
        {
            const bool negative = offset < std::chrono::seconds::zero();
            const auto absolute = negative ? -offset : offset;
            const auto hours = std::chrono::duration_cast<std::chrono::hours>(absolute);
            const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(absolute - hours);

            std::ostringstream stream;
            stream << (negative ? '-' : '+') << std::setfill('0') << std::setw(2) << hours.count() << std::setw(2)
                   << minutes.count();
            return stream.str();
        }

        std::string format_local_time(const std::string& format, const std::tm& local_time,
                                      std::chrono::seconds offset, const std::string& time_zone)
        {
            std::ostringstream stream;
            std::string pending_format;
            for (std::size_t i = 0; i < format.size();)
            {
                if (format[i] != '%' || i + 1 == format.size())
                {
                    pending_format += format[i++];
                    continue;
                }

                const char directive = format[i + 1];
                if (directive == '%')
                {
                    pending_format += "%%";
                    i += 2;
                    continue;
                }
                if (directive == 'z' || directive == 'Z')
                {
                    stream << std::put_time(&local_time, pending_format.c_str());
                    if (!stream)
                    {
                        return {};
                    }
                    pending_format.clear();
                    stream << (directive == 'z' ? format_utc_offset(offset) : time_zone);
                    i += 2;
                    continue;
                }

                pending_format += format[i++];
            }

            stream << std::put_time(&local_time, pending_format.c_str());
            return stream ? stream.str() : std::string{};
        }
    } // namespace

    bool format_utils::make_format_regex(const std::string& format, std::regex& result)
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

    bool format_utils::make_archive_name(const std::string& format, std::string& name)
    {
        std::string formatted_name;
        try
        {
            const auto now = std::chrono::system_clock::now();
            const auto* time_zone = std::chrono::current_zone();
            const std::chrono::zoned_time local_now{time_zone, now};
            const auto local_time = local_now.get_local_time();
            const auto local_day = std::chrono::floor<std::chrono::days>(local_time);
            const std::chrono::year_month_day date{local_day};
            const std::chrono::hh_mm_ss time_of_day{local_time - local_day};
            const auto zone_info = time_zone->get_info(now);

            std::tm calendar_time{};
            calendar_time.tm_year = static_cast<int>(date.year()) - 1900;
            calendar_time.tm_mon = static_cast<int>(static_cast<unsigned>(date.month())) - 1;
            calendar_time.tm_mday = static_cast<int>(static_cast<unsigned>(date.day()));
            calendar_time.tm_hour = static_cast<int>(time_of_day.hours().count());
            calendar_time.tm_min = static_cast<int>(time_of_day.minutes().count());
            calendar_time.tm_sec = static_cast<int>(time_of_day.seconds().count());
            calendar_time.tm_wday =
                static_cast<int>(std::chrono::weekday{std::chrono::sys_days{date}}.c_encoding());
            calendar_time.tm_yday = static_cast<int>(
                (std::chrono::sys_days{date} - std::chrono::sys_days{date.year() / std::chrono::January / 1}).count());
            calendar_time.tm_isdst = zone_info.save != std::chrono::minutes::zero();

            formatted_name = format_local_time(format, calendar_time, zone_info.offset, zone_info.abbrev);
        }
        catch (const std::runtime_error&)
        {
            return false;
        }
        if (formatted_name.empty())
        {
            return false;
        }
        name = std::move(formatted_name);

        const std::filesystem::path path(name);
        return !name.empty() && name != "." && name != ".." && !path.has_parent_path() && path.filename() == path &&
               name.find_first_of("<>:\"|?*") == std::string::npos;
    }

    std::string format_utils::to_lower(const std::string& value)
    {
        std::string result = value;
        std::transform(result.begin(), result.end(), result.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        return result;
    }

} // namespace archive