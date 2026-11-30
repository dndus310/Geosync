# GeoSync50

언리얼 엔진 5.7.4 데디케이티드 서버에 50명이 로비로 모인 뒤, Cesium 지형 위에서 서버가 계산한 MGRS 위치를 모두가 같은 값으로 보는 프로젝트입니다. 설계는 사양서 「Cesium 지형 기반 50인 데디케이티드 서버 · MGRS 위치 동기화 사양서」를 따릅니다.

## 구조

| 경로 | 내용 |
| --- | --- |
| `Source/GeoMgrs` | 좌표 변환 모듈. 언리얼 좌표(Cesium과 같은 축: X 동, Y 남, Z 위, cm) ↔ WGS84, UTM, MGRS. GeographicLib 2.7(MIT)을 `ThirdParty`에 넣어 함께 빌드합니다. 서버는 Cesium 없이 이 모듈만으로 MGRS를 계산합니다. |
| `Source/GeoMgrs/Public/GeoMgrsFix.h` | 복제용 MGRS 구조체. 정수 100비트(약 13바이트)로 보내고, 문자열은 각 클라이언트가 같은 정수로 만듭니다. |
| `Source/GeoSync50` | 게임 모듈. 로비(`AGeoLobbyGameMode`), 세계 맵(`AGeoWorldGameMode`), `AGeoPlayerState`(준비 여부, MGRS), `AGeoPlayerController`(콘솔 명령, 테스트 봇), `AGeoCharacter`. |
| `Config/DefaultGame.ini` | 최대 인원 50(엔진 기본 16), 지역 원점(임시: 서울시청 37.5665, 126.9780), 시작 인원, MGRS 갱신 5 Hz. |
| `Content/Maps` | `L_Lobby`, `L_Transition`, `L_World`(10 km 임시 바닥, CesiumGeoreference). `Tools/create_maps.py`로 다시 만들 수 있습니다. |
| `Tools/` | 맵 생성, Cesium 좌표 교차 검증, MGRS 기준값 생성, 서버+봇 세션 실행·비교 스크립트. |
| `Plugins/CesiumForUnreal` | Cesium for Unreal v2.31.0(UE 5.7용). 1.4 GB라 저장소에 넣지 않습니다. GitHub 릴리스의 `CesiumForUnreal-57-v2.31.0.zip`을 `Plugins/`에 풉니다. |

## 빌드

```powershell
& "C:\Program Files\Epic Games\UE_5.7\Engine\Build\BatchFiles\Build.bat" GeoSync50Editor Win64 Development "-Project=$PWD\GeoSync50.uproject" -WaitMutex
```

`GeoSync50Server`·`GeoSync50Client` 타깃은 소스 빌드 엔진(UE 5.7.4)이 있어야 빌드됩니다. 런처 엔진으로는 아래처럼 `UnrealEditor.exe -server`로 데디케이티드 서버를 띄웁니다.

## 실행

```powershell
# 서버 (로비 맵, 8명이 모두 준비되면 세계 맵으로 이동)
& "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe" "$PWD\GeoSync50.uproject" "/Game/Maps/L_Lobby?StartPlayers=8" -server -port=7777 -log
# 클라이언트
& "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe" "$PWD\GeoSync50.uproject" 127.0.0.1:7777 -game -windowed -ResX=1280 -ResY=720
```

콘솔 명령: `GeoReady`(준비), `GeoStart`(바로 시작), `GeoWhere`(내 MGRS), `GeoGo 52SCG2142459640`(MGRS 지점으로 이동).

URL 옵션: `?StartPlayers=N`(시작 인원), `?MaxPlayers=N`(최대 인원), `?LobbyTimeout=초`.

## 검증

```powershell
# 단위 테스트 4개 (MGRS·UTM·좌표계·복제 직렬화)
& "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\GeoSync50.uproject" "-ExecCmds=Automation RunTests GeoSync50;Quit" -unattended -nullrhi
# Cesium과 좌표 변환 일치 확인
& "C:\Program Files\Epic Games\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\GeoSync50.uproject" -run=pythonscript "-script=$PWD\Tools\verify_cesium_frame.py" -unattended
# 서버 + 봇 세션 (V-04 로비, V-05 MGRS 일관성)
powershell -File Tools\run_session.ps1 -Bots 8 -MaxPlayers 8 -ExtraClients 1 -Seconds 90
```

## 아직 하지 않은 것

- 실제 지형: 국토지리정보원 DEM·정사영상(국토정보플랫폼 로그인 필요)을 받아 3D Tiles와 충돌 하이트필드를 만드는 파이프라인. 지금 세계 맵은 10 km 평면 바닥입니다.
- KNGeoid24 지오이드 적용(`GeoidUndulationM`은 0).
- 소스 빌드 엔진에서 Linux 서버 타깃 빌드.
- 50명 실측. 이 PC(32 GB)에서는 클라이언트 하나가 약 1.5 GB를 써서 봇 50개를 동시에 띄울 수 없습니다.
