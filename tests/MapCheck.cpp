// Offline test only. Input is a copy of two PE sections produced by map_profiles.py.
#include "FusionCompatibility.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>
#include <string_view>
using namespace rb::compat;
using U=std::uint32_t;
void require(bool ok,const char* what) {
    if (!ok) throw std::runtime_error(what);
}
int wmain(int argc,wchar_t** argv) try {
    const bool inspect=argc==3 && std::wstring_view(argv[2])==L"--inspect";
    if (!inspect && argc!=2) return 2;
    std::ifstream stream(argv[1],std::ios::binary);
    U base{},size{},call{},draw{},project{},canvas{};
    for (auto* f:{&base,&size,&call,&draw,&project,&canvas})
        stream.read(reinterpret_cast<char*>(f),4);
    require(bool(stream) && size && size<0x4000000,"bad input");
    std::vector<unsigned char> text(size);
    stream.read(reinterpret_cast<char*>(text.data()),size);
    std::vector<unsigned char> table(std::istreambuf_iterator<char>{stream},{});
    require(table.size()%12==0 && table.size()>12,"table");
    if (inspect) {
        const auto hit=mapLayout(text,base,table);
        if (!hit) {
            std::puts("Unknown or modified Fusion Map layout. RouteLink preview only.");
            return 1;
        }
        std::printf("PASS reviewed %s layout, map call %08X, routes %08X, projection %08X, world +%X\n",
                    hit->layout,hit->canvasCall,hit->drawRoutes,hit->mapToScreen,hit->uiWorld);
        return 0;
    }
    auto test=[&](U delta){
        auto hit=mapLayout(text,base+delta,table);
        require(hit && hit->canvasCall==call+delta && hit->drawRoutes==draw+delta &&
            hit->mapToScreen==project+delta,"wrong or missing layout");
    };
    test(0);
    // Change unrelated code and independently relocate the draw body.
    text[0]^=0xab;
    test(0);
    auto moved=text;
    auto start=draw-base;
    auto dst=U(moved.size());
    moved.insert(moved.end(),text.begin()+start,text.begin()+start+0x34d);
    moved[start]^=1;
    auto put=[](unsigned char* p,U value){std::memcpy(p,&value,sizeof(value));};
    auto get=[](const unsigned char* p){U v;std::memcpy(&v,p,4);return v;};
    put(moved.data()+(call-base)+1,dst-(call-base)-5);
    for (U i:{0x157,0x1a1}) put(moved.data()+dst+i+1,(project-base)-dst-i-5);
    auto hit=mapLayout(moved,base,table);
    require(hit && hit->drawRoutes==base+dst && hit->mapToScreen==project &&
        hit->uiWorld==get(text.data()+start+0x22),"relocated route");
    for (U i:{canvas+10,call,call+1,draw+12,draw+0x22,draw+0x158,draw+0x1a2,project+3,project+0x12}) {
        text.at(i-base)^=1;
        require(!mapLayout(text,base,table),"accepted altered call or layout");
        text.at(i-base)^=1;
    }
    auto duplicate=table;
    for (std::size_t i=0;i<table.size();i+=12) {
        if (get(table.data()+i)==canvas)
            duplicate.insert(duplicate.end(),table.begin()+i,table.begin()+i+12);
        put(table.data()+i,get(table.data()+i)+0x3000);
        put(table.data()+i+4,get(table.data()+i+4)+0x3000);
    }
    test(0x3000);
    require(!mapLayout(text,base,duplicate) && !mapLayout({},base,table) &&
        !mapLayout(text,base,Bytes{table}.first(13)) && !mapLayout(Bytes{text}.first(99),base,table),
        "ambiguous or truncated input");
    std::puts("PASS real layout, unrelated edit, moved drawing, rebased section, 9 rejected edits, duplicates and truncation");
    return 0;
} catch (const std::exception& ex) { std::fprintf(stderr,"%s\n",ex.what());return 1;}
