# 바이오하자드 리벨레이션스 — UI Speed Tweaks

확인 버튼 좀 그만 누르게 해 줘! 수시로 저장한다며 확인 버튼을 누르게 하고, 응답 없는 RE.NET 접속을 한참 기다리게 하고, 타이틀 화면 뒤에는 긴 연출을 보여 줍니다. 이 모드는 그런 확인과 기다림을 줄여 게임으로 더 빨리 돌아가게 해 줍니다.

Steam판 바이오하자드 리벨레이션스용 ASI 모드입니다. OK 버튼이 하나인 메시지를 자동으로 확인하고, 저장·불러오기 메시지의 고정 대기 시간을 10분의 1로 줄이며, 응답 없는 RE.NET 접속은 3초 뒤에 포기합니다. 타이틀 화면, 메뉴, 메시지 애니메이션을 4배속으로 재생하고, 타이틀 화면 뒤의 눈 연출과 에피소드 시작 때의 지난 이야기 요약 영상을 건너뜁니다. 레이드 결과 화면은 점수 표시가 3배 빠르게 진행됩니다. 기능마다 켜고 끄거나 속도를 설정 파일에서 바꿀 수 있습니다.

[English](README.md)

## 지원 환경

현재 Steam PC판 바이오하자드 리벨레이션스와, 게임의 `scripts` 폴더에서 ASI 파일을 불러오는 32비트 ASI 로더가 필요하며, Windows와 Wine에서 동작합니다. 다른 버전의 게임에서는 아무것도 바꾸지 않고, 로그에 `Unsupported executable.`을 남깁니다.

## 설치

1. 게임을 종료하세요.
2. Steam에서 바이오하자드 리벨레이션스를 우클릭하고 **관리 → 로컬 파일 보기**를 선택하세요.
3. 압축 파일 안의 `RERev.UISpeedTweaks.asi`와 `RERev.UISpeedTweaks.ini`를 `scripts` 폴더에 복사하세요. 폴더가 없으면 만드세요. 업데이트할 때 설정을 바꿔 둔 `RERev.UISpeedTweaks.ini`가 있다면 기존 파일을 그대로 두세요.
4. 게임을 실행하세요. `scripts` 폴더의 `RERev.UISpeedTweaks.log`에서 적용된 기능을 확인할 수 있습니다.

압축 파일에는 ASI 로더가 들어 있지 않습니다. Resident Evil Revelations Fusion Fix에는 이미 들어 있습니다. 쓰고 있지 않다면 [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader)의 **Win32**용 `dinput8.dll`을 `rerev.exe` 옆에 넣으세요. 이미 `dinput8.dll`이 있다면 덮어쓰지 말고 먼저 백업하세요.

## 설정

텍스트 편집기로 `RERev.UISpeedTweaks.ini`를 고친 뒤 게임을 다시 실행하세요. 파일이나 항목이 없으면 기본값을 씁니다.

| 섹션 | 항목 | 기본값 | 범위 | 바꾸는 것 |
|---|---|---|---|---|
| `[AutoConfirm]` | `Messages` | 1 | 0–1 | 시작 시 자동 저장 안내 등 OK 버튼이 하나인 안내 메시지 자동 확인 |
| `[AutoConfirm]` | `RENETFailure` | 1 | 0–1 | RE.NET 접속 실패 메시지 자동 확인 |
| `[ShortenWaits]` | `SaveLoad` | 10 | 1–100 | 저장 표시와 "Save successful." 같은 저장·불러오기 메시지의 고정 대기 시간을 나눔(`1`이면 원래 대기) |
| `[RENETTimeout]` | `Enabled` | 1 | 0–1 | RE.NET 응답 대기 시간 제한 |
| `[RENETTimeout]` | `Seconds` | 3 | 1 이상 | RE.NET 제한 시간(초) |
| `[SkipTitleEyeSequence]` | `Enabled` | 1 | 0–1 | 타이틀 화면 뒤의 눈 연출을 검은 화면으로 바꾸고 나머지를 건너뜀 |
| `[SkipTitleEyeSequence]` | `FadeSpeed` | 4 | 0.25–16 | 그 페이드의 속도(`1`이면 0.5초) |
| `[SkipEpisodeRecap]` | `Enabled` | 1 | 0–1 | 에피소드 2~12 시작 때의 "Previously on" 지난 이야기 요약 영상을 건너뜀 |
| `[AnimationSpeed]` | `Title` | 4 | 0.25–16 | 타이틀 화면 애니메이션, 시작 버튼을 누른 뒤의 대기와 페이드 |
| `[AnimationSpeed]` | `Menu` | 4 | 0.25–16 | 일시정지 메뉴, 저장 슬롯 화면, 메인 메뉴 등장을 포함한 메뉴 애니메이션과 페이드 |
| `[AnimationSpeed]` | `Messages` | 4 | 0.25–16 | 게임 종료 확인, 저장·불러오기, RE.NET 메시지 등 메시지 창 애니메이션과 페이드 |
| `[AnimationSpeed]` | `RaidResult` | 3 | 0.25–16 | 레이드 결과 화면의 단계 사이 대기, 창과 보상 연출 애니메이션 |

켜고 끄는 항목은 `1`이 켜기, `0`이 끄기입니다. 속도는 배수이고, `1`이면 원래 속도로 해당 변경을 끈 것과 같습니다. 범위를 벗어난 값은 기본값을 씁니다.

## 알려진 제한

- 눈 연출이 끝난 뒤 메인 메뉴가 나오기까지 게임이 몇 초 동안 데이터를 불러옵니다. 이 대기 시간은 줄지 않습니다.
- 확인된 안내 메시지만 자동으로 확인합니다. 선택이 필요한 메시지는 그대로 입력을 기다립니다.
- 일부 에피소드가 끝난 뒤 에피소드 종료 화면이 결과 화면을 가린 채 남을 수 있습니다. 결과 화면은 확인 버튼에 반응하므로 계속 진행할 수 있습니다. 종료 화면 동안 모드의 변경을 멈춘 상태에서도 생겨서 원인은 아직 모릅니다.

## 제거

게임을 종료하고 `scripts` 폴더의 `RERev.UISpeedTweaks.asi`를 삭제하세요. `.ini`와 `.log` 파일도 지워도 됩니다. 이 모드는 게임 실행 파일이나 세이브 파일을 바꾸지 않습니다.

## 빌드

Python 3.10 이상과 `i686-w64-mingw32-gcc`가 필요합니다.

```sh
python3 build.py
```

결과물은 `dist/RERev-UI-Speed-Tweaks-1.0.2.zip`에 만들어집니다. 빌드에는 게임이 필요 없습니다.

## 라이선스

[MIT](LICENSE)
