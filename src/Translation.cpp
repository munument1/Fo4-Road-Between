#include "Translation.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <optional>
#include <stdexcept>

namespace rb::lang {
namespace {
// The file cannot supply format specifiers or code. Substitute only named
// values, once each. Reject a missing name or malformed brace as a unit.
std::optional<std::string> substitute(std::string_view pattern,Text::Values values) {
    std::string result;
    unsigned used=0;
    if (values.size()>12) return {};
    while (!pattern.empty()) {
        const auto p=pattern.find_first_of("{}");
        if (p==pattern.npos) {result+=pattern;break;}
        if (pattern[p]!='{') return {};
        const auto end=pattern.find('}',p+1);
        if (end==pattern.npos) return {};
        const auto key=pattern.substr(p+1,end-p-1);
        const auto it=std::find_if(values.begin(),values.end(),[&](const auto& v){return v.first==key;});
        if (it==values.end()) return {};
        const unsigned bit=1u<<(it-values.begin());
        if (used&bit) return {};
        used|=bit;
        result.append(pattern.substr(0,p));
        result.append(it->second);
        pattern.remove_prefix(end+1);
    }
    if (used!=(1u<<values.size())-1) return {};
    return result;
}
bool valid(const std::string& s,std::size_t limit) {
    return !s.empty() && s.size()<=limit && s.find_first_not_of(' ')!=s.npos &&
        std::ranges::none_of(s,[](unsigned char c){return c<32 || c==127;});
}
} // namespace
Text Text::read(const std::filesystem::path& file,std::string& error) {
    Text out;
    error.clear();
    try {
        std::ifstream in(file,std::ios::binary|std::ios::ate);
        if (!in || in.tellg()<=0 || in.tellg()>512*1024) throw std::runtime_error("absent, empty or too large");
        std::string bytes(std::size_t(in.tellg()),'\0');
        if (!in.seekg(0).read(bytes.data(),bytes.size())) throw std::runtime_error("read failed");
        auto json=nlohmann::json::parse(bytes,[](int level,auto,auto&){
            if (level>6) throw std::runtime_error("too deeply nested");
            return true;
        },false);
        if (!json.is_object()) throw std::runtime_error("invalid UTF-8 or JSON");
        auto table=std::make_shared<Table>();
        for (auto& [group,items]:json.items()) {
            if (group=="mcm" || group=="_meta" || group=="names") continue;
            if (!items.is_object() || !valid(group,48) || group.find('.')!=group.npos) {
                error="ignored invalid section";
                continue;
            }
            for (auto& [id,item]:items.items()) {
                if (!valid(id,128) || !item.is_string()) {error="ignored invalid field";continue;}
                const auto& value=item.get_ref<const std::string&>();
                if (!valid(value,group=="map"?80:768) ||
                    (group!="format" && value.find_first_of("{}")!=value.npos)) {
                    error="ignored invalid text in "+group+"."+id;
                    continue;
                }
                table->emplace(group+"."+id,value);
            }
        }
        if (table->empty()) throw std::runtime_error("no usable entries");
        out.entries=std::move(table);
    } catch (const std::exception& e) {error=e.what();}
    return out;
}
const std::string* Text::find(std::string_view key) const {
    if (!entries) return nullptr;
    const auto it=entries->find(key);
    return it==entries->end()?nullptr:&it->second;
}
const char* Text::get(std::string_view key,const char* fallback) const {
    if (const auto* value=find(key)) return value->c_str();
    return fallback;
}
std::string Text::format(std::string_view key,std::string_view fallback,Values values) const {
    if (const auto* translated=find(key))
        if (auto s=substitute(*translated,values)) return std::move(*s);
    return substitute(fallback,values).value_or(std::string(fallback));
}
Language load(const std::filesystem::path& folder,int index,std::string& error) {
    Language language;
    language.index=index>=0 && index<=4?index:0;
    const bool english=language.index==0;
    const bool mapOnly=language.index==2 || language.index==4;
    const auto filename=english?"en.json":language.index<=2?"ko.json":"custom.json";
    language.map=Text::read(folder/filename,error);
    language.hud=language.map;
    if (!error.empty()) error=std::string(filename)+" - "+error;
    if (mapOnly) {
        std::string status;
        language.hud=Text::read(folder/"en.json",status);
        if (!status.empty()) error+=" en.json - "+status;
    }
    return language;
}
} // namespace rb::lang
