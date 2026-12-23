// RBF-Check.exe in the Scenario Author Kit. Reads packs with the shared parser
// of the Fusion Map edition 1.3.1 and never writes a file.
#include "ScenarioPacks.h"
#include <cstdio>
#include <exception>

using namespace rb::travel::stories;
int wmain(int argc,wchar_t** argv) {
    if (argc!=2) {
        std::puts("Usage: RBF-Check.exe <pack.json or Scenarios folder>\n"
                  "Pass a folder to catch duplicate pack IDs. No files will be written.");
        return 2;
    }
    try {
        const auto library=loadPacks(argv[1],{},[](const std::string& s){std::puts(s.c_str());},{},true);
        bool ok=library && !library->rejected && !library->stories.empty();
        // The framework keeps the companion condition in one of the 8 perk places.
        if (library) for (const auto& s:library->stories)
            if (s.requiresPlayer.companion!=Party::any && s.requiresPlayer.perks.back()) {
                std::printf("Scenarios: %s: companion counts as a perk condition here, use at most 7 in requiresPerks\n",s.key);
                ok=false;
            }
        std::puts(ok?"PASS. Game dependencies, world IDs and fonts still depend on the active setup.":
                     "FAIL. Check the JSON and the pack IDs.");
        return ok?0:1;
    } catch (const std::exception& e) {
        std::printf("FAIL. %s\n",e.what());
        return 1;
    }
}
