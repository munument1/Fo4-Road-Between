set_xmakever("3.1.0")
-- Keep local build paths out of diagnostics. A one-element group preserves spaces in the MSVC option.
if is_plat("windows") and is_mode("releasedbg") then
    add_cxxflags("/experimental:deterministic", {tools = "cl", force = true})
    add_cxxflags({"/pathmap:" .. os.projectdir() .. "=RoadsBetweenFO4"},
        {tools = "cl", force = true, expand = false})
end
includes("vendor/commonlibf4")
set_project("RoadsBetweenFO4")
set_version("1.3.1")
set_languages("c++23")
set_encodings("utf-8")
set_warnings("allextra")
add_rules("mode.debug", "mode.releasedbg")
add_requires("nlohmann_json v3.12.0", "zlib v1.4")
add_requires("spdlog v1.16.0", {configs = {header_only = false, wchar = true, std_format = true}})

target("rbcore")
    set_kind("static")
    add_files("src/MapCompatibility.cpp")
    add_files("src/VehicleCatalog.cpp", "src/Translation.cpp", "src/TravelSettings.cpp")
    add_files("src/Nav.cpp", "src/Residents.cpp", "src/Routes.cpp", "src/Dashes.cpp", "src/Journey.cpp", "src/Encounters.cpp", "src/Regions.cpp", "src/Stories.cpp", "src/ScenarioPacks.cpp")
    add_includedirs("src", {public = true})
    add_packages("nlohmann_json", "zlib", {public = true})
    add_defines("NOMINMAX", "WIN32_LEAN_AND_MEAN", {public = true})

target("RoadsBetweenFO4")
    add_rules("commonlibf4.plugin", {
        name = "RoadsBetweenFO4",
        plugin_template = path.join(os.projectdir(), "src", "commonlibf4-plugin.cpp.in"),
        author = "RoadsBetweenFO4",
        description = "Fallout 4 NAVM routes and map travel for Fusion Map"
    })
    add_deps("rbcore")
    add_files("src/Vehicles.cpp", "src/RideControl.cpp", "src/FusionSettings.cpp")
    add_files("src/Plugin.cpp", "src/StoryRuntime.cpp", "src/MapOverlay.cpp", "src/TravelPanel.cpp", "src/TripDriver.cpp")
    add_includedirs("vendor/FusionFramework/include")
    add_packages("spdlog")
    add_defines("COMMONLIB_RUNTIMECOUNT=3")
    add_syslinks("user32", "shell32", "ole32", "bcrypt")
    add_shflags("/PDBALTPATH:RoadsBetweenFO4.pdb", {force = true})

target("rbtest")
    set_kind("binary")
    set_default(false)
    add_deps("rbcore")
    add_files("tests/Host.cpp", "tests/ScenarioTests.cpp", "tests/StoryTests.cpp", "tests/TripTests.cpp", "tests/GroupTests.cpp", "tests/TranslationTests.cpp", "tests/SettingsTests.cpp", "tests/RideSessionTests.cpp")
    add_includedirs("vendor/FusionMap/src")


target("rbprobe")
    set_kind("binary")
    set_default(false)
    add_files("tests/Probe.cpp")
    add_syslinks("shell32")

target("RBMapCapture")
    set_default(false)
    add_rules("commonlibf4.plugin", {name = "RBMapCapture", author = "RoadsBetweenFO4", description = "Local headless test client only",
        plugin_template = path.join(os.projectdir(), "src", "commonlibf4-plugin.cpp.in")})
    add_includedirs("src")
    add_files("tests/Capture.cpp")
    add_includedirs("vendor/FusionFramework/include")
    add_defines("COMMONLIB_RUNTIMECOUNT=3","NOMINMAX","WIN32_LEAN_AND_MEAN")
    add_packages("nlohmann_json","spdlog")
    add_syslinks("d3d11","ole32","windowscodecs")

target("rbmapcheck")
    set_kind("binary")
    set_default(false)
    add_deps("rbcore")
    add_files("tests/MapCheck.cpp")
    add_syslinks("bcrypt")
