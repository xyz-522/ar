#pragma once

#include <cstdint>
#include <string>

namespace arg_parse_cpp
{
    class arg_parser;

    struct option_utils final
    {
    public:
        option_utils() = delete;

    public:
        static bool is_integer(const std::string& value);
        static std::uint64_t positive_limit(const std::string& value);
        static bool get_single_value(const arg_parser& parser, const std::string& key, const std::string*& value);
    };

} // namespace arg_parse_cpp
