#pragma once
#include <cstdint>
#include <optional>
#include <span>

namespace rb::compat {
// 2.2 introduced the size-aware registry and this UI ABI. Newer versions are not
// refused by number: a changed layout, export or host ABI is detected instead.
// Each adapter still checks the actual functions/data it consumes.
constexpr std::uint32_t v220=0x02020000U,v300=0x03000000U,v400=0x04000000U;
constexpr bool framework(std::uint32_t header,std::uint32_t version) {
    return header==1 && version>=v220;
}
constexpr bool vehicles(std::uint32_t header,std::uint32_t version) {
    return framework(header,version); // riding is append-only. Verified separately.
}
constexpr bool compatiblePair(std::uint32_t map,std::uint32_t fw) {
    return framework(1,map) && framework(1,fw) && (fw>>24)>=(map>>24);
}
static_assert(framework(1,v220) && framework(1,v300) && framework(1,0x03010000) && framework(1,v400) && framework(1,0x04000010));
static_assert(!framework(2,v300) && !framework(1,0x02010000));
static_assert(vehicles(1,0x03000010) && !vehicles(0,v300) && !compatiblePair(v300,v220));
static_assert(compatiblePair(v400,0x04000010) && compatiblePair(0x03010000,v400) && !compatiblePair(v400,0x03010000) && compatiblePair(0x05000000,0x05010000));

using Bytes=std::span<const unsigned char>;
struct MapBuild {
    const char* layout;
    std::uint32_t canvasCall,drawRoutes,mapToScreen;
    std::uint32_t uiWorld; // offset of UiState's current WorldState pointer
};
// Match only reviewed drawing layouts. Inputs are read-only, bounded PE sections.
std::optional<MapBuild> mapLayout(Bytes text,std::uint32_t textRva,Bytes exceptionTable);
}
