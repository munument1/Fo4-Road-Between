#pragma once
#include <cstdint>
#include <optional>
#include <span>

namespace rb::compat {
// These SDK generations expose a size-aware registry and identical UI ABI.
// Each adapter still checks the actual functions/data it consumes.
constexpr std::uint32_t v220=0x02020000U,v300=0x03000000U,v400=0x04000000U;
constexpr bool framework(std::uint32_t header,std::uint32_t version) {
    return header==1 && version>=v220 && version<v400;
}
constexpr bool vehicles(std::uint32_t header,std::uint32_t version) {
    return framework(header,version); // riding is append-only. Verified separately.
}
constexpr bool compatiblePair(std::uint32_t map,std::uint32_t fw) {
    return framework(1,map) && framework(1,fw) && (map<v300 || fw>=v300);
}
static_assert(framework(1,v220) && framework(1,v300) && framework(1,0x03010000));
static_assert(!framework(2,v300) && !framework(1,0x02010000) && !framework(1,v400));
static_assert(vehicles(1,0x03000010) && !vehicles(0,v300) && !compatiblePair(v300,v220));

using Bytes=std::span<const unsigned char>;
struct MapBuild {
    const char* layout;
    std::uint32_t canvasCall,drawRoutes,mapToScreen;
    std::uint32_t uiWorld; // offset of UiState's current WorldState pointer
};
// Match only reviewed drawing layouts. Inputs are read-only, bounded PE sections.
std::optional<MapBuild> mapLayout(Bytes text,std::uint32_t textRva,Bytes exceptionTable);
}
