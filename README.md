# kindle-oasis-android

Kindle Oasis 1(8세대, 2016, 코드네임 `duet`, 펌웨어 5.16.2.1.1)에서 Android 11(AOSP 11)을 부팅하는 비공식 개인 포트입니다.

> **이미 탈옥된 기기를 전제로 합니다.** Winterbreak, LanguageBreak(또는 동등한 `sh_integration` 기반 탈옥) 등으로 이미 탈옥되어 `documents/`의 스크립트를 서재에서 실행할 수 있는 Kindle Oasis 1이어야 합니다. 이 저장소는 탈옥 도구나 탈옥 방법을 포함하지 않습니다. Amazon, Google, RIDI, LineageOS와 무관한 개인 프로젝트이며, 사용 책임은 각자에게 있습니다.

English: [README.en.md](README.en.md)

최신 정식 릴리스: [v1.3.0](https://github.com/saya6k/kindle-oasis-android/releases/tag/v1.3.0) (pre-release: [v1.3.1](https://github.com/saya6k/kindle-oasis-android/releases/tag/v1.3.1) — 잠자기 중 본체 만충 뒤 커버 5 V 승압이 꺼지지 않던 문제 수정 및 REAGL 스캔 속도 개선, `Android11-Duet.sh`만 교체; 같은 커널 수정으로 Android 17 실기기 검증 완료, Android 11 별도 부팅 확인 전). v1.3.0은 실기기 부팅과 겹침 시험을 마친 정식 릴리스입니다. 자체 구현 REAGL을 균형(기본) 모드에 넣고, 빠른 모드에 4단계 회색 파형(DU4)을 추가했습니다. 화면 갱신이 겹칠 때 파형이 날아가던 문제와 `fb_info` 잠금 멈칫거림을 고쳤고, 커버→본체 충전 제어(PMIC GPIO1)와 저전압 공급, 본체 기준 배터리 잔량 표시(잠자기 화면 포함)를 바로잡았습니다. v1.2.x에서 올리는 경우 `documents/Android11-Duet.sh`와 `android11/vendor.img`를 함께 바꾸세요. v1.2.2에서는 잠자는 동안의 배터리 소모를 순정 수준으로 줄였고(Android 17 실측 약 2.1 mA, 순정 2.0 mA), v1.2.1에서는 충전기를 뽑은 뒤에도 표시등이 남던 문제를 고쳤습니다. v1.2.0에서는 터치 칩 재우기, 움직일 때만 읽는 회전 센서, 잔상 정리, 메모리 확보를 가져왔습니다. v1.1.2에서 본체 배터리 충전 전류를 순정과 같은 133 mA로 낮췄습니다. v1.1.1에서는 Android가 연료계 설정을 망가뜨리던 문제를 고쳤고, v1.1.0에서 커널을 Linux 6.12.123으로 옮겼습니다(deep 잠자기, 전원 버튼·커버 깨우기).

**v1.1.0·v1.1.1 사용자는 v1.1.2 이상으로 올리세요.** 두 버전은 본체 배터리를 순정(133 mA)보다 센 466 mA 설정으로 충전해 배터리 수명에 좋지 않습니다. v1.1.2는 `documents/Android11-Duet.sh`만 바꾸면 되고, v1.2.0은 `system.img`와 `vendor.img`도 함께 바꿔야 합니다. 그 전까지는 KindleOS에서 충전하세요.

> v1.0.1 이전 릴리스는 Linux 4.9.337로 빌드되었고, 그 소스는 [v1.0.1 태그](https://github.com/saya6k/kindle-oasis-android/tree/v1.0.1)에 있습니다.

## 공개 릴리스에 대해

이 저장소의 **공개 빌드**는 라이선스 문제가 없는 구성만 담았습니다.

- 순정 Amazon 스플래시 이미지·폰트·잠자기 그림은 포함하지 않습니다.
- Broadcom Wi-Fi/Bluetooth 펌웨어·NVRAM·HCD는 포함하지 않습니다.
- Android 로봇 아이콘(Google 상표)은 사용하지 않습니다.
- 재배포가 허용되지 않는 서드파티 앱은 빼고 자체 E-Ink 홈 `DuetHome`(Apache-2.0)과 AOSP `Browser2`(브라우저)를 포함했습니다.
  - Readblio: PolyForm Strict 1.0.0(재배포 금지)이라 제외
  - Dropship: 재배포 가능한 공개 라이선스가 확인되지 않아 제외
  - EinkBro: GPLv3라 공개 이미지에서는 제외(필요하면 각자 정당하게 취득한 APK를 설치)
- 기기 고유 데이터(펌웨어, 패널 웨이브폼, MAC, 저장소 배치, 스플래시 등)는 **BYOD** 방식으로 실행 시점에 사용자의 순정 KindleOS에서 읽습니다. 자세한 내용은 [docs/BYOD.md](docs/BYOD.md)를 보세요.

## 설치

### 준비물

- Kindle Oasis 1(8세대, `duet`), 순정 펌웨어 `5.16.2.1.1`
- **이미 탈옥된 기기** (Winterbreak 등. 탈옥은 이 저장소에서 제공하지 않음)
- 컴퓨터와 USB 케이블, 사용자 영역에 약 2.6 GiB의 여유 공간
- 릴리스 파일: `Android11-Duet.sh`, `system.img.gz`, `vendor.img.gz`, `data.img.gz`, `SHA256SUMS`

### 설치 절차

1. 릴리스 페이지에서 파일을 내려받고 `SHA256SUMS`로 검증합니다.
2. 압축을 풉니다.
   - Windows: 7-Zip 등으로 `.gz` 해제
   - macOS/Linux: `gzip -d system.img.gz vendor.img.gz data.img.gz`
3. Kindle을 컴퓨터에 USB로 연결했을 때 보이는 사용자 저장소 루트에 `android11/` 폴더를 만들고 다음 세 파일을 넣습니다.
   - `android11/system.img`
   - `android11/vendor.img`
   - `android11/data.img` (빈 데이터 이미지. 기존 Android 데이터를 유지하려면 기존 `data.img`를 그대로 두세요)
4. `Android11-Duet.sh`를 Kindle의 `documents/` 폴더에 복사합니다.
5. 안전하게 제거한 뒤 **USB 케이블을 뽑습니다.** 충전기는 꽂아 둔 채로 부팅할 수 있습니다. (컴퓨터에 USB로 연결된 상태는 런처가 거부합니다.)
6. Kindle 서재에서 **Android 11 Oasis** 항목을 엽니다(스크립트 실행). 첫 부팅은 1~3분 정도 걸립니다.
7. Android에서 KindleOS로 돌아가려면 전원 버튼을 길게 눌러 **다시 시작**하거나 전원을 끄면 됩니다. 부트로더/파티션은 변경하지 않습니다.

### 공개 빌드의 동작

- 부팅 화면: 우리가 직접 그린 기어 아이콘 + `AOSP` + `Android 11 · Linux 6.12.123-duet`(v1.0.1은 `Linux 4.9.337-duet+`) + RIDI 스타일 5원 로딩 애니메이션(흰 바탕). 순정 Amazon 스플래시를 쓰고 싶으면 아래 "BYOD 스플래시"를 참고하세요.
- 전원 버튼 길게 누르기: Android 10 스타일의 우측 세로 흰 패널(`전원 끄기` / `다시 시작`), 배경 스크림·애니메이션·GC16 깜박임 없음.
- E-Ink UI: 상단 상태 바 숨김, 하단 5버튼 내비게이션 바는 아래쪽 스와이프로만 표시, 빠른 설정 패널, 전면 조명 0~24, 파일 앱 애니메이션/스크림 제거 등.
- 공개 런처에는 사전 Wi-Fi/SSH(순정 루트 라이브러리·Wi-Fi 자격증명·SSH 키 포함)가 들어 있지 않습니다. Android 자체 Wi-Fi 설정을 사용하세요. 부팅 후 셸이 필요하면 각자 빌드에서 `scripts/local-a11/a11-launcher.sh`(개발용)를 참고하세요.
- 앱은 AOSP 기본 앱과 자체 E-Ink 홈 `DuetHome`, `Browser2`, `KindleKeyboard`만 포함합니다. 서드파티 앱 설치는 각자 라이선스를 지켜 진행하세요.

### BYOD 스플래시 (선택)

순정 Kindle 스플래시 위에 우리 오버레이(AOSP 기어/문구/원)를 합성해 쓰려면, 자기 KindleOS에서 `/opt/amazon/low_level_screens/splash.png`를 직접 추출한 뒤 컴퓨터에서 생성합니다.

```bash
python3 scripts/local-a11/byod-splash/apply_aosp_splash_patch.py \
  --stock-splash splash.png --out-dir out
```

`out/boot-splash.raw`와 `out/boot-dots.raw`를 Kindle의 `android11/` 폴더에 넣으면 다음 부팅부터 공개 런처가 그 파일을 우선 사용합니다. (순정 이미지는 저장소/릴리스에 포함되지 않습니다.)

## BYOD가 읽는 것

공개 런처의 도우미(`boot/devicedata`)가 순정 KindleOS에서 실행되며 다음을 읽어 initramfs에 넣습니다.

- Wi-Fi/Bluetooth 펌웨어·NVRAM·HCD: `/opt/brcm_4343w/...`
- 패널 웨이브폼: `/proc/eink/...`
- eMMC/FAT 배치, ATAG(MAC/보드 등)
- 선택 파일: `android11/boot-splash.raw`, `android11/boot-dots.raw`(스플래시), `android11/wpa.conf` 등은 공개 런처에서 사용하지 않습니다.

Android 부팅 시 펌웨어는 `/vendor/firmware`에 bind mount되어 커널의 brcmfmac/Bluetooth가 사용합니다. 자세한 내용은 [docs/BYOD.md](docs/BYOD.md).

## 빌드

AOSP 11(`RSV1.210329.107` / Android 11 기반)과 Linux 6.12.123(NXP `linux-imx` `lf-6.12.49-2.2.0` + linux-stable v6.12.123, [saya6k/linux-imx `duet-6.12.123`](https://github.com/saya6k/linux-imx/tree/duet-6.12.123))을 사용합니다. 소스 트리와 패치, 빌드 방법은 [docs/BUILD.md](docs/BUILD.md)에 있습니다. v1.3.1(pre-release) 릴리스의 산출물은 다음 해시입니다(`system.img`, `vendor.img`, `data.img`는 v1.3.0과 같음).

| 파일 | SHA-256 |
|---|---|
| `Android11-Duet.sh` | `8a504d7619adf513c91d8155c90fafd41d6ace87466b03941e0fa8b1ace17842` |
| `system.img` | `bc702e13d280c553c8b72d3e69d4dc0eb902f57223c88d300d2afc0eccea34c5` |
| `vendor.img` | `e9c0b779b4960090dae002a3e2504527a83c5db4b6bc01389deca876b6dd2fcf` |
| `data.img` | `0a567be519ddbf85b5a8a159ce558a5aa063a0dd4816b02309888881b5e59864` |

## 라이선스

- 이 저장소의 자체 코드와 문서: Apache-2.0 (`LICENSE`)
- 부트 체인(`boot/`), 커널 패치(`patches/kernel/`), 런처/preinit(`scripts/local-a11/a10-init*`, `a11-launcher*.sh`, `footprint612.py`, `splash-kver.py`, `epdc-*.c`): GPL-2.0-only
- 서드파티 구성 요소와 소스 제공: [THIRD_PARTY.md](THIRD_PARTY.md) / [THIRD_PARTY.en.md](THIRD_PARTY.en.md), 라이선스 전문은 `LICENSES/`
- 기기별 Amazon/Broadcom 자산은 저장소에 없습니다.

## 참고

- 부트 체인과 핸드오프 아이디어는 [saya6k/kindle-oasis-oreo](https://github.com/saya6k/kindle-oasis-oreo), [hbyxabc/readom](https://github.com/hbyxabc/readom)에서 이어졌습니다.
- AOSP: https://source.android.com
- Linux 6.12.123 (duet): https://github.com/saya6k/linux-imx/tree/duet-6.12.123
