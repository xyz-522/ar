#include "base/arg_parser.h"
#include <stdexcept>

namespace arg_parse_cpp
{
   void arg_parser::parse(const std::vector<std::string>& tokens)
    {
        // === clear current overrides ===
        arguments.clear();

        // === start parse ===
        std::vector<std::string>* current_value_space = &(arguments[""]);

        for (const std::string& t : tokens)
        {
            // === change value space ===
            if (is_key(t))
            {
                current_value_space = &(arguments[t]);
            }
            else
            {
                current_value_space->emplace_back(t);
            }
        }
    }

   
   const std::unordered_map<std::string, std::vector<std::string>>& arg_parser::get_all() const
   {
       return arguments;
   }


    bool arg_parser::has(const std::string& key) const
    {
        return arguments.contains(key);
    }

    const std::vector<std::string>& arg_parser::get(const std::string& key) const
    {
        return arguments.at(key);
    }

    void arg_parser::set(const std::string& key, const std::vector<std::string>& values)
    {
        arguments[key] = values;
    }

    void arg_parser::add(const std::string& key, const std::string& value)
    {
        arguments[key].emplace_back(value);
    }
}