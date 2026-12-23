# Writing a Roads Between Framework scenario

## Put your first story on the road

1. Extract the optional Author Kit to a working folder. Copy QuickStart.json, give the pack and story unique IDs and edit the words and effects. Save as UTF-8. The active Pip-Boy font must support your characters.
2. From PowerShell inside the kit, check your file or a folder. The offline reader checks disabled packs too. A folder check catches duplicate pack IDs. The game still decides which plugins, worldspaces and fonts are available.

~~~powershell
.\RBF-Check.exe .\QuickStart.json
.\RBF-Check.exe .\Examples
~~~

3. In an MO2 ZIP, put the loose file at `F4SE/Plugins/RoadsBetweenFramework/Scenarios/MyStory.json`. The full path starts at Data. Keep the editor schema, checker and unedited templates outside that folder. Associate scenario-pack.schema.json through editor settings.
4. Point at a discovered marker and press F8. The framework reads JSON files directly inside Scenarios for each eligible plan. The current trip keeps its own copy. To test a story, use a route over 120 m. Enable stories and customStories. Set encounterLimit to at least 1, encounterChance, storyPriority and customStoryChance to 100 and both group chances to 0. The framework can still draw a built-in story when your pack has no eligible event.

## Smallest useful example

~~~json
{
  "schemaVersion": 1,
  "id": "sunset-mail",
  "stories": [{
    "id": "letter",
    "title": "Late delivery",
    "text": "Something rattles inside the rusty mailbox.",
    "actions": [{
      "label": "Open the envelope",
      "minutes": 2,
      "win": {"text": "Five caps tumble into your hand.", "gain": ["caps", 5]}
    }]
  }]
}
~~~

## Field guide

- Pack and story IDs start with a lowercase ASCII letter. Use up to 48 lowercase letters, digits, underscores or hyphens. Keep IDs stable. The co-save tracks `pack/story` across filename, text and ordering changes.
- A pack requires schemaVersion 1, id and stories (1–64). Optional fields include name (96 characters), enabled (defaults to true) and requiresPlugins (up to 32 plugin filenames).
- A story requires id, title (48 characters), text (200 characters) and actions (1–3). A free Pass by is always last. Keep display text on one line.
- An action requires label (40 characters) and win. Add minutes (0–30) and cost if needed. A stat check requires a lose result. Pick STR, PER, END, CHA, INT, AGI or LCK. The base chance is 12 by default (0–50, only with stat). Add eight times the checked stat, twice Luck, the difficulty adjustment and the pending bonus. The result is limited to 5–100%. An attempt costs supplies even if it fails.
- Each win or lose needs text (180 characters). Options include gain, bonus (0–25 points on the next check), delay (0–20 extra minutes), pace (−2 to 2 steps of 10% of remaining time, cumulative limit ±3), shortcut (multiply remaining time by 0.8 once), fight and opens.
- Write cost and gain as `["caps", 10]`. Amounts range from 1 to 150. Keys are caps, pin (bobby pin), water (purified water), stim (Stimpak), away (RadAway), radx (Rad-X), cola (Nuka-Cola), rounds (.38), cell (fusion cell) and ten (10mm). Inventory and history settle after a successful transfer.
- Optional filters include level (minimum level 1–100), weight (relative weight 1–10), cooldownHours (0–168 game hours, otherwise the global setting) and once. Passing applies the cooldown and keeps any pending lead and one-time opportunity.
- Add `"opens": "reply"` to a result and give another story in the same pack the ID reply and `"followUp": true`. It becomes eligible on later trips. Avoid cycles and orphan leads. See Examples/MileSixRadio.json.
- Choose a kind from people, salvage, hazard and faction. The gate may be any, common, island, park, robots, brotherhood, railroad, institute, minutemen, custom, night, day, glowing or gang. Day runs from 06:00 until 20:00. Faction gates consider region and quest progress.
- Use worldspace for a specific map, for example `Fallout4.esm|3C`. Use the defining plugin and a nonzero local WRLD ID in 1–6 hex digits, without load-order prefix or 0x. Light plugins allow up to FFF. A missing required or worldspace plugin skips the entire pack.
- Pair a story's danger with a result containing `"fight": true`. See Examples/Turnpike.json. Supported groups are raider, feral, dog, mutant, gunner, institute, trapper, rustDevils, brotherhood, railroad, disciples, operators, pack, mechanist and rogue. Combat stories require an eligible roster, region and formation space. Use peaceful stories in custom worldspaces. F6 confirms combat.

Limits are 128 files, 256 KiB each, 4 MiB combined, 1,024 active stories and 4,096 custom history entries per save. Duplicate active pack IDs exclude all participants. Invalid fields or JSON exclude the affected pack. Search for Scenarios in `Documents/My Games/Fallout4/F4SE/RoadsBetweenFramework.log`.

## Player conditions and outcomes

These optional fields use schema 1 in Roads Between FO4 1.3.0 and Roads Between Framework 0.6.0. An older reader rejects unknown fields. Tell players which edition and version your pack needs. The `companion` condition needs Roads Between Framework 0.6.2 or Roads Between FO4 1.3.1.

**Try it.** Copy [FieldTrial.json](FieldTrial.json) to `F4SE/Plugins/RoadsBetweenFramework/Scenarios/` and plan a new trip. It uses the first Locksmith perk, the player’s own PlayerKeyword, a tire iron and a gas mask from Fallout4.esm. It enters the normal pool and can occur once. [ModTrap.json](ModTrap.json) is an inactive template. Replace every placeholder with a real file and local form ID, choose unique pack and story IDs, then set `enabled` to true. Leave the schema in your editor folder.

### Who can see the encounter

Set `"requiresPerks": ["Fallout4.esm|0523FF"]` and `"requiresKeywords": ["Fallout4.esm|099306"]` on the story, beside `actions`. Each optional list takes 1–8 distinct forms. **All** listed conditions must hold at departure. A perk needs a positive rank in the named PERK record. Use the exact rank record you intend. A KYWD check asks the player actor directly. It does not search the backpack or iterate through worn items. Omit a list to leave it unrestricted.

`"companion": "required"` offers the story only while someone follows you, and `"companion": "none"` only while you travel alone. Omit the field if it does not matter. It is checked once at departure and holds for that trip. Anyone currently following the player counts, including Dogmeat, modded companions and quest followers. A companion told to wait does not. In the Framework edition this condition takes one of the eight perk places, so list at most 7 forms in `requiresPerks` beside it. [CompanionTrial.json](CompanionTrial.json) has one story for any companion, one for travelling alone and one for Dogmeat, ready to copy into the scenario folder.

To ask for a particular companion, use a form reference instead: `"companion": "Fallout4.esm|01D15C"` offers the story only while Dogmeat follows you. A list of 1 to 8, such as `["Fallout4.esm|002F1E", "Fallout4.esm|019FD9"]`, needs any one of them. Use the ID of the NPC or of its placed reference. An entry whose plugin is not installed is ignored, and a story with no entry left stays hidden. Name a companion in the text only if the story asks for that one alone.

| Companion | Form | Companion | Form |
| --- | --- | --- | --- |
| Cait | `Fallout4.esm\|079249` | Nick Valentine | `Fallout4.esm\|002F24` |
| Codsworth | `Fallout4.esm\|0179FF` | Paladin Danse | `Fallout4.esm\|027683` |
| Curie | `Fallout4.esm\|027686` | Piper | `Fallout4.esm\|002F1E` |
| Deacon | `Fallout4.esm\|045AC9` | Preston Garvey | `Fallout4.esm\|019FD9` |
| Dogmeat | `Fallout4.esm\|01D15C` | Strong | `Fallout4.esm\|027682` |
| Hancock | `Fallout4.esm\|022613` | X6-88 | `Fallout4.esm\|0BBEE6` |
| MacCready | `Fallout4.esm\|02740E` | Ada | `DLCRobot.esm\|00FD5A` |
| Old Longfellow | `DLCCoast.esm\|006E5B` | Gage | `DLCNukaWorld.esm\|00881D` |

In JSON, write a plain `|` without the backslash.

Use the original plugin filename plus a nonzero local hex ID of 1–6 digits, up to FFF for light plugins. Leave off `0x` and the runtime index. A missing plugin in these new fields, an invalid record type, a missing owned-only item or a resource the engine cannot read excludes that story, including when only one branch needs it. Explicit `requiresPlugins` and `worldspace` dependencies still apply to the entire pack. Malformed JSON, duplicate resources, out-of-range IDs and unsupported fields reject the pack.

### What happens after a roll

An action inside `actions` can equip gear and spend resources on either branch. The following fragment assumes the player already owns the backup mask. The file names are placeholders.

```json
{
  "label": "Cut the wire",
  "stat": "AGI",
  "win": {
    "text": "You salvage the rig.",
    "equip": {"form": "YourGear.esp|802"}
  },
  "lose": {
    "text": "The rig shorts out. Your backup mask snaps into place.",
    "equip": {"form": "YourGear.esp|803", "addIfMissing": false},
    "drain": [
      {"av": "health", "amount": 8},
      {"av": "ap", "amount": 12},
      {"av": "YourMeters.esl|810", "amount": 5}
    ]
  }
}
```

- `equip` accepts one WEAP or ARMO form per outcome. By default, an absent item is granted once, then the plugin requests normal equipment. An existing copy is reused, with its instance data. Set `addIfMissing` to false to require ownership. Already worn gear stays worn. The engine may decline a change, for example in power armour. The item stays in inventory. Equipment can trigger its own mod’s scripts and replace other gear in the same slot.
- `drain` takes 1–4 distinct resources. Use whole amounts of 1–1000. `health` leaves at least 1 HP and `ap` stops at zero. For another mod’s resource use its AVIF record. The plugin only requests damage down to zero and never edits the base value. Choose a writable, ordinary damage-based resource. Built-in IDs, hardcoded, derived, enumerated, deprecated, script-protected and positive-damage AVs are excluded. Regeneration, engine restrictions and other mods can change the actual result. `AV` in the outcome means a custom value. Name each resource in your result text.
- The selected outcome is queued until a confirmed arrival or successful stop, including a confirmed transfer to an encounter. Passing queues nothing. Failed travel, stale tickets and failed supply settlement apply no queued effects. Gear is processed before resource damage for each outcome, in travel order. A blocked native effect produces a warning. Previously settled changes and the event history stay committed, with no automatic retry.
- `RBF-Check.exe` in the Framework Author Kit checks syntax, bounds and references within the pack, even for disabled packs. It cannot determine which plugins, records, perks or inventory a save has. Test equipment and resource recovery in an isolated profile. No script calls, console commands or live grenade fields are accepted in JSON.
