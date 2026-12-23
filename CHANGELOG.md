# Changelog

## 0.6.2

- Fixed companions being left behind. Current followers, including Dogmeat, now arrive with you at your destination, when you stop along the way and when you run into an encounter.
- Companions you told to wait stay where they are.
- No changes to encounters, travel time, settings or scenario packs. Packs and the Scenario Author Kit made for 0.6.0 still work.

**Updating:** finish your current trip, then replace the whole mod. `Scripts/RBFVanillaJourney.pex` must be updated. The DLL is unchanged and still reports 0.6.0.

## 0.6.2 (한국어)

- 여행이 끝나면 동료가 출발지에 남던 문제를 고쳤습니다. 도그밋을 포함해 따라오던 동료가 목적지, 중간 정지, 조우 장소에 함께 도착합니다.
- 기다리라고 한 동료는 제자리에 남습니다.
- 조우, 이동 시간, 설정, 시나리오 팩은 바뀌지 않았습니다. 0.6.0용 팩과 Scenario Author Kit을 그대로 쓸 수 있습니다.

**업데이트 방법:** 진행 중인 여행을 마친 뒤 모드 전체를 교체하세요. `Scripts/RBFVanillaJourney.pex`가 반드시 새 파일이어야 합니다. DLL은 그대로라 버전이 0.6.0으로 표시됩니다.

## Source notes

- Only `RBFVanillaJourney` and the two README files differ from the 0.6.0 release.
- `scripts/RBFVanillaJourney.psc` was reconstructed from the released 0.6.0 PEX and the official Fusion Map edition source. It is not the original source file.
- The compiled script was checked against a simulated game. It has not been tested in Fallout 4 yet.
