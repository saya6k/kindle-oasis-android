# 빌드 노트

이 문서는 공개 릴리스 산출물(`Android11-Duet.sh`, `system.img`, `vendor.img`, `data.img`)을 만든 개발 빌드 트리의 구성을 정리한 것입니다. 일부 패치/적용 스크립트(`scripts/final-fixes/*.py`)는 개발 당시 NAS 컨테이너(`/home/builder/...`) 경로를 기준으로 작성되어 있습니다. 그대로 실행하기보다는 변경 내용을 참고해 자신의 AOSP 트리에 적용하세요.

## 1. AOSP 11 시스템·벤더 이미지

- 기준: AOSP 11 (`RSV1.210329.107` 계열, `aosp_arm` 계열 `duet-userdebug`), Android 11.0.0_r76 + LineageOS 보안 백포트 일부
- 기기 트리: `device/amazon/duet/`
- AOSP 프레임워크/앱/외부 프로젝트 변경:
  - `patches/aosp/`의 패치들
  - `scripts/final-fixes/`의 적용 스크립트들(전원 메뉴, 부팅 스플래시, 파일 앱 애니메이션, 내비게이션 바 등)
  - `device/amazon/duet/composer/`, `epdc/`, `gralloc/`, `health/`, `lights/`, `power/`, `sensors/` HAL/컴포저
  - `device/amazon/duet/apps/KindleKeyboard/` (Apache-2.0)
- 공개 빌드에서는 서드파티 APK(Readblio/Dropship/EinkBro)를 제외하고 자체 E-Ink 홈 `DuetHome`(Apache-2.0, `device/amazon/duet/apps/DuetHome/`)과 `Browser2`를 포함합니다. WebView는 AOSP `external/chromium-webview`에 LineageOS 공식 ARMv7 Chromium `159.0.8154.80` 프리빌트를 넣어 빌드했습니다(소스 제공은 `THIRD_PARTY.md` 참고).
- 빌드:

```bash
source build/envsetup.sh
lunch duet-userdebug
m -j24 systemimage vendorimage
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
truncate -s 1807745024 data.img
mke2fs -q -t ext4 -L userdata -b 4096 -m 0 -O ^metadata_csum,^64bit -F data.img
e2fsck -fn data.img
```

## 2. 커널과 런처 (`Android11-Duet.sh`)

- 커널: Linux 6.12.123, 설정 `config/linux-6.12.123-duet.config`
  - 소스: [saya6k/linux-imx `duet-6.12.123`](https://github.com/saya6k/linux-imx/tree/9cf6ca011703c616a38a9295a1d8c06bda706f56). NXP `linux-imx` `lf-6.12.49-2.2.0` 위에 linux-stable v6.12.123을 합치고 duet 커밋을 올린 트리입니다.
  - duet 변경만 보려면 `patches/kernel/linux-duet-6.12.123/`(`git format-patch` 시리즈, 적용 순서는 그 폴더의 README)를 보세요.
  - 빌드: `make O=../out-6.12 ARCH=arm CROSS_COMPILE=arm-linux-gnueabi- olddefconfig zImage dtbs` (설정 파일을 `../out-6.12/.config`로 복사한 뒤). 런처에는 8 MiB 미만의 zImage만 들어가므로 쓰지 않는 드라이버를 모두 뺀 설정입니다.
  - v1.0.1 릴리스의 Linux 4.9.337 패치·설정은 v1.0.1 태그에 남아 있습니다.
- 부트 체인: `boot/` (핸드오프 모듈, helper, devicedata; GPL-2.0-only). `devicedata.c`는 실행 중인 순정 KindleOS에서 웨이브폼, Wi-Fi/BT 펌웨어/NVRAM/HCD, ATAG, 저장소 배치를 읽어 initramfs에 추가합니다.
- 공개 런처 스크립트: `scripts/local-a11/a11-launcher-public.sh`
  - `boot/`의 helper에 Linux 커널/공개 initramfs를 패킹
  - 공개 initramfs에는 `busybox`(1.36.1, `config/busybox-1.36.1.config`, GPL-2.0-only), `epdc-test`, `epdc-splash`, `epdc-dots`, `duetloop`, 공개 기본 스플래시(`boot-splash.raw`, `boot-dots.raw`)만 포함
  - `scripts/local-a11/a10-init-public`을 preinit로 사용: 순정 라이브러리/자격증명/SSH 없이 스플래시→5원 애니메이션→Android 인계, BYOD 펌웨어로 brcmfmac 초기 로딩 후 `/firmware/image`를 `$R/vendor/firmware`에 bind mount
  - 6.12에서는 런처가 preinit의 `duet_preinit` wakelock을 빼서, Android가 화면을 끄면 스스로 deep 잠자기에 들어갑니다(전원 버튼·커버로 깨어남). Wi-Fi 펌웨어 요청 중 `.bin`/`.txt`가 아닌 것(6.12의 `.clm_blob` 등)은 건너뜁니다.
  - `scripts/local-a11/footprint612.py`: 압축 해제 단계가 건드리는 메모리 범위를 `head.S`, `.config`, `vmlinux`, `compressed/vmlinux`, `Image`, `zImage`, DTB에서 계산해 핸드오프 모듈에 넘김
  - `scripts/local-a11/splash-kver.py`: 부팅 스플래시 부제를 패킹하는 커널의 `kernel.release`로 다시 그림(Pillow, AOSP Roboto Regular 필요)
  - 기본 스플래시는 순정 이미지 없이 흰 바탕에 우리 오버레이만 합성해 생성
  - 선택: 빌드 시 자기 Kindle의 `splash.png`로 BYOD 스플래시를 만들려면 `scripts/local-a11/byod-splash/` 사용
- 빌드 실행(개발 환경 예):

```bash
cd /home/builder/k612
bash a11-launcher-public.sh
# 결과: a11-entry-public/launcher/Android11-Duet.sh
```

`a11-launcher-public.sh`는 `arm-linux-gnueabi-gcc`, `musl-gcc` 도구 모음과 `/mnt/port/boot/`의 부트 소스를 사용합니다. `$K`(`/home/builder/k49`)에는 `busybox-1.36.1/busybox`, `probe/`(`epdc-*.c`, `boot-splash-public.raw`, `boot-dots.raw`), `a10/`(`duetloop.c`, `init-public`)이, `$K612`(`/home/builder/k612`)에는 커널 트리·빌드 출력과 `footprint612.py`, `splash-kver.py`, `Roboto-Regular.ttf`(AOSP `external/roboto-fonts`)가 있어야 합니다. 경로는 자신의 빌드 환경에 맞게 조정하세요. 스크립트 안의 Python 블록에도 같은 경로가 적혀 있습니다.

## 3. BYOD 스플래시

```bash
python3 scripts/local-a11/byod-splash/apply_aosp_splash_patch.py \
  --stock-splash /path/to/your/splash.png --out-dir out
```

- `aosp-boot-overlay.png`(1072×1448 마스크)와 `aosp-boot-dots.png`(5프레임 144×28 시트)는 저장소에 포함된 우리 아트워크입니다.
- 오버레이 렌더링에는 AOSP의 Apache-2.0 Roboto 글꼴을 사용했으며 글꼴 파일 자체는 저장소에 넣지 않았습니다(`make_aosp_overlay.py` 참고).
- 생성한 `boot-splash.raw`, `boot-dots.raw`는 `android11/` 폴더에 두면 공개 런처가 실행 시 읽어 기본값을 덮어씁니다.

## 4. 공개 릴리스 체크섬 (v1.4.0)

| 파일 | SHA-256 |
|---|---|
| `Android11-Duet.sh` | `7bd9148a41c090e694ab9cb1d58c2de7863dc781e7b11be276d1723d31424ce9` |
| `system.img` | `bc702e13d280c553c8b72d3e69d4dc0eb902f57223c88d300d2afc0eccea34c5` |
| `vendor.img` | `f8b1f6801163951bd01628f286bfbe1d46f550ef4ea8dff2090151c62fc77c7c` |
| `data.img` | `0a567be519ddbf85b5a8a159ce558a5aa063a0dd4816b02309888881b5e59864` |
