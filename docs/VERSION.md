# SimpleGoTo 버전

펌웨어 이름과 버전은 `Arduino/app/src/version.h` 한 곳에 있습니다.

```cpp
#define SIMPLEGOTO_NAME    "SimpleGoTo"
#define SIMPLEGOTO_VERSION "0.7.1"
```

- 부팅 화면 첫 줄(`SimpleGoTo v0.7.1`)과 폰 원격 UI 페이지 맨 위에 나옵니다(접속 인사 `hello`의 `name`, `version`).
- PC 데모(`tools/ui_simulator/gui/web_bridge.py`)도 같은 파일을 읽어 보냅니다.

## 번호 규칙

`MAJOR.MINOR.PATCH`

- **MINOR**: 기능이 늘 때(새 화면, 새 원격 UI 단계 등).
- **PATCH**: 고치기만 할 때.
- **MAJOR**: 마운트가 실제로 쓸 만해질 때까지는 0으로 둡니다. 1.0.0은 실물에서 추적과 GoTo가 검증된 뒤에 올립니다.
- 버전을 올리는 커밋은 메시지에 새 버전을 적습니다.

## 기록

### 0.7.1 (2026-12-03)
- 원격 UI 페이지: 다이얼을 왼쪽으로 옮기고 오른쪽에 `▲` / `OK` / `▼` 버튼(누르고 있으면 반복).

### 0.7.0 (2026-12-03)
- 방위(Yaw): 경통 광축의 진북 방위를 Roll/Pitch 필터와 **따로** 추정(`estimation/heading.h`). 고른 추정기의 Roll/Pitch로 기울기 보정한 지자기 방위 + 자이로 수직 성분, τ 2 s(정지 중 10 s). `Acc`는 지자기 방위 그대로. EKF는 Roll/Pitch만.
- 3Status → Att.Estimator 배치 변경: 제목 `Att.Est.`와 `Static`/`Moving`, 추정기 목록 옆에 `Std.R/P/Y`(이동 sd), 아래에 Roll/Pitch/Yaw 값과 단위. Yaw를 못 구하면 까닭(`no mag`, `no mag cal`, `axis vertical`).
- 원격 UI: 폴링을 5 ms 간격으로(빈 폴링이 `NET`을 부풀리던 것), 폰이 안 받으면 화면 전송을 건너뛰고 3초 지나면 끊음(라이브러리가 최대 5 s 기다리며 루프 전체를 멈추던 것).
- OLED: 2초마다 설정 명령을 다시 보냄("화면 끄기" 없이라 깜빡이지 않음). Wi-Fi 송신 전류로 전원이 잠깐 떨어져 OLED가 리셋돼도 스스로 돌아옴.
- 5Settings에 `Mag decl`(자편각, 0.1° 단위, ±30°).
- 3Status → Accel/Gyro/Magneto 줄 이름을 `Raw`/`Calib`/`Bias`/`Scale`/`Std`/`Offs`로, 축은 6번째 칸부터, 값은 8칸.
- 3Status → Magneto 맨 아래에 `Dip`(복각). 자세와 상관없이 일정하면 지자기 축이 맞음.
- 지자기 축 매핑: AK09916 축(데이터시트상 가속도 X, −Y, −Z)을 몸체 축으로 바꾸는 `IMU_MAG_TO_BODY_*`를 `board_config.h`에 둠(지금 몸체 = −지자기, 모든 축). **매핑이 바뀌어 저장된 지자기 오프셋의 부호가 맞지 않으므로 4Calibration → Mag를 다시 해야 함.**

### 0.6.1 (2026-12-03)
- 3Status 센서 화면을 GPS / Accel / Gyro / Magneto / Temp 순서로 다시 나눔. Accel·Gyro·Magneto는 원시값(`r`) 위, 보정값(`c`) 아래이고, 다이얼로 내리면 지금 쓰는 보정 계수(바이어스·배율·sd, 지자기 오프셋·배율)가 이어짐. Magneto 제목에 보정된 `|M|`.
- `IMU Calib` 화면은 없앰(보정 계수는 각 센서 화면에서 봄).
- Att.Estimator: 추정기 목록(CF/EKF/Acc)에서 다이얼로 쓰는 추정기를 바로 고름(나갈 때 바뀌었으면 저장). 고른 추정기의 Roll/Pitch와 최근 5초 이동 sd, `static`/`moving`. Yaw 줄은 방위 추정 전까지 `---`. 설정 `att_filter`에 `Acc`(중력만) 추가.
- Health: 2번째 줄에 설정 주기와 실제로 잰 10초 평균 주기, `NET`(원격 UI 시간, 화면 전송 + HTTP/WebSocket 처리), `LP`(루프 전체).
- 실물: 원격 UI 접속 확인, 지자기 구 맞춤 R 49.6 µT, rms 3.3 µT.

### 0.6.0 (2026-12-02)
- 지자기 보정(4Calibration → Mag): 구 맞춤(오프셋 3 + 자기장 크기)으로 hard iron 오프셋을 구함. 돌리는 동안 정규방정식만 누적, 세 축 30 µT 넘게 돌려야 `Done`, 결과 화면에 새 값·쓰던 값과 R, rms. Apply는 축 배율을 1로.
- 지자기 보정값을 모든 지자기 값에 적용(`(m − 오프셋) / 배율`). 3Status → Mag/Temp에 보정된 `|M|`.
- 결정: 지자기는 ICM20948 내부 I2C 마스터로 읽고, yaw만 추정(EKF). 닫힌 루프 추적은 하지 않음.

### 0.5.0 (2026-12-02)
- 자세 추정에 확장 칼만 필터(EKF) 추가: roll, pitch, 남은 자이로 바이어스 3. 잡음은 보정에서 잰 sd. 5Settings `Att filter`(CF/EKF)로 고르고, 3Status → Att.Estimator에서 CF·EKF·Acc·EKF sd를 나란히 봄([ATTITUDE_EKF.md](ATTITUDE_EKF.md)).
- 정지 감지: RA 모터가 멈추고 경통이 1초 가만히 있으면 `still`. CF는 τ 10 s로 평균, EKF는 각도를 고정하고 자이로 바이어스를 다시 배움. 추적 중에는 항상 `moving`.
- IMU 잡음 줄이기: 가속도 ±2 g, 센서 DLPF 6 Hz, 10 ms마다 샘플해 프레임 전체(~100 ms) 평균.
- IMU 온도: 라이브러리가 부호를 잃어 21 °C 아래에서 196.3 °C 높게 나오던 것을 고침.
- 보정: Gyro Bias·Accel 6-pos 결과 화면에 새 값과 쓰던 값을 나란히. 가속도 6방향 안내를 화면 값 기준(`Ax +9.8` 등)으로. Apply 때 sd도 저장.
- 3Status: `RawAcc/Gyro`(원시값)와 `Calib.Acc/Gyro`(보정 적용값)로 나눔. `I2C Scan` 추가(응답한 주소와 아는 부품 이름).
- 상태바 시각을 UTC 또는 지역 시각으로(5Settings → Time → `Bar clock`, 설정 끝에 `bar_clock_local` 추가).
- 지향: 대상 화면에 `Sync` 추가(경통을 대상에 맞추고 클릭하면 가대 HA/Dec 오프셋을 두고 더함, 전원을 끄면 지워짐). 거울상 두 답은 직전 답에 이어지는 쪽을 고름(처음과 Sync 직후에는 대상 쪽).
- README.md 추가.
- 로터리: 인터럽트와 그레이 코드 상태표로 다시 씀(시간 디바운스 없앰).
- 설정 형식 끝에 `att_filter`, `gyro_sd[3]`, `accel_sd[3]`, `bar_clock_local`을 붙임(이전 설정은 기본값으로 읽힘).
- 실물(전장 점검, 망원경에 달기 전): 자이로·가속도 보정 끝까지 완료, Raw/Calib 화면, 정지 시 셋째 자리 정도 흔들림 확인.

### 0.4.0 (2026-11-24)
- 구조 정리([REFACTORING.md](REFACTORING.md) 0~6단계): 메인 루프 한 벌(`app::Core`, 보드와 시뮬레이터가 같이 씀), 앱 상태를 `app/`으로, 저장 설정 한 벌(`UiState::cfg`), 화면 파일 나누기(`ui/screens/`), 장치 코드(`Oled`, `Gps`, `StopwatchUs`) 정리. 저장 형식은 그대로.
- GPS 링크 끊김: 3초 넘게 NMEA가 안 오면 Status > GPS에 `NoLink`, 남은 fix는 위치·시각 출처와 직전 GPS 저장에 쓰지 않음.
- 직전 GPS 저장 조건에 HDOP 2.0 이하 추가(2D·3D fix 모두).
- 6RA Speed의 `RRcmd` 단위를 `DEG`에서 `PWM`으로 고침.
- 지자기 값도 설정으로 저장·복원(저장 형식은 그대로).

### 0.3.1 (2026-11-24)
- 시각 순서를 GPS → 폰 시각 → 수동 시각으로 바꿈(0.3.0은 수동 시각이 폰 시각보다 앞).

### 0.3.0 (2026-11-24)
- 전원 전압: A0 분압 측정(`VBAT_SENSE_ENABLE`, 기본 0), 거르기, 측정 전에는 `V --.--`.
- Sleep: OLED 전원을 끄고 버튼으로 다시 켬.
- 폰 시각(DES-LOC-05): 원격 UI 페이지가 접속할 때 보내는 시각을 GPS도 수동 시각도 없을 때 씀. 상태바 `P`, 출처 `PHN`.
- PC 데모: `web_bridge.py`가 페이지 접속 여부를 상태바 `w`/`W`로, 페이지 시각을 러너 `phone_time`으로 넘김.

### 0.2.0 (2026-11-24)
REQUIREMENTS.md 5절의 보정, 위치·시각, 극축 정렬, 지향 안내·추적, 메뉴 재구성(지자기 제외):
- 메뉴를 쓰는 순서대로 다시 묶음: 1Target / 2Polar Align / 3Status / 4Calibration / 5Settings / 6RA Speed / Sleep. Axis for Moon은 Target에 합침.
- 보정: 자이로 30초(결과 확인 후 적용), 가속도 6방향(바이어스·배율), 충격 감지와 재시도, 보정 중 모터 정지.
- 위치·시각: 출처 선택(GPS → 직전 GPS → 수동), 직전 GPS 자동 저장, 수동 위치·시각 입력, UTC 오프셋, 상태바 `T`/`M`.
- 극축 정렬: 경통 고도와 위도 차, 북극성 시계 위치, 정렬 확인.
- 대상 화면: dRA/dDEC 안내와 ON TARGET, 추적 방식(Sidereal/Lunar), 남반구·배선 방향, 안내 허용 범위 설정.

### 0.1.0 (2026-11-24)
처음 붙인 번호입니다. 이때까지 들어간 기능:
- OLED 메뉴 UI(로터리 엔코더), 상태 화면, IMU 보정, 자세 추정기, Health.
- 달과 행성 위치 계산, Planet Tracking(추적, Offset), 망원경 지향(T.R.A./T.DEC.).
- Wi-Fi 폰 원격 UI 0~3단계(빌드 옵션 `REMOTE_UI_ENABLE`, 기본 꺼짐): 화면 미러링(도트 화면), 다이얼 입력, 상태바 Wi-Fi 표시, 재접속, 페이지 캐시.
