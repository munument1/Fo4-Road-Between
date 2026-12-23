#include "Journey.h"
#include "Translation.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

void require(bool,const std::string&);
void translationChecks(const std::filesystem::path& folder) {
    namespace fs=std::filesystem;
    using rb::lang::load;
    std::string error;
    const auto en=load(folder,0,error);
    require(error.empty() && std::string_view(en.map.get("action.park",""))=="Stop and meet","English map resource");
    const auto ko=load(folder,1,error);
    require(error.empty() && std::string_view(ko.hud.get("hud.arrived",""))=="목적지에 도착했습니다.","Korean arrival HUD");
    const auto mapOnly=load(folder,2,error);
    require(error.empty() && std::string_view(mapOnly.map.get("scene.raiders",""))=="레이더" &&
        std::string_view(mapOnly.hud.get("hud.arrived",""))=="You have arrived.","Korean map, English HUD");
    require(ko.map.format("format.minutes_seconds","",{{"sec","01"},{"min","2"}})=="2분 01초","Korean time format");
    const auto badIndex=load(folder,-11,error);
    require(!badIndex.index && error.empty(),"out-of-range language uses English");
    const auto temp=fs::temp_directory_path()/("RoadsBetweenLocale-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    require(fs::create_directory(temp),"isolated locale directory");
    const auto custom=temp/"custom.json";
    struct Clean {
        fs::path folder;
        ~Clean() {
            std::error_code ec;
            fs::remove(folder/"custom.json",ec);
            fs::remove(folder/"en.json",ec);
            fs::remove(folder,ec);
        }
    } cleanup{temp};
    fs::copy_file(folder/"en.json",temp/"en.json");
    auto write=[&](std::string_view s) {
        std::ofstream f(custom,std::ios::binary);
        f.write(s.data(),s.size());
        require(bool(f),"write mock translation");
    };
    auto missing=load(temp,3,error);
    require(!error.empty() && std::string_view(missing.map.get("scene.raiders","Raiders"))=="Raiders","missing file");
    write("\xef\xbb\xbf" R"({"scene":{"raiders":"Asaltantes"},"hud":{"arrived":"Llegaste."},
        "names":{"Mod NPC":"Ignored"},"format":{"minutes_seconds":"{sec} / {min}","miles":"{n} millas"}})");
    auto first=load(temp,3,error);
    require(error.empty() && std::string_view(first.map.get("scene.raiders",""))=="Asaltantes" &&
        std::string_view(first.hud.get("hud.arrived",""))=="Llegaste." &&
        std::string_view(first.map.get("names.Mod NPC","Mod NPC"))=="Mod NPC" &&
        std::string_view(first.map.get("action.park","Stop and meet"))=="Stop and meet","custom file, BOM, no NPC overrides and per-field fallback");
    require(rb::travel::distanceText(1609.344,false,first.map)=="1.00 millas" &&
        first.map.format("format.minutes_seconds","",{{"min","2"},{"sec","45"}})=="45 / 2","custom units and reordered tokens");
    auto customMap=load(temp,4,error);
    require(error.empty() && std::string_view(customMap.map.get("scene.raiders",""))=="Asaltantes" &&
        std::string_view(customMap.hud.get("hud.arrived",""))=="You have arrived.","custom map with English HUD");
    write(R"({"scene":{"raiders":"Bandits","mutants":2,"ghouls":"\u0000","dogs":" "},
            "format":{"miles":"{n} {n}","metres":"{unknown}","kilometres":"{n:>5}"}})");
    auto revised=load(temp,3,error);
    require(!error.empty() && std::string_view(first.map.get("scene.raiders",""))=="Asaltantes" &&
        std::string_view(revised.map.get("scene.raiders",""))=="Bandits" &&
        std::string_view(revised.map.get("scene.mutants","fallback"))=="fallback" &&
        std::string_view(revised.map.get("scene.ghouls","fallback"))=="fallback" &&
        std::string_view(revised.map.get("scene.dogs","fallback"))=="fallback","immutable snapshots, invalid and empty text");
    for (bool metric:{true,false}) for (double distance:{42.,1700.})
        require(rb::travel::distanceText(distance,metric,revised.map)==rb::travel::distanceText(distance,metric),
            "malformed token fallback");
    for (const auto& input:{std::string("["),std::string("{\"s\":{\"v\":\"\xff\"}}"),std::string(524289,'x'),
        std::string(R"({"x":[[[[[[[["too deep"]]]]]]]]})"),std::string("{}")}) {
        write(input);
        const auto failed=load(temp,3,error);
        require(!error.empty() && std::string_view(failed.hud.get("hud.arrived","You have arrived."))=="You have arrived.",
            "broken translation fallback");
    }
    std::cout<<"PASS language modes 0-4, UTF-8, BOM, units, NPC isolation, reloading, placeholders and malformed files\n";
}
