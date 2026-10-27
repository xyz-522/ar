#pragma once

#include <string>

namespace archive
{

    struct output final
    {
    public:
        output() = delete;

        struct flush_guard final
        {
            ~flush_guard();
        };

    public:
        static void print_bare(const std::string& str);
        static void print_emphasis(const std::string& str);
        static void print_info(const std::string& str);
        static void print_warning(const std::string& str);
        static void print_error(const std::string& str);
    };

} // namespace archive