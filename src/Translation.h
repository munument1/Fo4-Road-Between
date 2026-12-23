#pragma once
#include <filesystem>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace rb::lang {
// A trip keeps its strings while a later route can pick up a revised JSON file.
class Text {
    using Table=std::map<std::string,std::string,std::less<>>;
    std::shared_ptr<const Table> entries;
    const std::string* find(std::string_view key) const;
public:
    using Values=std::initializer_list<std::pair<std::string_view,std::string_view>>;
    const char* get(std::string_view key,const char* fallback) const;
    std::string format(std::string_view key,std::string_view fallback,Values values) const;
    static Text read(const std::filesystem::path& file,std::string& error);
};
struct Language {
    Text map,hud;
    int index{};
};
Language load(const std::filesystem::path& folder,int index,std::string& error);
} // namespace rb::lang
