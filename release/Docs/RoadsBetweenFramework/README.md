# Roads Between Framework 0.6.2

## 0.6.2

Companions who are following you, including Dogmeat, now arrive with you whenever a trip on foot ends: at the destination, at a stop, or at an encounter. Companions told to wait stay where they are. Update `Scripts/RBFVanillaJourney.pex` together with the rest of the mod.

Scenario packs can now set `"companion": "required"` or `"none"`, so a story appears only with a companion or only when you travel alone. They can also name particular companions by form ID. [CompanionTrial.json](CompanionTrial.json) has examples to try.

The new condition comes from a second file, `F4SE/Plugins/RoadsBetweenFrameworkCompanion.dll`. Without it, everything else still works, but packs that use `companion` are skipped. `RoadsBetweenFramework.dll` is the unchanged 0.6.0 build and still reports version 0.6.0. Look for `Companion condition is ready` in `Documents/My Games/Fallout4/F4SE/RoadsBetweenFrameworkCompanion.log`.

**Scenario authors** can require player perks and keywords, equip another mod’s weapon or armour, or drain health, AP and custom resources on either outcome. [FieldTrial.json](FieldTrial.json) is a playable locksmith encounter. [ModTrap.json](ModTrap.json) is a disabled template with placeholder form IDs. Read [the author guide](SCENARIOS.md#player-conditions-and-outcomes) before installing either file.

**Controller users** can navigate the stock map with the game's normal controls. The mod's commands require keyboard input. Use F8 to plan, F6 to confirm, F7 to pause or resume and 1–4 for choices. There are no native gamepad bindings for these actions.

Travel on the original Fallout 4 Pip-Boy world map. Plan a dotted walking route, watch the ring move, then make decisions at encounters. Your character stays at the starting point until you arrive, stop or confirm a meeting or fight. Make a separate save before testing.

## Installation

Install the **OG-AE Travel MO2** ZIP as one mod in a separate profile with the stock Pip-Boy map. Keep Roads Between FO4 for Fusion Map in a different profile. Use the game files, F4SE and Address Library that match Fallout4.exe.

| Fallout 4 executable | F4SE | Address Library file under Data/F4SE/Plugins |
| --- | --- | --- |
| OG 1.10.163.0 | 0.6.23 | version-1-10-163-0.bin |
| AE 1.11.240.0 | 0.7.9 | version-1-11-240-0.bin |

Other runtimes, including 1.10.980 and 1.10.984, are unsupported. Launch with F4SE. Keep both DLLs, the settings JSON, Scripts/RBFVanillaJourney.pex and MCM/Config files together. Mod Configuration Menu (MCM) is optional. No ESP, interface replacement, HUDFramework or Fusion component is required. This edition supports walking and keyboard input. The interface is in English.

## How to travel

| Action | Keyboard |
| --- | --- |
| Open your outdoor world map, point at a marker or open ground and plot a route | F8 |
| Start, pause, resume or replay a preview without moving your character | F7 |
| Clear the plan or cancel a pending departure | Shift + F8 |
| Review a trip to a discovered location, then depart | F6 twice within 8 seconds |
| Pause or resume an actual journey | F7 |
| Respond to an encounter shown on the left | 1 to 4, as shown |
| Continue after a result or confirm a meeting or fight | F6 |
| End the journey at the last displayed point | F8, M, Tab or Esc |

A point you mark yourself or a location you have not discovered can be previewed only. Pick the destination with F8 again if it changes. Normal left click still uses vanilla commands before a journey. The travel controls take effect only on the world map. Keep the map open. Switching to a different page or losing the map without an explicit stop abandons the pending trip. A stop before any progress simply cancels it.

Your original arrow remains at the start. The ring is the travelling party. A solid stroke marks the completed portion, and dashes mark what remains. Distance and time estimates use 70 world units per metre and a default walking pace of 4 km/h. The bottom bar shows **game time**. Animation speed changes only how long you watch the route. Ordinary time can pass while the game closes the Pip-Boy and loads the destination.

## Encounters and saving

- The itinerary can include 80 written events with SPECIAL checks, 12 follow-up threads, travellers, enemies and nearby vanilla encounter sites. Short trips below 120 m have no encounters. The engine decides whether an original site actually starts a quest. Investigating ends the trip there.
- Known friendly travellers offer **Approach** and **Pass by**. For threats and unclassified groups you can sneak, detour, strike first or approach. High Perception reveals the group and its size. Attacking a friendly group makes it hostile even on a miss.
- Failed sneaking puts the closest actor about 6 m down the path. A failed detour adds 5 minutes to its usual cost. A failed opening shot loses the first hit. A successful shot removes 35% of the leader's current health when the group is placed. The displayed odds already include any bonus to the next roll.
- Stopping from an encounter or result ends travel there without starting an unconfirmed meeting or battle. Completed choices still count. Time is applied after relocation. Caps and supplies are settled once after a confirmed successful transfer. If the price is no longer affordable before departure from the map, the transfer is cancelled. Existing enemies can still attack at the destination. If combat has already begun, the scripted party can stay away.
- Keep the matching .fos and .f4se files together. Completed event history, cooldowns and follow-ups use the framework's own F4SE record. Trips in progress are never restored. The Fusion edition's history is separate.

## Route limits

The route follows connected outdoor navigation data for the active load order. A road is preferred where available. No route is offered across a disconnected gap. **Entrance** and **Exit** mark the current world's side of a two-way door. **Outside** keeps you outside an interior destination. **Approach** denotes a linked outdoor target and **Nearby** a walkable point close to the marker. An asterisk means some source records were unreadable. A path cannot guarantee that a mod has left the surface or the encounter space clear.

Start outdoors, standing, out of combat and within your carry limit. The framework checks the selected marker, the game's fast travel permission, the departure position and the player's state. It does not open interiors, drive vehicles, simulate walking through loaded cells or force vanilla encounters to run.

## Settings

With the matching **Mod Configuration Menu** installed, open **MCM → Roads Between Framework**. Travel, Encounters, Roadside stories and Custom scenarios provide 23 settings. MCM saves overrides in `Data/MCM/Settings/RoadsBetweenFramework.ini`. This mod never ships or edits that file.

Without MCM, edit `Data/F4SE/Plugins/RoadsBetweenFramework.json`. Use booleans and integers, and keep a copy of your edits. With MCM installed, **Use the settings JSON instead** on the main page selects the entire JSON file. Turn the switch off to use your MCM values again. The two sources are independent. Replan with **F8** after closing the menu. A malformed active setting limits the next plan to preview.

| Keys | Effect |
| --- | --- |
| enableTravel, followRoute, advanceTime, metric | Enable departure, camera following, game clock charges and kilometres instead of miles |
| animationPercent, walkingKph | Map animation from 25 to 400%, walking pace from 2 to 8 km/h |
| lowIntelligenceDetours | INT 1, 2 and 3 have a 45%, 30% and 15% chance to try a longer connected route during planning |
| encounterLimit | Maximum stops, 0 to 12. Set to 0 to disable all encounters |
| vanillaEncounterSites, localGroups | Look for vanilla triggers and infer eligible local parties in additional worldspaces |
| encounterChance, hostileChance, friendlyChance | Percentages from 0 to 100. The first applies to added encounters. The second chooses hostiles. The third applies to the remaining pool |
| difficulty, identifyPerception, unknownGroups | 0 easy, 1 standard, 2 hard. Identification threshold 1 to 15. Hide friendly or hostile intent at low PER when enabled |
| stories, followUps, storyCombat | Expanded event pool, later consequences and stories with combat outcomes. Turning off the expanded pool leaves three classic roadside events |
| storyCooldownHours, storyPriority | Repeat delay up to 168 game hours and a 0 to 100% chance to prefer one written event when eligible |
| customStories, customStoryChance | Load loose scenario packs (on) and set their share of eligible written stories (35% by default). Zero disables them, 100 prioritizes eligible packs. This percentage applies after a story is chosen |

## Adding custom scenarios

Install **Example Scenarios MO2** separately to try a damaged radio, the medic on the other end and a roadside toll. The main ZIP includes the 80 built-in stories. Add as many compatible packs as you like within the [pack limits](SCENARIOS.md). Place loose UTF-8 JSON files directly under `Data/F4SE/Plugins/RoadsBetweenFramework/Scenarios/`. In an MO2 archive, start with `F4SE/`.

Plan a route to an eligible marker with **F8**. Each plan keeps its own copy of the eligible packs. A missing dependency skips its pack, and a malformed file is reported in `RoadsBetweenFramework.log`. Pending leads and cooldowns use stable pack and story IDs in the co-save. The separate **Author Kit** includes a starter, both examples, an editor schema and an offline checker. See [Writing a scenario](SCENARIOS.md).

## Credits

Thanks to AGBFCED for sharing the original [Roads Between](https://github.com/AGBFCED/RoadsBetween) Skyrim project. The route and encounter systems build on Roads Between FO4. This edition uses F4SE and CommonLibF4. The notices directory includes the dependency licences.

