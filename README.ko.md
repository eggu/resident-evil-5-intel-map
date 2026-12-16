# RE5 Intel Map — Resident Evil 5

[English](README.md) | 한국어

<img src="docs/logo.png" alt="RE5 Intel Map" width="320">

**RE5 정보 지도** — Resident Evil 5 PC판(Steam)의 미니맵에 주변 아이템과 아이템이 든 상자를 표시하는 ASI 모드입니다.

- 바닥의 아이템과 상자 속 내용물을 분류별 색·모양과 아이템 이름으로 표시합니다.
- 조사할 수 있는 곳은 흰 `?`, 퍼즐·장치·협력 동작은 주황 `!`로 표시합니다.
- 엠블럼, 스코어 스타, 없는 수집 보물은 기본으로 미니맵과 실제 위치에 표시합니다. 나머지 표식의 기본값은 미니맵만입니다.
- 미니맵 아래에 이번 챕터의 시간·명중률·처치·사망과 랭크를 보여 줍니다(용병 모드: 팀 처치 수·점수·랭크).
- 미니맵이 "GPS UNAVAILABLE"일 때도 표식을 보여 줍니다. 잡음을 가리고, 미니맵을 확대해 캐릭터 방향으로 돌립니다.
- 본편, 로스트 인 나이트메어, 디스퍼레이트 이스케이프, 용병 모드에서 작동합니다.

## 표시

| 모양 | 분류 | 예 |
|---|---|---|
| ◆ 파랑 | 무기 | 총, 나이프, 수류탄 |
| ▲ 주황 | 탄약 | 각종 탄약 |
| ✚ 초록 | 회복 | 허브, 구급 스프레이, 계란 |
| ● 금색 | 보물 | 금화·은화, 보석, 금괴 |
| ⬢ 빨강 | 열쇠 | 열쇠, 카드 키 |
| ▼ 하늘 | 특수 | 아머, 석판 지도 |
| `T` 초록 | 시간 보너스 | 용병 모드: 부수면 시간이 늘어나는 모래시계 |
| `C` 노랑 | 콤보 보너스 | 용병 모드: 콤보 시간 연장 |
| ▮ 분홍 | 파일 | 문서 |
| ✕ 빨강 | 적 | 일반 적 |
| ✕ 흰색 | 닭 | 적 설정(`Enemy`)을 따름 |
| ⊗ 빨강 | 강적 | 처형·전기톱·개틀링·자이언트 마지니, 광기의 수호자, 리퍼 등 |
| ➤ 분홍 | AI 파트너 | 용병 모드·용병 리유니언에서 Battle Buddy로 추가한 두 번째와 세 번째 파트너. 대결 모드에서는 내 팀만 표시하고, 캠페인에서는 표시하지 않습니다. 게임 본래 파트너를 포함한 모든 AI 파트너의 머리 위에 HP 막대(초록·노랑·빨강, 쓰러지면 빨간 테두리가 깜빡임)가 붙습니다. 미니맵에서는 다쳤을 때만 보입니다 |
| □ 색 사각형 | 상자(내용 고정) | 안의 아이템 색·이름 |
| □ 흰 사각형 | 상자(내용 무작위) | 부술 때 결정 |
| ★ 파랑 | BSAA 엠블럼 | 쏘아서 모으는 엠블럼. 찾은 수는 미니맵 아래에 표시 |
| ★ 금색 | 스코어 스타 | 로스트 인 나이트메어에서 쏘아서 모으는 별 |

## 필요한 것

- Resident Evil 5 Steam PC판
- 게임 폴더의 ASI 로더(`dinput8.dll`). RE5Fix나 다른 `.asi` 모드를 쓰고 있다면 이미 있습니다. 없다면 [ASI 로더 설치](#asi-로더-설치)를 보세요.

## ASI 로더 설치

게임 폴더에 `dinput8.dll`이 이미 있다면(RE5Fix나 다른 ASI 모드가 설치함) 건너뛰세요.

1. Ultimate ASI Loader 배포 페이지를 엽니다: https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases
2. 최신 릴리스에서 **`Ultimate-ASI-Loader.zip`**(32비트용, `_x64`가 붙지 않은 파일)을 내려받습니다.
3. 압축 파일 안의 **`dinput8.dll`**을 게임 폴더의 `re5dx9.exe` 옆에 복사합니다.

## 설치

1. 게임을 종료합니다.
2. Steam 라이브러리에서 Resident Evil 5를 오른쪽 클릭하고 **관리 → 로컬 파일 보기**를 눌러 게임 폴더(`re5dx9.exe`가 있는 폴더)를 엽니다.
3. [Releases](https://github.com/eggu/resident-evil-5-intel-map/releases/latest)에서 `RE5-Intel-Map-<버전>.zip`을 내려받습니다(`Source code`는 설치 파일이 아닙니다).
4. 압축 파일 안의 `RE5.AnnotatedMap.asi`와 `RE5.AnnotatedMap.ini`를 게임 폴더에 복사합니다.
5. 게임을 실행합니다. **F7**로 설정 화면을 엽니다.

## 제거

게임을 종료하고 `RE5.AnnotatedMap.asi`, `RE5.AnnotatedMap.ini`, `RE5.AnnotatedMap.log`를 지웁니다. 게임 파일과 세이브는 수정하지 않습니다.

## 사용법

- **F7**: 설정 화면을 열고 닫습니다. 열려 있는 동안 마우스가 설정 화면 위에 있거나 입력칸에 글자를 입력하는 중이면 키보드와 마우스 입력이 설정 화면으로만 가고, 그 밖에는 게임으로 갑니다.

## 설정 (`RE5.AnnotatedMap.ini`)

INI를 직접 편집할 때는 게임을 종료한 상태에서 하세요.
표식 탭에서 분류별 표시 범위를 설정할 수 있습니다. `0`은 끔, `1`은 미니맵만, `3`은 실제 위치만, `5`는 미니맵과 실제 위치에 표시합니다(이전 버전의 `2`도 둘 다로 읽습니다). "모든 표식 한꺼번에"로 전체를 한꺼번에 바꿀 수 있습니다. 실제 위치 표식은 벽 너머에서도 보일 수 있습니다.

| 항목 | 기본값 | 설명 |
|---|---|---|
| `Enabled` | `1` | 전체 표시 |
| `ItemNames` | `1` | 미니맵 아이템 이름 |
| `OtherFloorNames` | `1` | 다른 층의 흐린 표식 이름 표시 |
| `EdgeArrows` | `1` | 미니맵 밖 아이템을 가장자리 화살표로 표시 |
| `DuringGpsNoise` | `1` | 미니맵이 "GPS UNAVAILABLE"일 때도 표식 유지, 내 위치는 초록 화살표 |
| `NoiseCover` | `85` | "GPS UNAVAILABLE" 잡음을 가리는 정도(%, `100`이면 완전히 가림) |
| `NoiseZoom` | `2.5` | "GPS UNAVAILABLE"일 때 미니맵 확대 배율(1–4) |
| `NoiseRotate` | `1` | "GPS UNAVAILABLE"일 때 미니맵을 캐릭터 방향으로 회전(정면이 위) |
| `WorldRange` | `30` | 화면 속 표식 거리(미터, 5–200) |
| `ChapterStats` | `1` | 미니맵 아래 챕터 시간·명중률·처치·사망과 랭크(용병 모드: 팀 처치 수·점수·랭크) |
| `[ChapterStats]` | `1` | 그 줄의 항목별 표시: `Time`, `Accuracy`, `Kills`, `Deaths`, `Rank`(`0`이면 숨김) |
| `FullMapMarkers` | `1` | 3-1 전체 지도(보트 탑승 중 포함)에 표식 표시. 전체 지도의 표식은 작게 그림 |
| `FullMapNames` | `0` | 3-1 전체 지도에서 이름 표시 |
| `MarkerSize` | `4` | 표식 크기(1080p 기준 픽셀, 2–20) |
| `NameSize` | `14` | 이름 크기(1080p 기준 픽셀, 8–36) |
| `MarkerOpacity` | `100` | 미니맵 표식의 불투명도(퍼센트, 10–100) |
| `NameOpacity` | `100` | 미니맵 이름의 불투명도(퍼센트, 10–100) |
| `WorldMarkerSize`, `WorldNameSize` | `4`, `14` | 게임 화면 표식과 이름의 크기(키가 없으면 `MarkerSize`, `NameSize` 값) |
| `WorldMarkerOpacity`, `WorldNameOpacity` | `100` | 게임 화면 표식과 이름의 불투명도(키가 없으면 미니맵 값) |
| `WorldNames` | `1` | 게임 화면 이름 (키가 없으면 `ItemNames` 값을 씀) |
| `PartnerHealthMap`, `PartnerHealthWorld` | `1` | 미니맵과 게임 화면의 AI 파트너 HP 막대 |
| `PartnerSizeMap`, `PartnerSizeWorld` | `1` | 미니맵과 게임 화면의 AI 파트너 화살표·HP 막대 크기 배율(0.5–3) |
| `WorldWithoutMinimap` | `0` | 미니맵을 끈 동안에도 게임 화면 표식 표시. 챕터 시간이 흐르는 동안에만 나타남 |
| `ZoomDistance`, `ZoomMax` | `5`, `3` | 가까이 확대: 이 거리(미터, 1–30)부터 게임 화면 표식이 커져 0 m에서 이 배율(1–5)이 됨 |
| `Language` | `en` | `en`, `ko`, `auto`(Windows 언어). 한국어는 Windows에 한글 글꼴이 있어야 함 |
| `GuiScale` | `0` | `0`이면 화면 크기에 맞춤. 표식 위치가 미니맵과 어긋날 때만 바꾸세요 |
| 아이템 분류 | `1` | `Weapon`, `Ammo`, `Recovery`, `Treasure`, `Key`, `Special`, `File`, `Other`. 내용물이 정해진 상자는 해당 아이템 분류를 따릅니다 |
| 기타 표식 분류 | `1` | `RandomContainer`, `Enemy`, `EliteEnemy`, `TimeBonus`, `ComboBonus` |
| `ExtraPartner` | `5` | AI 파트너 (미니맵과 게임 화면) |
| 수집 표식 | `5` | `Emblem`, `ScoreStar`, `MissingTreasure`. 없는 보물은 `NewTreasures`의 수집 기준을 따릅니다(강조가 꺼져 있으면 한 번도 얻지 못한 종류) |
| `[Areas]` 표식 분류 | `1` | `Examine`, `Device`, `Coop` |
| `[OtherFloorMap]`, `[OtherFloorWorld]` | `1`, `2` | 다른 층 표식을 위 분류 키별로 미니맵과 게임 화면에서 `0` 숨김, `1` 흐리게, `2` 그대로 표시 |
| `[Zoom]` | `0` (`ExtraPartner`: `1`) | `1`이면 그 분류의 게임 화면 표식이 가까울수록 커짐(위 분류 키별) |
| `NewTreasures` | `2` | 보물 이름을 분홍색으로 표시합니다. `0` 끔, `1` 한 번도 얻지 못한 종류, `2` 현재 갖고 있지 않은 종류 |
| `PanelKey` | `F7` | 설정 화면 키(`F1`–`F24`, 글자·숫자 하나). 변경 후 재실행 |

## 알려진 한계

- Steam판 `re5dx9.exe`(2023년 업데이트)만 지원합니다.
- 내용이 무작위인 상자는 부수는 순간 정해지므로 미리 알 수 없습니다.
- 적이 쓰러질 때 떨어뜨리는 아이템은 떨어진 뒤에 표시됩니다.
- 이름이 많으면 좁은 미니맵에서 겹칠 수 있습니다. 설정 화면에서 이름을 끄거나 크기를 줄이세요.

## 문제 신고

[Issues](https://github.com/eggu/resident-evil-5-intel-map/issues)에 챕터·장소, 게임 언어, 스크린샷을 함께 남겨 주세요. 게임 폴더의 `RE5.AnnotatedMap.log`도 첨부하면 도움이 됩니다.

## 빌드

Python 3와 i686-w64-mingw32 GCC/G++가 필요합니다. Dear ImGui와 MinHook 소스가 포함되어 있습니다.

```sh
python3 build.py
c++ -std=c++17 -I src -I build tests/test_items.cpp -o build/test_items && build/test_items
```

결과물(ASI, INI, 배포 ZIP)은 `dist/`에 만들어집니다.

## 다른 지도 모드

- [RE0 Annotated Map - Survivor's Notes](https://github.com/eggu/resident-evil-0-annotated-map) — 바이오하자드 0 HD 리마스터
- [RE1 Annotated Map - Survivor's Notes](https://github.com/eggu/resident-evil-annotated-map) — 바이오하자드 1 (1996)
- [RE1 HD Annotated Map - Survivor's Notes](https://github.com/eggu/resident-evil-hd-annotated-map) — 바이오하자드 HD 리마스터
- [RE2 Annotated Map - Survivor's Notes](https://github.com/eggu/resident-evil-2-annotated-map) — 바이오하자드 2 (1998)
- [RE3 Annotated Map - Survivor's Notes](https://github.com/eggu/resident-evil-3-annotated-map) — 바이오하자드 3 (1999)

## 크레딧과 라이선스

제작: **커트씨**. 비공식 팬 모드이며 Capcom과 관련이 없습니다. 소스 코드는 [MIT 라이선스](LICENSE)를 따릅니다. 로고는 AI 이미지 생성으로 만들었습니다. 포함된 라이브러리(Dear ImGui, MinHook)의 라이선스는 [THIRD_PARTY_LICENSES.txt](THIRD_PARTY_LICENSES.txt)에 있습니다.
