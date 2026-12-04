# SimpleGoTo

수동 적도의에 붙여 쓰는 작은 지향 안내·추적 장치입니다. ESP8266(NodeMCU)과 IMU·GPS·OLED·로터리 엔코더로 경통이 하늘의 어디를 가리키는지 보여 주고, 고른 대상(달, 행성)까지 손으로 찾아가도록 안내한 뒤 RA 모터 하나로 추적합니다.

- 이름의 "GoTo"는 자동으로 돌아가는 것이 아니라 **안내를 받아 손으로 찾아가는 것**입니다. Dec 모터와 자동 slew는 없습니다.
- 버전은 [Arduino/app/src/version.h](Arduino/app/src/version.h), 변경 기록은 [docs/VERSION.md](docs/VERSION.md)에 있습니다.

## 하는 일

| 기능 | 내용 |
|---|---|
| 위치·시각 | GPS, 없으면 직전 GPS 값 또는 수동 입력. 원격 UI가 켜져 있으면 폰 시각 |
| 자세 | ICM20948 가속도·자이로로 Roll/Pitch (상보필터와 EKF, 정지 감지), 지자기로 Yaw(방위, 따로 추정) |
| 지향 | 극축이 정렬된 적도의에서 중력 방향만으로 경통의 RA/Dec 계산, 대상으로 Sync |
| 안내 | 대상까지 `dRA`/`dDEC`와 돌릴 방향, 허용 범위 안이면 `ON TARGET` |
| 추적 | 항성시(15.041″/s)와 달 속도, 개루프 PWM |
| 극축 정렬 보조 | 경통 고도 대 위도, 북극성 시계 위치 |
| 보정 | 자이로 30초, 가속도 6방향(충격 시 재시도), 지자기 구 맞춤 |
| 설정 저장 | EEPROM 구조체 + CRC |
| 원격 UI(선택) | 폰 브라우저에서 같은 화면과 다이얼 조작 |

지자기는 hard iron 보정(구 맞춤)과 방위(Yaw, 자편각 포함)까지 있고, 방위를 쓰는 극축 정렬 `dAZ`와 지향 방법 A는 아직 없습니다. 닫힌 루프 추적은 하지 않기로 했습니다. 남은 일은 [docs/ROADMAP.md](docs/ROADMAP.md)에 있습니다.

## 하드웨어

| 부품 | 연결 |
|---|---|
| NodeMCU v3 (ESP8266, 160 MHz) | 주 보드 |
| ICM20948 (가속도·자이로·지자기) | I2C 0x69 |
| SSD1306 OLED 128×64 | I2C 0x3C |
| Adafruit Ultimate GPS | UART0 (USB와 공유) |
| KY-040형 로터리 엔코더 | D6, D7, 버튼 D4 |
| DC 모터 + L298N형 드라이버 | D0, D3, PWM D8 |
| 12 V 배터리, 5 V 강압 컨버터 | |

핀 표와 배선도는 [docs/architecture/ARCHITECTURE.md](docs/architecture/ARCHITECTURE.md)에 있습니다. 핀의 원본은 [board_config.h](Arduino/app/src/board_config.h)입니다. `(assumed)` 표시는 실물로 아직 확인하지 않은 부분입니다.

## 빌드와 업로드

Arduino IDE 2에 들어 있는 arduino-cli를 씁니다(Git Bash).

- 보드 패키지: ESP8266 (`esp8266:esp8266:nodemcuv2`, CPU 160 MHz)
- 라이브러리: Adafruit ICM20X, Adafruit SSD1306, Adafruit GFX, Adafruit GPS, Adafruit Unified Sensor. 원격 UI 빌드에는 WebSockets(Links2004)도 필요합니다.

```bash
Arduino/scripts/build.sh                  # 컴파일
Arduino/scripts/build.sh --upload -p COM7 # 컴파일하고 올리기
```

- GPS가 USB와 같은 UART0을 쓰므로, 업로드가 `Timed out waiting for packet header`로 실패하면 GPS TX 선을 빼고 다시 올립니다.
- 원격 UI는 [board_config.h](Arduino/app/src/board_config.h)의 `REMOTE_UI_ENABLE`을 1로 바꿔 빌드합니다([docs/REMOTE_UI_PLAN.md](docs/REMOTE_UI_PLAN.md)).

## 시험

하드웨어 없이 PC에서 확인합니다(MinGW g++, Python 3).

```bash
bash Arduino/scripts/check_all.sh   # 단위 시험, UI 시뮬레이터 시험, 펌웨어 빌드, 크기 확인 -> ALL OK
```

- 단위 시험: [Arduino/test](Arduino/test)
- OLED UI 시뮬레이터(tkinter GUI 포함): [Arduino/tools/ui_simulator/README.md](Arduino/tools/ui_simulator/README.md)

## 폴더

```
Arduino/
  app/            펌웨어 (app.ino, src/)
    src/app       메인 루프 로직, 상태, 지향·추적 연결
    src/astro     달·행성 위치, 항성시, 지향 계산
    src/estimation 자세 추정(CF, EKF), 보정, 정지 감지
    src/ui        OLED 화면 (순수 C++, PC에서도 돎)
    src/sensors   IMU, 전압, I2C 스캔
    src/remote    폰 원격 UI
  test/           PC 단위 시험
  tools/          UI 시뮬레이터, 천체 계산 벤치마크
  scripts/        빌드, 전체 확인
  archive/        예전 코드 (빌드하지 않음)
docs/             요구사항, 설계, 화면, 로드맵
```

## 문서

| 문서 | 내용 |
|---|---|
| [REQUIREMENTS.md](docs/REQUIREMENTS.md) | 요구사항(`REQ-*`)과 설계 결정(`DES-*`), 구현 상태 |
| [ROADMAP.md](docs/ROADMAP.md) | 지금 상태, 실물 확인할 일, 설계 공백 |
| [UI.md](docs/UI.md) | 메뉴 구조와 화면별 설명 |
| [ARCHITECTURE.md](docs/architecture/ARCHITECTURE.md) | 전장, 핀, 소프트웨어 구조 |
| [ATTITUDE_EKF.md](docs/ATTITUDE_EKF.md) | 자세 추정 EKF |
| [MOON_POSITION.md](docs/MOON_POSITION.md) | 달·행성 위치 계산 |
| [REMOTE_UI_PLAN.md](docs/REMOTE_UI_PLAN.md) | 폰 원격 UI |
| [IRAM.md](docs/IRAM.md) | ESP8266 IRAM 사용량 |
| [VERSION.md](docs/VERSION.md) | 버전 기록 |
| [VERIFY_LOG.md](docs/VERIFY_LOG.md) | 실물 확인 기록(요구사항 상태 칸 "확인"의 근거) |
