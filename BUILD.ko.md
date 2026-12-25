# 빌드와 검증

## 1.3.2 · Fusion 4.x

1.3.1은 `FusionCompatibility.h`에서 4.0 이상을 모두 거부했다. 그래서 Fusion Map 4.0.0과 Framework 4.0.1에서는 점선 경로와 F7 이동, Fusion Settings 페이지가 모두 꺼지고 화살표 미리보기만 남았다. 1.3.2는 버전 상한을 없앴다. 지도는 함수 지문으로, Framework는 내보내기와 호스트 ABI로 판단하며 설정 페이지도 등록 전에 ABI를 확인한다. Framework의 주 버전은 Map보다 낮으면 안 된다.

Map 4.0.0에서 검사하는 함수 일곱 개는 3.1.0 지문과 모두 같다. 그래서 새 레이아웃을 추가하지 않았고 로그에도 `Confirmed Fusion Map 04000000 (3.1 layout, world +190)`으로 남는다. Framework 4.0.1은 필요한 내보내기 36개를 모두 제공하며 호스트 ABI는 1, `ClientOptions`는 0x50바이트로 3.1.0과 같다. Fusion Vehicles 4.0.0은 확인하지 않았다.

## 1.3.1 · Fusion Map 3.1.0과 동료 이동

Fusion Map 3.1.0은 3.0.0과 그리기 코드가 같지만 `UiState`의 월드 포인터가 `0x168`에서 `0x190`으로 옮겨졌다. 지문만 추가하면 잘못된 메모리를 읽게 된다. `mapLayout`은 지문을 확인한 `DrawRoutes`의 `lea rax,[rdx+오프셋]`에서 위치를 읽어 `MapBuild::uiWorld`로 넘기고, `MapOverlay`는 그 값만 사용한다. 새 버전을 추가할 때도 이 명령을 먼저 확인한다.

도보 도착 시 `BringFollowers`가 따라오던 동료를 플레이어 위치로 옮긴다. 탑승 이동은 게임의 빠른 이동을 그대로 쓴다.

시나리오의 `companion` 조건은 `StoryRuntime.cpp`의 `follows`가 판정한다. AE 1.11.240의 `Game.GetPlayerFollowers`가 쓰는 판정과 같은 규칙을 CommonLibF4 필드로 옮긴 것이며 고정 주소는 없다. OG 1.10.163에서는 게임 안에서 확인해야 한다. 동료를 찾으면 로그에 `Road stories: XXXXXXXX is following`이 남는다. 동행, 기다리게 함, 도그밋, 혼자인 경우를 `CompanionTrial.json`으로 확인한다.

확인할 로그는 `Confirmed Fusion Map 03010000 (3.1 layout, world +190)`이다.

## 1.3.0 · Fusion 업데이트 확인

`xmake build -y rbmapcheck` 후 `python tests/check_fusion.py FusionMap.dll FusionFramework.dll B21_Vehicles.dll`을 실행한다. DLL 경로는 해당 버전으로 바꾸고 차량은 생략해도 된다. Python pefile이 필요하다. 검사기는 설치 파일을 데이터로 읽는다. 결과 0은 정적 구조 일치, 1은 지도 구조 불일치, 2는 잘못된 입력이나 지원하지 않는 세대를 뜻한다. 실제 등록 상태, 다른 플러그인이 바꾼 코드, 좌석과 차량 처리는 실행 중에도 확인한다.

참조 지도 2.2.0, 3.0.0, 3.1.0을 보유했다면 Capstone과 pefile을 설치하고 `python tests/map_profiles.py Map220.dll Map300.dll Map310.dll --tester build/windows/x64/releasedbg/rbmapcheck.exe`로 참조 지문과 위치 변경, 잘못된 연결, 중복 및 잘린 입력을 검사한다. 지도 그리기 함수 전체에서 외부 상대 주소만 제외하고 패턴을 만든다. 새 레이아웃을 추가할 때는 함수 인자, 좌표계, 월드·카메라 정보와 호출 관계를 검토한 뒤에만 참조 자료를 갱신한다. 세 기준본의 DLL이나 게임 파일은 소스와 배포 파일에 넣지 않는다.

`python tests/audit_effects.py Fallout4.exe version-1-11-240-0.bin --records`은 본편의 예제 레코드와 장비·퍽·자원 연동 주소를 확인한다. OG는 해당 실행 파일과 1.10.163용 주소 표를 사용한다. `rbtest --stories`는 양쪽 판에 공통인 조건과 정산 검사를 포함한다. 게임 내 착용이나 지도 표시를 대신하는 검사는 아니다.

Windows x64에서 MSVC C++23과 Windows SDK, Xmake 3.1 이상을 사용한다. 실제 빌드는 Visual Studio 2026, Xmake 3.1.3의 releasedbg 구성이다. 배포용 소스 압축에는 CommonLibF4와 하위 의존성의 빌드 입력, Fusion UI ABI와 설정 SDK(`FusionUI.h`, `Settings.h`), Fusion Framework의 탑승 API 및 테스트용 RouteLink 헤더가 들어 있다. Xmake가 나머지 세 패키지를 받는다. C++ 빌드와 독립 테스트는 게임 없이 진행할 수 있다. 배포본에는 게임 내 이동을 담당하는 PEX도 들어가므로 전체 패키지에는 Fallout 4 Creation Kit의 Papyrus 컴파일러와 Base.zip이 필요하다.

## 1.2.0 JSON 시나리오

두 에디션이 같은 스키마 1의 팩과 예제를 읽는다. Fusion Settings의 bCustomStories, iCustomStoryChance와 이동 수단에 따라 경로 작업자가 팩을 읽는다. 원본 324바이트 TALE은 그대로 유지한다. 외부 팩 기록은 RBF4의 PACK v1에 별도로 저장한다. --stories로 실제 예제 파일을 사용해 분기와 정산, 탑승 제한을 검사한다. --translations는 31개 옵션을 검사한다. 게임과 무관한 호스트 검사다. package.py가 예제 두 파일을 별도 MO2 압축으로 생성한다.

## 1.1.1 탑승 목적지 검사

Fusion Map은 마커가 속한 원래 월드 대신 화면의 루트 월드를 반환한다. 마커 선택에는 원래 마커의 높이가 포함되고 자유 선택에는 높이가 없다. 승차 중에는 현재 야외 월드의 활성 영구 XMRK와 좌표가 일치하는지 확인한다. 기본 XLKR가 있으면 연결된 참조도 같은 야외 월드에 있어야 한다. 확인할 수 없거나 같은 곳에 마커가 중복되면 도로를 직접 고르도록 안내한다. 클릭한 마커의 이름은 번역에 따라 달라질 수 있어 판정에 쓰지 않는다. 좌표로 요청하는 이름 없는 외부 API 미리보기와 도보에는 이 검사를 적용하지 않는다. 실시간 충돌과 주차 공간은 검사 범위에 포함되지 않는다.

tests/vehicle_destinations.py의 두 번째 인수에 직전 rbtest.exe 경로를 지정하면 차단되지 않은 경우의 거리, 경로 점 수, 오차와 오류까지 비교한다. 1.1.0 대조에서 45건 중 16건이 탐색 전에 차단됐고 29건은 결과가 유지됐다. 기존 인게임 기록은 이전 빌드의 시험이다.

## DLL과 독립 테스트

소스 압축을 풀고 `native` 폴더에서 PowerShell로 실행한다. Python 스크립트는 3.11 이상을 권장한다.

1.3.0은 OG 1.10.163.0과 F4SE 0.6.23, AE 1.11.240.0과 F4SE 0.7.9의 두 조합을 한 DLL로 처리한다. `src/commonlibf4-plugin.cpp.in`이 구형 Query 진입점과 새 버전 정보를 함께 내보낸다. OG 작업 큐는 매 프레임 등록 기능이 없어 대기 중인 작업 하나만 F4SE에 제출한다. 게임 객체는 게임 스레드에서만 다룬다. 새 런타임 번호만 추가해서 지원을 넓힐 수 없다. 두 버전의 주소표와 호출 지점을 별도로 검사한다.

```powershell
python build_stories.py --check
xmake f -p windows -a x64 -m releasedbg -y
xmake build -y -j 3 RoadsBetweenFO4
xmake build -y -j 3 rbtest
.\build\windows\x64\releasedbg\rbtest.exe
.\build\windows\x64\releasedbg\rbtest.exe --groups
.\build\windows\x64\releasedbg\rbtest.exe --translations
.\build\windows\x64\releasedbg\rbtest.exe --stories
python tests/test_runtime.py
python tests/test_translation.py
python tests/fixtures.py
# 선택 사항. 로컬 본편 데이터로 45가지 탑승 및 도보 경로를 검사한다.
python tests/vehicle_destinations.py "C:\Games\Steam\steamapps\common\Fallout 4\Data\Fallout4.esm"
python compile_script.py
python tests/test_group_script.py
python -m pip install pefile
python package.py
```

빌드 결과는 `native/build/windows/x64/releasedbg`에 생성된다. `package.py`는 상위 폴더의 `dist`에 한영 통합 MO2 설치 ZIP, 소스 ZIP, 번역 키트 ZIP과 검사 결과 JSON을 만든다. MO2에는 설치 ZIP 하나만 추가한다. 일반 게임이나 MO2 인스턴스에 자동 설치하지 않는다. `Translator-Kit`은 [JSON 편집 안내](TRANSLATION.md)를 포함한다.

MSVC 배포 빌드는 `/experimental:deterministic`과 `/pathmap`으로 CommonLib 진단 문자열의 로컬 빌드 경로를 `RoadsBetweenFO4`로 치환한다. 이 옵션을 지원하는 MSVC가 필요하다. 패키징 도중 로컬 빌드 경로 검사가 실패하면 지원되는 컴파일러로 `xmake build -r -y RoadsBetweenFO4`를 실행한다. 컴파일 시각 등은 달라질 수 있으므로 재빌드한 DLL 및 PEX의 해시는 배포본과 다를 수 있다.

### 이야기와 저장

`stories.json`은 선택지, 비용, 결과, 등장 조건과 후속 단서를 정의한다. 영어와 한국어 본문은 두 번역 JSON의 `tales`에 있다. 수정한 뒤 `python build_stories.py`로 `src/StoryTable.h`를 생성하고 DLL과 rbtest를 다시 빌드한다. 번역만 하는 사용자는 배포용 JSON을 편집하면 된다. 저장된 ID와 단서 비트의 의미를 바꾸지 않는다.

`--stories`는 80개 이야기, 160개 행동, 117개 실패 판정, 무료 통과, 12개 후속 관계, 9개 전투 확정·취소, 잔고와 중복 정산, 잘못된 기록 및 지능별 우회 범위를 검사한다. `RBF4`의 `TALE` v1은 324바이트로 단서 비트와 사건별 기록 시간만 저장한다. 진행 중인 여행과 미정산 물품은 저장하지 않는다. `tests/audit_stories.py`는 두 런타임의 Fallout4.esm과 해당 Address Library 파일을 각각 검사한다.

### 기존 여행 검사

`rbtest.exe`는 Fusion Map의 공개 파서와 실제 자료 구조를 사용한다. 빌드 시 메시지의 크기와 필드 위치를 대조하고, 실행 시 목적지 응답, 취소, 잘못된 응답 무시, 일부 구간 전송 실패 시 원상복구 및 다른 플러그인 경로 보존을 검사한다. 점선의 길이와 간격, 모서리와 화면 경계에서 패턴 유지, 높이를 반영한 Live 지도 투영과 부모 지도 좌표 변환도 검사한다. `tests/fixtures.py`는 임시 디렉터리에서 최소 레코드를 생성한다. 활성 모드 디렉터리에 배치하지 않는다.

기존 적대·우호 무리 10종과 브라더후드 및 레일로드 조건 조합 64개에 더해 인스티튜트 조건 32개, 누카월드 갱단별 판정 240개, 파 하버 및 오토매트론, 모드 지역에서의 빈 목록 처리와 인지력 공개 여부를 검사한다. 임시 플러그인을 쓰는 48개 묶음은 압축된 NPC 원형, ESL 추가와 삭제, 퀘스트 지정, 잘못된 형식, 레벨 목록 순환 및 안전한 경로 배치도 포함한다.

게임 파일을 읽는 추가 검사는 `python tests/audit_encounters.py`와 `python tests/audit_regions.py`로 실행한다. 필요하면 `FO4_ESM`에 Fallout4.esm 절대 경로를 지정한다. 두 번째 검사는 같은 폴더의 DLCRobot.esm, DLCCoast.esm, DLCNukaWorld.esm을 사용한다. 두 검사를 합해 NPC 원형 131개와 레벨 목록 18개를 대조한다. 이 검사용 원본 파일은 소스에 포함되지 않는다.

### 가변 인원 시험

- `rbtest.exe --groups`는 19개 후보별로 512개 시드와 두 이동 방식을 조합한다. 숫자 열은 왼쪽부터 1~5인 빈도다. 같은 시드에서 도보와 차량의 결과가 일치할 때만 한 번 기록한다. 직선 경로와 레벨 75에서 각 종류만 강제로 후보에 남겨 최솟값과 최댓값을 모두 확인한다. 레벨 1, 9, 10, 19, 20 및 100의 상한도 따로 대조한다.
- `python tests/test_group_script.py`는 빌드한 PEX를 임시 폴더로 복사하고 Creation Kit의 `PapyrusAssembler.exe -D`로 읽는다. `RB_ASSEMBLER`로 도구 경로를 지정할 수 있다. 이 스크립트가 쓰는 명령만 해석하고 외부 함수에는 모의 반환값을 쓴다. 정상적인 이동, 기존 사건, 적대 및 우호 대면, 선공 성공과 실패, 생성 중단, 잘못된 ID, 배치 충돌, 정차 위치 재계산, 가려진 화면 및 도중 전투를 검사한다. 실제 Papyrus VM 연결, 실행 타이밍, 게임 내 NPC와 물리 동작은 확인할 수 없다.
- `CommitGroupRoute`로 배우 원형과 자리별 XYZ 배열을 전달하며 `MetGroup`에서 인원수와 고유 참조를 검사한다. 0.8.0부터 사용하는 `BeginTimedRide`는 이동 티켓과 차량 번호 외에 이번 경로의 임시 마커 참조를 받는다. DLL과 PEX를 항상 함께 교체한다.
- 기존 `rbtest` 경로 입력의 최상위에 `"checkGroups":true`를 넣으면 각 경로에 8개 시드로 추가 적대 조우를 검사하고 `groups` 배열을 출력한다. 차량의 정차 지점부터 전방 10m 안에서 가상 주차 지점을 잡고 차체 반경 400 게임 유닛을 적용한다. `fits=false`는 전원이 설 수 없어 생성하지 않는 경우다. 실제 주차 예측에 쓰지 않는다. 모드 지역에서는 현재 적대 관계가 필수인 후보를 제외하고, 레벨 40으로 계산한다. 실제 게임의 퀘스트 단계와 소속 상태를 알 수 없으므로 출현 빈도로 해석하지 않는다.

### 탑승 보호와 시계의 오프라인 검사

- `rbtest.exe`는 1,120개 시간 배율 조합과 운전석 전환 및 보호 해제 시점을 검사한다. `RideSessionTests.cpp`는 이전 KA-26의 재탑승 전후에 기록된 시점으로 900 피해를 재현하고, 보호 종료·다른 차량·플레이어·중첩 호출과 세이브 교체를 모의한다. 게임 안에서의 물리나 실제 피해 경로를 보장하는 시험은 아니다.
- `python tests/ride_sites.py "Fallout4.exe 경로" "version-1-11-240-0.bin 경로" "B21_Vehicles.dll 경로"`는 입력 파일을 읽기만 한다. 해당 게임 빌드의 이동 호출과 보행 속력 읽기, 두 내구도 처리 경로, 시간 상수와 Fusion Vehicles 2.2~3.x 버전 선언을 확인한다. 실행 중 다른 플러그인이 바꾼 호출은 별도로 검사한다.
- `rbtest.exe --translations`는 언어 0~4, UTF-8과 BOM, 토큰 재배치, 누락 키, 잘못된 JSON, 29개 항목의 범위와 저장, 구버전 설정 우선순위, 전체 초기화와 쓰기 실패를 검사한다. `python tests/test_translation.py`는 번역 문구와 키를 비교하고 사용자 번역용 ZIP을 검사한다. `src/SettingsEnglish.h`와 `locale/en.json`의 설정 기본 문구는 일치해야 한다.
- `python tests/check_settings_api.py <FusionFramework.dll>`은 Framework 2.2~3.x 선언과 설정 함수 14개, UI·입력·API 함수 22개의 내보내기를 검증한다. 이 검사는 실제 등록이나 화면 출력을 대체하지 않는다.
- 실제 로드된 표시명은 `TripDriver.cpp`에서 읽는다. 신규 모드에서는 `TESFaction::GetFullName()`, 대표 `TESNPC::GetFullName()`, 번역된 현지 무리 순으로 사용한다. 인지력이 부족하면 해당 표시명을 전달하지 않는다.

### 모드 월드의 적 후보 조사

`python tests/survey_residents.py active.json --report results/local.json`은 게임을 실행하지 않고 동일한 C++ 색인에서 현지 후보 수를 구한다. `active.json`의 `files`에 실제 로드 순서대로 각 파일의 `path`와 런타임 FormID 접두사 `prefix`를 정수로 적는다. 예를 들어 첫 마스터는 0, 두 번째 일반 플러그인은 16777216, 경량 슬롯 0x012는 0xFE012000을 십진수로 변환한 값이다. `areas`에 월드 FormID를 정수로 나열하거나 `worlds`에 `id`와 `label`이 있는 객체를 나열할 수 있다. 둘 다 비우면 야외 NAVM이 있는 모든 월드가 대상이다.

`candidates`는 레벨과 관계 검사 전의 원형 수, `enemyOnly`는 게임에서 적대 관계를 추가로 확인해야 하는 원형 수다. `ranks`는 이 후자를 제외한 레벨별 팩션 수다. 정적 검사만으로 세이브의 현재 관계, 장비, 게임 내 전투 여부는 확인할 수 없다. 게임 내에서는 시작 로그의 `Local candidates`와 여행 계획 로그의 `families`로 비교한다. 게임은 자체 활성 플러그인 목록을 사용하므로 플레이 시 별도 목록을 작성할 필요가 없다.

## 게임 연동과 여행 검증

- `python compile_script.py`는 `RB_GAME` 경로 또는 기본 Steam 설치 경로에서 Papyrus Compiler와 `Data/Scripts/Source/Base/Base.zip`을 사용한다. `RB_PAPYRUS`와 `RB_BASE_ZIP`으로 각각 경로를 지정할 수 있다. SDK의 선언은 빌드 캐시에만 추출한다. PEX의 소스 경로, 계정, 컴퓨터 이름은 배포용 값으로 바꾼다. 컴파일한 PEX와 원본 PSC는 각각 바이너리와 소스 압축에 넣는다.
- `Journey.cpp`가 진행률, 거리, 시간, 조우와 판정을 관리한다. `TripDriver.cpp`는 F4SE 게임 작업에서 캐릭터 상태를 확인하고, 동일한 월드에서 한 번만 Papyrus 이동을 요청한다. 모달은 출발을 확인한 뒤에만 열린다. 게임 스레드와 렌더링 스레드 사이에는 변경 불가능한 화면 데이터와 경로 번호가 붙은 입력만 교환한다. VM 응답은 일회성 번호로 대조한다.
- `TravelPanel.cpp`가 Fusion Framework의 일시정지 모달에 등록한다. 이동창은 지도 하단 안내 줄 위에, 조우창은 왼쪽에 표시한다. 검증된 지도 빌드에서만 현재 지도 컨텍스트로 닫기 입력을 한 번 보낸다. 게임 입력이 회복될 때까지 실제 이동을 요청하지 않는다.
- `rbtest`는 미터와 마일 변환, 시간 경계, 명시적 정지와 패널 손실의 구분, 도보·차량·항공기 부분 이동, 조우 미확정 상태, 같은 주사위 값에 대한 정보 보너스 적용과 비판정 통과, 150개 난수 시드에 대한 전투 및 비전투 판정, 기존 조우 영역 선택과 통과를 검증한다. 생성한 테스트 플러그인으로 압축 REFR, 비활성 및 삭제된 지점, ESL 추가와 덮어쓰기를 검사한다. JSON 요청의 월드에 `"detailSites":true`를 지정하면 해당 월드의 대상 목록과 각 경로의 기존 조우 후보도 출력한다. 정적 후보와 실제 퀘스트 실행은 별도로 검증한다.

## 지도 표시

- 목적지 입력과 지도 열기는 Fusion Map의 기존 메시지를 쓴다. RouteLink v1의 한 구간에는 출발점과 끝점 두 개만 있다. 점선 모드에서는 구간 메시지를 보내지 않고, 게임 작업에서 읽은 월드 EditorID와 부모 지도 변환, 작업 스레드가 찾은 경로의 복사본을 함께 게시한다.
- `src/MapOverlay.cpp`는 F4SE PostPostLoad에서 이미 로드된 모듈을 확인한다. `MapCompatibility.cpp`가 실행 코드와 예외 처리 표에서 일치하는 지도 레이아웃을 찾는다. 확인한 호출 한 곳에서 원래 그리기를 먼저 수행하고 같은 그리기 목록에 점선을 추가한다. 일치하는 레이아웃이 없거나 호출이 변경되면 지도를 수정하지 않는다.
- `src/Dashes.cpp`는 매 프레임 현재 지도의 화면 좌표에서만 선을 정리한다. 1280×720에서 11px 중 52%를 칠하며, 4px 바탕 위에 2.1px 선을 그린다. 축척은 두 화면 비율 중 작은 값을 기준으로 0.65~6배 범위로 제한한다. 경로 좌표와 CSV에는 화면용 단순화를 적용하지 않는다.

## 로컬 게임 데이터 검사

- 전체 연구 폴더에서 `tests/sample.py`는 상위 `work`의 오프라인 조사 좌표와 실제 마스터를 이용한다. `RB_DATA`에 게임의 Data 폴더, `RB_FALLOUT34`에 추가 마스터가 있는 폴더를 지정한다. `tests/bridge.py`는 별도 분석 도구인 `src/esm.py`와 NumPy를 사용해 누카 월드의 두 교량 배치 사이를 가로지르는 단면을 검사한다.
- `tests/sweep.py`는 본편과 두 DLC의 기존 마커 좌표 쌍을 검사한다. `results/headless/nuka-fixed.log`가 있으면 그 세션의 모드 목록을 사용하고, 없으면 본편과 6개 DLC를 사용한다. 테스트용 게임 좌표와 게임에서 추출한 결과물은 소스 ZIP에 포함하지 않는다. 로컬 입력 없이 재현하는 테스트는 위의 `fixtures.py`다.
- `tests/Host.cpp`에 JSON 설정 경로와 결과 경로를 넘기면 다른 로드 순서도 시험할 수 있다. 파일별 `prefix`는 전체 플러그인의 경우 상위 8비트, 라이트 플러그인은 FE와 12비트 슬롯을 합쳐 하위 12비트를 비워 둔 값이다.

### 모드 월드와 다리 비교

- 전체 조사 폴더에서 `tests/sweep.py` 실행 후 `tests/extra_sweep.py`, `tests/isolated_worlds.py` 순으로 실행한다. 0.9.213 기준의 자동 표본 목록과 실제 마스터가 필요하다. 전자는 이전에 연결을 확인한 표본을, 후자는 연결되지 않은 표본을 검사한다. 모드의 새 버전에서 좌표와 월드 수가 달라지면 표본 목록부터 갱신한다.
- `tests/check_crossing.py`는 `tests/bridge.py` 결과, `work/NukaWorld/terrain.npz`, 두 게임 세션의 CSV와 보행 기록, 로컬 메시 아카이브를 추가로 사용한다. NumPy, SciPy, contourpy, Shapely 2가 필요하다. 비교 좌표는 지도 픽셀이 아닌 게임 월드 단위다.
- `tests/nuka_sweep.py`는 위 다리 검사와 `tests/sweep.py`를 마친 뒤 실행한다. 누카 월드의 조사 마커 10곳을 양방향으로 조합하고 목적지 높이를 주거나 생략해 180건을 검사한다. 독립적으로 구한 수면과 LAND 경계, 야외 NAVM 삼각형, 두 교량 모델을 평면에 투영해 비교한다. `maxGapToOfflineDryTriangles`는 수면 위 화살표를 최대 8유닛 간격으로 잘라 조사한 지점에서의 최대 거리다. 보행 캐릭터와 오브젝트의 충돌 여부를 검사하는 값은 아니다.
- `tests/check_picks.py`는 조사 폴더에 보관한 0.1.1의 `verify.log`, `verify-map.log`, `run.jsonl`을 이용해 실제 F8 선택 세 건을 같은 C++ 경로 엔진에 다시 넣는다. Fusion Map이 제공하는 장소 아이콘 좌표와 빠른 이동 착지점은 서로 다를 수 있다. 이 검사에서는 Fusion Map의 응답에서 읽은 좌표를 그대로 쓴다.
- `python tests/dash_audit.py`는 위 조사에서 얻은 `results`의 `nuka-sweep-inputs.json`, `nuka-sweep-raw.json`, `pick-inputs.json`, `sample.json`, `crossing.json`, `crossing-view.json`과 Shapely를 사용한다. 같은 경로를 여섯 배율로 변환해 지도에서의 오차와 누카 월드 수면 위 교량 범위를 확인한다. `results/dash-audit.json`에 결과를 기록한다. 이 로컬 입력은 소스 ZIP에 넣지 않는다.

## 격리된 HeadlessHarness 시험

테스트 전용으로 HeadlessHarness 0.3.0과 Python 모듈 psutil이 필요하다. `xmake build -y -j 3 RBMapCapture`로 별도의 캡처 도우미를 만든다. 게임 프레임에 Fusion UI가 그려진 뒤 렌더 타깃을 읽어 저장한다. 화면을 재구성하거나 게임 바깥에 입력을 보내지 않는다.

`tests/qa_setup.py`는 기존 인스턴스를 덮어쓰지 않는다. 1.1.0 전용 환경은 `RB_QA_FRESH=1`로 `work/RB-QA/stories-110/AE` 또는 `OG` 아래에 만든다. OG 게임 복사본은 이 폴더의 `Game`에 준비한다. 실행 파일과 F4SE, BA2의 세대가 일치해야 한다. 전용 MO2의 Python 플러그인은 F4SE 로그를 `TestLogs`로 분리한다. `RB_MO2`는 MO2 실행 파일, plugins, Address Library 모드가 있는 로컬 배포 폴더다. `RB_GAME`은 Fallout 4 설치 폴더, `RB_HARNESS`는 HeadlessHarness의 runner가 있는 상위 폴더다. 컴퓨터마다 경로가 다르므로 설정을 확인한다. MO2와 게임이 실행 중이면 테스트를 시작하지 않는다. 일반 프로필이나 기존 세이브를 연결하지 않는다.

```powershell
$env:RB_QA_FRESH = "1"
$env:RB_RUNTIME = "ae"
xmake build -y -j 3 rbprobe
xmake build -y -j 3 RBMapCapture
python tests/qa_setup.py "경로\Fusion Framework.zip" "경로\Fusion Map.zip"
$env:RB_TEST_ZIP = (Resolve-Path "..\dist\RoadsBetweenFO4-1.1.1-FusionMap-MO2.zip").Path
python tests/harness.py probe
python tests/harness.py launch
python tests/harness.py coc:NukaWorldNukaTownUSAMainGate route:-10054,-1034,466 settle status frame:nuka
python tests/harness.py quit
```

`probe`는 MO2의 가상 파일에서 시험용 저장 경로와 로그 표식, 플러그인 및 런타임에 맞는 주소표를 확인한다. `launch`는 전용 RoutesQA 프로필과 선택한 게임 버전을 검사한 뒤 숨김 상태로 실행한다. `quit`는 저장된 시험 PID와 MO2 인스턴스가 모두 같아야 한다.

새 시험 캐릭터는 `launch coc:SanctuaryExt wait:100 status`로 시작한다. `python tests/stories_live.py setup detour arrival stop save`로 지능별 경로와 도착·정지 정산을 확인한다. `reload`에서 모드 사용 경고가 뜨면 시험용 세이브가 맞는지 먼저 확인한다. 다시 불러온 후 `follow friends`로 후속 이야기와 우호 무리 두 가지 행동을 확인한다. 시험용 프로필과 결과 로그는 설치 파일에 포함하지 않는다.

짧은 경로의 지도 자동 열기를 검사할 때는 `quit` 전에 `python tests/picker.py X Y 이름 --repeat 5`를 실행한다. X, Y는 현재 지도의 화면상 목적지 픽셀이다. 누카 타운 정문 시험에서는 1280×720, 지도 배율 약 2.66, 플레이어가 (718, 487)에 있는 상태에서 `python tests/picker.py 750 448 dash-020-nuka-short --repeat 5`를 사용했다. 지도가 기억하는 위치가 달라지면 픽셀을 다시 확인한다. 이 검사는 F8, 클릭, Enter 입력을 반복하고 지도 메뉴가 다시 열렸는지, 점선 프레임과 선 조각 수가 양수인지 확인한다. 선택창이 닫히기 전에 계산을 마친 경우에는 최대 0.5초 동안 게임 입력이 돌아오기를 기다렸다가 지도 열기 요청을 한 번만 보낸다.

### 누카 월드 교량 보행 검사

테스트 월드 슬롯이 06인 구성에서 위 예시의 누카 월드 경로 화면을 연 뒤, `quit` 전에 다음 명령으로 보행 구간을 재현할 수 있다. 격리된 캐릭터만 사용한다. 출발점 배치 후에는 전진과 좌측 이동 입력으로 통과한다. 키를 누르는 시간에 따른 이동량은 프레임 속도와 캐릭터 상태에 따라 달라진다.

```powershell
python tests/harness.py key:Escape wait:24 key:LShift+F8 wait:15 status
python tests/bridge_walk.py prep inspect
python tests/bridge_walk.py start:-1920,70 walk:firstleg,900,5 strafe:678 walk:secondleg,900,11
python tests/harness.py quit
```

조사 폴더의 `tests/check_walk.py`는 0.1.1에서 다시 기록한 왕복 표본을 검사한다. `walk-verifyfirst.json`과 `walk-verifysecond.json`에는 진입부부터 반대편까지의 전진과 보도 진입 전후 위치가 들어 있다. 복귀 때는 시선 방향만 110.260도로 맞춰 같은 보도를 걸었다. 끝에서 잔해에 막혀 뒤로 약 0.4초, 왼쪽으로 약 0.7초 움직인 뒤 차도를 따라 빠져나왔다. 복귀 기록은 `walk-return.json`과 `walk-arrive.json`에 있다. 둘째 구간 첫 표본은 이음부를 확인하기 위해 정지 위치를 한 번 더 기록했다. 이 표본과 게임 원본 자료는 배포용 소스에 넣지 않는다.

### 지도 여행 실제 동작 확인

이 검사는 저장하지 않을 격리 프로필에서만 진행한다. 설치용 ZIP을 검증할 때는 위의 `RB_TEST_ZIP`을 지정한다. 테스트 도우미는 DLL, INI, PEX와 영어·한국어 JSON이 현재 소스 빌드와 일치하는지 비교하고 구형 MCM 폴더가 남은 설치를 거부한다. 첫 시험은 전용 테스트 월드에서 지원하지 않는 NAVM을 거절하는지 확인한 뒤 마친다. 이어서 기본 게임과 DLC, CC 16개 기준으로 아래 시험을 각각 새 프로세스에서 진행한다. 매번 설정을 바꿀 때 이전 시험의 재정의 값은 지운다. 시험이 끝나면 `python tests/harness.py quit`로 해당 세션을 종료한다.

설정 화면은 `python tests/harness.py launch coc:SanctuaryExt wait:80 settings:status settings:open wait:48 frame:settings-en`으로 연다. 응답의 `registered`와 `category`를 확인한다. 언어와 단위를 전환하고 설정 검색, 닫기와 다시 열기, 개별 초기화와 전체 초기화 후 저장값을 비교한다. `settings:close` 후 F8을 새로 누르거나 `route:x,y,z`로 다시 요청하면 `travel.settings`에서 해당 경로의 값을 확인할 수 있다. `settings:open`은 QA 전용 클라이언트가 Framework의 등록된 패널을 여는 명령이다. 실사용자는 일시정지 메뉴로 접근한다. 시험을 마치고 해당 프로세스를 종료한다.

1. 시간 시험은 격리 프로필의 `F4SE/Plugins/RoadsBetweenFO4/Travel.ini`의 `[Travel]`에 `iPacePreset=0`, `iSpeed=350`, `iLimit=2`, `iChance=100`, `iHostile=0`, `iFriendly=0`, `bVanilla=0`, `bPassTime=1`을 설정한다. `python tests/harness.py launch coc:SanctuaryExt` 후 `python tests/journey_live.py clock`을 실행한다. 새 테스트 캐릭터의 힘, 지능, 인지력과 게임 시각을 설정한다. 다이아몬드 시티 정문까지 갔다 돌아오며 양방향으로 76분과 추가 4분을 검사한다. 두 번째는 자정을 지나야 한다. 결과를 확인한 뒤 `python tests/harness.py quit`로 닫는다.
2. 기존 조우 시험은 `iPacePreset=2`, `iSpeed=200`, `iLimit=3`, `iChance=0`, `bVanilla=1`, `bPassTime=1`을 사용한다. 같은 방식으로 새로 실행하고 `python tests/journey_live.py site`를 사용한다. 기본 출발점에서 기존 여행자 지점 `0003948C`에 멈추는지, 추가 적 없이 게임을 재개하는지 검사한다. 게임이 선택하는 퀘스트 번호는 고정하지 않는다.
3. 지도 속도 시험은 `python tests/harness.py launch coc:NukaWorldNukaTownUSAMainGate`로 시작한다. `iChance=0`, `iLimit=0`, `bVanilla=0`, `bPassTime=1`, `iPacePreset=2`, `iUnits=0`으로 설정하고 `python tests/journey_live.py speed`를 실행한다. `iSpeed=100`과 `iSpeed=200` 각각에서 0.27마일 구간이 게임 속 7분으로 유지되는지 확인한다. F7부터 표식 도착까지와 화면 복귀까지의 현실 경과 시간도 초 단위로 기록한다. 로딩 시간을 고정 수치로 가정하지 않는다.
4. 같은 누카 월드 입구에서 `iSpeed=100`, `iChance=100`, `iHostile=100`, `iLimit=2`, `bVanilla=0`, `bPassTime=1`, `iPacePreset=2`, `iUnits=0`으로 `python tests/journey_live.py battle`을 실행한다. 격리 캐릭터의 SPECIAL을 조정해 선공을 확실히 성공시키고 화면 전환, 피해 35%, 양측 전투 상태를 검사한다. 현장 전투 등으로 적 생성이 생략되면 선공 검증을 통과시키지 않는다.

### 무리 조우 회귀 시험

각 시나리오는 별도 실행으로 `python tests/harness.py launch coc:NukaWorldNukaTownUSAMainGate`에서 시작한다. 일반 프로필과 기존 세이브를 쓰지 않는다. 앞에서 지정한 격리 경로에서만 실행하며 끝나면 `python tests/harness.py quit`으로 종료한다.

공통 설정은 `iChance=100`, `iLimit=1`, `bVanilla=0`, `bPassTime=1`, `bUncertainGroups=1`, `iIdentifyPer=6`, `iDifficulty=1`이다. 화면 검사에는 `iSpeed=300`을 사용할 수 있다.

| 추가 설정 | 명령 예시 | 확인 내용 |
|---|---|---|
| iHostile=0, iFriendly=100 | `python tests/groups_live.py friendly --scene settlers` | 정착민과 대면 후 전원 비전투 |
| iHostile=0, iFriendly=100 | `python tests/groups_live.py strike --scene merchants` | 행상인과 호위에게 선공 명중, 선두 체력 35% 감소 |
| iHostile=0, iFriendly=100 | `python tests/groups_live.py miss` | 빗나가도 전원이 반격 |
| iHostile=100 | `python tests/groups_live.py approach` | 미확인 적과 대면 후 선제 피해 없이 전투 |
| iHostile=100 | `python tests/groups_live.py spotted` | 은신 실패 후 가까운 배치 좌표와 2분 확인 |
| iHostile=100 | `python tests/groups_live.py lost` | 회피 실패 후 일반 대면 배치와 총 13분 확인 |

같은 경로에서 인지력만 바꿔 공개 여부를 대조한 뒤 원래 판정으로 돌아간다. 같은 조우를 다시 볼 때는 시험용 RBMapCapture에서 현재 경로 번호를 확인하고 여행창만 닫는 `dropTravel`을 사용한다. M·Esc·패드 B·화면의 정지 버튼은 실제 이동을 실행하므로 되감기에 쓰지 않는다. 필요한 결과가 나오지 않으면 새 경로로 최대 16회까지 시험한다. 실제 전송은 한 번만 한다. 커먼웰스 팩션 시험은 일반 세이브를 쓰지 않고 별도 임시 COC 캐릭터에서만 실시한다. 진행 플래그를 직접 재현한 시험을 전체 퀘스트 진행 검증으로 취급하지 않는다.

### 차량과 비행체 시험

`rbtest`는 플러그인 이름과 로컬 FormID로 된 차량 목록, ESL 인덱스, 목록 충돌 처리와 조우 정책 36개 조합을 확인한다. 테스트용 지도에서 물과 연결되지 않은 섬, 공중 출발, 잘못된 착륙 지점, 동승자도 검사한다. 지상 차량은 비선호 지형 비용을 최소 9로 두고 비행체는 출발점과 육상 착륙점만 사용한다. 위 경로 조사로 만든 입력이 있으면 같은 목적지를 세 가지 이동 방식으로 다시 확인할 수 있다.

```powershell
python tests/compare_transport.py results/sweep-inputs.json
python tests/compare_transport.py results/sweep-inputs.json --stops
python tests/compare_transport.py results/nuka-sweep-inputs.json
python tests/compare_transport.py results/extra-sweep-inputs.json
```

`compare_transport.py`는 도보로 갈 수 있는 표본을 입력으로 받는다. 비행 출발점만 5,400 유닛 높인다. 결과의 비율은 선호 삼각형 위의 누적 거리 비율이다. 게임에서 차체가 실제로 통과 가능한 폭은 검사하지 않는다. `compareRides=true`를 설정한 입력에서는 같은 구간마다 3개 여정을 조우 없이 확정하고 실제 청구 예정 시간이 미리보기와 일치하는지 검사한다. `fasterOnMap`과 `fasterOnClock`은 각각 도보보다 차량이, 차량보다 비행체가 일찍 도착한 구간 수다.

`--stops`를 붙이면 게임을 실행하지 않고 각 경로의 25%, 50%, 75% 지점에서 부분 이동을 검사한다. 중간 지점은 일시정지한 상태로 검사한다. 비행은 화면 표식의 XY로 착륙 가능한 NAVM 지점을 다시 찾고, 착륙할 곳이 없을 때는 출발지로 되돌리지 않고 비행을 재개하는지 확인한다. 같은 시점에서 원래 목적지에 도착하는 경우와 새 요청으로 도중에 정지하는 경우를 비교한다. `continuedFlights`는 착륙할 곳이 없어 계속한 비행 수이고 `laterStopAvailable`은 이후 표본에서 다시 정지할 수 있었던 수다. `travel.landingNotice`는 안내 표시 중이고 `travel.flightMapRecovery`는 지도 단축키 입력 뒤 지도 프레임을 확인하는 중이다. 지상 경로의 표식 좌표와 이동 요청, 도보의 분 단위 및 탑승의 초 단위 정산, 조우 미실행을 함께 검사한다. 실제 차량의 차체 배치와 재탑승은 여기서 검사하지 않는다.

격리 프로필의 Fusion Vehicles 2.2.0에서 직접 운전석에 탄 뒤 움직임이 멈추고 `ride.seat=1`인 상태에서 실행한다. Pillow는 도착 후 HUD만 보이는 검은 화면을 걸러내는 데 사용한다. 아래는 생추어리에서 레드 로켓과 스타라이트 방면으로 가는 예다. 각 시험에 새 COC 세션을 쓰고 일반 세이브를 사용하지 않는다.

```powershell
python -m pip install Pillow
python tests/vehicles_live.py road -69379 80148 7341 --name car-off
python tests/vehicles_live.py air -35805 59702 3858 --name flight-on
python tests/vehicles_live.py road -69379 80148 7341 --name car-pass --drive-past
python tests/vehicles_live.py road -69379 80148 7341 --name car-on --contact
```

- 네 시험 모두 `iChance=100`, `iHostile=100`, `iLimit=4`, `iSpeed=100`으로 둔다. 첫 시험은 `bVehicleEncounters=0`, 나머지는 1이다. 마지막 두 시험만 `bVanilla=0`으로 두고 나머지는 1이다.
- `travel.allowStops` 및 `travel.settings.vehicleEncounters`를 비교한다. 비행은 설정이 켜져도 `points=2`, `allowStops=false`, `stops=0`이어야 한다. 차량 무리 조우에서 3번과 4번은 무시된다. 1번은 판정이나 추가 시간 없이 즉시 지도 이동을 계속한다. 2번은 확인 후 실제 운전석 복귀 시에만 미리 정한 인원 전부가 생성되어야 한다. 도착지의 기존 적이 먼저 싸움을 걸거나 안전한 공간이 없으면 추가 생성을 취소하므로 해당 로그를 구분한다.
- 차량 대면 시험에서는 로그의 `Journey parking`에서 모든 배치점이 차량 안전 반경 밖이고 운전석에서 각각 420 유닛 이상 떨어졌는지 확인한다. 도착 후 `ride.ref`, 좌석, 월드, 위치와 실제 시점을 확인한다. `B21_Vehicles.log`에 잘못된 좌표, `nan from its body`, `inf km/h` 및 비정상적인 충돌 피해가 없는지 보고, 결과 PNG에서 도착 화면을 직접 확인한다. 빠른 이동 제한을 우회하지 않는다. 도착 시 탑승에 실패했다면 플레이어나 차량을 따로 이동시키지 않는다.
- 각 탑승 시 `rideGuard=true`, 예상 초, 실제 경과 시간과 원래 탈것의 내구도를 함께 적는다. `protectedVehicle`과 `blockedVehicleDamageEvents`를 통해 적용 대상과 실제 차단 건수를 구분한다. 운전석 복귀 직후와 3초가 지난 뒤를 대조한다. `Ride clock`, `Arrival guard` 로그를 확인하고 Fusion Vehicles의 충돌 계산 문구와 남은 내구도를 따로 확인한다. 보호 시간 동안 모델이나 시점이 정상화된다고 가정하지 않는다.

### 전투 전환 주의사항

1.11.240.0에서 `MoveTo`가 끝나도 잠시 `FaderMenu`가 남는다. 지형이 로드되면 무리 전원을 비활성 상태로 준비한다. 게임 작업 스레드가 조작 상태와 위치를 검사하고 허용 신호를 줄 때까지 활성화 및 전투 시작을 보류한다. 기존 전투가 감지되면 생성한 참조 전부를 정리한다. 플레이어에게 Papyrus `SetAngle`을 사용하면 같은 위치에서도 화면이 한 차례 더 어두워졌다. 도착 방향은 임시 마커에만 적용하고 한 번의 `MoveTo`로 상속한다. 각 NPC는 플레이어와 떨어진 별도의 경로점에 임시 마커를 놓고 생성한다. 시험 후 `results/headless/journey-live-battle.json`의 메뉴 목록과 `journey-live-resume.png`를 함께 확인한다.

지도에서 대면을 확정한 직후 다른 모드의 `MessageBoxMenu`가 열리면 입력이 돌아올 때까지 기다린다. 이 메뉴를 닫지 않은 채 45초 넘게 기다려도 시간이 차감되거나 새 무리가 생기면 안 된다. 안내창을 닫은 후 이동 요청은 한 번만 기록되어야 한다. 로딩 화면이나 VM 응답 지연에는 기존 제한 시간이 적용된다. 별도 시험으로 미리보기가 남은 상태에서 메인 메뉴로 나간 후 같은 월드에 COC로 들어가 `travel.phase=idle`, `points=0`을 확인한다.

### 시간 처리 회귀 방지

런타임 1.11.240.0의 격리 COC 시험에서 `Game.PassTime(1)` 단독 호출로 100시간이 경과했다. 빌드에서는 도보 시간과 선택지에서 추가된 분을 게임 시간 단위로 환산해 `GameHour`에 더한다. 자정 경계는 엔진이 처리한다. 긴 여행은 최대 12시간 단위로 나눈다. 게임 시각의 시와 분만 비교하면 날짜 오차를 놓칠 수 있으므로 테스트는 `GameDaysPassed`의 차이도 검사한다.

탑승 시에는 이번에 만든 임시 마커의 세대가 포함된 핸들이 일치한 경우에만 게임의 빠른 이동 시간 계산을 조정한다. 차량은 지나온 실제 도로 거리, 비행체는 직선거리로 초를 계산한다. 그 시점의 실제 보행 속력, `fFastTravelSpeedMult`와 `TimeScale`을 읽어 이번 호출에 쓰이는 `PLAYER_TARGET_LOC.fastTravelDist`를 조정하고 반환 시 복구한다. 보행 속력이 양수가 아니면 1.11.240의 대체값 1을 따른다. 전역 설정 변경이나 시간 되돌리기는 하지 않는다. `bPassTime=0`이면 이 이동의 시간 비용은 0이다. 선택으로 발생한 지연은 별도로 처리하며 로딩 중 자연스럽게 흐르는 시간은 달라질 수 있다. 게임이 이미 이동을 처리한 뒤 재탑승이 실패하면 이동 시간이 청구되었을 수 있다.

보호는 `kFinishPositionPlayer` 이벤트에서 같은 티켓의 탈것에만 적용한다. 대기 상한은 5초이고 동일한 운전석이 확인되면 그때부터 실제 시간 3초간 일반 파괴 오브젝트 내구도 피해를 막는다. 손상량이 0 이하인 호출과 다른 참조는 원래 경로에 전달한다. 타이머는 물리 프레임 수와 독립적이다. 탑승용 호출 지점 확인 실패 시 도보 기능은 유지하고 탑승 출발만 막는다. OG는 두 피해 경로가 합쳐지는 지점을 사용한다. 재탑승을 재구성하는 동안 이전 운전석과 도보 상태가 연속으로 보고될 수 있다. 도착 후 250ms 이내에 한해 도보 상태가 원래의 5초 대기로 복귀할 수 있다. 다른 탑승물과 조수석 전환, 시간 만료는 이 예외에 해당하지 않는다.

## 외부 호출

게임 작업 스레드에서 `RoadsBetweenFO4_RouteV1(const char*)`에 UTF-8 JSON을 전달한다. 반환값은 같은 스레드에서 다음 호출 전까지만 유효하다. 버전 1은 `status`, `pick`, `preview`, `clear`를 지원한다. 아래 예시에서 world를 생략하면 현재 월드를 사용하고 z를 생략하면 지도 위 평면 선택으로 처리한다.

```json
{"op":"preview","x":-10054,"y":-1034,"z":466}
```

경로 계산은 비동기다. `running`이 0이 될 때까지 `{"op":"status"}`로 확인한다. `state=drawn`은 표시 데이터를 전달한 상태다. `dashedAvailable`은 점선 그리기 연결 여부, `points`는 게시된 경로점 수, `dashFrames`는 일치하는 지도에서 처리한 누적 프레임 수, `dashes`는 마지막 처리 프레임에서 화면 범위에 걸친 점선 조각 수다. 지도에 마커나 메뉴가 겹치면 일부가 가려질 수 있다. 화살표 모드의 `arrows`는 Fusion Map에서 수락한 구간 수다.

여행 도중에는 상태 조회만 허용하고 미리보기 교체와 삭제는 거부한다. 기존 API에는 출발 또는 위치 이동 명령을 추가하지 않았다. 사용자가 직접 지도에서 출발을 확정한다. `travel.phase`는 `preview`, `moving`, `choice`, `result`, `arriving`, `closing`, `applying`, `finished`, `failed` 중 하나이며 경로가 없으면 `idle`이다. `state=ended`는 여행 처리가 끝나서 지도 선이 사라진 상태다. `travel.at`은 이동 표식, `player`는 캐릭터의 실제 위치다. `travel.site`와 `travel.quest`는 게임 자체의 지점과 확인된 실행 퀘스트다. `travel.spawned`는 새 무리 선두의 ID다. 세 값은 모두 실행 중 FormID 또는 0이다. `travel.total`, `travel.travelled`, `travel.left`는 화면 단위와 상관없이 미터로 보고된다.

지역 시험에서는 격리 프로필의 해당 월드에 COC로 진입한 뒤 `groups_live.py`에 `--region`과 `--target X Y Z`를 함께 지정한다. 예를 들어 수도 황무지의 볼트 101 외부에서 `python tests/groups_live.py approach --scene local --region F3_Wasteland --target -13581 -20918 14023`을 실행한다. 이때 현지 적 조우를 켜고 적대 무리 100%, 추가 조우 100%, 기존 조우 끄기, 한도 1회, 피아 식별 제한 켜기, 인지력 기준 6, 보통 난이도와 게임 시간 진행을 사용한다. 캐릭터는 시험을 위해 SPECIAL이 바뀌며 대면 확정 후 전투가 시작될 수 있다. 진행 상태가 필요한 팩션은 격리 캐릭터에서만 별도 재현한다.

`travel.localName`은 인지력이 충분한 현지 조우의 선두 이름이다. `travel.scene`은 확정 전 식별 제한에 따라 `group`, `hostile`, `friendly` 또는 실제 종류를 표시한다. `travel.contact`는 현장으로 돌아가는 무리 조우, `travel.spotted`와 `travel.lost`는 은신 실패와 회피 실패를 뜻한다. 미확인 대면은 완료 전까지 적대 여부를 노출하지 않는다. `travel.groupSize`는 식별한 무리의 크기이며 미확인 또는 조우가 없는 상태에서는 0이다. 대면이 끝난 뒤에 인원을 공개한다. `travel.members`는 조우 처리 뒤에만 각 NPC의 ID, 게임에서 조회한 원형, 요청한 원형, 레벨, 체력, 전투 여부, 초기 목표 좌표(`spawnAt`)와 현재 좌표(`position`)를 제공한다. 템플릿을 사용하는 NPC의 실제 원형은 런타임에 생성될 수 있다.
