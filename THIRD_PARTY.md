# 서드파티 구성 요소와 소스 제공

이 저장소와 공개 릴리스에 들어가는 서드파티 구성 요소입니다. 저장소 안 파일의 라이선스는 `LICENSE`/`LICENSES/`와 `REUSE.toml`을 따릅니다. 영어판: [THIRD_PARTY.en.md](THIRD_PARTY.en.md).

## 공개 릴리스 (`system.img`, `vendor.img`, `Android11-Duet.sh`, `data.img`)

| 구성 요소 | 버전 | 라이선스 | 소스 |
|---|---|---|---|
| Android 오픈 소스 프로젝트(AOSP) | Android 11 (`RSV1.210329.107` / Android 11 기반) | 대부분 Apache-2.0, 프로젝트별 NOTICE 기준 | https://android.googlesource.com , 저장소 `patches/`, `device/amazon/duet/`, `scripts/` |
| DuetHome | 이 프로젝트 | Apache-2.0 | `device/amazon/duet/apps/DuetHome/` |
| AOSP Browser2 | AOSP 11 | Apache-2.0 | AOSP `packages/apps/Browser2` |
| Android System WebView (Chromium) | LineageOS 공식 ARMv7 `159.0.8154.80` 프리빌트 | BSD-3-Clause 등, Blink LGPL-2.1 | Chromium 159 / LineageOS `android_external_chromium-webview`; 아래 "소스 제공" 참고 |
| SwiftShader / Subzero | AOSP 11 | Apache-2.0, Subzero NCSA | AOSP `external/swiftshader`, `patches/aosp/external-swiftshader.patch` |
| KindleKeyboard | 이 프로젝트 | Apache-2.0 | `device/amazon/duet/apps/KindleKeyboard/` |
| Linux 커널 (`zImage`) | Linux 6.12.123 (NXP `lf-6.12.49-2.2.0` + linux-stable v6.12.123) + 이 프로젝트 패치 | GPL-2.0-only | https://github.com/saya6k/linux-imx/tree/eedce280476872bfe4edf22a6ea61b29f85282c7 , `patches/kernel/linux-duet-6.12.123/`, `config/linux-6.12.123-duet.config` (v1.0.1 릴리스는 Linux 4.9.337: v1.0.1 태그의 `patches/kernel/linux-duet-4.9.337.patch`, `config/linux-4.9.337-duet.config`) |
| BusyBox | 1.36.1 (정적) | GPL-2.0-only | https://busybox.net/downloads/busybox-1.36.1.tar.bz2 , `config/busybox-1.36.1.config` |
| musl (helper 정적 링크) | musl-arm toolchain | MIT | https://musl.libc.org/ |
| SHA-256 구현 | Brad Conte | 퍼블릭 도메인 | https://github.com/B-Con/crypto-algorithms (`boot/handoff/sha256.c`) |
| 핸드오프 모듈, 로더, helper, preinit, EPDC 도구 | 이 프로젝트 | GPL-2.0-only | `boot/`, `scripts/local-a11/` |
| 부팅 스플래시 오버레이 아트워크 | 이 프로젝트 (Roboto 렌더링 포함) | Apache-2.0 | `scripts/local-a11/byod-splash/aosp-boot-overlay.png`, `aosp-boot-dots.png`; Roboto는 Apache-2.0 |
| 빈 데이터 이미지 | 이 프로젝트가 빈 디렉터리에서 생성 | Apache-2.0 | 위 `docs/BUILD.md` |

### 공개 이미지에서 제외한 것

- **Readblio**: PolyForm Strict 1.0.0(재배포 금지)이라 이미지/저장소에서 제외
- **Dropship**: 재배포 가능한 공개 라이선스가 확인되지 않아 제외
- **EinkBro**: GPLv3라 공개 이미지에서는 제외 (정당하게 취득한 APK를 각자 설치)
- **Amazon 순정 스플래시/글꼴/잠자기 그림**, **Broadcom Wi-Fi/BT 펌웨어/NVRAM/HCD**, Wi-Fi 자격증명, SSH 키, 탈옥 도구: 포함하지 않음 (BYOD로 기기에서 읽음)

## 이미지 안의 GPL/LGPL/MPL 구성 요소

AOSP 이미지에는 아래 같은 카피레프트 구성 요소가 들어 있습니다. 각 파일의 정확한 라이선스는 이미지 안 `/system/etc/NOTICE.xml.gz`(및 각 파티션의 NOTICE)에 있습니다.

| 구성 요소 | 출처 | 라이선스 | 비고 |
|---|---|---|---|
| `iptables`/`ip6tables` | AOSP `external/iptables` | GPL-2.0 | netd |
| `ip`, `ss`, `tc` | AOSP `external/iproute2` | GPL-2.0 | 네트워크 도구 |
| `e2fsck`, `mke2fs`, `blkid` 등 | AOSP `external/e2fsprogs` | GPL-2.0 (라이브러리 LGPL/BSD) | ext4 |
| `libnl` | AOSP `external/libnl` | LGPL-2.1 | Wi-Fi/네트워크 |
| `libselinux` | AOSP `external/selinux` | 프로젝트 NOTICE 기준(퍼블릭 도메인/일부 GPL 문구) | SELinux |
| `libcap` | AOSP `external/libcap` | BSD 또는 GPL-2.0 | |
| `libexif` | AOSP `external/libexif` | LGPL-2.1 | |
| libcore/ART (ojluni, OpenJDK) | AOSP `libcore`, `art` | GPL-2.0 with Classpath Exception | |
| WebView (Chromium) | LineageOS/Chromium 159 | BSD-3-Clause 등, LGPL-2.1 | 아래 소스 제공 |
| WebView 관련 정적 라이브러리 | AOSP | NOTICE 기준 | |
| 커널 (`Android11-Duet.sh`의 `zImage`) | Linux 6.12.123 + 패치 (v1.0.1은 4.9.337) | GPL-2.0-only | 커널 트리 포크 브랜치, 저장소에 패치/설정 |

## 소스 제공 (Written offer)

이 프로젝트가 배포하는 바이너리(공개 릴리스의 `system.img`, `vendor.img`, `Android11-Duet.sh`, `data.img`)에 포함된 GPL/LGPL/MPL 구성 요소의 완전한 대응 소스는 아래 방법으로 제공합니다. 이 제안은 릴리스 날짜로부터 최소 3년간 유효합니다.

1. **이 프로젝트의 변경분**: 이 저장소의 해당 소스/패치/스크립트(`device/amazon/duet/`, `boot/`, `patches/`, `scripts/`, `config/`)가 그대로 대응 소스입니다. 릴리스별 대응 소스는 그 릴리스 태그에 있습니다. v1.0.1(Linux 4.9.337)은 https://github.com/saya6k/kindle-oasis-android11/tree/v1.0.1 입니다.
2. **업스트림 소스**:
   - AOSP 11: https://android.googlesource.com (매니페스트/태그와 저장소 패치 참고)
   - Linux 6.12.123 (duet): https://github.com/saya6k/linux-imx/tree/eedce280476872bfe4edf22a6ea61b29f85282c7 (NXP https://github.com/nxp-imx/linux-imx `lf-6.12.49-2.2.0` + https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux-stable.git `v6.12.123`)
   - Linux 4.9.337 (v1.0.1 릴리스): https://cdn.kernel.org/pub/linux/kernel/v4.x/linux-4.9.337.tar.xz
   - BusyBox 1.36.1: https://busybox.net/downloads/busybox-1.36.1.tar.bz2
   - Chromium 159 / LineageOS WebView 프리빌트: Chromium 소스와 LineageOS `android_external_chromium-webview`의 해당 버전 소스. Chromium 전체 소스는 용량이 커서(수 GB) 저장소에 넣지 않았으며, 요청 시 GitHub Issues를 통해 소스 아카이브/다운로드 위치를 안내합니다.
3. **요청 방법**: 이 저장소의 GitHub Issues에 릴리스 버전과 필요한 구성 요소를 적어 요청하면, 해당 릴리스에 사용된 소스의 위치(또는 패치/아카이브)를 안내합니다.

## BYOD (저장소에 없는 기기 자산)

- Amazon KindleOS의 순정 스플래시 이미지, 글꼴, 잠자기/설정 자산, Broadcom Wi-Fi/Bluetooth 펌웨어·NVRAM·HCD, 패널 웨이브폼, 기기 MAC/ATAG/저장소 배치: 모두 사용자의 기기에서 실행 시 추출하며 저장소/릴리스에 포함하지 않습니다.
- 탈옥(Winterbreak 등)은 포함하지 않습니다.
