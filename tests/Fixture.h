#pragma once
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
void require(bool,const std::string&);
namespace fixture {
namespace fs=std::filesystem;
inline fs::path make(const char* group) {
    const auto dir=fs::current_path()/"build"/"fixtures"/group/
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    require(fs::create_directories(dir),"create an isolated settings test directory");
    return dir;
}
inline void write(const fs::path& file,const std::string& contents) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file,std::ios::binary);
    out.write(contents.data(),std::streamsize(contents.size()));
    out.close();
    require(out.good(),"test fixture write failed");
}
inline std::string read(const fs::path& file) {
    std::ifstream in(file,std::ios::binary);
    require(bool(in),"run travel_tests from the native directory");
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
} // namespace fixture
