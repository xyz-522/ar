#include "archive.h"
#include "archive_ls.h"
#include "archive_stat.h"
#include "format_utils.h"

#include <filesystem>
#include <string>

int main(int argc, char** argv)
{
    if (argc > 0 && argv[0] != nullptr)
    {
        const std::string executable_name = std::filesystem::path(argv[0]).stem().string();
        if (archive::format_utils::to_lower(executable_name) == "arls")
        {
            return archive::archive_ls_cli(argc, argv);
        }
        if (archive::format_utils::to_lower(executable_name) == "arstat")
        {
            return archive::archive_stat_cli(argc, argv);
        }
    }
    return archive::archive_cli(argc, argv);
}
