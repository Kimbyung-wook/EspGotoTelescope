# OLED UI / UX 설계

SimpleGoTo(망원경 적도의 제어 펌웨어)를 SSD1306 OLED(128×64)와 로터리 엔코더 하나로 조작하는 화면 구성입니다.
코드 위치: `Arduino/app/src/ui/` (화면 로직), `Arduino/app/src/display/oled.*` (출력). 구조는 아래 "10. 코드 구조"를 보세요.
메뉴 구성의 근거는 [REQUIREMENTS.md](REQUIREMENTS.md) DES-UI-01입니다.

## 1. 하드웨어 제약

| 항목 | 값 |
|---|---|
| 디스플레이 | SSD1306 128×64, I2C 0x3C, 400 kHz |
| 글자 | 기본 폰트 6×8 px, 텍스트 크기 1 |
| 화면 크기 | **8줄 × 21자** (`Frame::LINES` = 8, `Frame::COLS` = 22, 널 문자 포함) |
| 입력 | 로터리 엔코더(S1=D6, S2=D7) + 누름 버튼(KEY=D4), 모두 인터럽트로 처리 |
| 갱신 주기 | 메인 루프 10 Hz. 매 프레임 화면 전체를 다시 그림 |

## 2. 화면 레이아웃

모든 화면은 세 영역으로 나뉩니다.

```
줄0   T XX:XX:XX.X V XX.XXW   ← 상태바: 시각 출처 + 시각(0.1초 단위) + 전원 전압 + Wi-Fi 표시
줄1   *1Target                ← 제목줄: '*' + 화면 이름
줄2~7 ...                     ← 내용 영역 6줄 (메뉴 항목 또는 측정값)
```

- **상태바(줄0)**: 어느 화면에서든 늘 보입니다.
  - 첫 글자는 시각 출처입니다: `T` GPS, `M` 손으로 맞춘 시각(DES-LOC-04), `P` 폰 시각(DES-LOC-05). 시각이 없으면 `T  0: 0: 0.0`입니다.
  - 쓰는 순서는 GPS(fix 있을 때) → 폰 시각 → 수동 시각입니다. 폰 시각은 원격 UI 페이지가 접속할 때마다 보내고, 2020년 이전 시각은 버립니다. 저장하지 않습니다.
  - 시각은 기본이 UTC입니다. 5Settings → Time의 `Bar clock`을 `Local`로 바꾸면 지역 시각(UTC + UTC 오프셋)을 보여 줍니다. 설정으로 저장됩니다.
  - 전압은 A0에서 0.5초마다 읽어 거른 값입니다(`src/sensors/battery.h`). 분압 저항을 달고 `board_config.h`의 `VBAT_SENSE_ENABLE`을 1로 바꾸기 전에는 `V --.--`입니다. 배율은 `VBAT_FULL_SCALE_V`(가정: 직렬 1.2 MΩ, 15.2 V). 시뮬레이터는 `sensors`의 `power.v`(기본 12.60)를 씁니다.
  - 마지막 칸은 폰 원격 UI 표시입니다: 원격 UI를 끈 빌드는 비어 있고, AP만 켜져 있으면 `w`, 폰이 붙어 있으면 `W`입니다. PC 데모(`web_bridge.py`)도 페이지 접속 여부에 따라 `w`/`W`를 보여 줍니다.
- **제목줄(줄1)**: 메인 메뉴 문자열 앞에 `*`를 붙여 지금 어느 화면에 있는지 표시합니다. 대상 화면은 대상 이름과 상태(`computing...`, `no loc/time`, `ON TARGET`)를 보여 줍니다.
- **내용 영역(줄2~7)**: 한 번에 6줄을 보여줍니다. 이보다 긴 화면은 스크롤 창으로 보여줍니다.

## 3. 조작 규칙

| 입력 | 동작 |
|---|---|
| 로터리 회전 | 커서 위/아래 이동. 값 편집 모드에서는 값 증감 |
| 버튼 클릭 | 선택한 항목으로 들어가기 / 편집 확정 / 정보 화면에서 나가기 |

- **커서 표시**: 선택된 줄 맨 앞에 `>`가 붙습니다. 매 프레임 `>`와 `-`를 번갈아 그려 깜박이므로(10 Hz 루프 → 5 Hz 깜박임) 작은 화면에서도 커서 위치가 잘 보입니다.
- **편집 모드**: 값 앞의 커서가 깜박이는 상태가 편집 중이라는 뜻입니다. 한 번 더 클릭하면 끝납니다. 위치 입력처럼 자리를 옮기며 고치는 값은 고치는 줄 앞에 `*`가 붙고 제목줄에 지금 자리(`*Lat step 0.1`)를 보여 줍니다.
- **두 가지 고르기**: 보정 결과처럼 `Apply`/`Discard`, `Retry`/`Quit`를 한 줄에 두는 곳은 다이얼을 돌려 고르고 클릭합니다.
- **스크롤**: 메뉴는 커서가 맨 아래 줄에 닿은 뒤에도 계속 돌리면 목록이 한 칸씩 올라갑니다. 정보 줄과 항목이 섞인 화면(Target, Polar Align, Settings, Location, Time)은 커서를 따라 화면 전체가 스크롤되고, 첫 항목에서 위로 더 돌리면 맨 위 정보 줄까지 올라갑니다. 이때는 선택된 항목이 없고 클릭해도 아무 일이 없습니다(`PageCursor`).
- **위치 기억**: 하위 화면에서 나오면 커서가 방금 들어갔던 항목 위로 돌아갑니다. 화면을 스택으로 관리하고 각 화면이 자기 커서를 기억합니다.
- **하위 메뉴 진입**: 하위 메뉴에 들어가면 커서가 첫 줄에서 시작합니다(대상 목록은 지금 고른 대상에서 시작).
- **나가기**: 정보 화면은 버튼 클릭 한 번으로 나갑니다. 항목이 있는 화면은 `Back`/`Quit` 항목을 선택해서 나갑니다.
- **모터 정지**(DES-SYS-02): 보정 화면과 Polar Align 화면이 맨 위에 있는 동안 RA 모터 출력은 0입니다. 나가면 그 전 상태(추적, RRcmd)로 돌아갑니다.

## 4. 부팅 화면

전원을 켜면 첫 줄에 이름과 버전(`app/src/version.h`)을 보여주고, 장치를 하나씩 초기화하면서 결과를 한 줄씩 쌓아 보여줍니다. 실패한 장치는 `>>`로 시작하는 줄로 표시됩니다. 화면이 차면(원격 UI를 켠 빌드는 9줄) 첫 줄을 남기고 위로 밀어 올립니다.

```
SimpleGoTo v0.2.0     ← 이름과 버전
1. Display ON 160MHz  ← CPU 클럭 (ESP.getCpuFreqMHz)
2. IMU is ON          (실패: >> IMU failed)
Acc +-2G
Gyro 250 dps
Mag 10 Hz
3. GPS is ON          (실패: >> GPS is timeout)
4. Buttons are ON
5. GPIO/PWM is ON
6. Settings loaded    ← 저장된 설정 (처음: Settings new, 손상: >> Settings bad->def)
7. WiFi AP SimpleGoTo ← REMOTE_UI_ENABLE 1일 때만
```

## 5. 메뉴 구조

```
Main Menu
├─ 1Target ────────── Moon / Mercury / Venus / Mars / Jupiter / Saturn / Quit
│                     └─ 대상 화면: 대상·경통 좌표, dRA/dDEC 안내, Track / Rate / Offset / Sync / Back
├─ 2Polar Align ───── 고도 오차, 북극성 위치, Confirm aligned / Back
├─ 3Status ────────── GPS / Accel / Gyro / Magneto / Temp / Att.Estimator / Health / I2C Scan / Back
├─ 4Calibration ───── Gyro Bias / Accel 6-pos / Mag / Back
├─ 5Settings ──────── RAduty = RRcmd / Location > / Time > / Motor dir / Guide tol / Att filter / Mag decl / Save / Reset defaults / Back
│                     ├─ Location: Mode / Lat / Lon / Alt / Copy GPS fix / Save / Back
│                     └─ Time: Year … Second / UTC offset / Set clock / Bar clock / Back
├─ 6RA Speed ──────── RRcmd(클릭 → 속도 편집) / RRate / Quit
└─ Sleep
```

쓰는 순서대로 묶었습니다: 대상 고르기와 추적이 맨 앞, 처음 한 번 하는 일(극축 정렬, 보정, 설정)이 그 뒤, 모터를 손으로 돌리는 RA Speed는 모터 보정용으로 뒤에 둡니다.

## 6. 화면별 설계

### Main Menu
```
T 12: 0: 0.0 V 12.60
Main Menu
>1Target
 2Polar Align
 3Status
 4Calibration
 5Settings
 6RA Speed
 Sleep                  ← 스크롤해서 보임
```

### 1Target — 대상 선택, 안내, 추적
대상 목록(7개, 6줄 스크롤 창). 들어가면 커서가 지금 고른 대상 위에 있습니다. 추적 중인 대상 옆에 `TRACKING`이 붙습니다.
```
*1Target
 Moon
>Mercury
 Venus
 Mars     TRACKING
 Jupiter
 Saturn
 Quit                   ← 스크롤해서 보임
```
다른 대상을 고르면 추적이 꺼지고 추적 방식이 그 대상의 기본값(달은 `Lunar`, 나머지는 `Sidereal`)으로 바뀝니다(DES-TRK-01). 같은 대상을 다시 고르면 그대로입니다.

대상 화면은 정보 7줄 + 항목 4개(11줄)를 6줄 창으로 봅니다. 들어가면 커서가 `Track`에 있고 창은 이렇게 보입니다.
```
*Mars                    ← 고른 직후 한 프레임: *Mars    computing...
T.R.A. 187.48143 DEG?    ← 경통이 가리키는 RA ('?' = 극축 정렬 확인 전)
T.DEC.  52.43350 DEG?
dRA   -145.66 min W      ← 대상까지 RA 방향으로 돌릴 양(시간의 분)과 방향
dDEC   -38.38 deg S      ← 적위 방향으로 돌릴 양과 방향
ALT -28.09 AZ  40.75     ← 대상의 고도·방위(북 0°, 동 +)
>Track OFF 15.0411"/s    ← 추적 켜기/끄기와 지금 추적 속도
```
첫 항목에서 위로 돌리면 대상 좌표 두 줄이 보입니다.
```
*Mars
R.A.   151.06717 DEG     ← 대상의 날짜 기준 겉보기 좌표
DEC.    14.04876 DEG
T.R.A. 187.48143 DEG?
...
```
아래로 돌리면 나머지 항목이 보입니다.
```
 Track ON  15.0411"/s
 Rate Sidereal           ← 클릭하면 Sidereal ↔ Lunar
 Offset    +20.0 PWM     ← 클릭하면 편집 (다이얼 한 칸 = PWM 1)
 Sync to target          ← 경통을 대상에 맞춘 뒤 클릭. 맞춘 뒤에는 Sync  +1.50  -0.27
>Back   (RA uncal)       ← RAduty가 0(보정 전)이면 표시
```
- **위치와 시각**이 없으면(DES-AST-01) 제목이 `*Mars    no loc/time`이고 좌표·안내 줄이 `---`입니다. 위치는 GPS → 직전 GPS → 수동 값 순서, 시각은 GPS → 폰 시각 → 수동 시각 순서로 씁니다(DES-LOC-01, 04, 05).
- **대상 좌표**(R.A./DEC.): 광행시간, 세차, 관측지 시차를 보정한 날짜 기준 좌표입니다. 1초마다 다시 계산합니다.
- **경통 좌표**(T.R.A./T.DEC., DES-PNT-02): 경통에 붙인 IMU의 롤/피치(자세 추정기 값)로 매 프레임 계산합니다. 극축이 정렬된 적도의를 가정하므로, 2Polar Align에서 정렬을 확인하기 전에는 끝에 `?`가 붙습니다.
  - 중력만으로는 자오선 기준 거울상 두 자세를 구별할 수 없어서, 직전에 보여 준 답에 이어지는 쪽을 보여 줍니다. 처음(또는 위치·시각을 잃은 뒤)과 Sync 직후에는 고른 대상에 가까운 쪽, 대상이 없으면 자오선 쪽입니다. 피어 뒤집힘(meridian flip) 자세도 같은 하늘 방향으로 접어서 계산합니다.
  - 경통이 동서 수평(가대 시간각 ±90°)을 지나면 두 답이 만나서 반대쪽으로 이어질 수 있습니다. 좌표가 이상하면 Sync로 다시 맞춥니다.
  - IMU 축 방향은 `board_config.h`의 `IMU_TUBE_OPTICAL_AXIS`(광축), `IMU_TUBE_DEC_AXIS`(적위축)으로 정합니다. 경통을 천구 북극에 맞추고 T.DEC.가 +90 근처인지 확인합니다.
  - 정확도는 가속도계 수준(0.2~0.5°)이고, 극축 정렬 오차가 그대로 더해집니다. 지자기를 쓰는 방법 A(DES-PNT-01)는 아직 없습니다.
- **안내**(DES-PNT-04): `dRA` = 대상 RA − 경통 RA(±180°로 접음)를 시간의 분(1° = 4분)으로, `E`(+)/`W`(−)와 함께 보여 줍니다. `dDEC`는 도 단위, `N`/`S`입니다. `|dRA·cos Dec|`와 `|dDEC|`가 모두 허용 범위(5Settings의 Guide tol, 기본 1°) 안이면 제목에 `ON TARGET`이 붙습니다.
- **Sync**(DES-PNT-05): 경통을 대상(달, 행성)에 손으로 정확히 맞추고 클릭하면, 대상과 경통 좌표의 차이를 가대 시간각·적위 오프셋(도)으로 두고 이후 경통 좌표에 더합니다. 줄에 `Sync dHA dDEC`가 나옵니다. IMU를 붙인 각도 오차와 극축 정렬 오차를 Sync한 근처에서 없애며, 멀리 갈수록(특히 자오선 반대쪽) 덜 맞습니다. 대상이나 경통 좌표가 없으면 `Sync          ---`이고 클릭해도 아무 일도 없습니다. 전원을 끄면 지워지고, 다시 클릭하면 새로 맞춥니다.
- **추적**(DES-TRK-01, 02): `Track`을 클릭하면 켜고 끕니다. 추적은 대상이 아니라 지금 경통이 가리키는 곳을 고른 속도로 따라갑니다. `Sidereal`은 위치·시각 없이도 돌고, `Lunar`는 달 계산(위치·시각 필요)이 있어야 돕니다(없으면 `Track ON    ---`, 모터 지령은 그대로).
- **모터 지령**(DES-MOT-01, 02): 추적이 켜져 있으면 RRcmd를 `방향 × (RAduty × 속도 / 15.041 + Offset)`으로 덮어씁니다. 방향은 남반구(위도 < 0)에서 −1, 5Settings의 `Motor dir Reverse`면 한 번 더 뒤집습니다. RAduty가 0이면 Offset만으로 모터가 돕니다.
- 추적은 화면에서 나가도 계속됩니다. 다른 대상을 고르거나 6RA Speed에서 RRcmd를 편집하면 꺼집니다. Offset은 대상을 바꿔도 유지됩니다.

### 2Polar Align — 극축 정렬 보조 (DES-PA)
들어가면 모터를 멈춥니다. 정보 6줄 + 항목 2개를 6줄 창으로 봅니다.
```
*2Polar Align
Dec 90: tube // axis     ← 첫 줄(위로 돌리면 보임): Dec를 90°로, 경통을 극축과 나란히
ALT +36.00 LAT +37.50    ← 경통 광축의 고도(중력)와 관측지 위도
dALT  -1.50 UP           ← 고도 - 위도. 극축을 올릴지(UP) 내릴지(DOWN), 0.5° 안이면 OK
dAZ    --- no mag        ← 방위 오차: 지자기(DES-MAG) 전까지 없음
Polaris at  1:19         ← 북극성이 천구 북극 둘레 어느 시계 방향에 있는지
State: adjust            ← adjust / ALT OK. AZ: Polaris / ALIGNED
>(Confirm: wait OK)      ← OK가 2초 유지되면 Confirm aligned, 확인 후에는 Clear aligned
 Back
```
- 고도 오차 `|dALT|`가 0.5°(`PA_ALT_TOL_DEG`) 안에서 2초(`PA_OK_HOLD_MS`) 넘게 유지되면 `Confirm aligned`를 누를 수 있습니다. 누르면 "정렬됨"이 켜지고 대상 화면의 `?`가 없어집니다. 전원을 끄면 꺼집니다.
- 방위는 아직 지자기가 없어서 고도만 확인합니다. 방위는 북극성 위치를 보고 맞춥니다(`ALT OK. AZ: Polaris`).
- **북극성 시계**(DES-PA-03, DES-AST-02): J2000 좌표(RA 02h31m49s, Dec +89°15′51″)를 날짜로 세차 보정한 뒤 시간각 h로 시계 위치 = 12 − h/30°(12시 = 극 바로 위)를 구합니다. **맨눈으로 북쪽 하늘을 본 방향**입니다. 상이 뒤집히는 극축 망원경에서는 6시간 돌려서 읽습니다. 위도가 북반구일 때만 보여 줍니다.
- 위치가 없으면 `LAT    ---`, `dALT   --- no loc`입니다.

### 3Status — 상태 화면
```
*3Status
>GPS
 Accel
 Gyro
 Magneto
 Temp
 Att.Estimator
 Health                 ← 스크롤해서 보임
 I2C Scan
 Back
```
각 화면은 정보만 보여 주고, 클릭하면 3Status로 돌아갑니다.

```
*GPS                     *Temp
Date: 2026/11/21         Temp   25.50000 'c
Time:   12:00:05.400
  GPS Sat  8
Pos GPS  Time GPS
 N  37.56650000 DEG
 E 126.97800000 DEG
```
**Accel / Gyro / Magneto**: 센서 하나를 한 페이지로 봅니다. 처음에는 원시값(`Raw`) 세 줄 위에 보정값(`Calib`) 세 줄이 보이고, 다이얼을 돌리면 지금 쓰는 보정 계수까지 내려갑니다(맨 아래에서 멈춤).
```
*Accel                  (아래로 돌리면)          *Magneto |M|  49.612
Raw  Ax +0.12000 mpss   Bias Ax +0.12000 mpss   Raw  Mx +23.4000 uT
Raw  Ay -0.08000 mpss   Bias Ay -0.08000 mpss   Raw  My -41.2000 uT
Raw  Az +9.80665 mpss   Bias Az +0.25000 mpss   Raw  Mz +5.00000 uT
CalibAx +0.00000 mpss   ScaleAx  1.01000        CalibMx +11.4000 uT
CalibAy +0.00000 mpss   ScaleAy  0.99000        CalibMy -11.2000 uT
CalibAz +9.79000 mpss   ScaleAz  1.02000        CalibMz +0.00000 uT
```
| 화면 | 줄 (위에서부터 3줄씩) |
|---|---|
| Accel | `Raw` 원시값, `Calib` 보정값 `(a − Bias) / Scale`, `Bias` 바이어스(m/s²), `Scale` 배율, `Std` 잡음 표준편차(EKF에 씀) |
| Gyro | `Raw` 원시값, `Calib` 보정값 `w − Bias`, `Bias` 바이어스(°/s), `Std` 잡음 표준편차(EKF에 씀) |
| Magneto | `Raw` 원시값, `Calib` 보정값 `(m − Offs) / Scale`, `Offs` 오프셋(µT), `Scale` 배율, 맨 아래 `Dip` 복각(°) |

- 줄 모양: 이름 5칸, 6번째 칸부터 축(`Ax`), 값 8칸(10 이상이면 소수 자리를 줄여 칸을 맞춤), 단위.

- GPS 화면 4번째 줄은 Fix 상태(NoFix/GPS/DGPS)와 위성 수입니다. 3초 넘게 GPS에서 NMEA 문장이 오지 않으면(배선 끊김, 전원) 줄 끝에 `NoLink`가 붙습니다(예: `  GPS Sat  8 NoLink`). 이때 날짜·시각·좌표는 마지막으로 받은 값이고, 위치·시각 출처로는 쓰지 않습니다(5번째 줄이 `LAST`/`MAN`/`---`로 바뀜. Location의 `Copy GPS fix`도 `(none)`).
- GPS 화면 5번째 줄은 지금 쓰는 위치 출처(`GPS`/`LAST`/`MAN`/`---`)와 시각 출처(`GPS`/`MAN`/`PHN`/`---`)입니다(DES-LOC-01).
- Magneto 제목 줄의 `|M|`은 보정된 자기장 세기입니다. 보정이 맞으면 경통을 어느 쪽으로 돌려도 거의 같습니다(한국 약 50 µT).
- Magneto 맨 아래 `Dip`은 자기장이 수평 아래로 기운 각(복각)입니다. 한국은 약 +53°입니다. **경통을 어느 쪽으로 기울이고 돌려도 거의 같아야** 지자기 축이 몸체 축과 맞는 것입니다(`board_config.h`의 `IMU_MAG_TO_BODY_*`). 자세에 따라 크게 바뀌면 축 매핑이 틀린 것입니다.
- 보정값(`Calib`)이 자세 추정에 들어가는 값입니다. 보정 계수는 4Calibration에서 `Apply`한 값입니다.

```
*Att.Est.      Static   *Health
>CF      Std.R 0.0012   Hz 10.0 avg10s  9.98
 EKF     Std.P 0.0008   MAIN  24300 LP 100000
 Acc     Std.Y 0.0450   DISP  21800
Roll     +1.50000 deg   GPS    650
Pitch    -30.2500 deg   IMU   1250 NET   900
Yaw      +351.500 deg   EST    180 AST  4000
```
- **Att.Estimator**: 지금 쓰는 자세 추정기 하나의 값만 봅니다.
  - 2~4번째 줄은 추정기 목록입니다. **다이얼을 돌리면 쓰는 추정기가 바로 바뀝니다**(5Settings의 `Att filter`와 같은 값). 클릭하면 나가고, 바뀌었으면 그때 저장합니다.
    - `CF`: 상보필터(τ = 1 s). `EKF`: 확장 칼만 필터([ATTITUDE_EKF.md](ATTITUDE_EKF.md)). `Acc`: 가속도만으로 구한 기울기(거르지 않음, 비교용).
    - 세 추정기는 늘 같이 돌고, 고른 것이 지향·극축 정렬에 쓰입니다.
  - 제목 줄은 `Att.Est.`이고, 오른쪽 `Static` / `Moving`: 정지 감지 상태입니다. RA 모터가 멈춰 있고 경통이 1초 동안 가만히 있으면 `Static`이 되고, CF·EKF가 정지 모드로 바뀝니다([ATTITUDE_EKF.md](ATTITUDE_EKF.md) 4절). 추적 중에는 항상 `Moving`입니다.
  - 목록 오른쪽 `Std.R` / `Std.P` / `Std.Y`는 고른 추정기의 Roll / Pitch / Yaw를 최근 50프레임(5초) 이동 창으로 잰 표준편차[°]입니다. 값이 얼마나 흔들리는지 보여 주고, 추정기를 바꾸면 창을 새로 채웁니다. Yaw가 없으면 `---`.
  - 5~7번째 줄은 Roll / Pitch / Yaw 값이고, 오른쪽 끝이 단위(`deg`)입니다.
  - **Yaw**는 경통 광축의 방위[°]입니다. 진북에서 동쪽으로 0~360이고, 자북 방위에 5Settings의 `Mag decl`을 더한 값입니다(DES-ATT-02, DES-MAG-03).
    - Roll/Pitch 필터(CF, EKF)와 따로 돕니다. 고른 추정기의 Roll/Pitch로 수평을 잡고, 자이로로 따라가며 지자기 방위로 천천히(τ 2 s, `Static`이면 10 s) 끌어당깁니다. `Acc`는 지자기 방위를 그대로 씁니다.
    - 방위를 못 구하면 값 대신 까닭이 나옵니다: `no mag`(지자기 값이 0), `no mag cal`(4Calibration → Mag를 아직 안 함), `axis vertical`(광축이 거의 수직이라 방위가 없음), `waiting...`(아직 첫 값 전). 예: `Yaw      no mag cal`.
- **Health**: 2번째 줄은 설정 주기와 **실제로 잰 주기**(최근 10초, 100프레임의 시작 시각으로 구한 평균 Hz)입니다. 나머지는 구간별 실행 시간[µs]입니다.
  - `LP`: 한 루프 전체(일 + 남는 시간). `MAIN`: 일하는 부분. `DISP`: OLED. `GPS`, `IMU`: 센서 읽기. `EST`: 자세 추정. `AST`: 마지막 천체 계산.
  - `NET`: 원격 UI(Wi-Fi) 시간입니다. 화면을 폰으로 보내는 시간과, 다음 프레임까지 기다리는 동안 5 ms마다 HTTP·WebSocket을 처리한 시간을 합칩니다. 폰이 데이터를 받지 않으면(화면 꺼짐, 백그라운드) 그 프레임은 보내지 않고 건너뛰며, 3초 넘게 이어지면 연결을 끊습니다(폰 페이지가 다시 붙음). 원격 UI를 끈 빌드에서는 0입니다.

```
*I2C Scan    3 found      *I2C Scan
0x3C SSD1306 OLED         Scanning...
0x48 unknown
0x69 ICM20948 IMU
```
- **I2C Scan**: 화면이 열려 있는 동안 메인 루프가 I2C 버스(0x08~0x77)에 빈 쓰기를 보내 ACK가 오는 주소를 모읍니다. 열자마자 한 번, 그 뒤 `I2C_SCAN_PERIOD_MS`(2 s)마다 다시 훑습니다(한 번에 몇 ms). 열린 첫 프레임은 `Scanning...`입니다.
- 왼쪽은 7비트 주소, 오른쪽은 아는 부품 이름입니다(`sensors/i2c_devices.h`의 `i2cDeviceName`). 모르는 주소는 `unknown`이고, 알게 되면 그 표에 이름을 더합니다.
- 아는 주소: `0x3C` SSD1306 OLED, `0x69` ICM20948(AD0 high), `0x68` ICM20948(AD0 low), `0x0C` AK09916(ICM20948 안의 지자기, bypass 모드일 때만 보임). GPS는 UART라 나오지 않습니다.
- 6개가 넘으면 다이얼로 스크롤합니다. 16개까지 담고, 더 있으면 `more...`(SDA가 눌려 붙은 버스처럼 모든 주소가 답하는 경우).

### 4Calibration — 보정 (DES-CAL)
```
*4Calibration
>Gyro Bias
 Accel 6-pos
 Mag
 Back
```
세 보정 모두 화면에 있는 동안 모터를 멈추고, 결과를 보여 준 뒤 `Apply`를 골라야 적용·저장합니다. 나가거나 `Discard`를 고르면 이전 값이 남습니다.

**Gyro Bias** (DES-CAL-03): 1초 안정 대기 뒤 30초(300개) 동안 축별 평균과 표준편차를 잽니다.
```
*Gyro Calib              *Gyro Calib              *Gyro Calib
Keep still  0/30 s       Measuring 15/30 s        Apply?  new      old
Wx    +0.50000 dps       bWx   +0.50000 dps       Wx +0.50000 +0.48000
Wy    -0.25000 dps       bWy   -0.25000 dps       Wy -0.25000 -0.30000
Wz    +0.12500 dps       bWz   +0.12500 dps       Wz +0.12500 +0.10000
                         sd 0.010 0.000 0.000     sd 0.010 0.000 0.000
>Cancel                  >Cancel                  >Apply   Discard
```
측정 중 충격(DES-CAL-02: |ω|가 평균에서 2 °/s, |a|가 0.5 m/s² 넘게 벗어남, `CAL_SHOCK_*`)이 나면 `Shock detected.`와 `Retry`/`Quit`를 보여 줍니다.

**Accel 6-pos** (DES-CAL-04~06): X+, X−, Y+, Y−, Z+, Z− 순서로 그 축을 위로 향하게 둡니다. 자세가 맞으면(그 축 0.8 g 넘게, 나머지 0.35 g 안) 1초 기다린 뒤 5초 잽니다.
```
*Accel Calib             *Accel Calib
Step 1/6 Ax +9.8         Apply?  new      old
Ax    +9.80665 mpss      Ax +0.12000 +0.10000     ← 바이어스(m/s²) 새 값, 쓰던 값
Ay    +0.00000 mpss      Ay -0.08000 +0.00000
Az    +0.10000 mpss      Az +0.25000 +0.20000
Turn to Ax +9.8, hold    s1.0100 0.9900 1.0200    ← 배율 X Y Z
>Cancel                  >Apply   Discard
```
- 결과 화면은 축마다 **왼쪽에 새로 잰 바이어스, 오른쪽에 지금 쓰는 값**을 보여 주므로 `Apply` 전에 비교할 수 있습니다(자이로도 같음). 값이 커서 8자를 넘으면 소수 자릿수를 줄입니다.
- 자이로 보정 화면과 같은 배치입니다: 2번째 줄 상태, 3~5번째 줄 축별 값, 6번째 줄 보조 정보, 7번째 줄 선택.

**Mag** (DES-MAG-01): 지자기 hard iron 오프셋을 구 맞춤(4개: 오프셋 3, 자기장 크기)으로 구합니다. 경통(또는 센서)을 모든 방향으로 천천히 돌리고 `Done`을 누릅니다.
```
*Mag Calib               *Mag Calib
Turn all ways   23 s     Apply?  new      old
Mx  +23.4 span 88.0      Ox +12.0000 +0.00000     ← 오프셋(µT) 새 값, 쓰던 값
My  -41.2 span 21.5<     Oy -30.0000 +0.00000
Mz   +5.0 span 90.1      Oz +5.00000 +0.00000
n  230                   R  45.0 uT rms  0.8      ← 자기장 크기, 맞춤 잔차
>Done   Cancel           >Apply   Discard
```
- 매 프레임(10 Hz) 원시값을 더해 가며 4×4 정규방정식만 누적합니다(샘플을 저장하지 않음). `span`은 축별 최댓값 − 최솟값이고, 30 µT보다 작으면 끝에 `<`가 붙습니다.
- 10초(100개)를 넘고 세 축 모두 30 µT 넘게 돌렸으면 6번째 줄에 `ready, Done`이 나옵니다. 그 전에 `Done`을 누르면 `Keep turning` 또는 `Turn more`를 보여 주고 계속 잽니다.
- 실패: 맞춤이 안 됨(한 평면으로만 돌림, `Bad fit`), 자기장 크기가 15~100 µT 밖(`Field odd`), 잔차가 크기의 15% 넘음(`Noisy fit`). `Retry` / `Quit`.
- `Apply`는 오프셋을 저장하고 축 배율은 1로 되돌립니다(구 맞춤은 배율을 구하지 않음). 이후 모든 지자기 값은 `(m − 오프셋)`입니다.
- 제안 순서: 경통에 달기 전에 센서를 손에 들고 크게 돌려 한 번, 단 뒤 RA·Dec 두 축을 끝까지 돌려 다시 한 번(가대·경통의 철이 만드는 오프셋).
- 단계 안내는 칩에 인쇄된 화살표가 아니라 **화면 값 기준**입니다(`Ax +9.8`, `Ax -9.8`, `Ay +9.8` …). 경통 좌표의 X축은 칩 X축과 부호가 반대라서, `Ax +9.8` 단계는 칩의 X 화살표가 아래를 향합니다.
- 6번째 줄은 `Turn to Ax +9.8, hold` → `Hold still...` → `Measuring 3/5 s`로 바뀝니다. 충격이 나거나 자세가 흐트러지면 **그 단계만** 다시 하고 `Moved! Redo Ax +9.8`을 보여 줍니다.
- 배율이 0.9~1.1, |바이어스|가 1 m/s² 안이 아니면 `Bad result. Retry`와 `Retry`/`Quit`입니다.
- 경통에 붙인 채로는 6방향을 만들기 어려우므로 IMU를 떼어 평평한 곳에서 하고 같은 방향으로 다시 붙입니다.

### 5Settings — 설정 (DES-CFG-05)
정보 2줄 + 항목 10개를 6줄 창으로 봅니다.
```
*5Settings
Flash: loaded           ← loaded / saved / SAVE FAILED / defaults
RAduty   +187.5 PWM     ← 항성시 속도에 해당하는 RA 듀티 (0 = 보정 전)
>RAduty = RRcmd         ← 지금 RRcmd 값을 RAduty로 정하고 저장
 Location >
 Time >
 Motor dir Normal       ← 클릭하면 Normal ↔ Reverse (배선 방향)
 Guide tol  1.00 deg    ← 클릭하면 편집 (0.1° 단위, 0.1~20°)
 Att filter CF          ← 클릭하면 CF → EKF → Acc (지향에 쓸 자세 추정기, Att.Estimator에서도 고름)
 Mag decl  -8.5 deg     ← 자편각(동편 +), 클릭하면 편집 (0.1° 단위, ±30°). 한국은 약 −8~−9°
 Save                   ← 지금 값들을 저장
 Reset defaults         ← 클릭하면 'Reset? click again', 한 번 더 누르면 기본값으로 되돌리고 저장 (돌리면 취소)
 Back
```
- 저장하는 값과 형식은 `src/config/settings.h`(DES-CFG-02, 03). 플래시에는 ESP8266 `EEPROM` 라이브러리로 256 B를 씁니다.
- **언제 쓰는가**: `Save`, `RAduty = RRcmd`, `Reset defaults`, 보정 `Apply`, Location의 `Save`, Time의 `Set clock`(UTC 오프셋 때문)과 `Bar clock`, 그리고 직전 GPS 위치 자동 저장(아래). 저장된 내용과 같으면 쓰지 않습니다.
- UI는 요청 플래그만 세우고, 메인 루프가 UI 다음에 `app::serviceRequests`로 씁니다. 그래서 `Flash: saved`는 한 프레임 뒤에 나옵니다.
- Motor dir, Guide tol, Att filter, Mag decl은 바로 쓰이고, 전원을 꺼도 남기려면 `Save`를 누릅니다.

**Location** (DES-LOC-01~03)
```
*Location               *Lat step 0.1           ← 편집 중: 지금 고치는 자리
In use: GPS             In use: GPS
>Mode Auto               Mode Manual
 Lat   +0.0000 deg      *Lat  +37.5000 deg
 Lon   +0.0000 deg       Lon +126.9780 deg
 Alt      0 m            Alt     40 m
 Copy GPS fix            Copy GPS fix
 Save                   ← 스크롤
 Back
```
- `Mode`: `Auto`는 GPS fix → 직전 GPS → 수동 값 순서, `Manual`은 수동 값만 씁니다. `In use`는 지금 쓰는 출처입니다.
- 값 줄을 클릭하면 큰 자리부터 고칩니다(위도 10°, 1°, 0.1° … 0.0001°, 경도 100°부터, 고도 1000 m부터). 클릭할 때마다 다음 자리로, 마지막 자리 다음 클릭에서 끝납니다. 값을 하나라도 고치면 수동 값이 "있음"이 됩니다.
- `Copy GPS fix`: 지금 GPS fix를 수동 값으로 복사합니다(fix가 없으면 `(none)`).
- **직전 GPS 위치**(DES-LOC-02): fix(2D·3D 모두, 위성 4개 이상, HDOP 2.0 이하)가 30초 유지되면, 저장된 값이 없거나 1 km 넘게 옮겨졌을 때 위치와 날짜를 저장합니다. 전원을 켤 때마다 최대 한 번입니다.

**Time** (DES-LOC-04)
```
*Time (local)
In use GPS 21:00:08     ← 지금 쓰는 시각을 지역 시각으로
>Year   2026
 Month  11
 Day    21
 Hour   21
 Minute  0
 Second  0              ← 스크롤
 UTC +09:00             ← 15분 단위, -12:00 ~ +14:00
 Set clock  (set)       ← 클릭하면 위 값으로 수동 시각을 맞춤
 Bar clock UTC          ← 클릭: 상태바 시각 UTC <-> Local (바로 저장)
 Back
```
- 값을 클릭해서 고치고(월·일·시·분·초는 한 바퀴 돌아감), `Set clock`을 누르면 지역 시각 − UTC 오프셋을 수동 시각으로 씁니다. 날짜가 그 달에 없으면(2월 31일) 그 달 마지막 날로 맞춥니다.
- 수동 시각은 `millis()`로 흘러가고 저장하지 않습니다. GPS 시각이나 폰 시각이 있으면 그것을 씁니다. UTC 오프셋은 저장합니다.
- 들어올 때 시각이 있으면 지금 시각으로 칸을 채웁니다.

### 6RA Speed — 적경 축 모터 수동 구동
```
*6RA Speed
>RRcmd    0.00000PWM    ← 클릭하면 편집 모드 (*Set RA Speed, 다이얼 한 칸 = 1)
 RRate    0.00000DPS    ← 보정된 자이로로 잰 실제 회전 속도
 Quit
 ROL    0.00000  DEG
 LAT N 37.566500DEG     ← 지금 쓰는 위치의 위도
 PIT    0.00000  DEG
```
RRcmd를 편집하면 추적이 꺼집니다. 별을 따라가는 RRcmd를 찾아 5Settings의 `RAduty = RRcmd`로 저장합니다(DES-MOT-01).

### Sleep
OLED를 끕니다(SSD1306 display off). 폰 원격 UI에는 상태바만 남은 빈 화면이 계속 갑니다. 버튼을 누르면 화면을 켜고 메인 메뉴로 돌아갑니다.

## 7. 설계와 현재 코드의 차이

| 항목 | 설계 | 현재 코드 |
|---|---|---|
| 방위(dAZ), 지향 방법 A | DES-PA-02, DES-PNT-01, 03: 지자기 방위 | 지자기(DES-MAG) 전이라 `--- no mag`. 지향은 늘 방법 B(중력), 정렬 확인 전에는 `?` |
| 정렬 OK | DES-PA-04: 고도와 방위 | 고도만 |
| Calibration | Gyro, Accel, Mag | Mag는 구 맞춤 hard iron만(soft iron 없음) |
| Magneto | DES-MAG-03: 방위 HEAD | 원시·보정값과 `|M|`, Dip. 방위는 Att.Estimator의 Y 줄 |
| Att.Estimator | DES-ATT-03: Yaw | 같음. 방위가 없으면 까닭 표시 |
| 숫자 서식 | `%9.4f` | 대부분 `%10.5f` |

## 8. 이후 구조 구상 (`Arduino/archive/ws/menu_display.h`, 미완성)

`switch` 문 하나에 몰려 있던 메뉴 로직을 `MenuDisplay` 클래스로 옮기려던 초안입니다. 지금의 `Screen` 클래스 구조(10절)가 이 구상을 이어받았습니다.

## 9. UI의 변천

1. `archive/ws/gps_imu_oled_button.cpp`: 버튼 하나로 GPS → IMU → EST → PERFORM 페이지를 차례로 넘김
2. `archive/ws/menu.ino`, `app/app.ino`: 로터리 + 버튼 기반 메뉴, 상태바/제목줄/내용 영역 레이아웃 정립
3. `src/ui/`: `Screen` 클래스와 화면 스택. PC 테스트와 시뮬레이터가 같은 코드를 씀
4. v0.2.0: 쓰는 순서대로 메뉴 재구성(DES-UI-01), 보정·위치·극축 정렬·안내 화면 추가

## 10. 코드 구조

| 파일 | 역할 |
|---|---|
| `src/ui/frame.h` | 한 화면 분량(8줄×22바이트) 버퍼. `set(row, fmt, ...)`은 줄 너비를 넘으면 잘라내고 `overflow`를 켬(테스트가 확인) |
| `src/ui/screen.h` | `Screen` 인터페이스(`onEnter`/`onRotate`/`onClick`/`tick`/`render`) |
| `src/ui/screen_manager.*` | 화면 스택(push = 들어가기, pop = 나가기), 커서 깜박임, 매 프레임 `motor_inhibit` 초기화 |
| `src/ui/screens/widgets.h` | `MenuCursor`(메뉴 선택·스크롤), `PageCursor`(정보 줄 + 항목 화면의 스크롤), `Choice`(한 줄 두 선택지), `PageScreen`(정보 줄 + 항목 화면의 기반, `renderPage`) |
| `src/ui/screens/*` | 화면 클래스: `menu`, `status`(GPS..Health, Sleep), `ra_speed`, `calibration`(`CalibScreen<Calib>` 기반의 자이로·가속도 보정), `polar_align`, `target`(1Target 메뉴, Target), `settings`(Settings, Location, Time). `ui/screens.h`가 모두 include |
| `src/ui/simplegoto_ui.*` | 화면들을 묶은 `SimpleGoToUi`와 상태바. 메인 루프는 프레임마다 `ui.step(회전량, 클릭, ctx, frame)`만 호출 |
| `src/app/app_state.h` | 앱 전체 상태. `Telemetry`(측정·계산값, 메인 루프가 매 프레임 채움. `gps`, `obs`(쓰는 위치·시각), `moon`, `target`, `scope`, `imu`, `power`, `health`로 묶음), `UiState`(UI가 바꾸는 값: 저장하는 설정 `cfg`(`config::Settings` 한 벌), RA 속도 명령, 추적, 수동·폰 시계, 모터 정지·화면 끄기, 저장 요청) |
| `src/app/core.h` | 메인 루프 한 프레임(`app::Core`: `begin`, `step`, `finish`). `app.ino`는 하드웨어 값을 `FrameInput`에 채워 넘기고, 시뮬레이터는 가짜 센서 값으로 똑같이 함 |
| `src/app/boot_text.h` | 부팅 화면 문구(`app.ino`와 시뮬레이터가 같이 씀) |
| `src/app/loop_logic.h` | 메인 루프의 순수 로직(`correctImu`, `updateLocationTime`, `updateAstro`, `motorCommand`). `app.ino`와 시뮬레이터가 같이 씀 |
| `src/estimation/calibration.*` | 충격 감지, 자이로 30초 보정, 가속도 6방향 보정 |
| `src/location/location.*` | 위치 출처 고르기, 거리, 직전 GPS 기록 |
| `src/app/sky.h` | 천체 계산 결과를 `Telemetry`로(달, 추적 대상), 경통 지향, 북극성 |
| `src/app/tracking.h` | 추적 정책: 속도(항성/달), 방향(남반구, 배선 반전), 모터 duty |
| `src/config/settings.*` | 저장할 설정 구조체, 직렬화(little endian), CRC-32, 범위 검사, `SettingsStore` 인터페이스와 PC용 `RamSettingsStore` |
| `src/app/settings_binding.h` | 부팅 때 설정을 `UiState::cfg`로 읽기(`loadSettings`), UI의 저장·초기화 요청 처리(`serviceRequests`) |
| `src/config/eeprom_store.h` | 보드 전용 `EepromSettingsStore`(ESP8266 `EEPROM`) |

메인 루프 한 바퀴: 센서 읽기(`app.ino`) → `core.step`: `correctImu`(보정값 적용) → 자세 추정 → `updateLocationTime`(위치·시각 출처) → `updateAstro`(1초마다 천체, 매 프레임 경통 지향) → `ui.step` → (화면 표시) → `core.finish`: 설정 저장 요청 처리 → `motorCommand`(추적, 모터 정지).

UI 코드는 하드웨어에 의존하지 않아서 PC에서도 빌드됩니다. 단위 테스트(`Arduino/test/test_ui.cpp`)와 UI 시뮬레이터가 같은 코드를 씁니다.

화면을 추가하려면 `Screen`을 상속한 클래스를 만들고, `SimpleGoToUi`에 멤버로 넣은 뒤 메뉴 항목에 연결하면 됩니다.
