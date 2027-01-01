# kindle-oasis-android — Android 17 (duet)

Kindle Oasis 1(8세대, 2016, 코드네임 `duet`, 펌웨어 `5.16.2.1.1`)에서 Android 17을 부팅하는 비공식 개인 포트입니다. 같은 저장소의 `main` 브랜치는 Android 11 공개 빌드이고, 이 `android-17` 브랜치가 Android 17 공개 빌드입니다.

> **이미 탈옥된 기기를 전제로 합니다.** 이 저장소는 탈옥 도구나 방법을 포함하지 않습니다. Amazon, Google, RIDI, LineageOS와 무관한 개인 프로젝트이며, 사용 책임은 각자에게 있습니다.

English: [README.en.md](README.en.md)

릴리스: [v17.0.0](https://github.com/saya6k/kindle-oasis-android/releases/tag/v17.0.0) — Android 17 첫 공개 BYOD 빌드입니다. Linux 6.12.123 커널의 imx6sl **busfreq가 기본으로 켜져** 화면이 멈춘 읽기 구간에 DDR·AHB·periph 클럭을 24 MHz로 낮춥니다. 중간 회색이 20% 이상인 만화/삽화 페이지는 자동으로 GC16으로 승격하고, 실제로 바뀐 128px 타일만 잔상 부채로 세어(회색 타일 2배) 불필요한 전체 갱신을 줄입니다. 자체 구현 REAGL(균형 모드 기본)·DU4(빠른 모드), 겹친 갱신 파형 보존, 커버→본체 충전 제어, 본체 기준 배터리 표시, 최대 절전용 드라이버 콜백을 포함합니다.

**Android 11과 나란히 설치할 수 있습니다.** Android 17은 사용자 저장소의 `android17/` 폴더와 `documents/Android17-Duet.sh`를 사용하고, Android 11은 `android11/`와 `documents/Android11-Duet.sh`를 사용합니다. 두 버전의 이미지를 서로 섞지 마세요.

## 공개 릴리스에 대해

- 순정 Amazon 스플래시 이미지·폰트·잠자기 그림은 포함하지 않습니다.
- Broadcom Wi-Fi/Bluetooth 펌웨어·NVRAM·HCD는 포함하지 않습니다. 실행 시 사용자의 KindleOS에서 읽습니다(BYOD).
- Wi-Fi 자격증명, SSH 키, 재배포가 허용되지 않는 서드파티 앱(Readblio/Dropship/EinkBro 등)은 포함하지 않습니다.
- 시스템 앱은 AOSP 기본 앱과 자체 E-Ink 홈 `DuetHome`, `Browser2`, `KindleKeyboard`만 포함합니다. WebView는 Chromium 160.0.8195.60을 소스에서 빌드해 넣었습니다(`scripts/local-a17/chromium-build.sh`).
- 패키지 서명은 공개 test-keys입니다.

## 설치

### 준비물

- Kindle Oasis 1(8세대, `duet`), 순정 펌웨어 `5.16.2.1.1`, 이미 탈옥된 기기
- 컴퓨터와 USB 케이블, 사용자 영역에 약 1.05 GiB 이상의 여유 공간(`system.img` 약 937 MiB, `vendor.img` 약 63 MiB, `data.img` 약 1 GiB)
- 릴리스 파일: `Android17-Duet.sh`, `system.img.gz`, `vendor.img.gz`, `data.img.gz`, `SHA256SUMS`

### 설치 절차

1. 릴리스 페이지에서 파일을 내려받고 `SHA256SUMS`로 검증합니다.
2. 압축을 풉니다.
   - Windows: 7-Zip 등으로 `.gz` 해제
   - macOS/Linux: `gzip -d system.img.gz vendor.img.gz data.img.gz`
3. Kindle을 컴퓨터에 USB로 연결했을 때 보이는 사용자 저장소 루트에 `android17/` 폴더를 만들고 다음 세 파일을 넣습니다.
   - `android17/system.img`
   - `android17/vendor.img`
   - `android17/data.img` (빈 데이터 이미지. 기존 Android 17 데이터를 유지하려면 기존 `data.img`를 그대로 두세요)
4. `Android17-Duet.sh`를 Kindle의 `documents/` 폴더에 복사합니다.
5. 안전하게 제거한 뒤 **USB 케이블을 뽑습니다.** 충전기는 꽂아 둔 채로 부팅할 수 있습니다. (컴퓨터에 USB로 연결된 상태는 런처가 거부합니다.)
6. Kindle 서재에서 **Android 17 Oasis** 항목을 엽니다(스크립트 실행). 첫 부팅은 1~4분 정도 걸립니다.
7. Android에서 KindleOS로 돌아가려면 전원 버튼을 길게 눌러 **다시 시작**하거나 전원을 끄면 됩니다. 부트로더/파티션은 변경하지 않습니다.

### 공개 빌드의 동작

- 부팅 화면: 직접 그린 AOSP 스플래시(`Android 17 · Linux 6.12.123-duet`)와 5원 로딩 애니메이션.
- E-Ink UI: KindleOS 식 상단 상태 바, 하단 내비게이션 바(스와이프로 표시), 퀵 패널, 전면 조명, 어두운 테마, 뒤로 가기/새로고침 버튼.
- 전원 버튼 길게 누르기: Android 10 스타일의 전원 메뉴.
- 공개 런처에는 사전 Wi-Fi/SSH 자격증명이 없습니다. Android 설정에서 직접 Wi-Fi에 연결하세요.
- 기본 홈은 `DuetHome`입니다. Readblio 등 서드파티 앱은 각자 라이선스를 지켜 설치하세요.

## BYOD가 읽는 것

공개 런처의 도우미(`boot/devicedata`)가 순정 KindleOS에서 실행되며 다음을 읽어 initramfs에 넣습니다.

- Wi-Fi/Bluetooth 펌웨어·NVRAM·HCD: `/opt/brcm_4343w/...`
- 패널 웨이브폼: `/proc/eink/...`
- eMMC/FAT 배치, ATAG(MAC/보드 등)

Android 부팅 시 펌웨어는 `/vendor/firmware`에 bind mount됩니다. 자세한 내용은 [docs/BYOD.md](docs/BYOD.md)를 참고하세요.

## 듀얼 부트 선택기 (실험적)

`android-17` 브랜치에는 diag 슬롯을 사용하는 직접 부트 선택기 소스와 문서가 추가되어 있습니다: `boot/selector/`, [docs/DUALBOOT.md](docs/DUALBOOT.md). `Android17-Duet.sh` 릴리스/설치 경로에는 포함되지 않으며, 부트 영역을 쓰고 Wi-Fi SSH 복구가 보장되지 않는 실험적 기능입니다. 사용 전 백업·Stage A 일회성 검증·복구 한계를 반드시 읽으세요. English: [docs/DUALBOOT.en.md](docs/DUALBOOT.en.md)

## 빌드와 릴리스 해시

AOSP 17과 Linux 6.12.123(NXP `linux-imx` `lf-6.12.49-2.2.0` + linux-stable v6.12.123, [saya6k/linux-imx `duet-6.12.123`](https://github.com/saya6k/linux-imx/tree/9cf6ca011703c616a38a9295a1d8c06bda706f56))을 사용합니다. 소스 트리·패치·빌드 방법은 [docs/BUILD.md](docs/BUILD.md)에 있습니다. v17.0.0 릴리스 산출물:

| 파일 | SHA-256 |
|---|---|
| `Android17-Duet.sh` | `1a0a4133f506c2bb1ada50c3a5729ce99b1de0eb99207d7ba56b6517ca7a9c85` |
| `system.img` | `d794e4abcef426cf675700e5f0c0e5173875389ae1a4d2dfce66b16e129d4be4` |
| `vendor.img` | `ef72f6a7f41494fe33f1e7bb869432cde40e423b2736f2129194e03d300d35e5` |
| `data.img` | `956c712d41bef86ba8e3c0c8f28e98c6ea0ad5b3228653f5711a5c580bb5b418` |

## 라이선스

- 이 저장소의 자체 코드와 문서: Apache-2.0 (`LICENSE`)
- 부트 체인(`boot/`), 커널 패치(`patches/kernel/`), 런처/preinit(`scripts/local-a17/a10-init*`, `a17-launcher-public.sh`, `footprint612.py`, `splash-kver17.py`, `epdc-*.c`): GPL-2.0-only
- 서드파티 구성 요소와 소스 제공: [THIRD_PARTY.md](THIRD_PARTY.md) / [THIRD_PARTY.en.md](THIRD_PARTY.en.md), 라이선스 전문은 `LICENSES/`
- 기기별 Amazon/Broadcom 자산은 저장소에 없습니다.

## 참고

- 부트 체인과 핸드오프는 [saya6k/kindle-oasis-android](https://github.com/saya6k/kindle-oasis-android)의 Android 11 공개 빌드에서 이어졌습니다.
- Linux 6.12.123 (duet): https://github.com/saya6k/linux-imx/tree/duet-6.12.123
