#include "TravelSettings.h"
#include "SettingsEnglish.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string_view>

void require(bool,const std::string&);

void settingsChecks(const std::filesystem::path& folder) {
    namespace fs=std::filesystem;
    using namespace rb::prefs;
    using namespace std::string_view_literals;
    const auto data=fs::temp_directory_path()/("RoadsBetweenSettings-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    require(fs::create_directory(data),"isolated test settings directory");
    struct Temp {
        fs::path root;
        ~Temp() {std::error_code ec; fs::remove_all(root,ec);}
    } cleanup{data};
    const auto file=path(data);
    const auto old=data/"MCM/Config/RoadsBetweenFO4/settings.ini";
    const auto user=data/"MCM/Settings/RoadsBetweenFO4.ini";
    auto put=[](const fs::path& p,std::string_view content) {
        fs::create_directories(p.parent_path());
        std::ofstream f(p);
        f<<content;
        f.close();
        require(bool(f),"create test settings");
    };
    auto get=[](const fs::path& p){
        std::ifstream f(p);
        return std::string(std::istreambuf_iterator<char>(f),{});
    };
    const auto initial=defaults();
    require(Count==31 && read(data,false)==initial && read(data,true)[iLanguage]==1 &&
        !fs::exists(file) && !fs::exists(data/"MCM"),"fresh installation, read without file creation");
    const auto cfg=config(initial);
    require(cfg.enabled && !cfg.metric && cfg.language.index==0 && cfg.follow && cfg.advanceTime &&
        cfg.nativeSites && cfg.localGroups && !cfg.vehicleEncounters && cfg.speed==100 && cfg.pace==4 &&
        cfg.roadPace==30 && cfg.airPace==90 && cfg.limit==3 && cfg.rate==65 && cfg.hostile==60 &&
        cfg.friendly==50 && cfg.wrongTurns && !cfg.uncertainGroups && cfg.identifyPer==6 && cfg.difficulty==1 && cfg.tales.enabled && cfg.tales.follow && cfg.tales.combat &&
        cfg.tales.custom && cfg.tales.customChance==35 && cfg.tales.cooldown==72 && cfg.tales.priority==50 && cfg.tales.weight==std::array{100,100,100,100},"default config parity");
    auto custom=initial;
    custom[bCustomStories]=0;
    custom[iCustomStoryChance]=87;
    require(!config(custom).allowPacks() && config(custom).tales.customChance==87,"pack settings");
    auto efficient=initial; efficient[bWrongTurns]=0;
    require(!config(efficient).wrongTurns,"wrong turns can be turned off");
    constexpr auto oldData="[Travel]\niSpeed=190\niUnits=1\niLanguage=0\nbFollow=0\n"sv;
    constexpr auto userData="[Travel]\niSpeed=175\niLanguage=2\niAirPreset=3\n"sv;
    put(old,oldData);
    require(read(data,true)[iLanguage]==1 && read(data,false)[iSpeed]==190,"legacy config precedence");
    put(user,userData);
    auto migrated=read(data,true);
    require(migrated[iSpeed]==175 && migrated[iLanguage]==2 && migrated[iUnits]==1 && !migrated[bFollow] &&
        config(migrated).korean && !config(migrated).koreanHud && migrated[iAirPreset]==3 &&
        !fs::exists(file),"legacy user values and map-only language");
    require(save(data,migrated) && read(data,false)==migrated,"save migrated settings");
    require(get(old)==oldData && get(user)==userData,"legacy files are read-only");
    put(user,"[Travel]\niLanguage=1\niSpeed=80\n");
    require(read(data,false)==migrated,"no further MCM overrides");
    put(file,"[Other]\nretain=42\n[Travel]\niSpeed=125tail\niLanguage=9\niIdentifyPer=1000\niUnits=1\n"
        "iDifficulty=-1\niChance=-50\niRoadPreset=100\niLimit=9999999999999999999999999999999999999\n");
    const auto repaired=read(data,false);
    require(repaired[iSpeed]==100 && repaired[iLanguage]==0 && repaired[iIdentifyPer]==10 &&
        repaired[iUnits]==1 && repaired[iDifficulty]==0 && repaired[iChance]==0 &&
        repaired[iRoadPreset]==7 && repaired[iLimit]==3 && repaired[bFollow]==1,"malformed settings handling");
    std::set<std::string> names;
    std::string error;
    auto en=rb::lang::load(folder,0,error);
    auto ko=rb::lang::load(folder,1,error);
    for (std::size_t i=0;i<Count;++i) {
        const auto& field=fields[i];
        const std::string id=field.id;
        require(names.insert(id).second && field.low<=field.initial && field.initial<=field.high,"unique fields with valid defaults");
        if (field.kind==Kind::choice) require(field.low==0 && field.high<8,"choice fits the UI");
        for (const auto& key:{id,id+"_help",std::string(field.section)})
            require(*label({},key) && *ko.map.get("settings."+key,""),"missing settings label "+key);
        if (field.kind==Kind::choice) for (int n=0;n<=field.high;++n) {
            const auto key=id+"_"+std::to_string(n);
            require(*label({},key) && *ko.map.get("settings."+key,""),"missing choice "+key);
        }
        for (auto n:{field.low,field.high}) {
            auto values=initial;
            values[i]=n;
            require(save(data,values) && read(data,true)==values,"range and persistence "+id);
            auto invalid=values;
            invalid[i]=field.high+1;
            require(!save(data,invalid) && read(data,false)==values,"reject invalid value "+id);
        }
    }
    std::string_view prev;
    for (const auto& entry:english) {
        const std::string key="settings."+std::string(entry.key);
        require(prev<entry.key && entry.text==std::string_view(en.map.get(key,"")) &&
            *ko.map.get(key,"") && entry.text==std::string_view(label({},entry.key)),"compiled default and translation parity "+key);
        prev=entry.key;
    }
    require(save(data,initial) && read(data,true)==initial && get(file).find("retain=42")!=std::string::npos,
        "reset all, preserve other sections");
    put(data/"not-a-directory","x");
    require(!save(data/"not-a-directory",initial),"write failure reported");
    std::cout<<"PASS "<<Count<<" Fusion Settings fields, "<<std::size(english)
        <<" labels, upgrade precedence, defaults, limits, failed writes and resets\n";
}
