# Changelog

## 0.6.2

- Fixed companions being left behind. Current followers, including Dogmeat, now arrive with you at your destination, when you stop along the way and when you run into an encounter. Companions you told to wait stay where they are.
- Added a companion condition for scenario packs. Set `"companion": "required"` or `"companion": "none"` on a story to offer it only with a companion or only when you travel alone. To ask for particular companions, give their form IDs, for example `"companion": "Fallout4.esm|01D15C"` for Dogmeat. See `SCENARIOS.md` and `CompanionTrial.json`.
- Existing packs, encounters, travel time and settings are unchanged.

**Updating:** finish your current trip, then replace the whole mod. There is a new file, `F4SE/Plugins/RoadsBetweenFrameworkCompanion.dll`, and `Scripts/RBFVanillaJourney.pex` must be updated. The main DLL is unchanged and still reports 0.6.0.

**Scenario authors:** use the 0.6.2 Author Kit. The older checker rejects the new field.

## 0.6.2 (한국어)

- 여행이 끝나면 동료가 출발지에 남던 문제를 고쳤습니다. 도그밋을 포함해 따라오던 동료가 목적지, 중간 정지, 조우 장소에 함께 도착합니다. 기다리라고 한 동료는 제자리에 남습니다.
- 시나리오 팩에 동료 조건을 추가했습니다. 사건에 `"companion": "required"` 또는 `"companion": "none"`을 넣으면 동료가 있을 때만, 또는 혼자일 때만 등장합니다. `"companion": "Fallout4.esm|01D15C"`(도그밋)처럼 폼 ID를 적으면 특정 동료를 지정할 수 있습니다. `SCENARIOS.ko.md`와 `CompanionTrial.json`을 참고하세요.
- 기존 팩, 조우, 이동 시간, 설정은 바뀌지 않았습니다.

**업데이트 방법:** 진행 중인 여행을 마친 뒤 모드 전체를 교체하세요. `F4SE/Plugins/RoadsBetweenFrameworkCompanion.dll`이 새로 추가됐고 `Scripts/RBFVanillaJourney.pex`도 새 파일이어야 합니다. 본체 DLL은 그대로라 버전이 0.6.0으로 표시됩니다.

**시나리오 제작자:** 0.6.2 Author Kit을 사용하세요. 이전 검사기는 새 필드를 오류로 처리합니다.

## Source notes

- `companion/` is the source of `RoadsBetweenFrameworkCompanion.dll`. It connects to the released 0.6.0 `RoadsBetweenFramework.dll` at two places and does nothing with any other build. Once the framework itself reads `companion`, remove it.
- `scripts/RBFVanillaJourney.psc` was reconstructed from the released 0.6.0 PEX and the official Fusion Map edition source. It is not the original source file.
- `author-kit/RBFCheck.cpp` builds with the `rbcore` target of the Fusion Map edition 1.3.1.
- Checked against the released DLL and a simulated game. Not tested in Fallout 4 yet.
