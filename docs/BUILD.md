# Android 17 빌드 노트

이 문서는 `android-17` 브랜치와 공개 릴리스 `v17.0.0` 산출물(`Android17-Duet.sh`, `system.img`, `vendor.img`, `data.img`)을 만든 개발 빌드 트리의 구성을 정리한 것입니다. 개발 당시 NAS 컨테이너(`/home/builder/...`) 경로를 기준으로 적은 부분은 자신의 빌드 환경에 맞게 조정하세요.

## 1. AOSP 17 시스템·벤더 이미지

- 기준: Android 17 (`CSV1.260518.019` 계열, 제품 `duet`, `duet-userdebug`, ARMv7 `cortex-a9`).
- 기기 트리: `device/amazon/duet/` (`duet.mk`, `BoardConfig.mk`, HAL: `composer/`, `epdc/`, `gralloc/`, `health/`, `lights/`, `sensors/`, 앱: `DuetHome`, `KindleKeyboard`, 오버레이·sepolicy·sleep 자산).
- AOSP 프로젝트 변경분: `patches/aosp/*.patch` (pinned AOSP 17 트리에 적용). 포함 프로젝트: `build/release`, `frameworks/av`, `frameworks/base`, `frameworks/native`, `packages/modules/Connectivity`, `packages/modules/Wifi`, `system/security`. `device/amazon/duet` 밖의 변경은 이 패치들이 전부입니다.
- WebView: Chromium `160.0.8195.60`을 소스에서 ARMv7로 빌드한 APK를 `external/chromium-webview/160.0.8195.60/arm/webview.apk`에 넣고 `build/release`의 `flag_values/cp2a/RELEASE_PACKAGE_WEBVIEW_VERSION.textproto`를 그 버전으로 지정했습니다. 빌드 인자는 `scripts/local-a17/chromium-build.sh`에 있습니다(소스 자체는 용량 때문에 저장소에 없음).
- 빌드:

```bash
source build/envsetup.sh
lunch duet-cp2a-userdebug   # 또는 해당 릴리스의 release config
m -j2 systemimage vendorimage
SIMG=out/host/linux-x86/bin/simg2img
OUT=out/target/product/duet
"$SIMG" "$OUT/system.img" "$OUT/system.raw.img"
"$SIMG" "$OUT/vendor.img" "$OUT/vendor.raw.img"
e2fsck -fy "$OUT/system.raw.img" || true; resize2fs -M "$OUT/system.raw.img"; e2fsck -fn "$OUT/system.raw.img"
e2fsck -fy "$OUT/vendor.raw.img" || true; resize2fs -M "$OUT/vendor.raw.img"; e2fsck -fn "$OUT/vendor.raw.img"
```

`vendor.img`에는 Broadcom 펌웨어가 없으며 `/vendor/firmware/README`만 들어 있습니다(실행 시 기기에서 추출해 bind mount).

### 빈 `data.img`

```bash
truncate -s 1073741824 data.img
mke2fs -q -t ext4 -L data -b 4096 -m 0 -O ^metadata_csum,^64bit -F data.img
e2fsck -fn data.img
```

## 2. 커널과 런처 (`Android17-Duet.sh`)

- 커널: Linux 6.12.123, 설정 `config/linux-6.12.123-duet.config` (HIBERNATION, USERFAULTFD, CMA 32 MiB 포함 A17 설정).
  - 소스: [saya6k/linux-imx `duet-6.12.123`](https://github.com/saya6k/linux-imx/tree/9cf6ca011703c616a38a9295a1d8c06bda706f56). NXP `linux-imx` `lf-6.12.49-2.2.0` 위에 linux-stable v6.12.123을 합치고 duet 커밋을 올린 트리입니다.
  - duet 변경만 보려면 `patches/kernel/linux-duet-6.12.123/`(`git format-patch` 시리즈, 적용 순서는 그 폴더의 README; `0002`–`0033`)를 보세요. 이 커널은 Android 11 공개 빌드와 공유합니다.
  - 빌드: `make O=../out-a17-pub ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- olddefconfig zImage dtbs` (설정 파일을 `.config`로 복사한 뒤). 런처에는 8 MiB 미만의 zImage만 들어가므로 쓰지 않는 드라이버를 모두 뺀 설정입니다.
- 부트 체인: `boot/` (핸드오프 모듈, helper, devicedata; GPL-2.0-only). `devicedata.c`는 실행 중인 순정 KindleOS에서 웨이브폼, Wi-Fi/BT 펌웨어/NVRAM/HCD, ATAG, 저장소 배치를 읽어 initramfs에 추가합니다.
- 공개 런처 스크립트: `scripts/local-a17/a17-launcher-public.sh`
  - `boot/`의 helper에 Linux 커널/공개 initramfs를 패킹, `Android17-Duet.sh` 생성
  - 공개 initramfs에는 busybox(1.36.1, `config/busybox-1.36.1.config`), `epdc-test`, `epdc-splash`, `epdc-dots`, `duetloop`, 공개 기본 스플래시(`boot-splash.raw`, `boot-dots.raw`)만 포함
  - `scripts/local-a17/a10-init-public`을 preinit로 사용: BYOD 펌웨어로 brcmfmac 초기 로딩 후 `/firmware/image`를 `$R/vendor/firmware`에 bind mount; 이미지는 `/mnt/us/android17/{system,vendor,data}.img`
  - `scripts/local-a17/splash-kver17.py`: 부팅 스플래시 부제를 `Android 17 · Linux <release>`로 그림
  - `scripts/local-a17/footprint612.py`: 압축 해제 단계가 건드리는 메모리 범위 계산
- 빌드 실행(개발 환경 예):

```bash
cd /home/builder/k612
bash a17-launcher-public.sh
# 결과: a17-entry-public/launcher/Android17-Duet.sh
```

`a17-launcher-public.sh`는 `arm-linux-gnueabi-gcc`, musl 도구 모음과 `/mnt/port/boot/`의 부트 소스, `$K`(`/home/builder/k49`)의 busybox/epdc/probe 스플래시 자산과 `$K/a10/init-public`이 필요합니다. 경로는 자신의 빌드 환경에 맞게 조정하세요.

## 3. 공개 릴리스 체크섬 (v17.0.0)

| 파일 | SHA-256 |
|---|---|
| `Android17-Duet.sh` | `1a0a4133f506c2bb1ada50c3a5729ce99b1de0eb99207d7ba56b6517ca7a9c85` |
| `system.img` | `d794e4abcef426cf675700e5f0c0e5173875389ae1a4d2dfce66b16e129d4be4` |
| `vendor.img` | `ef72f6a7f41494fe33f1e7bb869432cde40e423b2736f2129194e03d300d35e5` |
| `data.img` | `956c712d41bef86ba8e3c0c8f28e98c6ea0ad5b3228653f5711a5c580bb5b418` |
