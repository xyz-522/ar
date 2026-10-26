#include "archive.h"
#include "standard_arg_parser.h"

#include <string>
#include <vector>

namespace archive
{

int archive_cli(int argc, char** argv)
{
    // === PARSE ARGS === 
    std::vector<std::string> tokens;
    tokens.reserve(argc > 1 ? argc - 1 : 0);

    for (int i = 1; i < argc; ++i)
    {
        tokens.emplace_back(argv[i]);
    }

    arg_parse_cpp::standard_arg_parser parser;
    parser.parse(tokens);

    return 0;
}

} // namespace archive
