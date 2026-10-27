#pragma once

#include <regex>
#include <string>

namespace archive
{

    struct format_utils final
    {
    public:
        format_utils() = delete;

    public:
        inline static constexpr char default_format[] = "ARCHIVE_%Y%m%dYMD_%H%M%SHMS";

        static bool make_format_regex(const std::string& format, std::regex& result);
        static bool make_archive_name(const std::string& format, std::string& name);
        static std::string to_lower(const std::string& value);
    };

} // namespace archive