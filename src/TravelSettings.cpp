#include "TravelSettings.h"
#include "SettingsEnglish.h"
#include <Windows.h>
#include <algorithm>
#include <cerrno>
#include <cwchar>
#include <mutex>
#include <string>

namespace rb::prefs {
namespace {
std::mutex fileLock;
namespace fs=std::filesystem;
int checked(std::size_t i,int n) {
    const auto& spec=fields[i];
    if (i==iLanguage && (n<spec.low || n>spec.high)) return spec.initial;
    return std::clamp(n,spec.low,spec.high);
}
std::wstring wideKey(std::size_t i) {
    std::string_view key=fields[i].id;
    return {key.begin(),key.end()};
}
bool readSection(const fs::path& file,Values& values) {
    bool complete=true;
    for (std::size_t i=0;i<Count;++i) {
        wchar_t text[32]{};
        const auto n=GetPrivateProfileStringW(L"Travel",wideKey(i).c_str(),L"",text,32,file.c_str());
        if (!n || n>=31) {complete=false;continue;}
        wchar_t* end{};
        errno=0;
        const long number=std::wcstol(text,&end,10);
        if (errno==ERANGE || !end || end==text || *end) {complete=false;continue;}
        values[i]=checked(i,static_cast<int>(number));
    }
    return complete;
}
} // namespace

fs::path path(const fs::path& data) {
    return data/L"F4SE/Plugins/RoadsBetweenFO4/Travel.ini";
}
Values read(const fs::path& data,bool korean) {
    std::scoped_lock lock(fileLock);
    auto values=defaults();
    if (korean) values[iLanguage]=1;
    std::error_code ec;
    const auto own=path(data);
    if (fs::exists(own,ec) || ec) {
        readSection(own,values);
    } else {
        // Before the first edit only. Never create or write the old MCM files.
        const auto old=data/L"MCM/Config/RoadsBetweenFO4/settings.ini";
        const auto user=data/L"MCM/Settings/RoadsBetweenFO4.ini";
        if (fs::is_regular_file(old,ec)) readSection(old,values);
        if (korean) values[iLanguage]=1;
        if (fs::is_regular_file(user,ec)) readSection(user,values);
    }
    return values;
}
bool save(const fs::path& data,const Values& values) {
    std::scoped_lock lock(fileLock);
    const auto own=path(data);
    std::error_code ec;
    fs::create_directories(own.parent_path(),ec);
    if (ec) return false;
    // A single double-NUL-terminated profile section. Keep other sections intact.
    std::wstring section;
    for (std::size_t i=0;i<Count;++i) {
        if (checked(i,values[i])!=values[i]) return false;
        section+=wideKey(i)+L"="+std::to_wstring(values[i]);
        section.push_back(L'\0');
    }
    if (!WritePrivateProfileSectionW(L"Travel",section.c_str(),own.c_str())) return false;
    Values persisted{};
    return readSection(own,persisted) && persisted==values;
}
travel::Config config(const Values& raw) {
    auto n=[&](Key key){return checked(key,raw[key]);};
    travel::Config c;
    c.language.index=n(iLanguage);
    c.korean=n(iLanguage)==1 || n(iLanguage)==2;
    c.koreanHud=n(iLanguage)==1;
    c.metric=n(iUnits)!=0;
    c.enabled=n(bEnabled)!=0;
    c.follow=n(bFollow)!=0;
    c.advanceTime=n(bPassTime)!=0;
    c.localGroups=n(bLocalGroups)!=0;
    c.vehicleEncounters=n(bVehicleEncounters)!=0;
    c.nativeSites=n(bVanilla)!=0;
    c.speed=n(iSpeed);
    c.pace=n(iPacePreset)+2;
    c.roadPace=travel::roadPaces[n(iRoadPreset)];
    c.airPace=travel::airPaces[n(iAirPreset)];
    c.rate=n(iChance);
    c.hostile=n(iHostile);
    c.friendly=n(iFriendly);
    c.uncertainGroups=n(bUncertainGroups)!=0;
    c.identifyPer=n(iIdentifyPer);
    c.limit=n(iLimit);
    c.difficulty=n(iDifficulty);
    c.wrongTurns=n(bWrongTurns)!=0;
    c.tales={n(bRoadStories)!=0,n(bStoryChains)!=0,n(bStoryCombat)!=0,n(iStoryCooldown),n(iStoryPriority),
        {n(iPeopleWeight),n(iSalvageWeight),n(iHazardWeight),n(iFactionWeight)}};
    c.tales.custom=n(bCustomStories)!=0;
    c.tales.customChance=n(iCustomStoryChance);
    return c;
}
const char* label(const lang::Text& strings,std::string_view key) {
    const auto entry=std::ranges::lower_bound(english,key,{},&DefaultText::key);
    const auto* fallback=entry!=std::end(english) && entry->key==key?entry->text:"";
    return strings.get("settings."+std::string(key),fallback);
}
} // namespace rb::prefs
