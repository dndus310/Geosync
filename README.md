# Geosync

언리얼 엔진 5.7.4 데디케이티드 서버에 50명이 로비로 모인 뒤, Cesium 지형 위에서 서버가 계산한 MGRS 위치를 모두가 같은 값으로 보는 프로젝트입니다. 설계는 사양서 「Cesium 지형 기반 50인 데디케이티드 서버 · MGRS 위치 동기화 사양서」를 따릅니다.

설계 그림(시스템 구성, 모듈, 클래스, 기능별 흐름)은 [docs/design.html](docs/design.html)에 있습니다. Mermaid로 그리므로 브라우저에서 엽니다.

프로젝트 이름은 2026-12-10에 GeoSync50에서 Geosync로 바꿨습니다. 그 전에 저장한 에셋이 옛 모듈 이름(`/Script/GeoSync50`)을 가리키므로 `Config/DefaultEngine.ini`의 `[CoreRedirects]`가 새 이름으로 이어 줍니다.

## 구조

| 경로 | 내용 |
| --- | --- |
| `Source/GeoMgrs` | 좌표 변환 모듈. 언리얼 좌표(Cesium과 같은 축: X 동, Y 남, Z 위, cm) ↔ WGS84, UTM, MGRS. GeographicLib 2.7(MIT)을 `ThirdParty`에 넣어 함께 빌드합니다. 서버는 Cesium 없이 이 모듈만으로 MGRS를 계산합니다. |
| `Source/GeoMgrs/Public/GeoMgrsFix.h` | 복제용 MGRS 구조체. 정수 100비트(약 13바이트)로 보내고, 문자열은 각 클라이언트가 같은 정수로 만듭니다. |
| `Source/Geosync` | 게임 모듈. 로비(`AGeoLobbyGameMode`, `AGeoLobbyGameState`, 대기실 화면 `SGeoLobbyWidget`), 세계 맵(`AGeoWorldGameMode`), `AGeoPlayerState`(방장, 입장 순서, 준비 여부, MGRS), `AGeoPlayerController`(콘솔 명령, 서버 요청), `UGeoTestBot`(테스트 봇), `AGeoCharacter`, `UGeoTerrainSubsystem`(화면이 있는 클라이언트에만 Cesium 타일셋을 만듦). 클래스가 나뉜 기준은 아래 "코드 구조". |
| `Source/GeosyncEditor` | 에디터 전용 모듈. 구운 하이트맵으로 충돌용 랜드스케이프를 만드는 `UGeoTerrainEditorLibrary`. 게임·서버 빌드에는 들어가지 않습니다. |
| `Tools/terrain` | 지형 파이프라인(Python, `Tools/.venv`). 공개 데이터 받기, 굽기, 3D Tiles 만들기, 타일 서버, 검증. |
| `Config/DefaultGame.ini` | 최대 인원 50(엔진 기본 16), 지역 원점(임시: 서울시청 37.5665, 126.9780, 지면 타원체고 52.01 m), 지오이드 높이 23.09 m, 타일 주소, 시작 인원, MGRS 갱신 5 Hz. |
| `Content/Maps` | `L_Lobby`, `L_Transition`, `L_World`(숨긴 충돌용 랜드스케이프 `Terrain_Collision`, CesiumGeoreference). `Tools/create_maps.py`로 빈 맵을 만들고 `Tools/import_terrain.py`로 지형을 넣습니다. |
| `Tools/` | 맵 생성, Cesium 좌표 교차 검증, MGRS 기준값 생성, 서버+봇 세션 실행·비교 스크립트. |
| `Source/Geosync` (훈련지역 편집) | `AGeoAreaEditorGameMode`·`AGeoAreaEditorController`(L_AreaEditor), `AGeoAreaEditorPawn`(지구 카메라), `UGeoAreaEditorWidget` 등 위젯의 C++ 부모(화면), `UGeoAreaCatalog`(목록 동기화·생성·이름 변경·삭제), `UGeoAreaEditorModel`(목록·초안·이름 검사), `UGeoAreaServerSubsystem`(REST 클라이언트). 아래 "코드 구조". |
| `Design/AreaEditor.dwocanvas.json` | 훈련지역 편집 화면 디자인. `Tools/ui/make_area_editor_design.py`가 쓰고, DwoCanvas가 `/Game/UI/AreaEditor/WBP_*`로 가져옵니다(재임포트 기록은 `DwoCanvas/Records`). |
| `Tools/AreaServer` | 훈련지역 서버(FastAPI + SQLite, 포트 8090). 자세한 내용은 그 폴더의 README. |
| `docs/design.html` | 설계 보고서(소프트웨어 설계, 기능 단위 설계 그림). |
| `Plugins/CesiumForUnreal` | Cesium for Unreal v2.31.0(UE 5.7용). 1.4 GB라 저장소에 넣지 않습니다. GitHub 릴리스의 `CesiumForUnreal-57-v2.31.0.zip`을 `Plugins/`에 풉니다. |

## 코드 구조

값과 이름은 한곳에만 적고, 클래스는 한 가지 일만 맡고, 서로는 좁은 인터페이스로만 압니다.

**값이 있는 곳**

| 무엇 | 어디 |
| --- | --- |
| 주소, 맵, 위젯 클래스, 원점, 시작 인원 | `UGeoSyncSettings` (`DefaultGame.ini`의 `/Script/Geosync.GeoSyncSettings`) |
| 로비·스폰·캐릭터·봇·대기실 화면의 수치와 색 | `UGeoPlaySettings` (`/Script/Geosync.GeoPlaySettings`) |
| 지구 카메라, 사각형 규칙, 이름 길이, 대기 시간, 색·크기, 격자, 카메라 단축키, 사진 층 | `UGeoAreaEditorSettings` (`/Script/Geosync.GeoAreaEditorSettings`) |
| 명령줄 옵션 이름 | 기능별 네임스페이스: `GeoPlayOptions`, `GeoAreaEditorOptions`, `GeoAreaScriptOptions`. 읽는 곳은 `FGeoCommandLine` 하나 |
| WGS84 상수와 타원체 계산 | `GeoEllipsoid` |
| 훈련지역 서버의 주소 규칙·JSON 필드 이름·오류 코드 | `GeoAreaServerSubsystem.cpp`의 `GeoAreaRest` |
| `imagery.json` 키 | `GeoGlobeImagery.cpp`의 `GeoImageryFile`, Python은 `Tools/imagery_tiles.py` |
| 스크립트가 쓰는 폴더·포트·파일 이름 | `Tools/geosync_paths.py`, 지형은 `Tools/terrain/terrain_common.py`, 서버는 `Tools/AreaServer/area_settings.py` |

기본값은 코드에 있는 그대로이므로 `DefaultGame.ini`에 적지 않아도 이전과 같이 동작합니다. 바꾸려면 프로젝트 설정의 "Geosync - ..." 항목이나 ini에 적습니다.

**훈련지역 편집**

| 클래스 | 맡은 일 |
| --- | --- |
| `IGeoAreaRepository` | 훈련지역을 두는 곳(목록, 생성, 이름 변경, 삭제). `UGeoAreaServerSubsystem`이 REST로 구현하고, 결과는 `EGeoAreaError`로 돌려줍니다. |
| `UGeoAreaCatalog` | 화면 없는 편집기 로직. 목록을 5초마다 맞추고, 연결 상태를 알고, 지금 할 수 있는 일(`FGeoAreaActions`)과 안내 문구를 정합니다. |
| `UGeoAreaEditorModel` | 서버 항목 + 초안 + 선택 + 입력 중인 이름. |
| `UGeoAreaEditorWidget` | 화면. 카탈로그가 알려 주는 대로 보여 주고 버튼을 전달합니다. 폰·컨트롤러·서버는 인터페이스로만 압니다. |
| `FGeoAreaRectangle` | 사각형 규칙. 화면 사각형을 지면에서 재고, 허용 여부와 문구, MGRS 스냅을 정합니다. |
| `FGeoPointerTool` (`FGeoGrabTool`, `FGeoTurnTool`, `FGeoRectangleTool`) | 마우스 누름~뗌 한 번이 하는 일. 새 동작은 새 도구로 더합니다. |
| `FGeoGlobeOverlayPainter` | 지구 위에 그리는 것(격자, 영역 테두리, 크기 표시). |
| `UGeoAreaMarkerLayer` | 마커를 만들고 매 프레임 지면 위치에 둡니다. |
| `FGeoGlobeCameraRig` | 카메라 상태와 움직임(엔진 객체 없음, ECEF 계산). `AGeoAreaEditorPawn`은 이를 월드에 옮기고 `IGeoGlobeCamera`·`IGeoGlobeProjector`로 내놓습니다. |
| `UGeoGlobeImagery` | `ImageryLayers` 설정대로 사진 층을 입히고, 일부만 덮는 층을 거리에 따라 켜고 끕니다. |
| `FGeoAreaEditorScript` | 시험용 명령줄. 옵션 하나가 함수 하나입니다. |
| `AGeoAreaEditorController` | 위 조각들을 조립하는 한 곳. `IGeoAreaEditorNavigator`(로비로, 지형편집 열기)를 구현합니다. |

**로비·세계**

| 클래스 | 맡은 일 |
| --- | --- |
| `FGeoLobbyHostRegistry`, `FGeoLobbyHeadcount` | 입장 순서·방장·방장 넘기기, 인원 세기. |
| `IGeoLobbyStartRule` (`FGeoAllReadyStartRule`, `FGeoTimeoutStartRule`) | 자동 시작 조건. 새 조건은 새 규칙으로 더합니다. |
| `EGeoLobbyRefusal`, `GeoLobbyText` | 시작 거절 사유. 서버는 값만 보내고 문장은 클라이언트가 만듭니다. |
| `FGeoGroundProbe`, `FGeoSpawnGrid`, `FGeoMgrsGroundLocator` | 지면 찾기, 스폰 자리, MGRS 지점의 지면. |
| `FGeoMgrsFixUpdater`, `FGeoMgrsServerLog`, `FGeoMgrsClientLog` | MGRS 갱신과 JSONL 기록. |
| `FGeoLobbyScreen`, `FGeoLobbySnapshot` | 대기실 화면을 띄우고 내리기, 화면이 그릴 내용. |
| `UGeoTestBot`, `FGeoBotTask` | 테스트 봇. 행동 하나가 클래스 하나이고 명령줄 옵션으로 고릅니다. |
| `UGeoLobbyLinkSubsystem` | 훈련지역 편집으로 나갈 때 돌아올 로비 주소. |
| `IGeoGlobeOwner` | 지구를 직접 그리는 게임 모드 표시(지형 서브시스템이 그 월드를 건너뜀). |

## 빌드

```powershell
& "C:\Program Files\Epic Games\UE_5.7\Engine\Build\BatchFiles\Build.bat" GeosyncEditor Win64 Development "-Project=$PWD\Geosync.uproject" -WaitMutex
```

`GeosyncServer`·`GeosyncClient` 타깃은 소스 빌드 엔진(UE 5.7.4)이 있어야 빌드됩니다. 런처 엔진으로는 아래처럼 `UnrealEditor.exe -server`로 데디케이티드 서버를 띄웁니다. 에디터 실행 파일에 서버 코드가 들어 있어서, `-server`를 주면 에디터 화면 없이 렌더링 없는 서버 프로세스로 돕니다. 서버 PC에 엔진과 프로젝트 원본이 있어야 하고 메모리를 더 쓰므로 개발·검증용입니다.

### Windows 클라이언트 패키지

런처 엔진으로 만들 수 있습니다(게임 타깃 `Geosync`, Development). 결과는 `Packaged\Windows\Geosync.exe`입니다.

```powershell
& "C:\Program Files\Epic Games\UE_5.7\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$PWD\Geosync.uproject" -noP4 -platform=Win64 -clientconfig=Development -target=Geosync -build -cook -stage -pak -archive "-archivedirectory=$PWD\Packaged" -utf8output -unattended
# 패키지 클라이언트로 접속
Packaged\Windows\Geosync.exe 127.0.0.1:7777 -windowed -ResX=1280 -ResY=720
```

세계 맵은 서버 이동으로만 열리므로 `DefaultGame.ini`의 `MapsToCook`에 맵 세 개를 모두 적어 두었습니다. 패키지 클라이언트의 로그와 스크린샷은 `Packaged\Windows\Geosync\Saved`에 쌓입니다.

## 실행

```powershell
# 서버 (로비 맵, 8명이 모두 준비되면 세계 맵으로 이동)
& "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe" "$PWD\Geosync.uproject" "/Game/Maps/L_Lobby?StartPlayers=8" -server -port=7777 -log
# 클라이언트
& "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe" "$PWD\Geosync.uproject" 127.0.0.1:7777 -game -windowed -ResX=1280 -ResY=720
```

다른 PC에서 접속받으려면 서버 PC에서 UDP 7777(게임)과 TCP 8080(타일)을 방화벽에서 열고, 클라이언트는 `<서버IP>:7777`과 `-geotiles=http://<서버IP>:8080/tileset.json`으로 접속합니다. 서버는 `StartPlayers`명이 모두 준비하면 세계 맵으로 이동합니다. 인원이 적을 때는 방장이 시작을 누르거나 `?LobbyTimeout=120`을 붙입니다. 서버 로그는 `Saved\Logs\Geosync.log`, 위치 기록은 `Saved\Logs\mgrs-server-*.jsonl`입니다.

### 대기실

화면이 있는 클라이언트는 로비 맵에 들어오면 대기실 화면을 봅니다.

- 목록: 입장 순서, 이름, 방장 표시, 준비/대기, 내 항목에 "(나)". 모든 클라이언트에서 같은 순서(입장 순서)로 보입니다.
- 위쪽 줄: 접속 인원 / 최대 인원, 준비 인원, 자동 시작 조건(`StartPlayers`명이 모두 준비).
- 준비 버튼: 모두에게 있습니다. 다시 누르면 준비를 취소합니다.
- 시작 버튼: **방장에게만** 보입니다. 누르면 지금 대기 중인 모든 플레이어가 심리스 트래블로 함께 필드(세계 맵)에 들어갑니다. 인원 조건은 없습니다.
- 방장: 로비에 처음 로그인한 플레이어입니다. 방장이 나가면 남은 사람 중 입장 순서가 가장 빠른 사람이 이어받습니다.
- 방장이 아닌 사람의 시작 요청(콘솔 `GeoStart` 포함)은 서버가 거절하고 화면에 "방장만 시작할 수 있습니다."를 보여 줍니다. 서버 로그에는 `Lobby: start refused for <이름>`이 남습니다.
- 필드에 도착하면 대기실 화면은 저절로 닫힙니다.

검증(2026-12-02, 패키지 클라이언트 5개): 방장 화면(시작 버튼 있음)과 방장이 아닌 화면(시작 버튼 없음, 거절 문구)을 스크린샷으로 확인했고, 방장이 아닌 봇의 시작은 거절, 방장 봇의 시작으로 5명 모두 심리스 트래블, MGRS·지형 검사 통과. 방장 넘김도 확인했습니다. 방장(입장 1번)이 대기실에서 게임을 끄자 서버가 입장 2번에게 방장을 넘겼고, 그 화면에 시작 버튼이 나타났습니다. 새 방장의 시작으로 남은 4명이 필드로 이동했습니다. 마우스로 직접 누르는 조작은 아직 확인하지 않았습니다(봇은 버튼과 같은 함수를 부릅니다).

자동 시작(`StartPlayers`명 모두 준비)과 `LobbyTimeout`도 그대로 동작합니다. 방장만 시작하게 하려면 `?StartPlayers`를 최대 인원과 같게 두고 `LobbyTimeout`은 0으로 둡니다.

콘솔(`` ` `` 키) 명령: `GeoReady`(준비), `GeoStart`(시작, 방장만), `GeoWhere`(내 MGRS), `GeoGo 52SCG2142459640`(MGRS 지점으로 이동).

URL 옵션: `?StartPlayers=N`(시작 인원), `?MaxPlayers=N`(최대 인원), `?LobbyTimeout=초`.

클라이언트 명령줄: `-geotiles=<주소>`(타일 주소), `-geotileslog`(Cesium 타일 선택 통계). 테스트 봇용: `-geobot`, `-geomgrslog`, `-geogo=<MGRS>`, `-geoshot=<초>`, `-geohoststart=<N>`(방장이면 N명이 모이고 5초 뒤 시작), `-geostarttry`(방장이 아니면 시작을 한 번 눌러 봄), `-geolobbyshot=<N>`(N명이 보이면 대기실 화면 스크린샷).

화면이 있는 클라이언트는 타일 서버(`Tools/terrain/serve_tiles.py`)가 떠 있어야 지형이 보입니다. 서버는 타일 없이 충돌 랜드스케이프만 씁니다.

### 훈련지역 편집

대기실의 **훈련지역 편집** 버튼은 로비 서버를 나가 `L_AreaEditor`(혼자 쓰는 레벨)로 갑니다. **로비로**를 누르면 같은 로비 서버에 다시 접속합니다. 방장이었다면 나갈 때 방장이 넘어갑니다. 설계는 사양서 「Geosync 훈련지역 편집 화면 사양서」를 따릅니다.

- 왼쪽 목록은 훈련지역 서버(`Tools/AreaServer`)에서 받아 오고 5초마다 바뀐 것만 다시 받습니다. 서버가 꺼져 있으면 그렇다고 알리고 5초마다 다시 연결합니다.
- 가운데는 WGS84 타원체 지구(Cesium `FromEllipsoid`, 네트워크 없음)와 위도·경도 격자입니다. 처음에는 한반도 위 20,000 km에서 지구 전체가 보입니다. 지구 사진이 있으면 그 위에 입힙니다(아래 「지구 사진」). 훈련지역마다 마커가 있고, 저장된 것은 진하게, 저장 안 된 초안은 흐리게 보입니다. 지구 뒤편 마커는 그리지 않습니다.
- 조작은 Google Earth와 같습니다.

  | 입력 | 동작 |
  | --- | --- |
  | 왼쪽 드래그 | 잡은 땅이 커서를 따라 움직입니다. 빠르게 놓으면 관성으로 조금 더 돌다 멈춥니다. |
  | 휠, PageUp/PageDown | 커서 아래 지점을 향해 부드럽게 확대·축소합니다(한 칸 0.75배, 300 m~40,000 km). |
  | 더블클릭(왼쪽/오른쪽) | 그 지점으로 확대/축소합니다. |
  | 오른쪽·가운데 드래그, Ctrl+왼쪽 드래그 | 좌우로 방향을 돌리고 위아래로 기울입니다(가까울수록 더 기울어지고, 3,000 km 밖에서는 기울지 않음). |
  | N / U / R | 북쪽 위로 / 똑바로 내려다보기 / 둘 다 |
  | Home | 지구 전체 보기 |
- **+ 훈련지역 생성**: 서버에 올리기 전의 초안("새 훈련지역 N")을 만들고 오른쪽 패널을 엽니다. **사각 드래그**를 켜고 지구 위에 사각형을 그리면 중심 → MGRS(1 m) → 그 칸의 중심 위도·경도가 정해지고 흐린 마커가 생깁니다. 한 변은 0.5~20 km입니다. 사각 드래그를 켜면 화면 폭이 약 40 km인 높이로 내려가고(200 km보다 높거나 3 km보다 낮을 때), 그리는 동안 커서 옆에 크기(예: `5.9 × 4.3 km`)가 보입니다. 범위를 벗어나면 테두리와 글자가 빨갛게 바뀌고 "너무 큼(한 변 20 km 이하)"처럼 알려 줍니다. 사각 드래그가 켜져 있을 때도 휠과 오른쪽 드래그는 그대로 씁니다.
- 이름은 목록·패널·마커에 글자마다 함께 바뀌고, 겹치면 패널에 알립니다(대소문자·앞뒤 공백 무시). **생성하기**는 위치가 정해지고 이름에 문제가 없고 훈련지역 서버에 연결돼 있을 때만 켜지며, 꺼져 있으면 패널 아래에 이유(서버에 연결되지 않음, 위치 없음, 이름 문제)를 적습니다. 서버 없이도 초안을 만들고 위치를 그려 둘 수 있고, 서버가 켜지면(5초마다 다시 연결) 바로 생성할 수 있습니다. 생성하기로 서버에 올리면 마커가 진해지고 버튼이 **편집하기**로 바뀝니다. 저장된 항목의 이름은 Enter로 서버에 반영합니다. **삭제**는 확인을 받습니다.
- **편집하기**는 지형편집레벨(`TerrainEditorMap`, 아직 없음)을 엽니다. 지금은 "아직 준비되지 않았습니다"를 알립니다.

설정(`DefaultGame.ini`): `UGeoSyncSettings`에 `AreaServerUrl`(명령줄 `-AreaServerUrl=`), `AreaEditorMap`, 위젯 클래스 3개, `TerrainEditorMap`. `UGeoAreaEditorSettings`에 카메라, 사각형 크기(0.5~20 km), 이름 길이(40자, 서버의 `NAME_MAX`와 같아야 함), 목록 갱신 간격, 색, 단축키, 사진 층(`ImageryLayers`: 폴더, 층 이름, 명령줄 옵션, 켜고 끄는 거리)이 있습니다. 작성자 이름은 `-geouser=이름`, 없으면 Windows 사용자 이름입니다.

시험용 명령줄(`L_AreaEditor`): `-geoareacreate=이름,위도,경도`, `-geoarearename=이전|새 이름`, `-geoareadelete=이름`, `-geoareatype=이름|글자`, `-geoareapick=이름`, `-geoareaflyto=위도,경도,km`, `-geoareagrab=dx,dy`(화면 가운데에서 왼쪽 드래그, 잡은 지점이 커서 아래에 남는지 기록), `-geoareasizes`(작은·중간·큰 사각형의 크기 표시를 기록하고 찍음), `-geoareawheel=N`(가운데에서 휠 N칸, 음수는 축소), `-geoareaev=값`(노출 조정), `-geoareaimagery=폴더`, `-geoareadetail=폴더`(지구 사진·상세 사진 폴더), `-geoareacreatedelay=초`, `-geoareaback=초`, `-geoareashot`, `-geoareaquit=초`. 대기실에서는 `-geoopenareaeditor[=초]`.

화면을 고칠 때는 디자인 생성기를 고친 뒤 다시 가져옵니다(에디터를 닫고).

```powershell
python -I Tools/ui/make_area_editor_design.py
.\__dwookit.bat canvas-validate Design/AreaEditor.dwocanvas.json
.\__dwookit.bat canvas-import Design/AreaEditor.dwocanvas.json
```

맵은 `Tools/create_area_editor_map.py`로 만듭니다(`create_maps.py`는 L_World를 다시 만들므로 따로 둡니다).

#### 지구 사진

지구 전체를 담은 2:1 사진(경도 -180°~180°, 위도 90°~-90°, 예: NASA Blue Marble Next Generation, 퍼블릭 도메인, 출처 "NASA Earth Observatory")을 타일로 잘라 `Content/Imagery/Earth`에 두면 지구에 입혀집니다. 디스크에서 읽고(`file:///`) 네트워크는 쓰지 않습니다. 패키지에는 `Imagery` 폴더가 그대로 들어갑니다(`DirectoriesToAlwaysStageAsNonUFS`). 폴더가 없으면 사진 없는 지구로 뜹니다.

저장소에 들어 있는 타일(682장, 21.5 MB)은 NASA Earth Observatory의 Blue Marble Next Generation w/ Topography and Bathymetry, 2004년 6월판 21600×10800 JPEG(27.9 MB, 퍼블릭 도메인)으로 만들었습니다. 원본은 `_downloads/`(git 제외)에 두고 다시 만듭니다.

```powershell
New-Item -ItemType Directory -Force _downloads/bluemarble
curl.exe -L -o _downloads/bluemarble/world.topo.bathy.200406.3x21600x10800.jpg https://assets.science.nasa.gov/content/dam/science/esd/eo/images/bmng/bmng-topography-bathymetry/june/world.topo.bathy.200406.3x21600x10800.jpg
python -I Tools/make_earth_imagery.py _downloads/bluemarble/world.topo.bathy.200406.3x21600x10800.jpg --source "NASA Earth Observatory, Blue Marble Next Generation w/ Topography and Bathymetry, June 2004 (public domain)"
```

512 px 타일, 뿌리 2×1, 원본 해상도까지만 단계를 만듭니다(21600×10800이면 0~4단계, 가장 고운 단계가 적도에서 약 2.4 km/px). 그래서 수백 km 높이까지는 선명하고, 100 km보다 가까우면 흐려집니다.

#### 한반도 상세 사진(국토지리정보원 정사영상 등)

한반도 일부를 더 선명하게 보려면 좌표가 있는 사진(국토지리정보원 정사영상 도엽: `.tif` + `.tfw`, 또는 그것들이 든 `.zip`, GeoTIFF 등)을 `Tools/make_detail_imagery.py`로 잘라 `Content/Imagery/Korea`에 둡니다. 지구 사진 위에 두 번째 층(`Overlay1`)으로, 사진이 덮는 직사각형 안에만 입혀집니다(설정 `UGeoAreaEditorSettings`의 `ImageryLayers`, 명령줄 `-geoareadetail=폴더`). 국토지리정보원 자료는 국토정보플랫폼(map.ngii.go.kr, 로그인 필요)에서 직접 받습니다.

```powershell
# 받은 도엽(.zip 그대로도 됨)을 한 폴더에 모아 둡니다. 좌표계가 없는 파일은 --crs, 없으면 EPSG:5186부터 한국 좌표계를 차례로 맞춰 봅니다.
Tools/.venv/Scripts/python.exe -I Tools/make_detail_imagery.py Saved/Terrain/ngii_in/ortho --crs EPSG:5186 --res-m 1 --source "국토지리정보원 정사영상 (공공누리 유형 확인)"
```

받은 도엽에 `.tfw`가 없고 좌표도 들어 있지 않으면(국토정보플랫폼에서 `.tif`와 메타데이터 `.xml`만 받은 경우) 먼저 `Tools/georef_ngii_sheets.py`로 `.tfw`를 만듭니다. 파일 이름의 도엽 번호(예: `37612028`)에서 1:5,000 도엽의 위치를 구하고, 사진 크기가 그 규칙(도엽 칸 + 사방 50 m, 3 m 단위)과 픽셀까지 맞을 때만 씁니다. 맞지 않는 도엽은 건너뛰고 알립니다. 원본 폴더는 건드리지 않고 `--out` 폴더에 하드 링크와 `.tfw`를 둡니다.

```powershell
Tools/.venv/Scripts/python.exe -I Tools/georef_ngii_sheets.py "C:\Users\<사용자>\Downloads\정사영상" --out Saved/Terrain/ngii_in/ortho
Tools/.venv/Scripts/python.exe -I Tools/make_detail_imagery.py Saved/Terrain/ngii_in/ortho --crs EPSG:5186 --res-m 0.25 --source "국토지리정보원 정사영상 2025 (도엽 번호, 공개)"
```

지금 이 PC의 `Content/Imagery/Korea`는 2025년 25 cm 정사영상 5도엽(37612028, 37612029, 37612038, 37612039, 37612040: 관악산 남쪽~과천·안양, 약 7.0 × 5.9 km)으로 만든 타일 5,461장(131 MB, 0~6단계)입니다.

- 타일은 512 px WebP(투명 포함), 사진의 해상도까지 단계를 만듭니다(`--res-m`을 주지 않으면 최소 1 m/px). 타일이 `--max-tiles`(기본 60,000)보다 많아지면 만들지 않고 알립니다. 넓은 지역이면 `--res-m`을 키웁니다(예: 20 km × 20 km를 1 m로 만들면 0~6단계, 약 5,500장).
- 상세 사진은 카메라가 그 지역 크기의 약 6배 거리 안으로 들어오면 켜지고 8배 밖으로 나가면 꺼집니다. 멀리서는 사진 전체가 몇 픽셀로 줄어 평균색(가장 작은 밉)이 지구 타일 한 장 크기의 색 사각형으로 번져 보이기 때문입니다.
- 가장자리에 투명한 여백(2 %)을 둡니다. 여백이 없으면 Cesium이 가장자리 픽셀을 바깥으로 늘여 그립니다.
- `Content/Imagery/Korea`는 git에서 뺐습니다(`.gitignore`). 국토지리정보원 자료로 만든 파일은 이 PC와 국내 서버에서만 씁니다(해외 저장소에 올리지 않음).


## 검증

```powershell
# 단위 테스트 4개 (MGRS·UTM·좌표계·복제 직렬화)
& "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\Geosync.uproject" "-ExecCmds=Automation RunTests Geosync;Quit" -unattended -nullrhi
# Cesium과 좌표 변환 일치 확인
& "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\Geosync.uproject" -run=pythonscript "-script=$PWD\Tools\verify_cesium_frame.py" -unattended
# 서버 + 봇 세션 (V-04 로비, V-05 MGRS 일관성, G-1~G-3 지형)
# -ShotClient: 봇 1이 화면을 켜고 타일을 받아 -ShotGo 지점(남산)으로 GeoGo한 뒤 스크린샷 4장을 찍습니다.
powershell -File Tools\run_session.ps1 -Bots 8 -MaxPlayers 8 -ExtraClients 1 -Seconds 90 -ShotClient -ShotGo 52SCG2228857923
# 같은 세션을 패키지 클라이언트로(서버는 그대로 에디터). 다른 서버가 7777을 쓰고 있으면 -Port로 바꿉니다.
powershell -File Tools\run_session.ps1 -Bots 8 -MaxPlayers 8 -ExtraClients 1 -Seconds 90 -ShotClient -ShotGo 52SCG2228857923 -ClientExe Packaged\Windows\Geosync.exe -Port 7790 -TilePort 8090
# 방장 시작: 자동 시작이 걸리지 않게 최대 인원을 봇보다 크게 둡니다. 마지막 봇(방장 아님)이 먼저 시작을 눌러 거절되고,
# 방장 봇이 5명이 모이면 시작합니다. -LobbyShot: 화면 클라이언트가 대기실 화면을 찍습니다.
# -HostLeave: 방장(봇 1)이 5명이 모이면 게임을 끄고, 이어받은 방장이 남은 4명으로 시작합니다.
#   -ShotClient -ShotIndex 2를 함께 주면 새 방장 화면을 넘겨받은 직후에 찍습니다.
powershell -File Tools\run_session.ps1 -Bots 5 -MaxPlayers 50 -Seconds 90 -HostStart -ShotClient -LobbyShot -ShotGo 52SCG2228857923 -ClientExe Packaged\Windows\Geosync.exe -TilePort 8090
```

같은 포트에 다른 서버가 떠 있으면 클라이언트가 그 서버로 붙으므로, 스크립트는 포트가 쓰이고 있으면 시작하지 않습니다. 패키지의 `Geosync.exe`는 실제 게임(`Geosync\Binaries\Win64\Geosync.exe`)을 자식 프로세스로 띄우는 실행기라서, 스크립트는 실제 게임을 직접 띄웁니다(실행기를 끄면 게임이 남습니다).

G-3은 위치 기록이 0.1 cm로 반올림되어 있어 1 m 경계에서 1.5 mm 안쪽인 점은 불일치로 세지 않고 따로 셉니다. G-1은 캡슐 아래쪽 반구와 가장 가까운 지면 삼각형 사이 간격을 재고(엔진이 유지하는 1.9~2.4 cm, 허용 -1~3.4 cm), 서버가 공중(낙하·점프)으로 기록한 위치는 땅속에 있지 않은지만 봅니다.

50명 세션(패키지 봇 50 + 정원 초과 1). 봇 50개를 한꺼번에 띄우면 프레임 제한 없는 봇들이 CPU를 다 써서 늦게 뜬 봇이 3분 넘게 시작하지 못하므로 `-BotMaxFps`로 묶습니다. `-MinFreeMB`는 남은 메모리가 그 아래면 봇을 더 띄우지 않습니다.

```powershell
powershell -File Tools\run_session.ps1 -Bots 50 -MaxPlayers 50 -ExtraClients 1 -Seconds 150 -Port 7790 -ClientExe Packaged\Windows\Geosync.exe -MinFreeMB 2500 -LobbyTimeout 240 -BotMaxFps 20
```

| 항목 | 결과 (2026-12-01, Ryzen 9 5900X, 32 GB) |
| --- | --- |
| 로비 | 50명 입장, 50명 모두 준비해 세계 맵으로 이동, 51번째는 "Server full"로 거절, 연결 끊김 0 |
| V-05 | 클라이언트가 받은 MGRS 9,487개 중 클라이언트끼리 불일치 0, 서버 기록과 대조한 4,120개 불일치 0 |
| G-1~G-3 | 8,549개 위치: 캡슐과 지면 간격 1.5~2.5 cm(중앙값 2.0), 고도 ±0.05 m, MGRS 불일치 0 |
| 서버 | 메모리 1.5 GB, CPU 한 코어의 약 28% |
| 봇 | 하나에 약 334 MB(전용 252 MB). 51개가 뜬 뒤 남은 메모리 약 2 GB |

| 검사 | 내용 |
| --- | --- |
| P-1~P-5 (`test_prepare_ngii.py`) | 국토지리정보원식 도엽 파일을 합치고 자른 결과가 원래 격자와 같은지, 좌표계 추정, 지역 밖 도엽 건너뛰기 |
| T-1~T-4 (`verify_tiles.py`) | 타일 정점이 DEM+지오이드 면 위에 있는지, 굽기 격자와 같은지, 경계 영역이 부모 안에 있는지, ENU 계산이 pyproj와 같은지 |
| `landscape_check.json` (`import_terrain.py`) | 랜드스케이프 충돌 높이와 굽기 결과(정점, 칸 안의 삼각형) |
| Cesium 좌표 (`verify_cesium_frame.py`) | GeoMgrs와 Cesium 변환 차이. 원점이 타원체 위 52 m라서 Cesium Native의 위쪽 축이 2.6e-8 rad 기울어, 5 km에서 0.13 mm 차이가 납니다(허용 1 mm). |
| G-1~G-3 (`check_session_ground.py`) | 캐릭터 캡슐이 지면 삼각형 위에 엔진의 간격으로 서 있는지, 서버의 고도와 MGRS가 pyproj로 따로 계산한 값과 같은지 |

## 지형 파이프라인

서버와 모든 클라이언트는 같은 구운 지면 위에서 움직입니다. 서버와 화면 없는 봇은 랜드스케이프 충돌만 쓰고, 화면이 있는 클라이언트는 같은 정점으로 만든 3D Tiles를 Cesium으로 봅니다.

```text
DEM + 지오이드 -> bake_terrain.py -> 언리얼 좌표 격자(지구 곡률 포함) -+-> import_terrain.py -> L_World 충돌 랜드스케이프(숨김)
                                                                    +-> make_tiles.py -> 3D Tiles -> serve_tiles.py -> 클라이언트(Cesium)
```

```powershell
python -m venv Tools\.venv; Tools\.venv\Scripts\python.exe -m pip install rasterio==1.5.2 pyproj==3.8.0 numpy Pillow
# 1. 공개 대체 자료(로그인 불필요): Copernicus DEM GLO-30, EGM2008 지오이드. 지역 구간만 읽습니다.
Tools\.venv\Scripts\python.exe Tools\terrain\fetch_public.py
# 2. 굽기. --set-origin-height는 원점의 지면 높이와 지역 평균 지오이드 높이를 DefaultGame.ini에 씁니다.
Tools\.venv\Scripts\python.exe Tools\terrain\bake_terrain.py --set-origin-height
# 3. 3D Tiles 만들기와 독립 검증(T-1~T-4)
Tools\.venv\Scripts\python.exe Tools\terrain\make_tiles.py
Tools\.venv\Scripts\python.exe Tools\terrain\verify_tiles.py
# 4. 맵에 충돌 랜드스케이프 넣기(랜드스케이프와 굽기 결과를 600개 지점에서 비교)
& "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\Geosync.uproject" -run=pythonscript "-script=$PWD\Tools\import_terrain.py" -unattended -AllowCommandletRendering
# 5. 타일 서버(데디케이티드 서버 옆에서 실행. 클라이언트는 TerrainTilesetUrl이나 -geotiles=<주소>로 지정)
python Tools\terrain\serve_tiles.py --port 8080
```

### 국토지리정보원 자료로 바꾸기

국토정보플랫폼(map.ngii.go.kr, 로그인 필요)에서 지역(경도 126.910~127.046, 위도 37.512~37.621, 여유 1 km 포함)에 걸치는 도엽을 받아, 압축을 풀지 않은 채 아래 폴더에 넣습니다.

| 폴더 | 넣을 것 | 형식 |
| --- | --- | --- |
| `Saved/Terrain/ngii_in/dem` | 수치표고모델(공개DEM) | `.img`, `.tif`, `.asc`, `x y z` 텍스트, 또는 이것들이 든 `.zip` |
| `Saved/Terrain/ngii_in/ortho` | 정사영상(선택) | `.tif` + `.tfw`, 또는 `.zip` |
| `Saved/Terrain/ngii_in/geoid` | KNGeoid 격자(선택. 없으면 EGM2008) | GeoTIFF, `.isg`, `.gtx`, `위도 경도 N` 텍스트 |

```powershell
# 도엽을 합쳐 지역만 잘라 Saved/Terrain/ngii/에 dem.tif, ortho.tif, geoid.tif를 만들고, 다음 명령을 출력합니다.
Tools\.venv\Scripts\python.exe Tools\terrain\prepare_ngii.py
Tools\.venv\Scripts\python.exe Tools\terrain\bake_terrain.py --dem Saved\Terrain\ngii\dem.tif --geoid Saved\Terrain\ngii\geoid.tif --quads 2016 --set-origin-height
Tools\.venv\Scripts\python.exe Tools\terrain\make_tiles.py --ortho Saved\Terrain\ngii\ortho.tif --tex 512
Tools\.venv\Scripts\python.exe Tools\terrain\verify_tiles.py
# 그다음 위 4번(import_terrain.py)으로 맵의 충돌 랜드스케이프를 다시 만듭니다.
```

- 좌표계가 없는 파일(`.tfw`만 있는 영상, 좌표계 정보가 없는 `.img`)은 국내 좌표계(EPSG:5186, 5179, 5181, 5174, 5185, 5187, 5188, UTM 52N, 경위도)를 차례로 대 보고 지역 안에 놓이는 첫 좌표계를 씁니다. 둘 이상이 맞으면(5181과 5174는 수백 m 차이) `prepare.json`에 적으니, 자료 설명서의 좌표계를 `--dem-crs`·`--ortho-crs`로 넘깁니다.
- `x y z` 텍스트는 북쪽 좌표가 먼저 오는 순서도 알아봅니다.
- 지역 밖 도엽은 건너뛰고, DEM이 지역을 다 덮지 못하면 빠진 쪽(북·남·동·서)을 알려 주고 멈춥니다.
- DEM 높이가 대체 자료보다 지오이드 높이만큼 높으면 타원체고로 보고 경고합니다(그때는 `--dem-ellipsoidal`로 굽습니다).
- 정사영상은 `--ortho-res`(기본 1 m)로 줄여 합칩니다. 타일의 텍스처 한 칸이 약 0.6~1.2 m라 그보다 세밀한 원본은 쓰이지 않습니다.
- 검증: `test_prepare_ngii.py`가 대체 자료로 국토지리정보원식 파일(좌표계 없는 `.img`·`.asc`, 북쪽 좌표 먼저인 텍스트, 경계에 -9999가 든 도엽, `.tfw` 영상, 압축 파일, 지역 밖 도엽, 텍스트 지오이드)을 만들어 합친 결과가 원래 격자와 같은지(P-1~P-5) 보고, 굽기·타일·T-1~T-4까지 돌립니다.

- 격자: 기본 1008칸(약 9.9 m 간격, 1009×1009 정점)입니다. 5 m DEM에는 `--quads 2016`(약 5 m)을 씁니다.
- 높이: DEM 값은 정표고(지오이드 기준)로 보고 지오이드 높이 N을 더해 타원체고로 바꿉니다. 서버가 MGRS와 함께 보내는 고도는 타원체고에서 지역 평균 N(`GeoidUndulationM`)을 뺀 값입니다.
- 지금 자료는 Copernicus GLO-30입니다. 30 m 해상도의 표면 모델이라 건물·나무 윗면이 들어 있고, 텍스처는 높이로 만든 음영입니다. 출처 표기는 `Saved/Terrain/src/ATTRIBUTION.txt`에 있습니다.
- 타일은 국내 서버에서만 제공합니다. 국토지리정보원 자료로 만든 타일은 해외 서비스(Cesium ion 등)에 올리지 않습니다.
- 맵에는 타일셋을 두지 않습니다. 맵에 두면 서버와 봇도 맵을 읽는 순간 타일을 받기 시작하고, 한 PC의 여러 프로세스가 Cesium 요청 캐시(`cesium-request-cache.sqlite`)를 동시에 처음 만들 때 프로세스가 죽습니다.
- 화면이 있는 클라이언트 창을 최소화하면 뷰포트가 0×0이 되어 Cesium이 타일을 고르지 않습니다.
- 랜드스케이프는 격자 칸을 북서–남동 대각선으로 나눕니다. 타일도 같은 대각선으로 나눠, 보이는 면과 충돌 면이 같습니다.

## 아직 하지 않은 것

- 국토지리정보원 DEM·정사영상·KNGeoid24(국토정보플랫폼 로그인 필요). 파이프라인은 준비되어 있고, 지금 지형은 공개 대체 자료(Copernicus GLO-30, EGM2008)로 만들었습니다.
- 한 PC에서 화면 있는 클라이언트 여러 개를 캐시 파일 없이 동시에 띄우면 Cesium 요청 캐시 생성이 겹쳐 죽을 수 있습니다(Cesium 쪽 동작). 플레이어마다 PC가 다른 실제 환경에서는 해당하지 않습니다.
- 소스 빌드 엔진에서 Linux 서버 타깃 빌드.
- 여러 PC와 실제 네트워크에서의 50명 시험. 지금 50명 결과는 한 PC 안(루프백)이라 대역폭과 지연은 재지 않았습니다.
- 사람이 플레이하는 50명 세션. 봇은 걷기만 하고 점프하지 않습니다.
- 훈련지역 편집: 지형편집레벨(편집하기의 목적지), 지구 위 영상·지형(지금은 무늬 없는 타원체), 마우스로 직접 끌고 누르는 조작(자동 시험은 같은 함수를 부릅니다).
