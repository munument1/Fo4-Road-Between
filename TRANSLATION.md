# Roads Between FO4 translations

## English and Korean are included

Press **Esc → Fusion Settings → Script Extender → Roads Between → Language**. You can switch languages and distance units independently. Changing the language updates this page immediately. Start a new F8 route to refresh travel text. Fusion Map's menus and the shared settings window keep their own language.

| Language | iLanguage | Travel and settings | Game HUD |
| --- | --- | --- | --- |
| English | 0 | English | English |
| Korean | 1 | 한국어 | 한국어 |
| Korean map only | 2 | 한국어 | English |
| Custom | 3 | custom.json | custom.json |
| Custom map only | 4 | custom.json | English |

The game HUD needs a font for the chosen script. The two map-only modes keep notifications in English. To set this manually, use `iLanguage` under `[Travel]` in `Data/F4SE/Plugins/RoadsBetweenFO4/Travel.ini`. MO2 may place that file in Overwrite.

## Translate one file

1. Copy `en.json` or `ko.json` to `custom.json` in `Data/F4SE/Plugins/RoadsBetweenFO4/Translations/`. Keep the same path in a separate mod after the main archive in MO2 to protect your work on updates.
2. Edit the string values. Save as UTF-8. Keep keys, option indices and all placeholders such as `{min}` and `{sec}` intact. Placeholders may be reordered. Avoid blank text, line breaks and duplicate keys. Keep `map` values within 80 UTF-8 bytes, other values within 768 bytes, and the file within 512 KiB.
3. Select **Custom** or **Custom map only**. Reopen the settings page and plan a new route to review your edits. Restart the game after adding a new file through MO2. No script or DLL rebuild is needed.

The file covers 817 travel strings and 105 settings strings. Partial translations are supported. Missing or unusable entries fall back to English. Malformed JSON can cause the entire file to fall back.

The 929 built-in keys include the custom scenario settings. Translate each external scenario in its source pack, keeping IDs and references unchanged.

1.1.0 keeps all 288 keys from 1.0.0 and adds 628. Copy your translated values into the new template. Check `tales` for story text, `road` for effects and `goods` for supplies. Also update `preview`, `action`, `hud` and `settings`. Keep the numerical story IDs and placeholder counts intact. Existing partial translations use the English text for new entries.

When updating from 0.9.0 or earlier, translate `progress.cancel`, `hint.cancel` and `outcome.cancel` as “Stop here”. Keep the keys. Add `progress.stopping`, `progress.no_landing`, `hud.stopped` and `hud.no_landing`. Use `progress.no_landing` for a flight continuing on the map and `hud.no_landing` for the fallback when the map could not be restored. The “pts” in check bonuses means percentage points. A short example follows.

```json
{
  "settings": {
    "iSpeed": "지도 재생 속도",
    "iSpeed_help": "지도의 재생 속도만 바꿉니다. 게임 속 이동 시간은 그대로입니다."
  },
  "progress": { "time_left": "남은 시간" },
  "action": { "drive_past": "그대로 지나가기", "park": "정차 후 대면" },
  "format": { "minutes_seconds": "{min}분 {sec}초" }
}
```

| Section | Contents |
| --- | --- |
| `settings` | Headings, labels, help text and numbered choices on the Roads Between page |
| `preview`, `progress`, `map` | Route preview, moving panel and markers |
| `scene`, `story`, `action` | Group names, events and choices |
| `effect`, `hint`, `outcome` | Costs, hints and results |
| `special`, `format` | Attributes, units, time and counts |
| `route`, `hud` | Status messages and arrival notifications |

Official regions use the translated group names in `scene`. In new mod worlds the game supplies the faction display name, then the lead NPC's name if the faction has no display name. `scene.local` is the last fallback. There is no per-NPC dictionary.

## Optional translator kit

Extract the kit outside the game directory. From the `Translator` folder, edit `custom.json` and run the following command with Python 3.11 or later.

```powershell
python translate.py custom.json
```

The tool checks keys and placeholder counts, fills missing text from English and writes `RoadsBetweenFO4-custom-MO2.zip`. Add `--strict` to require all strings. Install the result after the main file in MO2. The ZIP contains just `F4SE/Plugins/RoadsBetweenFO4/Translations/custom.json`. It does not change the active language. When updating translations from 0.8, start from the new template, bring over the travel sections and translate `settings`. Drop the previous `mcm` section.

## 한국어 적용과 번역

**한국어는 본편에 포함되어 있습니다.** 일시정지 메뉴에서 **Fusion Settings → Script Extender → Roads Between → Language → Korean**을 선택하세요. 설정 페이지는 바로 한글로 바뀌고 여행 화면은 다음 F8 경로부터 반영됩니다. 거리 단위는 별도로 선택합니다. 게임 알림에 한글이 나오지 않으면 **Korean map only**를 선택하세요. 지도와 설정은 한글로 유지하고 HUD 알림은 영어로 표시합니다. Fusion Map 자체 메뉴와 공용 설정 창은 각각의 언어 설정을 따릅니다.

설정 문구를 포함한 내장 키는 총 929개입니다. 외부 시나리오는 팩에서 표시 문구만 번역하고 ID와 참조는 유지하세요.

1.1.0은 1.0.0의 288개 키를 모두 유지하며 628개를 추가했습니다. 기존 번역을 새 양식에 옮기고 `tales`, `road`, `goods`, `preview`, `action`, `hud`, `settings`의 새 항목을 번역하세요. 이야기 번호와 치환 기호는 그대로 둡니다. 번역하지 않은 항목에는 영어가 표시됩니다.

1. `Data/F4SE/Plugins/RoadsBetweenFO4/Translations/`에서 `en.json` 또는 `ko.json`을 `custom.json`으로 복사합니다. MO2에서 본편보다 우선하는 별도 모드에 같은 경로로 보관하면 업데이트할 때 번역을 유지할 수 있습니다.
2. 위 예시처럼 오른쪽의 문자열만 바꿔 UTF-8로 저장합니다. 항목명과 선택지 번호는 유지하세요. `{min}`처럼 중괄호 안에 들어가는 토큰은 순서만 바꿀 수 있습니다. 파일 전체는 512KiB, `map` 문구는 80바이트, 그 밖의 문구는 768바이트 이내로 작성하세요. 번역이 빠진 문구는 영어로 표시됩니다.
3. **사용자 번역** 또는 **지도만 사용자 번역**을 고르세요. 수동으로는 `Travel.ini`의 `[Travel]`에 각각 `iLanguage=3` 또는 `iLanguage=4`를 지정합니다. MO2에 파일을 새로 추가했다면 게임을 다시 시작하세요.
4. 배포용 ZIP은 선택 사항입니다. 번역 키트의 `Translator` 폴더에서 위 명령을 실행하면 여행 문구 817개와 설정 문구 105개를 한 파일에 담습니다. `--strict`로 누락을 검사할 수 있습니다. 0.8 번역을 옮길 때는 새 양식에 기존 여행 문구를 복사하고 `settings`의 설정 문구를 번역하세요. 구버전 `mcm` 섹션은 제외합니다. 0.9.1에서 완성한 번역은 1.0.0에서도 그대로 사용합니다. 0.9.0 이하에서 옮길 때는 `progress.cancel`, `hint.cancel`, `outcome.cancel`을 ‘여기서 정지’로 바꾸고 `progress.stopping`, `progress.no_landing`, `hud.stopped`, `hud.no_landing`을 추가하세요. `progress.no_landing`은 비행을 계속할 때, `hud.no_landing`은 지도 복원에 실패해 출발지에 남았을 때 표시합니다. 정보 보너스의 pts는 %p를 뜻합니다.

기본 게임과 DLC 무리명은 `scene`에 있습니다. 신규 모드 지역은 게임이 불러온 팩션명, 대표 NPC 이름, `scene.local` 순으로 표시합니다. 개별 NPC의 이름은 해당 모드와 그 번역을 따릅니다.
