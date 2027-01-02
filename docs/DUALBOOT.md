# Oasis 1 직접 듀얼 부트 선택기 (실험적)

English: [DUALBOOT.en.md](DUALBOOT.en.md)

## 범위와 상태

이 문서는 Kindle Oasis 1(8세대, 코드네임 `duet`, 펌웨어 5.16.2.1.1)에서 진행한 직접 듀얼 부트 선택기 실험을 설명합니다. 기존 diag raw 슬롯에 Linux 6.12 선택기 커널을 넣고, 5초 터치 메뉴로 Android 17과 순정 KindleOS를 선택합니다. 참고 소스는 [boot/selector/](../boot/selector/README.md)에 있습니다.

- **공개 릴리스/설치 경로에는 포함되지 않습니다.** `Android17-Duet.sh`와 v17.0.0 릴리스는 여전히 순정 커널에서 핸드오프하는 기존 방식을 사용합니다. 이 선택기는 개발 기기의 로컬 Android 17 BYOD 이미지와 로컬 preinit rootfs로 실기 검증했으며, 공개 트리에는 설치 스크립트나 이미지가 없습니다.
- **부트 영역을 기록합니다.** diag raw 슬롯과 `boot1`의 U-Boot 환경을 수정하고, `boot0`는 U-Boot의 IDME 임시 업데이트 경로를 통해서만 건드립니다. 세 영역 모두 백업이 필수입니다.
- **Wi-Fi SSH 복구가 항상 가능한 것은 아닙니다.** 선택기 커널이 `/init` 실행 전에 멈추거나 panic하면 초기 IDME 보호와 Wi-Fi/SSH가 모두 동작하지 않습니다. 이 경우 물리적 부트 영역 복구 수단이 필요합니다.

## 슬롯 배치

| 위치 | 내용 | 이 작업에서 변경 |
|---|---|---|
| raw user `0x041000` | 순정 KindleOS 커널 `Linux-3.0.35-lab126` | 아니오 |
| raw user `0x0E41000` (14 MiB diag 슬롯) | 선택기 커널 + 내장 initramfs (Android 17 커널 포함) | 예, 백업 후 |
| raw user `0x3F000..0x403FF` | U-Boot IDME 임시 업데이트 영역 (5 KiB) | 예, 선택기가 기록/삭제 |
| `boot0` `0x5E000..0x5F3FF` | IDME 블록, `+0x1000`에 bootmode | U-Boot가 임시 업데이트를 소비할 때만 |
| `boot1` `0x30000..0x303FF` | 1024바이트 U-Boot 저장 환경 | 예, 단계별 기록 |
| `0x2000000` 이후 파티션 | KindleOS rootfs와 사용자 저장소 FAT | 아니오 |

선택기 이미지는 `zImage + imx6sl-duet.dtb`를 payload로 갖는 비압축 legacy ARM uImage이며 load/entry 주소는 `0x82000000`입니다. 순정 부트로더는 `bootm` 인자가 `0x01000000` 미만이면 raw user에서 14 MiB를 `0x80800000`으로 읽습니다. `0x82000000`에 두면 `0x80008000`부터 전개되는 커널/DTB와 원본 복사 영역이 겹치지 않습니다.

## 부팅 흐름

정상 부팅의 U-Boot `bootcmd`는 `run bootcmd_FB; bootm 0xE41000; bootm 0x41000`입니다. 첫 명령은 순정 SBIOS/FBIOS 초기화를 유지하고, 두 번째가 선택기를 부팅하며, 세 번째가 선택기 uImage 로드 실패 시 순정 커널로 돌아가는 fallback입니다.

1. 선택기 커널은 강제 내장 cmdline과 내장 initramfs로 시작합니다. `/init` 초기에는 EPDC, Wi-Fi, 메뉴보다 먼저 IDME 임시 영역에 `bootmode=diags`를 기록해 비상 보호를 걸어 둡니다.
2. bootmenu가 성공하면 선택 결과를 사용자 저장소 FAT의 `/kus/boot-last`에 저장합니다. Android 17 선택(또는 Android 17 강조 상태에서 타임아웃)이면 init이 최대 절전 마커/이미지를 검증해 유효하면 resume하고, 아니면 마커를 지운 뒤 임시 업데이트를 지우고 일반 Android 경로로 갑니다. KindleOS를 고르면 최대 절전 마커/스왑 파일을 폐기합니다.
3. 일반 Android 17 경로에서는 기존 preinit이 EPDC, Wi-Fi(로컬 rootfs에 자격증명이 있는 경우), SSH를 준비하고 `system.img`, `vendor.img`, `data.img`를 매핑한 뒤 같은 커널 부팅 안에서 Android init으로 넘어갑니다. 공개 레이아웃 `/kus/android17`을 사용하고, 없으면 기존 `/kus/android11`을 사용합니다.
4. 순정 KindleOS를 고르면 `diags` 임시 보호를 유지(또는 재설정)한 채 `reboot(2)`로 재부팅합니다. U-Boot가 임시 블록을 소비하고 `bootcmd_diags`(`idme bootmode main; bootm 0x41000`)로 순정 커널을 실행합니다.
5. 메뉴나 디스플레이가 실패하면 init이 초기 보호를 유지한 채 재부팅해 `bootcmd_diags`로 순정 KindleOS에 복귀하며, 사용자 저장소의 최대 절전 상태도 폐기합니다.

### 선택 메뉴 동작

- 두 이미지는 1072x1448, 8비트 luma, 1088바이트 stride입니다. 왼쪽 절반(`x < 536`)은 Android 17, 오른쪽 절반(`x >= 536`)은 KindleOS입니다.
- 강조 항목은 `/kus/boot-last`에서 읽습니다. 없음/읽기 실패/손상/알 수 없는 값은 Android 17로 처리합니다. 타이머는 첫 이미지 표시 후 5초입니다.
- 터치 장치는 고정 이벤트 번호 대신 evdev 이름(`cyttsp4`)으로 찾습니다. 메뉴가 열릴 때 이미 눌린 터치는 놓을 때까지 무시해 이전 터치가 오선택을 일으키지 않게 합니다.
- 새 접촉은 좌표가 포함된 첫 프레임에서 즉시 선택하며, 이미 강조된 항목도 즉시 확정합니다. 기존 접촉의 이동은 다시 선택하지 않습니다.
- "5초 후 자동 부팅" 줄 아래에 조명 밝기 바처럼 10칸 세그먼트로 남은 5초를 표시합니다. 처음 전체 화면 GC16 갱신에 순수 검정으로 채워진 10칸을 포함하고, 0.5초 간격으로 한 칸씩 빠른 A2 부분 EPDC 업데이트로 순수 흰색까지 지웁니다(이 패널의 A2 파형은 흑/백 전용이며, 마지막 칸도 5초 타임아웃 전에 지워집니다). 업데이트가 실패하면 로그만 남기고 정적 메뉴 이미지로 계속 진행합니다.
- 결과는 `/tmp/boot-choice`에 원자적으로 기록됩니다. 메뉴 오류 시 비정상 종료하고 init이 KindleOS fallback을 수행합니다.

### U-Boot 환경 단계

저장 환경 블록은 CRC32와 1020바이트 `key=value` 문자열입니다. 유효한 저장 블록은 내장 환경과 병합되지 않고 전체를 대체하므로, 752바이트 기본 환경 전체를 기준으로 두 부트 명령만 치환합니다.

| 단계 | `bootcmd` | `bootcmd_diags` | 목적 |
|---|---|---|---|
| sleep 확인 | `run bootcmd_FB; sleep 8; bootm 0x41000` | `run bootcmd_FB; bootm 0xE41000` | 저장 환경이 실제 적용되는지 확인 |
| A | `run bootcmd_FB; bootm 0x41000` | `run bootcmd_FB; idme bootmode main; bootm 0xE41000` | 선택기 일회성 검증, 평상시는 순정 유지 |
| B | `run bootcmd_FB; bootm 0x41000` | `run bootcmd_FB; idme bootmode main; bootm 0x41000` | diag 경로의 bootmode 복원과 순정 부팅 확인 |
| C | `run bootcmd_FB; bootm 0xE41000; bootm 0x41000` | `run bootcmd_FB; idme bootmode main; bootm 0x41000` | 최종 선택기 우선 부팅 |

### 최대 절전(swsusp) resume

최대 절전에서 깨어날 때도 선택기 메뉴는 표시됩니다. Android 17을 선택하거나
5초 타임아웃이 지나면 사용자 저장소 FAT의 `/kus/hib-state` 마커를 확인하고,
KindleOS를 선택하면 마커와 `hib.swap`을 지운 뒤 순정으로 부팅합니다.

- `hib-state`는 작은 `key=value` 마커입니다(`version=1`, `os=android17`,
  `kernel_id=<uname -r>|<uname -v>`, `swap_path=hib.swap`,
  `swap_bytes=268435456`, `generation`, `state=armed`). 임시 파일에 쓰고
  rename/sync하는 방식으로 원자적으로 기록합니다.
- `hib.swap`은 FAT의 256 MiB 파일입니다. 빌드 설정과 cmdline 게이트는
  `CONFIG_HIBERNATION`, `CONFIG_SWAP`, `CONFIG_HIBERNATION_COMP_LZO`,
  `CONFIG_CRYPTO_LZO`, `CONFIG_PM_WAKELOCKS`, `hibernate=nocompress`,
  `imx2_wdt.timeout=128`을 요구합니다.
- 유효한 마커이면 selector는 정확한 kernel ID, 스왑 파일 크기, swsusp 헤더
  (`S1SUSPEND` 매직과 원래 `SWAPSPACE2` 시그니처)를 확인하고 IDME 임시 영역을
  지운 뒤 `hibmap`으로 스왑 파일을 `/dev/mmcblk1p4` 위의 dm-linear 장치로
  매핑합니다(루프 장치 금지). 마커를 지우고 FAT를 unmount한 뒤, 메모리 복원
  전에 Wi-Fi 펌웨어/네트워크를 초기화해 복원된 Android 드라이버의 하드웨어
  상태와 SSH를 유지하고 dm 장치를 `/sys/power/resume`에 기록합니다.
- resume이 성공하면 복원된 Android 태스크가 이어서 dm 매핑·스왑 파일·wake
  lock을 정리하고 `hib-refresh`로 전체 EPDC 업데이트를 요청해 selector 메뉴
  대신 복원된 framebuffer를 화면에 표시합니다. 이어서 `wifi-recover`가 먼저
  Android Wi-Fi를 비활성화해 복원 시점의 netdev를 해제한 뒤 `2198000.mmc`
  SDIO 호스트(sdhci-esdhc-imx)를 power-cycle하고 정확한 펌웨어 이름을 제공,
  Android Wi-Fi를 다시 켜서 주소를 기다리고 스캔이 BSSID를 반환하는지
  확인합니다(스캔 실패 시 Android Wi-Fi 토글 1회 재시도). 그래도 Android가
  재연결하지 않을 때만 preinit wpa_supplicant로 fallback합니다. 전원 차단
  전에 비활성화하지 않으면 복원된 wificond/wpa_supplicant/framework가 사라진
  netdev를 붙잡아 수동 Wi-Fi 토글 전까지 스캔이 동작하지 않을 수 있습니다.
  resume 호출이 반환되면 selector init이
  매핑을 제거하고 마커/스왑 파일을 폐기한 뒤 일반 Android cold boot로
  이어갑니다. 잘못된 마커, 커널
  불일치, 파일 부재, 헤더 손상도 같은 방식으로 거부됩니다.
- 루트 테스트 헬퍼(selector/Android initramfs 셸, 예: Wi-Fi SSH):
  `/bin/duet-hib hibernate shutdown|reboot`, `/bin/duet-hib discard`.
  로그는 `/tmp/duet-hib.log`와 `/dev/kmsg`의 `SEL: HIB:` 접두사로 남습니다.
  `hib.swap`은 메모리 내용이므로 기기 밖으로 복사하거나 커밋하지 마세요.
  순정 KindleOS에서 수동 정리 시 `device-tools.sh discard-hib --dir
  <마운트된 사용자 저장소>`를 사용합니다.

## 안전 게이트와 검증 결과

실기 검증은 쓰기 전 백업, 단계별 게이트, Wi-Fi SSH와 해시 readback으로 진행했습니다.

| 게이트 | 확인 내용 | 결과 |
|---|---|---|
| 0 | 깨끗한 순정 부팅, `boot0`·`boot1`·user 앞 32 MiB·14 MiB diag 슬롯 백업과 SHA 일치 | 통과 |
| 1 | 로컬 도구/메뉴/파형, 호스트 로직 테스트, IDME dry-run 바이트 diff | 통과 |
| 2 | 선택기 커널 빌드, 설정 게이트, 크기/주소/CRC 게이트, 핸드오프 사전 검증 | 통과 |
| 3 | diag 슬롯 기록, 정확한 길이 readback SHA와 `mkimage -l` CRC 확인 | 통과 |
| 4 | IDME 무변경 업데이트, sleep 환경, Stage A/B/C, 메뉴 경로, 손상된 `boot-last`, 실패 fallback | 통과 |

실기 최종 상태는 diag 슬롯의 선택기 readback 일치, `boot1` Stage C 환경, `boot0` 원본 해시 유지, IDME 임시 영역 0, `boot-last=android17`, Android 17 부팅과 SSH 접속 가능이었습니다. 초기 검증은 개발 기기의 로컬 preinit/디버그 rootfs와 로컬 Android 17 이미지로 수행했고, 공개 소스에서는 경로를 공개 레이아웃에 맞게 조정했습니다.

직접 U-Boot 부팅에서 PMIC EPDC VCOM 값이 0으로 남아 패널이 흐려지는 문제도 확인해, selector init이 BYOD `/etc/epdc-vcom`을 읽어 VCOM 레벨을 기록하도록 수정했고 실기에서 순정 KindleOS와 같은 값이 설정되는 것을 확인했습니다.

직접 selector 부팅은 순정 KindleOS가 하는 충전기 레지스터 설정도 건너뜁니다. 6.12 충전기 드라이버는 `CHG_CNFG_04`(`CHG_CV_PRM`)를 PMIC 기본값인 index 14(3.95 V)로 남겨 두어 충전기가 done/Full을 보고해도 배터리가 63% 부근에서 멈췄습니다. selector init이 이제 순정 WHISKY 충전기 레지스터(4.2 V CV, 4.1 V JEITA, 133 mA CC, 6시간 fast-charge timer, 20분/50 mA top-off, 500 mA 입력 제한, low-power mode)를 적용하고 충전 상태 머신을 재시작합니다. 실기에서 배터리는 63%에서 100%까지 충전됐습니다.

공개 저장소의 `boot/selector/` 소스와 로컬 전용 입력으로 다시 빌드한 이미지로도 같은 절차를 실기에서 재현했습니다. `device-tools.sh`로 백업·diag 슬롯 기록·readback 검증·Stage A 일회성 부팅·KindleOS 복귀·Stage C 최종 부팅을 수행했고, `boot-last=kindleos` 경로로 KindleOS 선택과 재진입도 확인했습니다. 각 단계에서 `boot0` 원본 해시 유지, IDME 임시 영역 0, `boot1` 환경 해시 일치, Android 17 부팅과 Wi-Fi SSH 접속을 확인했습니다.

### 최대 절전 검증 결과 (2027-01-02)

최종 selector `ff908dbb4dff17e0b0bd8788aeee60f619c051781869c14bfe1f2d96e17cece3`
(13,818,905 bytes), rootfs `2bf7c2cbc6e9213aabfc16976a24ec3b62d010ba9bccf723f2aedb6a49f50944`를
동일 입력으로 두 번 빌드해 동일 해시를 확인했습니다. 호스트 메뉴/최대 절전 테스트,
57개 심볼 설정 게이트, Stage A 일회성 부팅, Stage C 최종 부팅과 최대 절전 resume이
모두 통과했고 VCOM은 `0x64=0x1c`, `0xb4=0x01`로 유지됐습니다.

selector init은 부팅 중 `/sys/devices/platform/soc/soc:busfreq/enable`에 `0`을 써서
imx6sl busfreq low mode를 막고(clock high 유지), `sys.boot_completed` 후 `1`로 되돌려
기본 절전 동작으로 복귀합니다. 이 커널의 GPT clocksource가 부팅 시 고정한 66 MHz와
busfreq low mode의 실제 clock(12 MHz)이 어긋나 커널/Android 시간(sleep, 5초 메뉴
카운트다운, bootanim)이 몇 배로 늘어지는 문제를 피하기 위한 것입니다. Oasis 1 실측
콜드부팅은 trigger→launcher 292~327초에서 171~173초, trigger→`sys.boot_completed`
320~348초에서 188.5~191.0초로 줄었고, 5초 메뉴 카운트다운도 실제 약 5초가 됐습니다
(`SEL: BOOT: busfreq hold/restored` 로그). 부팅 후 기본 low mode로 돌아가면 커널
시간 왜곡은 다시 나타나므로, 근본 수정은 timer/clock-tree 커널 패치로 별도 진행해야
합니다.

| 검증 | 결과 |
|---|---|
| 마커/헤더 검증, 커널 ID 불일치, 구버전/손상 마커, 스왑 크기/헤더 오류, KindleOS 선택 분기 | 호스트 테스트 통과 (`tests/test_bootmenu.c`, `tests/test_hib.sh`) |
| Stage A 일회성 최종 이미지 | Android 17 부팅, boot0 원본, env-A, IDME 임시 영역 0, boot-last `android17` |
| Stage C 최종 상태 | env-C, diag 슬롯 해시 일치, boot0 원본, IDME 임시 영역 0 |
| 충전 설정 복원 | 순정 WHISKY CV/충전기 레지스터 적용 및 상태 머신 재시작으로 배터리 63%→100% 충전; selector 로그에서 매 부팅마다 PMIC 기본값이 덮어써지는 것 확인, 최종 상태 100% top-off |
| 10칸 카운트다운 바 | 초기 GC16 프레임에 순수 검정 10칸 표시; A2 부분 소거 10회를 500 ms 간격으로 발행(각 235~272 ms), 마지막 칸도 5초 타임아웃 전에 완료 |
| 최대 절전 resume(`duet-hib hibernate reboot`) | 복원 전 proof 파일 유지; selector가 `hib.swap`을 dm-linear로 매핑하고 마커/FAT 정리 후 resume; 헬퍼가 dm/스왑/마커 제거, EPDC 전체 갱신, Android Wi-Fi 비활성화 후 `2198000.mmc` power-cycle, Wi-Fi 재활성화·재연결 및 스캔 결과 검증, SSH 복구; 부트 해시 유지 |
| Wi-Fi 복구 순서(최종 selector) | resume 로그: SDIO power-cycle 전에 Android Wi-Fi 비활성화 확인, `2198000.mmc` rebind 성공(0.9초), Android Wi-Fi 재활성화, 주소 획득, `cmd wifi start-scan`이 BSSID 반환(`android wifi scan ok`), resume 후 약 46초에 cleanup 완료; proof 파일 유지, 수동 Wi-Fi 토글 불필요, 부트 해시·VCOM·배터리 유지 |
| resume 성능/상태 | CPU 996 MHz, governor ondemand, busfreq enabled, 복원된 Android 반응 정상(사용자 확인) |
| 이미지가 있는 상태에서 KindleOS 선택 | 메뉴에서 KindleOS 선택 후 마커/스왑 폐기, 순정 부팅(`bootmode main`, 임시 영역 0), 다음 Android 부팅은 proof 파일 없는 cold boot |
| resume 실패 fallback | 실기에서 강제 실패 시 커널 오류 로그 후 dm 매핑 제거, 마커/스왑 폐기, Android cold boot로 진행해 부트 루프 없음 |
| 실제 `hibernate shutdown` + 전원 버튼 | 전원 꺼짐 확인 후 전원 인가, selector 메뉴 5초 후 resume으로 proof 복원, Android Wi-Fi/SSH 복구, 해시 유지 |

충전기·카운트다운 바·Wi-Fi 복구 수정 후 selector를 Stage A 일회성 부팅,
Stock KindleOS 복귀, Stage C 최종 부팅과 최대 절전 경로(`duet-hib hibernate
reboot`)로 다시 검증했습니다. 256 MiB FAT 스왑 파일을 dm-linear로 매핑해
저장된 Android 이미지를 resume하고 dm 매핑/스왑/마커를 정리한 뒤 EPDC 전체
갱신, SDIO 호스트 power-cycle 전 Android Wi-Fi 비활성화, Wi-Fi 재활성화와
스캔 결과 검증까지 완료했습니다. proof 파일이 유지됐고 수동 Wi-Fi 토글 없이
SSH가 복구됐으며 부트 해시·VCOM·배터리 상태는 그대로였고 FAT 상태 로그는
`duet-hib discard`로 제거했습니다.

최대 절전 이미지는 약 192 MB를 약 0.26초에 읽었고, resume 후 체감 지연은 주로
EPDC 전체 갱신(~1초), 안전한 Wi-Fi 호스트 재초기화·재활성화 및 스캔 검증(~39초,
최종 검증에서 cleanup 완료까지 약 46초), 기존의 selector 직접 부팅 wall-clock
지연입니다. 256 MiB `hib.swap`과 `hib-state` 마커는
resume/폐기 후 제거되어 최종 상태에 남아 있지 않았고, `boot-last=android17`과
`/mnt/us/duet-boot-backup`의 원본 매니페스트도 다시 확인했습니다.

## 공개 소스로 듀얼부트 재현하기

아래 순서는 공개 저장소의 `boot/selector/device-tools.sh`와 빌드 산출물(`selector-uImage.bin`, `env-A.bin`, `env-C.bin`, `boot0.bin` 백업)을 사용합니다. 기기 노드는 커널에 따라 다르므로 반드시 확인합니다: 순정 KindleOS 3.0.35는 `/dev/mmcblk0`, `/dev/mmcblk0boot0`, `/dev/mmcblk0boot1`; selector/Android 6.12는 `/dev/mmcblk1`, `/dev/mmcblk1boot0`, `/dev/mmcblk1boot1`입니다. 모든 명령은 root 및 충전기 연결 상태에서 실행합니다.

1. **백업 (순정 KindleOS):**
   ```sh
   sh device-tools.sh backup --user-dev /dev/mmcblk0 \
     --boot0-dev /dev/mmcblk0boot0 --boot1-dev /dev/mmcblk0boot1 \
     --outdir /mnt/us/duet-boot-backup
   ```
   새 디렉터리를 사용하고, `MANIFEST.sha256`을 확인한 뒤 백업을 기기 외부에도 보관합니다. 기존 백업이 있으면 스크립트는 덮어쓰지 않고 중단합니다.
2. **선택기 uImage를 diag 슬롯에 기록:**
   ```sh
   sh device-tools.sh write-selector --user-dev /dev/mmcblk0 \
     selector-uImage.bin --expected-sha256 <selector-uImage-sha256>
   ```
   기록 직후 정확한 길이로 readback SHA를 검증합니다.
3. **Stage A (일회성 검증):**
   ```sh
   sh device-tools.sh write-env --boot1-dev /dev/mmcblk0boot1 \
     env-A.bin --expected-sha256 <env-A-sha256>
   /usr/sbin/idme -d --bootmode diags
   sync
   reboot
   ```
   선택기가 한 번 부팅해 Android 17로 이어지는지 확인합니다. Android에서 재부팅하면 Stage A의 `bootcmd`가 순정 KindleOS로 돌아갑니다. 돌아온 뒤 `verify-selector`/`verify-env`로 슬롯과 환경을 다시 확인합니다.
4. **Stage C (최종):**
   ```sh
   sh device-tools.sh write-env --boot1-dev /dev/mmcblk0boot1 \
     env-C.bin --expected-sha256 <env-C-sha256>
   reboot
   ```
   선택기가 기본 경로로 뜨고 Android 17이 자동 부팅되는지, `boot-last=android17`, IDME 임시 영역 0, `boot0` 원래 해시인지 확인합니다. KindleOS 선택은 `boot-last`를 `kindleos`로 두고 재부팅해 `bootcmd_diags` 경로를 검증합니다.
5. **최대 절전 resume (선택, Stage C):**
   selector/Android 루트 셸에서 `/bin/duet-hib hibernate reboot`(자동 테스트:
   재부팅 후 선택기가 저장된 Android 상태를 resume) 또는
   `/bin/duet-hib hibernate shutdown`(실제 전원 끄기 후 전원 인가)을
   실행합니다. selector 로그의 `SEL: HIB: resuming`, 복원된 태스크의 정리,
   `/kus/hib.swap`·`/kus/hib-state` 제거, IDME 임시 영역 0, `boot0`/`boot1`
   해시 유지를 확인합니다. 유효한 마커에서 KindleOS를 선택하면 상태를
   폐기하고 순정으로 부팅해야 하며, 다음 Android 부팅은 cold boot여야 합니다.
   손상된 이미지에서는 선택기가 거부 로그를 남기고 정리한 뒤 Android cold
   boot로 넘어가야 합니다. `hib.swap` 생성 전 FAT 여유 공간이 256 MiB
   이상이어야 합니다.
6. **복구:**
   ```sh
   sh device-tools.sh restore-boot1 --boot1-dev /dev/mmcblk0boot1 boot1.bin
   sh device-tools.sh restore-diag --user-dev /dev/mmcblk0 diag-slot.bin
   ```
   각 스크립트는 백업 크기와 SHA-256을 먼저 확인하고 기록 후 readback을 검증합니다. `boot0`는 자동 복구하지 않으며, 필요한 경우에만 문서의 복구 절차와 원본 백업으로 별도 복원합니다.

## 복구와 남은 위험

| 실패 | 동작/복구 |
|---|---|
| uImage 로드/CRC 실패 | U-Boot가 다음 `bootm 0x41000`을 실행해 순정 KindleOS 부팅 |
| `/init` 이후 메뉴/화면/터치 실패 | 초기 IDME 보호 유지, 재부팅 시 `bootcmd_diags`로 순정 복귀 |
| Android 부팅 실패 | 재설정 시 선택기로 복귀, KindleOS 선택 또는 5초 초과 |
| KindleOS 선택 | `bootcmd_diags`가 bootmode를 `main`으로 되돌려 다음 전원 인가 때 다시 선택기 표시; 최대 절전 마커/스왑 파일은 폐기 |
| `boot-last` 없음/손상 | Android 17 기본 선택 후 다음 메뉴 완료 시 재기록 |
| 최대 절전 마커 손상/커널 불일치/스왑 파일 없음/헤더 손상 | 마커와 스왑 파일을 폐기하고 일반 Android cold boot로 진행 |
| 최대 절전 resume 실패 | selector가 dm 매핑을 제거하고 마커/스왑을 폐기한 뒤 Android cold boot로 진행, 부트 루프 없음 |
| 다른 커널에서 만든 최대 절전 이미지 | `kernel_id` 검사에서 거부하고 폐기 |
| `/init` 전 선택기 커널 hang | 초기 보호와 SSH 불가, 물리적 부트 영역 복구만 가능 |

백업은 기기 사용자 저장소와 기기 외부의 개인 보관소에 유지합니다. `boot1`만 복원하면 U-Boot가 내장 순정 환경으로 돌아가고, 14 MiB diag 슬롯을 복원하면 이전 `Linux-4.9-gondor` 이미지로 돌아갑니다.

## 공개 트리 경계

공개 저장소에는 선택기 소스와 문서만 있습니다. 다음은 포함하지 않으며 커밋하면 안 됩니다.

- 패널 웨이브폼, Broadcom Wi-Fi/Bluetooth 펌웨어/NVRAM/HCD, Wi-Fi 자격증명, SSH 호스트/인증 키
- `boot0`, `boot1`, raw user 백업, 이전 diag 슬롯, 생성된 initramfs/rootfs, 빌드된 uImage
- 최대 절전 `hib.swap` 이미지(기기 메모리 내용 포함), `hib-state` 마커, `duet-hib.log` 등 메모리 이미지/로그
- 기기 시리얼/MAC, 사설 네트워크 이름/주소, 사용자의 Android `system.img`/`vendor.img`/`data.img`

공개 `init.selector`는 개인 Wi-Fi 자동 연결 블록을 제거한 버전이며, Wi-Fi SSH 복구를 쓰려면 사용자가 자신의 로컬 rootfs에 `wpa_supplicant`, `wpa_cli`, `dropbear`, `wpa.conf`, authorized keys를 넣어야 합니다. 공개 v17.0.0 릴리스에는 이런 자격증명이 없습니다.

## 실기에서 확인한 구현 함정

1. **순정 `idme`는 `-d`가 필요합니다.** 이 펌웨어에서 `/usr/sbin/idme --bootmode diags`는 usage만 출력하고 rc=0으로 끝나며 쓰지 않습니다. 실제 명령은 `/usr/sbin/idme -d --bootmode diags`입니다.
2. **IDME helper는 커널 3.0.35에서도 실행돼야 합니다.** glibc 2.35 정적 바이너리는 `FATAL: kernel too old`로 중단됩니다. `idme-set-bootmode`/`idme-clear-update`는 musl 정적 도구로 빌드해 순정 KindleOS와 선택기 양쪽에서 동작합니다.
3. **핸드오프 모듈은 8 MiB 초과 커널을 거부합니다.** 내장 initramfs가 포함된 선택기 uImage는 이 한도를 넘으므로, 사전 검증은 같은 설정에서 내장 initramfs만 뺀 테스트 커널과 외부 테스트 initrd로 수행했고 실제 U-Boot `bootm` 경로는 Stage A에서 검증했습니다.
4. **uImage는 디스크와 RAM 창을 동시에 만족해야 합니다.** 14 MiB diag 슬롯은 `0x1C41000`에서 끝나 `0x2000000`의 파티션 1 앞에 있고, 전개된 `Image`+DTB는 `0x82000000` load 주소 앞에서 끝나야 합니다. 빌드 게이트가 두 조건과 uImage 헤더/데이터 CRC를 확인합니다.
5. **직접 부팅에 미해결 지연이 있습니다.** U-Boot가 선택기를 직접 부팅한 실측에서 재부팅 명령부터 SSH 포트 열림까지가 선택기 내부 커널 시간보다 훨씬 길었습니다(약 150–200초 vs 커널 시작→핸드오프 약 26초). 선택적 스플래시 이미지를 제거해도 변화가 없었고 원인은 아직 찾지 못했습니다.

6. **직접 부팅에서는 EPDC VCOM 캘리브레이션이 빠집니다.** 기존 handoff 경로는 KindleOS가 PMIC에 설정해 둔 VCOM 전압을 이어받지만, U-Boot에서 selector를 직접 부팅하면 PMIC VCOM 코드가 0으로 남아 화면이 흐려집니다. selector init은 BYOD `/etc/epdc-vcom`(stock KindleOS의 `max77696-vcom` regulator microvolts ÷ 9985, 0..511)을 읽어 EPDVCOM(0x64)/EPDVCOMR(0xb4 bit0)을 기록해야 합니다. 이 값은 기기별 데이터이므로 공개 저장소에 넣지 않습니다.
7. **최대 절전은 같은 커널과 dm-linear 매핑이 필요합니다.** 마커에 selector 커널의 release+version을 기록하므로 다른 커널(예: 순정 핸드오프 런처로 부팅한 Android)에서 만든 이미지는 거부됩니다. FAT 스왑 파일은 루프 장치가 아니라 raw user 파티션 위의 dm-linear로 매핑해야 하고, `/sys/power/resume` 전에 FAT를 unmount해야 합니다. 쓰기/복원 커널을 일치시키고 긴 resume 중 watchdog 리셋을 막기 위해 강제 cmdline에 `hibernate=nocompress`와 `imx2_wdt.timeout=128`을 유지합니다.
8. **FAT 스왑 파일 크기를 읽어서 재지 마세요.** busybox `wc -c < hib.swap`은 256 MiB 파일 전체를 읽어 page cache에 넣고, 새 resume 부팅에서 남은 메모리가 부족해 `swsusp` 이미지 로드가 `-ENOMEM`으로 실패합니다. 헬퍼는 `stat -c %s`를 사용합니다. 또한 `/sys/power/resume` 전에 Wi-Fi 하드웨어/펌웨어를 초기화하고 resume 후 전체 EPDC 업데이트를 요청해야 하며, 그렇지 않으면 복원된 Android가 실행 중이어도 화면이 메뉴에 멈추고 SSH가 끊깁니다.
9. **직접 selector 부팅에서는 충전기 설정도 복원해야 합니다.** 순정 KindleOS는 MAX77696 충전기를 설정합니다(WHISKY/Oasis 1: 133 mA CC, 4.2 V CV, 4.1 V JEITA, 6시간 fast-charge timer, 20분/50 mA top-off, 500 mA input limit, CHG low-power mode). PMIC 전원 기본값은 CHG_CV_PRM이 index 14(3.95 V)로 남아 충전기가 done/Full을 보고해도 배터리가 63% 부근(실측 약 3.99 V)에서 멈춥니다. selector init이 메뉴 전에 순정 충전기 레지스터를 기록하고 충전 상태 머신을 재시작합니다. 이는 기기별 캘리브레이션이 아닌 보드 공통 설정입니다.

## 후속 항목

- 직접 부팅 wall-clock 지연을 U-Boot 로드/CRC/압축 해제/진입 단계별로 측정해 줄입니다.
- 최종 메뉴에서 실제 손가락 터치 1회와 Android 전원 끄기/켜기를 육안 확인합니다. 자동 검증은 uinput 터치, 타임아웃, 손상된 `boot-last` 경로를 다룹니다.
- 선택기 커널/initramfs를 바꿀 때마다 Stage A 일회성 검증을 거치고, Stage C 상태에서 선택기 슬롯을 바로 덮어쓰지 않습니다.
- 최대 절전 진입은 현재 루트 셸 헬퍼(`duet-hib`)이며 Android 전원 메뉴/시스템 서비스가 아닙니다. Android 측 진입 트리거와 resume 후 정리 서비스는 별도 기능으로 추가해야 합니다. 256 MiB FAT 스왑 파일을 위한 여유 공간이 필요하고 성공/폐기 후 삭제됩니다.
- 공개 설치 기능으로 만들려면 BYOD 데이터를 설치/부팅 시 추출하는 흐름과 이미지 제공 방식을 별도로 설계합니다.

## 소스와 빌드

구현은 [boot/selector/](../boot/selector/README.md)에 있습니다. `build-tools.sh`는 호스트 테스트와 정적 도구를 빌드하고, `build-selector.sh`는 rootfs·커널·uImage와 설정/메모리 게이트를 실행하며, `make-env.py`는 로컬 `boot0` 백업에서 각 단계 환경을 만듭니다. 공개 Android 17 런처 빌드는 [docs/BUILD.md](BUILD.md), `scripts/local-a17/a17-launcher-public.sh`를 참고하세요. 기기에서 수정하기 전에 백업과 게이트를 먼저 재현해야 합니다.

`build-selector.sh`는 기본적으로 `SOURCE_DATE_EPOCH=0`, `KBUILD_BUILD_USER=builder`, `KBUILD_BUILD_HOST=kindle-oasis-build`, `KBUILD_BUILD_VERSION=1`을 사용하고, rootfs mtime 정규화·`cpio --reproducible`·출력 디렉터리 기준 상대 `CONFIG_INITRAMFS_SOURCE`·mkimage 타임스탬프 고정으로 재현 가능하게 빌드합니다. 서로 다른 작업 경로에서 같은 입력과 툴체인으로 두 번 새로 빌드했을 때 `rootfs.cpio.gz`와 `selector-uImage.bin`이 비트 단위로 동일했습니다. 타임스탬프나 빌드 식별자를 바꾸려면 `SOURCE_DATE_EPOCH` 또는 `KBUILD_BUILD_*`를 지정하세요.
