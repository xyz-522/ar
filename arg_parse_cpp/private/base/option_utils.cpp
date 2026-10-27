#include "base/option_utils.h"
#include "base/arg_parser.h"

#include <limits>

namespace arg_parse_cpp
{

    bool option_utils::is_integer(const std::string& value)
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

    std::uint64_t option_utils::positive_limit(const std::string& value)
    {
        if (!is_integer(value) || value.front() == '-')
        {
            return 0;
        }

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

    bool option_utils::get_single_value(const arg_parser& parser, const std::string& key, const std::string*& value)
    {
        value = nullptr;
        if (!parser.has(key))
        {
            return true;
        }
        const std::vector<std::string>& values = parser.get(key);
        if (values.size() != 1)
        {
            return false;
        }
        value = &values.front();
        return true;
    }

} // namespace arg_parse_cpp
