#include "output.h"

#include <iostream>

namespace archive
{

    output::flush_guard::~flush_guard() { std::cout.flush(); }

    void output::print_bare(const std::string& str) { std::cout << str; }

    void output::print_emphasis(const std::string& str) { std::cout << "\033[32m" << str << "\033[0m"; }

    void output::print_info(const std::string& str) { std::cout << "\033[34m" << "INFO: " << str << "\033[0m"; }

    void output::print_warning(const std::string& str) { std::cout << "\033[33m" << "WARNING: " << str << "\033[0m"; }

    void output::print_error(const std::string& str) { std::cout << "\033[31m" << "ERROR: " << str << "\033[0m"; }
} // namespace archive