#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <ShlObj.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <iostream>
int wmain(int argc,wchar_t** argv) {
    namespace fs=std::filesystem;
    wchar_t exe[32768]{};
    GetModuleFileNameW(nullptr,exe,32768);
    auto out=fs::path(exe).parent_path()/"qa-probe.txt";
    std::ofstream log(out);
    wchar_t docs[MAX_PATH]{};
    SHGetFolderPathW(nullptr,CSIDL_PERSONAL,nullptr,SHGFP_TYPE_CURRENT,docs);
    const auto dir=fs::path(docs)/"My Games"/"Fallout4";
    auto ini=dir/"Fallout4.ini";
    log<<"privateLogs="<<fs::is_regular_file(dir/"F4SE"/"rb-qa-only-log.txt")<<std::endl;
    if (argc!=3 || !fs::is_regular_file(fs::path(argv[1])/"Fallout4.exe")) return 2;
    const auto data=fs::path(argv[1])/"Data"/"F4SE"/"Plugins";
    const bool old=std::wstring_view(argv[2])==L"og";
    wchar_t gameinit[512]{};
    GetPrivateProfileStringW(L"General",L"sLocalSavePath",L"",gameinit,512,ini.c_str());
    log<<"config="<<(std::wstring(gameinit)==L"__MO_Saves\\")<<std::endl;
    for(auto s:{"Saves","__MO_Saves","MO_Saves","__MO2_Saves"}) {
        std::ifstream in(dir/s/"rb-qa-only.txt");
        std::string code;
        in>>code;
        log<<s<<"="<<(code=="RoutesQA")<<std::endl;
    }
    if (!fs::is_directory(data)) { log<<"No virtual plugins directory"<<std::endl; return 3; }
    for (auto f:{"HeadlessHarness.dll","RBMapCapture.dll","FusionMap.dll","FusionFramework.dll","RoadsBetweenFO4.dll",
        old?"version-1-10-163-0.bin":"version-1-11-240-0.bin"}) {
        log<<f<<"="<<fs::exists(data/f)<<std::endl;
    }
    log<<"plugins: ";
    for(auto const& f : fs::directory_iterator(data)) if (f.path().extension()==".dll") log<<f.path().filename().string()<<" ";
    log<<std::endl;
    return 0;
}

