#include "standard_arg_parser.h"

namespace arg_parse_cpp
{
    bool arg_parse_cpp::standard_arg_parser::is_key(const std::string& str) const
    {
        return !str.empty() && str.starts_with('-');
    }
} // namespace arg_parse_cpp


