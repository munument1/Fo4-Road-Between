// Connects to the released 0.6.0 build of RoadsBetweenFramework.dll. Its source
// was not available when this was written. Every address below belongs to that
// one build, and install() changes nothing in any other.
//
// The parser turns "companion" into a reserved perk ID next to the story's real
// perks. The framework then evaluates it at departure with its own condition code.
// Named companions get one reserved ID per distinct list. IDs are never saved.
#include "Bridge.h"
#include <Windows.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace rbf::companion {
namespace {
using Json=nlohmann::json;
using Id=std::uint32_t;
constexpr std::uint32_t stamp=0x6B2AF158,imageSize=0x148000;
constexpr std::size_t parseCall=0x7DFCA,parseStory=0x86AE0;   // Pack::story, called once
constexpr std::size_t perkSlot=0xD3130+3*8,perkCheck=0x35070; // Backpack::perk
constexpr std::size_t resolve=0x82CF0;                        // Pack::form
constexpr std::size_t perks=0x3A4,conditions=16;              // 8 perks, then 8 keywords
constexpr std::size_t missing=0x3E4;                          // hides a story whose forms are absent
constexpr std::size_t unresolved=0xA1;                        // Pack: form() met an absent plugin
constexpr std::size_t evaluation=0x76CD0;
// The loop that passes each stored perk ID to Backpack::perk.
constexpr std::array<std::uint8_t,15> loop{0x8B,0x16,0x85,0xD2,0x74,0x11,0x48,0x8B,0x07,0x48,0x8B,0xCF,0xFF,0x50,0x18};
// 0xFF is the game's prefix for forms made at run time. The parser never yields it.
constexpr Id required=0xFFC0A001,none=0xFFC0A002,named=0xFFC10000;
constexpr std::array<std::uint8_t,13> resolveStart{0x40,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57};

using Parse=void*(*)(void* pack,std::byte* story,const Json& row);
using Perk=bool(*)(const void* account,Id id);
using Resolve=Id(*)(void* pack,const Json& value,std::string_view* field,std::set<std::string>* seen,bool resource);
Parse originalParse{};
Perk originalPerk{};
Resolve form{};
Following following{};
std::mutex lock; // packs may be read while a trip departs
std::vector<std::vector<Id>> lists;

// Reads form references with the framework's own rules and messages.
Id people(std::byte* pack,std::byte* story,const Json& value) {
    const bool one=value.is_string() && value.get_ref<const std::string&>().contains('|');
    if (!one && !(value.is_array() && !value.empty() && value.size()<=8))
        throw std::runtime_error("companion must be \"required\", \"none\" or 1 to 8 form references");
    std::vector<Id> ids;
    std::set<std::string> seen;
    for (std::size_t i=0;i<(one?1:value.size());++i) {
        std::string_view field="companion";
        pack[unresolved]=std::byte{}; // the framework has already used it for this story
        const auto id=form(pack,one?value:value[i],&field,&seen,false);
        if (pack[unresolved]==std::byte{}) ids.push_back(id);
    }
    // Any one of them is enough, so an absent plugin only removes its own entry.
    if (ids.empty()) story[missing]=std::byte{1};
    std::ranges::sort(ids);
    std::scoped_lock guard(lock);
    const auto at=std::ranges::find(lists,ids)-lists.begin();
    if (at==std::ssize(lists)) lists.push_back(std::move(ids));
    return named+static_cast<Id>(at);
}

void* parse(void* pack,std::byte* story,const Json& row) {
    if (!row.is_object() || !row.contains("companion")) return originalParse(pack,story,row);
    auto rest=row;
    rest.erase("companion");
    auto* result=originalParse(pack,story,rest);
    // The framework reports these with the file and story names and skips the pack.
    const auto& value=row.at("companion");
    const Id mark=value=="required"?required:value=="none"?none:people(static_cast<std::byte*>(pack),story,value);
    for (std::size_t i=0;i<conditions/2;++i) {
        Id id{};
        auto* slot=story+perks+i*sizeof(id);
        std::memcpy(&id,slot,sizeof(id));
        if (id) continue;
        std::memcpy(slot,&mark,sizeof(mark));
        return result;
    }
    throw std::runtime_error("companion counts as a perk condition here, use at most 7 in requiresPerks");
}
bool perk(const void* account,Id id) {
    if (id==required || id==none) {
        const auto state=following({});
        return state && *state==(id==required);
    }
    if (id<named) return originalPerk(account,id);
    std::vector<Id> who;
    {
        std::scoped_lock guard(lock);
        if (id-named<lists.size()) who=lists[id-named];
    }
    return !who.empty() && following(who).value_or(false);
}
// A near jump reaches 2 GiB, and this module may be farther away.
void* nearby(std::uintptr_t base) {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    const std::uintptr_t step=info.dwAllocationGranularity;
    for (std::uintptr_t offset=step;offset<0x70000000;offset+=step)
        for (auto at:{base+imageSize+offset,base>offset?base-offset:0}) {
            at&=~(step-1);
            if (at) if (auto* page=VirtualAlloc(reinterpret_cast<void*>(at),info.dwPageSize,
                    MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)) return page;
        }
    return nullptr;
}
bool write(void* target,const void* data,std::size_t size) {
    DWORD old{};
    if (!VirtualProtect(target,size,PAGE_EXECUTE_READWRITE,&old)) return false;
    std::memcpy(target,data,size);
    VirtualProtect(target,size,old,&old);
    FlushInstructionCache(GetCurrentProcess(),target,size);
    return true;
}
}
const char* install(void* framework,Following query) noexcept {
    if (!framework || !query) return "RoadsBetweenFramework.dll is not loaded";
    if (originalParse) return "already installed";
    auto* image=static_cast<std::byte*>(framework);
    const auto base=reinterpret_cast<std::uintptr_t>(image);
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(image+dos->e_lfanew);
    if (nt->FileHeader.TimeDateStamp!=stamp || nt->OptionalHeader.SizeOfImage!=imageSize)
        return "RoadsBetweenFramework.dll is not the supported 0.6.0 build";
    std::int32_t relative{};
    std::uintptr_t slot{};
    std::memcpy(&relative,image+parseCall+1,sizeof(relative));
    std::memcpy(&slot,image+perkSlot,sizeof(slot));
    if (image[parseCall]!=std::byte{0xE8} || parseCall+5+relative!=parseStory || slot!=base+perkCheck ||
        std::memcmp(image+evaluation,loop.data(),loop.size()) ||
        std::memcmp(image+resolve,resolveStart.data(),resolveStart.size()))
        return "RoadsBetweenFramework.dll was changed by something else";

    auto* page=static_cast<std::uint8_t*>(nearby(base));
    if (!page) return "no memory near RoadsBetweenFramework.dll";
    const auto target=reinterpret_cast<std::uintptr_t>(&parse);
    constexpr std::uint8_t jump[]{0xFF,0x25,0,0,0,0}; // jmp [rip+0]
    std::memcpy(page,jump,sizeof(jump));
    std::memcpy(page+sizeof(jump),&target,sizeof(target));
    DWORD old{};
    if (!VirtualProtect(page,sizeof(jump)+sizeof(target),PAGE_EXECUTE_READ,&old)) {
        VirtualFree(page,0,MEM_RELEASE);
        return "could not prepare the parser connection";
    }
    originalPerk=reinterpret_cast<Perk>(slot);
    originalParse=reinterpret_cast<Parse>(base+parseStory);
    form=reinterpret_cast<Resolve>(base+resolve);
    following=query;
    // The evaluator goes first. A pack is only accepted once it can be evaluated.
    const auto check=reinterpret_cast<std::uintptr_t>(&perk);
    const auto hop=static_cast<std::int32_t>(reinterpret_cast<std::intptr_t>(page)-
                                             static_cast<std::intptr_t>(base+parseCall+5));
    if (!write(image+perkSlot,&check,sizeof(check)) || !write(image+parseCall+1,&hop,sizeof(hop)))
        return "could not write to RoadsBetweenFramework.dll";
    return nullptr;
}
}
