#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>

namespace arg_parse_cpp
{
    class arg_parser
    {
    public:
        arg_parser() = default;
        virtual ~arg_parser() = default;

    public:
        virtual bool is_key(const std::string& str) const = 0;

    public:
        virtual void parse(const std::vector<std::string>& tokens);

        const std::unordered_map<std::string, std::vector<std::string>>& get_all() const;

        bool has(const std::string& key) const;
        const std::vector<std::string>& get(const std::string& key) const;
        void set(const std::string& key, const std::vector<std::string>& values);
        void add(const std::string& key, const std::string& value);

    protected:
        std::unordered_map<std::string, std::vector<std::string>> arguments;
    };
}