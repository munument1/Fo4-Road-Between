# Roads Between FO4 · Fusion Map용 시나리오

1. 설치본의 문서 폴더에 있는 QuickStart.json을 별도 작업 폴더에 복사하고 팩과 사건 ID를 바꿉니다. 선택지를 1~3개 만들고 UTF-8로 저장합니다. 화면 문구는 팩에 적은 언어로 표시되며 기본 메뉴와 지나치기 등 공통 문구는 Fusion Settings의 언어를 따릅니다.
2. MO2용 ZIP 안에서 파일을 `F4SE/Plugins/RoadsBetweenFramework/Scenarios/MyStory.json` 경로에 둡니다. 게임 안에서 보이는 경로는 `Data/F4SE/Plugins/RoadsBetweenFramework/Scenarios/`입니다. 바닐라판과 같은 팩을 사용합니다. 두 본편 DLL을 함께 설치하지 마세요. 각 에디션이 별도의 .f4se 기록을 사용합니다.
3. **Fusion Settings → Script Extender → Roads Between**에서 도로 이야기와 추가 시나리오를 켭니다. 기본 외부 이야기 비율은 35%입니다. 두 종류의 이야기가 모두 가능할 때 적용됩니다. 0은 끄기, 100은 조건이 맞는 외부 팩 우선입니다. F8로 경로를 다시 계산하고 F7로 출발합니다. 이미 계산한 여행에는 영향을 주지 않습니다.
4. 시험하려면 120m 이상의 경로에서 한도 1 이상, 추가 조우 확률과 이야기 우선 확률 및 외부 비율을 100%, 우호·적대 무리 확률을 0%로 설정합니다. 해당 종류의 가중치가 0이면 제외됩니다. 지상 차량은 차량 조우를 켰을 때 비전투 이야기만 지원하며 비행체는 항상 조우를 건너뜁니다.

선택 설치 예제 팩에는 무전기로 연결되는 두 사건과 통행료 사건이 들어 있습니다. 바닐라판의 별도 Author Kit에 들어 있는 검사기도 같은 JSON 형식을 지원합니다. 검사기는 작업 폴더에서 실행할 수 있습니다.

~~~powershell
.\RBF-Check.exe .\MyStory.json
~~~

## 최소 예시

~~~json
{
  "schemaVersion": 1,
  "id": "sunset-mail",
  "stories": [{
    "id": "letter",
    "title": "늦은 배달",
    "text": "녹슨 우체통에서 동전 구르는 소리가 들린다.",
    "actions": [{
      "label": "봉투를 열어 본다",
      "minutes": 2,
      "win": {"text": "우표 대신 병뚜껑이 들어 있다.", "gain": ["caps", 5]}
    }]
  }]
}
~~~

## 작성 규칙

- 팩과 사건 ID는 영문 소문자로 시작하며 소문자·숫자·밑줄·하이픈을 써서 48자 이내로 정합니다. 저장 기록은 `팩ID/사건ID`로 연결되므로 업데이트할 때 유지하세요. 파일명과 표시 문구는 바꿀 수 있습니다.
- 팩은 schemaVersion 1, id, stories(1~64건)가 필수입니다. name(96자), enabled(기본 true), requiresPlugins(최대 32개 플러그인 파일명)를 추가할 수 있습니다.
- 사건은 id, title(48자), text(200자), actions(1~3개)가 필수입니다. 마지막에 무료 Pass by가 붙습니다. 줄바꿈 없는 짧은 문장을 권장합니다.
- 선택지는 label(40자), win이 필수입니다. minutes(0~30분), cost(물품과 수량)를 쓸 수 있습니다. stat에 STR, PER, END, CHA, INT, AGI, LCK 중 하나를 넣으면 lose도 필요합니다. base는 판정이 있을 때만 0~50, 기본 12입니다. 성공률은 base에 해당 능력치×8과 행운×2, 난이도 보정과 다음 판정 보너스를 더해 5~100%로 제한합니다. 비용은 실패해도 지불합니다.
- win과 lose에는 text(180자)가 필요합니다. gain(물품), bonus(다음 판정에 0~25%p), delay(추가 0~20분), pace(남은 소요 시간에 −2~2단계, 단계당 10%, 누적 ±3단계), shortcut(true면 남은 시간에 0.8배 한 번), fight, opens를 쓸 수 있습니다.
- cost와 gain은 `["caps", 10]`처럼 씁니다. 수량은 1~150입니다. 지원 키는 caps(병뚜껑), pin(머리핀), water(정제수), stim(스팀팩), away(라드어웨이), radx(라드-X), cola(누카콜라), rounds(.38탄), cell(퓨전 셀), ten(10mm탄)입니다. 정산과 기록은 이동 성공 후에 적용합니다.
- level(최소 레벨 1~100), weight(상대 가중치 1~10), cooldownHours(0~168시간, 생략하면 전역 설정), once(한 번만 진행)를 지정할 수 있습니다. Pass by는 재등장 대기만 적용하며 일회성 기회와 후속 단서를 남깁니다.
- 앞 사건의 결과에 `"opens": "reply"`를 넣고 같은 팩에 id가 reply인 사건을 `"followUp": true`로 만듭니다. 다음 여행부터 조건이 맞을 때 등장할 수 있습니다. 순환 연결과 연결되지 않은 후속 사건은 허용하지 않습니다. MileSixRadio.json을 참고하세요.
- kind는 people, salvage, hazard, faction 중 하나입니다. gate는 any, common, island, park, robots, brotherhood, railroad, institute, minutemen, custom, night, day, glowing, gang 중 하나입니다. day는 06시부터 20시 전까지입니다. 팩션 조건은 해당 지역과 퀘스트 진행도도 확인합니다.
- worldspace에는 `Fallout4.esm|3C`처럼 원본 플러그인과 로컬 WRLD ID를 씁니다. 로드 순서와 0x를 제외한 16진수 1~6자리이며 경량 플러그인은 FFF 이하입니다. 필수 플러그인이나 지정 월드의 플러그인이 빠지면 팩 전체를 건너뜁니다.
- 전투는 사건의 danger와 결과의 `"fight": true`를 함께 사용합니다. Turnpike.json을 참고하세요. 지원 키는 raider, feral, dog, mutant, gunner, institute, trapper, rustDevils, brotherhood, railroad, disciples, operators, pack, mechanist, rogue입니다. 전투 가능 이야기에는 지역·적대 관계·배치 공간 제한이 있습니다. 모드 신규 월드에는 비전투 이야기를 사용하세요. Enter 또는 전투 버튼으로 확정해야 전투를 시작합니다.

폴더당 128개 파일, 파일당 256 KiB, 합계 4 MiB, 활성 사건 1,024개, 세이브당 외부 사건 기록 4,096개까지 지원합니다. 중복 팩 ID는 충돌하는 팩을 모두 제외합니다. 잘못된 필드나 JSON이 있으면 해당 팩을 제외합니다. 문서 폴더의 `My Games/Fallout4/F4SE/RoadsBetweenFO4.log`에서 Scenarios를 찾으세요. 검사기는 비활성화된 팩도 검사합니다.

## 퍽·키워드와 장비·자원 효과

Roads Between FO4 1.3.0과 Roads Between Framework 0.6.0은 공통 스키마 1에 선택 필드를 지원합니다. 새 필드를 모르는 버전은 해당 팩을 거부하므로 배포할 때 필요한 버전을 알려주세요. `companion` 조건은 Roads Between FO4 1.3.1부터 지원하며 Framework 0.6.0과 그 제작자 키트의 검사기는 이 필드가 든 팩을 거부합니다.

**예제를 써 보려면** [FieldTrial.json](FieldTrial.json)만 `F4SE/Plugins/RoadsBetweenFramework/Scenarios/`에 복사하고 새 경로를 계획합니다. 자물쇠공 첫 단계와 PlayerKeyword가 필요하며 일반 후보 추첨을 거쳐 한 번만 완료할 수 있습니다. 성공하면 타이어 렌치를, 실패하면 방독면을 착용하고 체력과 AP를 잃습니다. [ModTrap.json](ModTrap.json)은 비활성 양식입니다. 예시 플러그인 이름과 폼 번호를 실제 값으로 바꾸고 팩과 사건에 고유한 ID를 부여한 뒤 `enabled`를 true로 바꾸세요. 편집기용 스키마는 시나리오 폴더에 넣지 마세요.

### 등장 조건

사건의 `actions`와 같은 단계에 `"requiresPerks": ["Fallout4.esm|0523FF"]`와 `"requiresKeywords": ["Fallout4.esm|099306"]`를 넣습니다. 각 배열에는 서로 다른 항목을 1–8개 넣을 수 있습니다. 출발할 때 **모든 조건**을 만족해야 합니다. 퍽은 지정한 PERK 레코드에서 보유 랭크가 1 이상인지 봅니다. 필요한 단계의 레코드를 정확히 지정하세요. KYWD는 플레이어 액터의 키워드만 조회합니다. 가방 속 물품이나 착용 장비 목록을 순회하지 않습니다. 조건이 없으면 그 필드를 생략하세요.

최초 정의한 플러그인과 0이 아닌 1–6자리 16진수 로컬 번호를 씁니다. 라이트 플러그인은 FFF까지 가능합니다. `0x`나 로드 순서 번호를 붙이지 마세요. 새 필드가 참조한 모드가 없거나 폼 종류가 틀린 경우, 소지 필수 장비가 없거나 자원 값을 읽지 못한 경우에는 그 사건만 제외합니다. 성공과 실패 중 한쪽에서만 쓰는 폼도 확인합니다. 기존 `requiresPlugins`나 `worldspace` 의존성은 팩 전체에 적용됩니다. 잘못된 형식, 중복 자원, 범위를 넘은 번호, 미지원 필드는 팩 전체를 거부합니다.

`"companion": "required"`는 동료가 따라올 때만, `"companion": "none"`은 혼자일 때만 사건을 등장시킵니다. 동료와 상관없는 사건에는 필드를 생략하세요. 출발하는 순간 한 번 확인하고 그 여행 동안 유지합니다. 지금 플레이어를 따라오는 NPC가 기준이며 도그밋, 모드 동료, 따라오는 퀘스트 NPC도 포함합니다. 기다리라고 한 동료는 제외합니다. [CompanionTrial.json](CompanionTrial.json)에는 동료가 있을 때, 혼자일 때, 도그밋이 있을 때의 사건이 하나씩 있어 시나리오 폴더에 복사해 바로 시험할 수 있습니다.

특정 동료를 지정하려면 폼 참조를 쓰세요. `"companion": "Fallout4.esm|01D15C"`는 도그밋이 따라올 때만 사건을 등장시킵니다. `["Fallout4.esm|002F1E", "Fallout4.esm|019FD9"]`처럼 1~8개를 적으면 그중 한 명만 있어도 됩니다. NPC의 ID나 배치된 참조의 ID를 쓰세요. 설치되지 않은 플러그인의 항목은 무시하고, 남는 항목이 없으면 그 사건만 숨깁니다. 문구에 동료 이름은 그 동료 한 명만 지정한 사건에서만 쓰세요. 주요 동료의 폼 참조는 영문 가이드 [SCENARIOS.md](SCENARIOS.md)의 표에 있습니다.

### 성공과 실패 결과

아래는 `actions` 안에 넣을 선택지 하나입니다. 실패 시 착용하는 예비 마스크는 이미 소지해야 합니다. 파일 이름과 폼 번호는 예시입니다.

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

- `equip`은 결과 하나에 무기 WEAP 또는 방어구 ARMO 한 종류를 받습니다. 기본 설정은 없을 때 한 개만 지급하고 보유품이 있으면 해당 개조 상태를 사용합니다. `addIfMissing`을 false로 설정하면 소지한 장비만 착용합니다. 이미 착용했다면 그대로 둡니다. 파워 아머나 다른 모드 때문에 장착이 거부되면 아이템은 남습니다. 장비 자체의 스크립트가 실행되거나 같은 부위의 기존 장비가 교체될 수 있습니다.
- `drain`에는 서로 다른 자원 1–4개와 1–1000 사이의 정수 수량을 씁니다. `health`는 체력 1까지, `ap`는 0까지 차감합니다. 사용자 정의 자원은 모드의 AVIF 폼을 사용합니다. 기본값은 건드리지 않고 현재 값에서 0까지만 피해를 요청합니다. 피해를 받으면 감소하는 일반 자원을 쓰세요. 본편 번호, 하드코딩·파생·열거·폐기된 값, 스크립트 변경 금지 값과 피해 시 증가하는 값은 제외됩니다. 자연 회복이나 다른 모드의 처리로 실제 변화량은 달라질 수 있습니다. 결과창의 `AV`는 사용자 정의 자원입니다. 자원 이름은 결과 문장에도 적어 주세요.
- 선택한 결과만 보류해 두고 도착, 중도 정지 또는 조우 현장으로의 이동이 확인된 뒤 한 번 적용합니다. 지나치기, 이동 실패, 중복 처리, 물품 정산 실패에는 적용하지 않습니다. 사건 순서대로 장비를 먼저 처리하고 자원을 소모합니다. 일부 효과가 막히면 안내를 표시합니다. 먼저 적용된 결과와 사건 기록은 유지하며 자동 재시도하지 않습니다.
- Framework 제작자 키트의 `RBF-Check.exe`는 비활성 팩도 형식과 범위, 팩 내부 참조를 검사합니다. 실제 플러그인이나 세이브의 폼 종류와 퍽·장비 보유 여부는 게임에서 확인합니다. 장착과 자원 회복은 격리 프로필에서 확인하세요. JSON에서 스크립트·콘솔 명령을 실행하거나 실시간 수류탄을 생성하는 필드는 지원하지 않습니다.
