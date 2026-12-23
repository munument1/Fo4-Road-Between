set_xmakever("3.1.0")
-- CommonLibF4 is the copy in native/vendor of the Fusion Map edition source.
local commonlib = os.getenv("RB_COMMONLIBF4") or "vendor/commonlibf4"
if is_plat("windows") and is_mode("releasedbg") then
    add_cxxflags("/experimental:deterministic", {tools = "cl", force = true})
    add_cxxflags({"/pathmap:" .. os.projectdir() .. "=Companion"}, {tools = "cl", force = true, expand = false})
    add_cxxflags({"/pathmap:" .. path.absolute(commonlib) .. "=commonlibf4"}, {tools = "cl", force = true, expand = false})
end
includes(commonlib)
set_project("RoadsBetweenFrameworkCompanion")
set_version("0.6.2")
set_languages("c++23")
set_encodings("utf-8")
set_warnings("allextra")
add_rules("mode.debug", "mode.releasedbg")
add_requires("nlohmann_json v3.12.0")
add_requires("spdlog v1.16.0", {configs = {header_only = false, wchar = true, std_format = true}})
add_defines("NOMINMAX", "WIN32_LEAN_AND_MEAN")

target("RoadsBetweenFrameworkCompanion")
    add_rules("commonlibf4.plugin", {
        name = "RoadsBetweenFrameworkCompanion",
        plugin_template = path.join(os.projectdir(), "src", "commonlibf4-plugin.cpp.in"),
        author = "RoadsBetweenFramework",
        description = "Companion condition for Roads Between Framework scenarios"
    })
    add_includedirs("src")
    add_files("src/Plugin.cpp", "src/Bridge.cpp")
    add_packages("nlohmann_json", "spdlog")
    add_defines("COMMONLIB_RUNTIMECOUNT=3")
    add_shflags("/PDBALTPATH:RoadsBetweenFrameworkCompanion.pdb", {force = true})

-- Runs the bridge against the released RoadsBetweenFramework.dll, without the game.
-- RB_STORIES is the src folder of the Fusion Map edition 1.3.0, whose types it shares.
target("bridgetest")
    set_kind("shared")
    set_default(false)
    add_includedirs("src", os.getenv("RB_STORIES") or "stories")
    add_files("tests/BridgeTest.cpp", "src/Bridge.cpp")
    add_packages("nlohmann_json")
