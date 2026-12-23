#include "FusionCompatibility.h"
#include <Windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace rb::compat {
namespace {
using Digest=std::array<unsigned char,32>;
consteval Digest digest(const char (&hex)[65]) {
    auto digit=[](char c) {
        if (c>='0' && c<='9') return c-'0';
        if (c>='a' && c<='f') return c-'a'+10;
        throw "Invalid digest";
    };
    Digest result{};
    for (std::size_t i=0;i<result.size();++i)
        result[i]=static_cast<unsigned char>(digit(hex[2*i])*16+digit(hex[2*i+1]));
    return result;
}
struct Body {
    std::uint32_t length;
    std::span<const std::uint16_t> addresses;
    Digest hash;
};
#include "MapProfiles.h"

struct Profile {
    const char* name;
    Body canvas,extent,world,size,routes;
    std::uint32_t extentCall,worldCall,routeCall;
};
constexpr Profile layouts[]={
    {"2.2",canvas220,bounds220,editor220,dimensions220,routes,0x3e4,0x4e5,0x711},
    {"3.0",canvas300,bounds300,editor300,dimensions300,routes,0x3e1,0x4e2,0x716},
    // Same code as 3.0, but 40 bytes were added to UiState ahead of its world pointer.
    {"3.1",canvas310,bounds310,editor310,dimensions310,routes310,0x3e1,0x4e2,0x716}
};
template<class T> T read(const unsigned char* p) {
    T x{};
    std::memcpy(&x,p,sizeof(x));
    return x;
}
struct Image {
    Bytes code;
    std::uint32_t base;
    Bytes unwind;
    bool fits(std::uint32_t rva,std::size_t size) const {
        return rva>=base && size<=code.size() && rva-base<=code.size()-size;
    }
    bool same(std::uint32_t rva,const Body& body) const {
        if (!fits(rva,body.length)) return false;
        auto data=code.subspan(rva-base,body.length);
        std::vector<unsigned char> normalized(data.begin(),data.end());
        for (auto offset:body.addresses) {
            if (offset+4U>body.length) return false;
            std::fill_n(normalized.data()+offset,4,0);
        }
        Digest h{};
        return BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,normalized.data(),body.length,
                          h.data(),static_cast<ULONG>(h.size()))==0 && h==body.hash;
    }
    // Only a complete, unique function with a matching unwind range qualifies.
    std::uint32_t unique(const Body& body) const {
        std::uint32_t result=0;
        for (std::size_t i=0;i<unwind.size();i+=12) {
            auto rva=read<std::uint32_t>(unwind.data()+i);
            auto end=read<std::uint32_t>(unwind.data()+i+4);
            if (end<=rva || end-rva!=body.length || !same(rva,body)) continue;
            if (result) return 0;
            result=rva;
        }
        return result;
    }
    std::uint32_t target(std::uint32_t call,unsigned char opcode=0xe8) const {
        if (!fits(call,5) || code[call-base]!=opcode) return 0;
        const auto rva=std::int64_t(call)+5+read<std::int32_t>(code.data()+(call-base)+1);
        if (rva<base || rva>=std::int64_t(base)+std::int64_t(code.size())) return 0;
        return static_cast<std::uint32_t>(rva);
    }
};
} // namespace

std::optional<MapBuild> mapLayout(Bytes code,std::uint32_t base,Bytes table) {
    if (!base || base>0x10000000 || code.empty() || code.size()>0x4000000 ||
        table.empty() || table.size()>0x400000 || table.size()%12) return {};
    const Image img{code,base,table};
    std::optional<MapBuild> match;
    for (const auto& layout:layouts) {
        const auto canvas=img.unique(layout.canvas);
        if (!canvas) continue;
        // A relocated draw pass is valid only if the referenced world, extent,
        // both endpoints and the live camera have the reviewed ABI as well.
        if (match || !img.unique(layout.size) ||
            !img.same(img.target(canvas+layout.extentCall),layout.extent) ||
            !img.same(img.target(canvas+layout.worldCall),layout.world)) return {};
        const auto call=canvas+layout.routeCall;
        const auto draw=img.target(call);
        if (!img.same(draw,layout.routes)) return {};
        const auto project=img.target(draw+0x157);
        if (!img.same(project,projection) || project!=img.target(draw+0x1a1) ||
            !img.same(img.target(project+0x11,0xe9),camera)) return {};
        // lea rax,[rdx+UiState::world]. The body hash above covers the operand,
        // so the offset always belongs to the reviewed layout it is used with.
        const auto at=draw-base+0x1f;
        if (std::memcmp(code.data()+at,"\x48\x8d\x82",3)) return {};
        match=MapBuild{layout.name,call,draw,project,read<std::uint32_t>(code.data()+at+3)};
    }
    return match;
}
} // namespace rb::compat
