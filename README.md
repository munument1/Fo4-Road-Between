# Roads Between FO4 1.3.2

**Scenario authors** can require player perks and keywords, equip another mod’s weapon or armour, or drain health, AP and custom resources on either outcome. [FieldTrial.json](FieldTrial.json) is a playable locksmith encounter. [ModTrap.json](ModTrap.json) is a disabled template with placeholder form IDs. Read [the author guide](SCENARIOS.md#player-conditions-and-outcomes) before installing either file.

**Controller support is partial.** Roads Between uses keyboard input to open the route picker (F8) and depart (F7). After departure, use the D-pad to move between choices, A to select or confirm, X to pause or resume, and B to request a stop. The landing rules still apply in flight.

**JSON scenario packs**  
Add your own stories alongside the 80 built-in encounters. Try the optional Example Scenarios file or start with [the author guide](SCENARIOS.md) and QuickStart.json. The shared folder works with either map edition. Install only the Fusion Map travel DLL in this profile.

Open **Fusion Settings → Script Extender → Roads Between → Custom scenarios** to enable packs or set their share. Plan a new route to apply changes. Ground vehicles skip encounters by default and can opt in to peaceful stories. Flights always skip encounters.

**Vehicle destinations**  
When driving or flying, pick a verified outdoor location in your current world. If a marker leads indoors, belongs to a separate city world, or cannot be verified, choose open ground on the road outside the entrance. For example, Vault 81's outdoor marker is available and the Atrium marker is blocked. Walking and free outdoor point selection are unchanged. This update adds no new dependency.

Plan a route outdoors, watch your journey on Fusion Map and decide what to do when something happens on the road. A solid gold line marks the ground you have covered. White dashes show the route ahead. The game stays paused while your marker moves. Your character stays at the starting point until you stop along the route, arrive, investigate a local encounter site or confirm a meeting or fight.

80 roadside stories, 12 follow-ups, real inventory changes and optional wrong turns for low-INT walkers. Known friendly groups offer **Approach** and **Pass by**. One plugin supports both game builds listed below.

**Vehicle and aircraft travel is experimental.** Test it on a separate profile and save. Parking, physics and camera recovery depend on Fusion Vehicles and local terrain.

## Installation

Choose the row matching your Fallout4.exe. Use [F4SE](https://f4se.silverlock.org/) and the [Address Library](https://www.nexusmods.com/fallout4/mods/47327) for that runtime.

| Game | F4SE | Address Library file |
|---|---|---|
| OG 1.10.163.0 | 0.6.23 | `version-1-10-163-0.bin` |
| AE 1.11.240.0 | 0.7.9 | `version-1-11-240-0.bin` |

Only these two builds are supported. Install matching releases of **Fusion Framework** and **Fusion Map**. The reference pairs are 2.2.0, 3.0.0, 3.1.0 and Map 4.0.0 with Framework 4.0.1. In MO2 install `RoadsBetweenFO4-1.3.2-FusionMap-MO2.zip` as a complete replacement. Keep a separate copy of your own `Travel.ini` and `Translations/custom.json` if you saved them inside the previous installation. Keep the DLL, `Scripts/RoadsBetweenJourney.pex` and both translation JSONs together. Launch through F4SE. No ESP or Mod Configuration Menu is required.

**Upgrading from 1.0.0** — Finish the active trip first. Keep your existing game save and matching .f4se file. The first journey starts with empty story history. Missing settings use the new defaults. An explicit choice in Travel.ini takes precedence.

**Upgrading from 0.8 or earlier** — Disable the old Roads Between MCM language patch and replace the old main installation to avoid stale menu files. Other mods can still use MCM. Your previous `[Travel]` values are read until you save an edit or reset in Fusion Settings. The old files are never written.

**After a Fusion update** the plugin checks the functions it needs in Framework 2.2 and later. There is no upper version limit. The dotted route depends on seven parts of Fusion Map, including its drawing and projection functions. A rebuilt or relocated copy that still matches a reviewed layout can work without a Roads Between update. The check runs on the loaded module and leaves installed files unchanged. Look for `dashed (verified Fusion Map)` in the F4SE log.

If the layout changes, another mod replaces the drawing call, a required interface is missing, or `Dashed=0`, the plugin can still request RouteLink v1 arrow previews. F7 journeys need the verified map layer. Major API changes and new Fallout 4 runtimes need a separate review.

The settings page registers with Fusion Framework directly. It does not modify Fusion Map. Updating Map may disable dashed travel until the new build is checked. A change to Framework’s settings interface can also require a plugin update. The settings file remains usable independently.

## Take a trip

1. Outside, press **F8** and click a location or a point on the map. Confirm with **Enter**. Choose a spot on the approach if a location icon sits above a building or an interior door.
2. Check the dashed route and the estimated time. Press **F7** to depart. The panel at the bottom shows distance covered, distance remaining, time left and projected arrival. The actual character stays at the origin during the map animation.
3. Press **Space** to pause or resume. During an encounter, use the number keys, click a choice, or select with the arrow keys and confirm with Enter. Press **Enter** on the result to continue travelling, meet a group or begin combat.
4. After departure, press **M** (or your rebound Fusion Map key), **Esc** or **B** on a controller, or click **Stop here**. The map closes and play resumes at the latest visible marker. This also works while paused and on encounter choice and result screens. Stopping at an encounter dismisses any unconfirmed meeting, combat or opening hit. If you already chose a story action, its costs and rewards still apply on a successful stop. Normal enemies already in the area can still react.
5. While choosing a destination, **Esc** still cancels the selection. During normal gameplay, **Shift + F8** clears a preview. If the map stays open after confirming a transfer, close it with Esc. Read and dismiss any quest messages normally. Travel timeouts pause while they are open. Returning to the main menu clears the route.

Only distance already covered and time spent on decisions count toward the clock. For a partial trip the minimum is one game minute on foot or one second in a vehicle, unless clock changes are off. Stopping before the marker moves leaves you at the start. A lost map or panel without a stop command also leaves you at the start. During a flight, **Stop here** looks for dry ground near the marker. If there is no landing site, a notice appears above the travel panel and the flight resumes, even from pause. The route, distance covered and destination stay the same. Press Stop here again when you reach land. There is no automatic stop or extra time charge. If the map key closed Fusion Map, the plugin tries once to restore the map. If it cannot recover the map, you stay at the start.

A dry navigation surface is only a candidate. Fusion Vehicles still handles the final placement and boarding. A blocked parking spot after a transfer is a separate case. The destination chosen before departure still needs dry ground.

The route disappears after a transfer. Pick a new route when you are ready to continue. There is no automatic walking, player invulnerability or suppression of normal world encounters. Hazards and enemies can affect you when the world resumes.

### Wrong turns at low INT

Enabled by default in **Fusion Settings → Script Extender → Roads Between**. When you plan a walking route of at least 120 m, INT 1, 2 or 3 gives a 45%, 30% or 15% chance to look for a longer path. The extra distance is capped at 20%, 15% or 10% respectively and never exceeds 300 m. The path must stay connected on dry ground. If a suitable detour exists, the preview shows the extra distance and includes it in the route and time estimate. Otherwise you keep the original route. INT 4 and above, ground vehicles and flights are unaffected.

## Driving and flying

[Fusion Vehicles](https://www.nexusmods.com/fallout4/mods/112130) is optional. The 2.2.0, 3.0.0 and 3.1.0 downloads use the riding API. The 3.0.0 download reports 3.0.1 in its DLL. Version 4.0.0 is accepted but has not been tested with this release. Take the driver's or pilot's seat, then press **F8** to plan a new route. Plan again if you change vehicles or get out.

| Travel mode | Map marker and route | Encounters |
|---|---|---|
| Walking | Original directional marker and walking route | Your usual settings |
| Driving | Car marker and stronger road preference | Off by default. Enable **Ground vehicle encounters** in Fusion Settings to use the usual chances and stop limit. |
| Flying | Aircraft marker and a straight line to dry ground | Always skipped, including when ground vehicle encounters are on |

The switch covers friendly and hostile groups, short events and investigations of existing encounter sites. It affects each new road trip. It leaves walking unchanged. Add `bVehicleEncounters=1` under `[Travel]` in `Travel.ini` to enable it manually.

When you spot a group in a ground vehicle, there are two choices.

| Key | Driving choice | Outcome |
|---|---|---|
| 1 | Drive past | Guaranteed. Continue immediately with no roll, delay or extra actors. Keep any tip bonus. |
| 2 | Stop and meet | Press **Enter** to confirm. If the group is hostile, combat begins at the stop. Friendly travellers stay peaceful. Neither side takes an opening hit. |

Low PER can hide the group's identity until you meet them. The options for local sites and short events stay the same. On foot, all four group choices remain available.

Ground routes can leave the road to follow connecting dry terrain. A line on the map cannot guarantee clearance for a particular vehicle. Flight paths can cross water and gaps in the ground network. The plugin reads the active vehicle catalogs and the Framework's seat API. You do not need a separate model list.

If you start in first person, the camera briefly switches to third person while loading the destination and returns to first person once you are back in the same driver's seat. Starting in third person leaves that view unchanged.

The game handles fast travel and Fusion Vehicles finds space to park and puts you back at the controls. A trip can be blocked by combat or travel restrictions. Mounted travel is unavailable in Survival, in a passenger or gunner seat, in a boat or with an unidentified vehicle. Standing on the deck of an airship is outside the pilot's seat. If you stop to meet a group, the plugin checks that you are back in the same driver's seat. It uses the vehicle bounds and your position to find room on the route for everyone. If there is too little space, the group does not appear. If boarding fails, check the area. There is no automatic retry. Normal enemies and events at the destination can still react to you.

**Arrival protection.** The transferred vehicle is protected while Fusion Vehicles reboards the driver, then for three real seconds from the first confirmed driver or pilot seat. Boarding protection times out after five seconds if the seat is missing. During protection, the vehicle can take no ordinary destructible-object damage, including real impacts, bullets, explosions and burning. The player, other vehicles and regular fast travel receive no such protection. Dismounting, switching vehicles and loading a save end it early. Prior damage remains. If the required game calls are already modified or the supported vehicle build cannot be verified, the route remains available for preview only.

## Reading the clock

**Duration, time left and ETA use the in-game clock.** On foot at the defaults, a 0.27-mile trip (about 432 m) takes 7 game minutes. The marker moves for about 8 real seconds. Pausing or reading a choice stops progress. Loading takes additional time.

| Travel mode | Default speed | In-game time per km | Map playback for 1 km at 100% |
| --- | --- | --- | --- |
| Walking | 2.5 mph / 4 km/h | 15 min | 18.2 s |
| Ground vehicle | 18.6 mph / 30 km/h | 2 min | 9.1 s on a straight route |
| Aircraft | 55.9 mph / 90 km/h | 40 s | 4.5 s |

- **Map playback speed** changes playback only. Short routes leave at least 3 seconds to stop on foot, 2 by road and 1.5 by air. Long road detours play faster to keep the marker moving.
- **Walking speed**, **Ground speed** and **Airspeed** set the travel clock independently. Roads include turns. A flight uses the direct route. A mid-route stop bills only the part reached. Time is rounded up to a game minute on foot and a game second when riding. The `~` arrival time is an estimate. Normal clock ticks can affect the result.
- For a mounted trip, the plugin recognizes its own temporary marker and uses the engine's fast travel calculation once. It leaves global speed and time scale settings alone. Choices can add delays.
- Turn off **Advance the game clock** to skip the journey charge and delays in all three modes. Duration is still shown. A frozen time scale keeps the mounted clock frozen.

## Encounters

**Local sites** come from the game's actual travel, camp, scene and object encounter triggers. Investigate ends the journey at a nearby point on your connected path. Pass by keeps you on the map. The game's own scripts decide what happens. A site may already be in use, on cooldown or quiet. The plugin does not force a quest to start, reset it or clone its actors. Scripted ambushes, checkpoints, conditional references and custom encounter systems are outside this detection method.

**Groups** can include one to five people or creatures. The message tells you whether the group is hostile or friendly. At PER 6 or higher, the map shows the group type and size. For example, `x3` means three in total. Lower PER hides the number. Turn on **Hide disposition at low PER** if you want both sides to look and act the same on the map until you commit. The PER threshold is configurable. The game uses your SPECIAL at departure.

**Recognized friends on foot** offer **1 Approach** and **2 Pass by**. Approach lets you confirm a peaceful meeting. Pass by keeps you travelling without a roll, delay or new actors. If low PER hides the group's disposition, the four choices below remain available. An attack on an unidentified friendly group turns it hostile.

| Key | On foot, hostile or unidentified | Outcome |
|---|---|---|
| 1 | Sneak past · AGI | Spend 2 game minutes. Failure puts the leader about 6 m ahead on the path. |
| 2 | Detour · END | Spend 8 minutes. Failure costs 5 more minutes, 13 in total, and you meet the group. |
| 3 | Strike first · PER | Fight the entire group even on a miss. A hit removes 35% of the leader's current health. Attacking civilians turns them all hostile. |
| 4 | Approach | No roll, delay or opening damage. Meet civilians peacefully or face enemies where you stopped. |

Press **Enter** on the result to commit. Sneaking and detouring let you continue on the map if successful. Failure ends your journey at the group. Civilians remain peaceful unless attacked. There is no automatic damage to the player. Use Stop here before confirming to resume at the marker without starting that encounter. Once you confirm, the transfer cannot be cancelled.

### How many will you meet?

| Encounter | Size |
|---|---:|
| Settlers | 1–3 |
| Travelling trader | 1 trader and 1–2 guards |
| Raiders, feral ghouls | 2–5 |
| Wild dogs, Gunners, synths, trappers and Nuka-World gangs | 2–4 |
| Super mutants, Brotherhood, Railroad, Rust Devils, Mechanist and rogue robots | 2–3 |
| Yao guai | 1 |
| Local enemies in mod worlds | 1–3, or 1 for a recognised large creature |

At player levels 1–9, hostile groups have up to three members. At levels 10–19 the cap rises to four, then to five at level 20. Each group keeps its own limits. Ordinary local enemies in mod worlds have a cap of two below level 10. Solitary creatures always appear alone.

The group size is fixed when the encounter appears. On tight routes the group may be reduced to its minimum before you see the encounter. Once offered, the entire group must fit, including after parking. If space is too tight, the plugin skips the encounter. Quests at standard encounter sites control their own actors.

- Friendly encounters include a trader with an escort or settlers. They are new local actors. The plugin leaves existing residents, faction diplomacy and quests alone. It does not add a recruitment or barter system.
- Commonwealth hostiles include raiders, feral ghouls and wild dogs. Gunners enter the pool at level 8, super mutants at 10 and yao guai at 16. The leader uses a vanilla level band and the other members normally use the previous band. Actual levels and equipment come from the loaded game forms.
- In the Commonwealth, Brotherhood patrols require the Prydwen's arrival. Railroad agents require contact through their quest line or a history of joining. Each group also requires expulsion and a current enemy relationship. Membership, allied status and a destroyed faction rule them out.
- All members need distinct points on the route. They stay disabled until the loading fade has cleared and you can play. If a fight starts nearby, controls stay blocked or you leave the area, the plugin skips the group and opening hit. Picking Approach at a friendly group cannot protect you from other enemies nearby.

### Roadside stories

Built-in stories offer two actions. Pack authors can provide one to three. You can always pass for free. The 80 stories include repairs, deals, hazards and faction encounters. Availability depends on where and when you travel, your level and the state of the world. Twelve stories follow earlier decisions. You can disable those links without erasing leads you already have.

- The panel shows any required supplies. A choice can cost caps or an item even when the check fails. Earlier gains and costs on this trip count towards later offers.
- After a successful arrival or mid-route stop, the plugin settles the balance once and records the outcome. A failed transfer pays nothing. History is stored in your save's F4SE companion file. There is no cross-character progress.
- A story may change your remaining travel time or give a bonus to the next roll. A bonus of +25 pts raises 40% to 65%, capped at 100%. The displayed chance includes it. Passing preserves the bonus. Rolling spends it. Unused bonuses expire at the end of the trip.
- Some failed checks on foot can lead to combat. Press **Enter** to accept the fight. **Stop here** ends the trip at the marker without starting the unconfirmed fight. Nearby enemies may still react.

Shown chances include current SPECIAL values, Luck, difficulty and stored bonuses. A roll from 1 to 100 succeeds at or below the displayed chance. There are no stops on trips shorter than 120 metres. The game’s own sites normally take priority. The story priority setting can reserve one stop after a successful extra encounter roll. The extra chance is tested roughly once per 500 metres, with a minimum of one opportunity on eligible trips. Stops close together or without safe positions for everyone may be skipped.

### Who can appear in each region

| Region | Additional hostile groups |
|---|---|
| Commonwealth | Institute synths from level 5 after expulsion and only during active hostility. Membership, friendly relations or destruction of the Institute rule them out. |
| Commonwealth with Automatron | Once robot attacks begin, level 15 opens Rust Devils and Mechanist robots. After the ending, rogue robots replace Mechanist patrols when follow-up jobs are available. A level-matched robot leads each Rust Devil group. The game rolls the human escorts' levels and equipment. |
| Far Harbor island | Trappers from level 8. Extra raiders and Gunners stay off the island. |
| Nuka-World | Disciples, Operators and the Pack from level 14. Each gang must have rebelled or expelled you and must currently be hostile. Ordinary raider and super mutant groups are omitted here. |

Only active DLC files contribute groups. Reaching a level or stage makes the group eligible for a roll. Members and allies cannot be selected as enemies. The plugin checks your level, faction relationships and actor templates again before transfer.

### New worldspaces

No per-mod registry is required. Outside these three main worlds, the plugin reads recurring outdoor placements and leveled actor lists from the current worldspace. A new group uses eligible local actor bases. Existing actors stay where they are. Each eligible faction receives one slot regardless of how many variants it has. With sufficient Perception, the panel shows the loaded faction name, then the lead NPC's name if the faction has none. If both are unavailable, it shows the localized label for a local group. The three official worlds keep their preset group names.

- The index uses the winning records and resolves master and light-plugin references against the active load order. It skips disabled and conditional placements, scripts, direct quest assignments, unique and protected actors, and template combinations it cannot safely separate.
- Arbitrary mod scripts and every story condition cannot be inferred from static records. Turn off **Use local enemies in mod worlds** if a particular world works better without these encounters. Pick a new route after changing settings.
- Local deathclaws, yao guai, behemoths, mirelurk queens and fog crawlers are treated as solitary if their own or inherited NPC editor IDs indicate that species. Custom names may be missed. This only affects existing candidates. It does not add any species to a world.
- If the index is incomplete or no safe local candidates qualify, no extra group is added. The plugin does not import a default Commonwealth enemy, trader or settler group. Standard game sites and map-only stories remain independent.

## Settings

Press **Esc → Fusion Settings → Script Extender → Roads Between**. The 31 options include a per-row reset and **Reset All**. English and miles are the defaults. **Language** updates the page immediately. Choose a new F8 route to apply changes to travel. **Korean** includes the map, settings and HUD. **Korean map only** uses Korean for the map and settings with English HUD notifications if your game fonts lack Korean glyphs. Fusion Map and the shared window keep their own language.

For another language, copy `F4SE/Plugins/RoadsBetweenFO4/Translations/en.json` to `custom.json` beside it and edit the text. Select **Custom** or **Custom map only**. The single file covers the travel display, notifications and settings. See the [translation guide](TRANSLATION.md).

Changes are saved under `[Travel]` in `Data/F4SE/Plugins/RoadsBetweenFO4/Travel.ini`. With MO2 this may appear in Overwrite. The main archive leaves this file out to preserve user preferences. To edit manually, close the game and set only the keys you need. Defaults are shown below.

```ini
[Travel]
iLanguage=0
iUnits=0
bEnabled=1
bFollow=1
bPassTime=1
bVanilla=1
bLocalGroups=1
bVehicleEncounters=0
iSpeed=100
iPacePreset=2
iRoadPreset=4
iAirPreset=1
iChance=65
iHostile=60
iFriendly=50
bUncertainGroups=0
iIdentifyPer=6
iLimit=3
iDifficulty=1
bWrongTurns=1
bRoadStories=1
bStoryChains=1
bStoryCombat=1
iStoryCooldown=72
iStoryPriority=50
iPeopleWeight=100
iSalvageWeight=100
iHazardWeight=100
iFactionWeight=100
bCustomStories=1
iCustomStoryChance=35
```

| Setting | Values |
|---|---|
| iLanguage / iUnits | 0 English, 1 Korean, 2 Korean map only, 3 Custom, 4 Custom map only. Units use 0 for miles and 1 for metric |
| bEnabled / bFollow | Set either to 0 for preview only or to stop automatic map panning, respectively |
| bPassTime | Set to 0 to show estimates without advancing the game clock |
| bVanilla | Set to 0 to skip local encounter offers |
| bLocalGroups | Set to 0 to skip extra local enemies in mod worlds |
| bVehicleEncounters | Set to 1 for encounters on ground trips. Flights always skip encounters |
| iSpeed | 25 to 400 percent of map animation speed |
| iPacePreset | 0 to 6 selects 2 to 8 km/h. Default 2 is about 2.5 mph |
| iRoadPreset | 0–7 selects 10, 15, 20, 25, 30, 40, 50 or 60 km/h. Default 4 |
| iAirPreset | 0–6 selects 75, 90, 120, 150, 180, 240 or 300 km/h. Default 1 |
| iChance / iHostile | 0 to 100 for the chance of an extra event and the share that are hostile |
| iFriendly | Percentage of non-hostile extra encounters that are friendly groups. The rest are stories |
| bUncertainGroups | 0 always shows disposition. Set to 1 to conceal it below the PER threshold |
| iIdentifyPer | 1 to 10. At this PER or higher you also see the group type and size |
| iLimit | 0 to 8 stops per trip including local sites. Use 0 for uninterrupted travel |
| iDifficulty | 0 easy adds 15 percentage points, 1 normal, 2 hard subtracts 15 |
| bWrongTurns | 1 allows longer walking routes at INT 1–3. Set to 0 to disable |
| bRoadStories | 1 enables the 80 stories. Set to 0 for the three original tip events |
| bStoryChains | 1 enables follow-ups. 0 keeps existing leads on hold |
| bStoryCombat | 1 permits story fights on foot. Set to 0 to exclude them. Group rules stay the same |
| iStoryCooldown | 0–168 game hours. Default 72. A story can only happen once per trip |
| iStoryPriority | 0–100% chance to reserve one successful extra roll for a story. Default 50 |
| iPeopleWeight / iSalvageWeight | Relative weights for travellers and trade, and salvage and equipment. Each defaults to 100, range 0–200 |
| iHazardWeight / iFactionWeight | Relative weights for terrain hazards and faction stories. Each defaults to 100, range 0–200. Zero excludes a category |
| bCustomStories / iCustomStoryChance | Load external JSON stories and set their share when both pools are eligible. Defaults are on and 35%. Zero disables packs |

Outside the reserved story slot, default extra rolls target 60% hostile groups, 20% friendly groups and 20% stories before eligibility and placement checks. Use `iHostile=0` and `iFriendly=0` for stories only, or `iHostile=0` and `iFriendly=100` for friendly groups only. The local site setting remains independent.

Use `iChance=0` with `bVanilla=1` to offer only the game's own encounter sites. Even with all map encounters disabled, enemies already at the destination can attack once gameplay resumes. The F8 binding is the decimal Windows virtual key in `Data/F4SE/Plugins/RoadsBetweenFO4.ini`. Restart the game after changing that file.

## Limits and troubleshooting

- Both ends must be on the same outdoor world. The plugin reads active plugin records and follows connected exterior Fallout 4 navigation meshes. Compatible new worlds need no manual registration. Fusion Map must be able to display the world. Roads, water, bridges and stacked floors depend on the quality of those records. Live changes to buildings, locks and quest restrictions may not be reflected.
- The default distance estimate uses 70 world units per metre. Travel time includes the distance completed and delays from choices. Walking time is applied once the new position is confirmed. The engine charges mounted time during the transfer, before the final seat check. If boarding fails, that time may have passed. The estimate does not include loading or time spent after gameplay resumes.
- You must be near the original departure point, within carry capacity and out of combat. The script checks movement and fast travel controls and rejects certain scenes and player states. A travel check is separate from normal map-marker fast travel. Try a separate save first. Do not remove the script or save during a transfer.
- Check `Documents/My Games/Fallout4/F4SE/RoadsBetweenFO4.log` for the renderer, Journey script registration, transfer results and site references. If the destination could not be verified or a group failed to appear, check your surroundings before trying again. The plugin never retries an uncertain transfer automatically.
- The route itself is temporary. Player movement, elapsed time, inventory, story history, spawned groups and normal quest outcomes can affect subsequent saves. To uninstall, finish the trip or stop along the route first, exit the game and disable the mod and its optional translation in MO2.

## Credits

**[AGBFCED](https://github.com/AGBFCED)** is the original author of [Roads Between for Skyrim](https://github.com/AGBFCED/RoadsBetween). Special thanks for sharing the source code and making this Fallout 4 adaptation possible. This plugin is a separate Fallout 4 implementation. See [THIRD_PARTY.md](THIRD_PARTY.md) for dependencies and notices.
