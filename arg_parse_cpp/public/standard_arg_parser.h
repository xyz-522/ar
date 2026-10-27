#include "base/arg_parser.h"

namespace arg_parse_cpp
{
    class standard_arg_parser : public arg_parser
    {
    public:
        virtual bool is_key(const std::string& str) const override;
    };
} // namespace arg_parse_cpp
