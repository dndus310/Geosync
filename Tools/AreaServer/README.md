# Area Server

훈련지역 목록을 보관하는 FastAPI 서버입니다. 로비의 **훈련지역 편집** 화면(`L_AreaEditor`)이 목록을 받아 오고, 새 훈련지역을 추가하고, 이름을 바꾸고, 삭제합니다. 데이터는 SQLite(`areas.db`, WAL)에 저장합니다. 인터넷이 없는 폐쇄망에서도 Swagger UI(`static/swagger`, Apache-2.0)가 동작합니다. UE 쪽 클라이언트는 `Source/GeoSync50/Private/GeoAreaServerSubsystem.cpp`입니다.

## 실행

```
run_server.bat          (포트 8090)
run_server.bat 9090     (포트 지정)
```

처음 실행하면 `.venv`를 만들고 `requirements.txt`의 패키지를 설치합니다. 폐쇄망에서는 인터넷이 되는 PC에서 `pip download -r requirements.txt -d wheels`로 받은 `wheels` 폴더를 옆에 두면 그것으로 설치합니다. 이후 `http://localhost:8090/`을 열면 저장된 훈련지역이 표로 보입니다(읽기 전용, 5초마다 갱신, 위쪽에 이 서버가 쓰는 DB 파일 경로). API를 직접 실행해 보려면 `http://localhost:8090/docs`를 엽니다.

- DB 위치를 바꾸려면 환경 변수 `AREA_SERVER_DB`에 경로를 줍니다(시험할 때 쓰는 DB를 따로 둘 때).
- 다른 PC에서 접속하려면 Windows 방화벽에서 해당 포트를 허용합니다.
- 게임 쪽 주소: `Config/DefaultGame.ini`의 `AreaServerUrl`(기본 `http://127.0.0.1:8090`), 또는 실행 인자 `-AreaServerUrl=http://서버:8090`.

## API

| 메서드 | 경로 | 요청 | 응답 |
|---|---|---|---|
| GET | `/areas?if_rev=N` | | `{"list_rev", "items": [...]}`. 목록 번호가 `N`과 같으면 **304**(본문 없음) |
| GET | `/areas/{id}` | | 항목 하나, 없으면 404 |
| POST | `/areas` | `{name, author, center_lat, center_lon, mgrs, bounds: {south, west, north, east}}` | **201** 항목. 같은 이름이 있으면 409 `name_taken` |
| PATCH | `/areas/{id}` | `{name, rev}` | 항목. `rev`가 지금 값과 다르면 409 `stale`, 이름이 겹치면 409 `name_taken` |
| DELETE | `/areas/{id}?rev=N` | | `{"id", "deleted": true, "list_rev"}`. `rev`가 다르면 409 `stale`, 없으면 404 |
| GET | `/health` | | `{"ok": true}` |
| GET | `/` | | 저장된 훈련지역 표(HTML, `static/index.html`). `/areas`를 읽어 그립니다 |
| GET | `/info` | | `{"title", "version", "db"}`. `db`는 이 서버가 쓰는 SQLite 파일 경로 |

- 항목: `id`, `name`, `author`, `created_at`, `updated_at`(UTC ISO 8601), `center_lat`, `center_lon`, `mgrs`(1 m, 공백 없음), `bounds`(`south`, `west`, `north`, `east`), `rev`.
- 이름 규칙: 앞뒤 공백을 지우고 NFC로 맞춘 뒤 1~40자, 제어 문자 금지. 중복 검사는 대소문자를 구분하지 않습니다(casefold)(`name_key` UNIQUE). 어기면 422(`name_empty`, `name_too_long`, `name_control`).
- 위치 규칙: 위도 -80~84(MGRS 범위). `bounds`가 중심을 포함해야 하고 경도 180도를 넘지 않아야 하며(422 `bounds`), `mgrs`가 MGRS 형식이어야 합니다(422 `mgrs`).
- 오류 본문: `{"detail": {"code": "...", "message": "한국어 문구"}}`.
- 동시에 여러 PC가 고쳐도 `BEGIN IMMEDIATE`로 한 번에 하나씩 반영하고, 목록이 바뀔 때마다 `list_rev`가 1 오릅니다. 게임은 5초마다 `if_rev`로 물어봅니다.

## 파일

| 파일 | 맡은 일 |
|---|---|
| `main.py` | HTTP 경로. 실행 진입점은 그대로 `main:app`입니다 |
| `area_settings.py` | 설정을 모아 둔 곳: DB 위치(`AREA_SERVER_DB`), 이름 길이 40자, 작성자 64자, 위도·경도 범위, 기본 포트, Swagger 경로 |
| `area_rules.py` | 이름·범위·MGRS 규칙과 오류 코드(`name_taken`, `stale` 등). HTTP와 DB를 쓰지 않습니다 |
| `area_repository.py` | SQLite 저장소(이름 중복, `rev`, `list_rev`). HTTP를 쓰지 않습니다 |
| `area_schemas.py` | 요청 본문 모델과 응답 JSON 모양 |

이름 길이(40자)는 게임 편집 화면의 제한과 같아야 합니다. 바꿀 때는 `area_settings.py`의 `NAME_MAX`와 게임 설정을 함께 바꿉니다.

## 시험

```
python -I test_area_server.py --python <venv의 python.exe>
```

빈 임시 DB로 서버를 띄워 API 응답 코드(E-1), 같은 이름 20개 동시 추가(E-2), 예전 `rev`로 수정·삭제(E-3), 바뀐 게 없을 때 304(E-4)를 확인합니다.
