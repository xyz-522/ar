#include "output.h"

#include <iostream>

namespace archive
{

    output::flush_guard::~flush_guard() { std::cout.flush(); }

    void output::print_bare(const std::string& str) { std::cout << str; }

    void output::print_info(const std::string& str) { std::cout << "INFO: " << "\033[34m" << str << "\033[0m"; }

    void output::print_warning(const std::string& str) { std::cout << "WARNING: " << "\033[33m" << str << "\033[0m"; }

    void output::print_error(const std::string& str) { std::cout << "ERROR: " << "\033[31m" << str << "\033[0m"; }
} // namespace archive