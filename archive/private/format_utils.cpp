#include "format_utils.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>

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