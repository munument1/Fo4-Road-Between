#pragma once
#include "Stories.h"
#include <deque>

namespace rb::travel::stories {
inline constexpr std::uint32_t packRecord=0x4B434150; // PACK, independent of TALE v1
inline constexpr std::uint32_t packVersion=1;
inline constexpr std::size_t maxName=48;
inline constexpr std::size_t maxKey=2*maxName+1;
inline constexpr std::size_t maxPackBytes=256*1024, maxAllBytes=4*1024*1024;
inline constexpr std::size_t maxFiles=128, maxPerPack=64, maxStories=1024;
inline constexpr std::size_t maxRecordBytes=4+maxHistory*(6+maxKey);
struct TextPool {
    std::deque<std::string> words;
    const char* keep(std::string s) {words.push_back(std::move(s));return words.back().c_str();}
};
// Words and links point into the corresponding pool. Journey::View owns a
// shared, immutable snapshot. Replanning cannot invalidate an open choice.
struct Library {
    std::vector<std::shared_ptr<const TextPool>> packs;
    std::vector<Story> stories;
    std::size_t rejected{},skipped{};
};
using Prefixes=std::map<std::string,Id,std::less<>>;
Prefixes activePlugins(std::span<const File> files);
std::shared_ptr<const Library> loadPacks(const std::filesystem::path& path,
    const Prefixes& files,Log log={},Cancel cancelled={},bool validateOnly=false);
bool validToken(std::string_view token);
std::vector<std::uint8_t> encodeHistory(const Records& custom);
std::optional<Records> decodeHistory(std::uint32_t version,std::span<const std::uint8_t> bytes);
} // namespace rb::travel::stories
