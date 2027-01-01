// SPDX-License-Identifier: Apache-2.0
// Native HWC 2.1 + NEON 2D Composer for Kindle Oasis (duet).
// Composes directly into gralloc.duet's EPDC luma canvas without hwc2on1adapter.
#define LOG_TAG "duet.composer"

#include "BufferFormat.h"
#include "LumaCompose.h"
#include "../gralloc/PanelOps.h"
#include "../gralloc/gralloc_priv.h"

#include <composer-hal/2.1/Composer.h>
#include <composer-hal/2.1/ComposerHal.h>
#include <hidl/HidlTransportSupport.h>
#include <binder/ProcessState.h>
#include <cutils/properties.h>
#include <hardware/fb.h>
#include <hardware/gralloc.h>
#include <linux/fb.h>
#include <log/log.h>
#include <sync/sync.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <time.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace android {
namespace hardware {
namespace graphics {
namespace composer {
namespace V2_1 {
namespace hal {
namespace {

using common::V1_0::ColorMode;
using common::V1_0::Dataspace;
using common::V1_0::Hdr;
using common::V1_0::PixelFormat;

constexpr Display kPrimaryDisplay = 1;
constexpr Config kDefaultConfig = 0;
constexpr size_t kMaxDamage = 8;

int64_t nowNs() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000000000LL + t.tv_nsec;
}

void waitAndCloseFence(int& fd) {
    if (fd < 0) return;
    int rc;
    do {
        rc = sync_wait(fd, 3000);
    } while (rc < 0 && errno == EINTR);
    close(fd);
    fd = -1;
}

struct LayerState {
    Layer id = 0;
    IComposerClient::Composition requestedType = IComposerClient::Composition::DEVICE;
    IComposerClient::Composition validatedType = IComposerClient::Composition::DEVICE;
    buffer_handle_t buffer = nullptr;
    int acquireFence = -1;
    std::vector<hwc_rect_t> surfaceDamage;
    std::vector<hwc_rect_t> visibleRegion;
    mutable std::vector<duet::Rect> clampedVisible;
    int32_t blendMode = HWC2_BLEND_MODE_PREMULTIPLIED;
    IComposerClient::Color color{0, 0, 0, 255};
    hwc_rect_t displayFrame{0, 0, 0, 0};
    hwc_frect_t sourceCrop{0.f, 0.f, 0.f, 0.f};
    float planeAlpha = 1.0f;
    int32_t transform = 0;
    uint32_t zOrder = 0;
    bool bufferChanged = true;
};

class DuetComposerHal : public ComposerHal {
  public:
    DuetComposerHal() {
        const hw_module_t* mod = nullptr;
        if (hw_get_module(GRALLOC_HARDWARE_MODULE_ID, &mod) != 0 || !mod) {
            ALOGE("failed to load gralloc.duet");
            return;
        }
        gralloc_ = reinterpret_cast<const gralloc_module_t*>(mod);
        if (framebuffer_open(mod, &fb_) != 0 || !fb_) {
            ALOGE("failed to open framebuffer device");
            return;
        }
        panel_ = duetPanelOps(fb_);
        if (panel_) {
            int w = 0, h = 0;
            uint8_t* luma = panel_->canvas(fb_, &w, &h);
            canvas_ = {luma, w, h};
        }
        blankFd_ = open("/dev/graphics/fb0", O_RDWR | O_CLOEXEC);

        int32_t hz = property_get_int32("ro.kindle.epd.vsync_hz", 15);
        hz = property_get_int32("debug.duet.vsync_hz", hz);
        if (hz < 5) hz = 5;
        if (hz > 60) hz = 60;
        vsyncPeriodNs_ = 1000000000LL / hz;

        vsyncThread_ = std::thread(&DuetComposerHal::vsyncLoop, this);
        ALOGI("native HWC 2.1 ready: %dx%d @ %d Hz (panelOps=%s)",
              canvas_.width, canvas_.height, hz, panel_ ? "yes" : "no");
    }

    ~DuetComposerHal() override {
        {
            std::lock_guard<std::mutex> lk(vsyncLock_);
            stopping_ = true;
        }
        vsyncCv_.notify_all();
        if (vsyncThread_.joinable()) vsyncThread_.join();
        {
            std::lock_guard<std::mutex> lk(lock_);
            for (auto& kv : layers_) waitAndCloseFence(kv.second.acquireFence);
            waitAndCloseFence(clientTargetFence_);
            if (fb_) framebuffer_close(fb_);
            if (blankFd_ >= 0) close(blankFd_);
        }
    }

    bool hasCapability(hwc2_capability_t) override { return false; }

    std::string dumpDebugInfo() override {
        std::lock_guard<std::mutex> lk(lock_);
        std::ostringstream os;
        os << "Kindle Oasis Native HWC 2.1 (NEON 2D)\n"
           << "  size=" << canvas_.width << "x" << canvas_.height
           << " vsync_hz=" << (1000000000LL / vsyncPeriodNs_)
           << " cpu_frames=" << cpuFrames_
           << " client_frames=" << clientFrames_
           << " unchanged_frames=" << unchangedFrames_
           << " filtered_frames=" << filteredFrames_ << "\n";
        return os.str();
    }

    void registerEventCallback(EventCallback* callback) override {
        {
            std::lock_guard<std::mutex> lk(vsyncLock_);
            callback_ = callback;
        }
        if (callback) {
            callback->onHotplug(kPrimaryDisplay, IComposerCallback::Connection::CONNECTED);
        }
    }

    void unregisterEventCallback() override {
        std::lock_guard<std::mutex> lk(vsyncLock_);
        callback_ = nullptr;
    }

    uint32_t getMaxVirtualDisplayCount() override { return 0; }

    Error createVirtualDisplay(uint32_t, uint32_t, PixelFormat*, Display*) override {
        return Error::NO_RESOURCES;
    }

    Error destroyVirtualDisplay(Display) override { return Error::BAD_DISPLAY; }

    Error createLayer(Display display, Layer* outLayer) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        Layer id = nextLayerId_++;
        LayerState st;
        st.id = id;
        layers_[id] = std::move(st);
        geometryChanged_ = true;
        *outLayer = id;
        return Error::NONE;
    }

    Error destroyLayer(Display display, Layer layer) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        auto it = layers_.find(layer);
        if (it == layers_.end()) return Error::BAD_LAYER;
        waitAndCloseFence(it->second.acquireFence);
        layers_.erase(it);
        geometryChanged_ = true;
        return Error::NONE;
    }

    Error getActiveConfig(Display display, Config* outConfig) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        *outConfig = kDefaultConfig;
        return Error::NONE;
    }

    Error getClientTargetSupport(Display display, uint32_t width, uint32_t height,
                                 PixelFormat format, Dataspace dataspace) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        if (!fb_ || int(width) != int(fb_->width) || int(height) != int(fb_->height))
            return Error::UNSUPPORTED;
        if (format != PixelFormat::RGBA_8888 && format != PixelFormat::RGBX_8888 &&
            format != PixelFormat::BGRA_8888 && format != PixelFormat::RGB_565)
            return Error::UNSUPPORTED;
        if (dataspace != Dataspace::UNKNOWN && dataspace != Dataspace::SRGB)
            return Error::UNSUPPORTED;
        return Error::NONE;
    }

    Error getColorModes(Display display, hidl_vec<ColorMode>* outModes) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        outModes->resize(1);
        (*outModes)[0] = ColorMode::NATIVE;
        return Error::NONE;
    }

    Error getDisplayAttribute(Display display, Config config,
                              IComposerClient::Attribute attribute, int32_t* outValue) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        if (config != kDefaultConfig || !fb_) return Error::BAD_CONFIG;
        switch (attribute) {
            case IComposerClient::Attribute::WIDTH:
                *outValue = int32_t(fb_->width);
                return Error::NONE;
            case IComposerClient::Attribute::HEIGHT:
                *outValue = int32_t(fb_->height);
                return Error::NONE;
            case IComposerClient::Attribute::VSYNC_PERIOD:
                *outValue = int32_t(vsyncPeriodNs_);
                return Error::NONE;
            case IComposerClient::Attribute::DPI_X:
                *outValue = int32_t(std::lround(fb_->xdpi * 1000.0f));
                return Error::NONE;
            case IComposerClient::Attribute::DPI_Y:
                *outValue = int32_t(std::lround(fb_->ydpi * 1000.0f));
                return Error::NONE;
            default:
                return Error::BAD_PARAMETER;
        }
    }

    Error getDisplayConfigs(Display display, hidl_vec<Config>* outConfigs) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        outConfigs->resize(1);
        (*outConfigs)[0] = kDefaultConfig;
        return Error::NONE;
    }

    Error getDisplayName(Display display, hidl_string* outName) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        *outName = "Kindle Oasis EPDC";
        return Error::NONE;
    }

    Error getDisplayType(Display display, IComposerClient::DisplayType* outType) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        *outType = IComposerClient::DisplayType::PHYSICAL;
        return Error::NONE;
    }

    Error getDozeSupport(Display display, bool* outSupport) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        *outSupport = false;
        return Error::NONE;
    }

    Error getHdrCapabilities(Display display, hidl_vec<Hdr>* outTypes,
                             float* outMaxLuminance, float* outMaxAverageLuminance,
                             float* outMinLuminance) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        outTypes->resize(0);
        *outMaxLuminance = 0.0f;
        *outMaxAverageLuminance = 0.0f;
        *outMinLuminance = 0.0f;
        return Error::NONE;
    }

    Error setActiveConfig(Display display, Config config) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        return config == kDefaultConfig ? Error::NONE : Error::BAD_CONFIG;
    }

    Error setColorMode(Display display, ColorMode mode) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        return mode == ColorMode::NATIVE ? Error::NONE : Error::UNSUPPORTED;
    }

    Error setPowerMode(Display display, IComposerClient::PowerMode mode) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        const bool on = (mode == IComposerClient::PowerMode::ON);
        if (on == displayOn_) return Error::NONE;
        displayOn_ = on;
        if (!on) {
            if (panel_ && fb_) panel_->sleep(fb_);
            if (blankFd_ >= 0) ioctl(blankFd_, FBIOBLANK, FB_BLANK_POWERDOWN);
        } else {
            if (blankFd_ >= 0) ioctl(blankFd_, FBIOBLANK, FB_BLANK_UNBLANK);
            canvasCurrent_ = false;
            geometryChanged_ = true;
        }
        return Error::NONE;
    }

    Error setVsyncEnabled(Display display, IComposerClient::Vsync enabled) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        {
            std::lock_guard<std::mutex> lk(vsyncLock_);
            vsyncEnabled_ = (enabled == IComposerClient::Vsync::ENABLE);
        }
        vsyncCv_.notify_all();
        return Error::NONE;
    }

    Error setColorTransform(Display display, const float*, int32_t hint) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        colorTransformIdentity_ = (hint == HAL_COLOR_TRANSFORM_IDENTITY);
        return Error::NONE;
    }

    Error setClientTarget(Display display, buffer_handle_t target, int32_t acquireFence,
                          int32_t, const std::vector<hwc_rect_t>&) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        waitAndCloseFence(clientTargetFence_);
        clientTarget_ = target;
        clientTargetFence_ = acquireFence;
        return Error::NONE;
    }

    Error setOutputBuffer(Display, buffer_handle_t, int32_t releaseFence) override {
        int fd = releaseFence;
        waitAndCloseFence(fd);
        return Error::BAD_DISPLAY;
    }

    Error validateDisplay(Display display, std::vector<Layer>* outChangedLayers,
                          std::vector<IComposerClient::Composition>* outCompositionTypes,
                          uint32_t* outDisplayRequestMask,
                          std::vector<Layer>*, std::vector<uint32_t>*) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        outChangedLayers->clear();
        outCompositionTypes->clear();
        *outDisplayRequestMask = 0;

        bool canCpu = panel_ != nullptr && colorTransformIdentity_ && !layers_.empty();
        if (canCpu) {
            for (const auto& kv : layers_) {
                duet::Layer tmp{};
                if (!toDuetLayer(kv.second, &tmp)) {
                    canCpu = false;
                    break;
                }
            }
        }
        useCpu_ = canCpu;
        for (auto& kv : layers_) {
            auto& l = kv.second;
            IComposerClient::Composition target =
                useCpu_ ? (l.requestedType == IComposerClient::Composition::SOLID_COLOR
                               ? IComposerClient::Composition::SOLID_COLOR
                               : IComposerClient::Composition::DEVICE)
                        : IComposerClient::Composition::CLIENT;
            l.validatedType = target;
            if (l.requestedType != target) {
                outChangedLayers->push_back(l.id);
                outCompositionTypes->push_back(target);
            }
        }
        return Error::NONE;
    }

    Error acceptDisplayChanges(Display display) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        for (auto& kv : layers_) kv.second.requestedType = kv.second.validatedType;
        return Error::NONE;
    }

    Error presentDisplay(Display display, int32_t* outPresentFence,
                         std::vector<Layer>* outLayers,
                         std::vector<int32_t>* outReleaseFences) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        *outPresentFence = -1;
        outLayers->clear();
        outReleaseFences->clear();

        if (!displayOn_ || !fb_) {
            for (auto& kv : layers_) waitAndCloseFence(kv.second.acquireFence);
            waitAndCloseFence(clientTargetFence_);
            return Error::NONE;
        }

        if (!useCpu_ || !panel_) {
            waitAndCloseFence(clientTargetFence_);
            if (clientTarget_) {
                fb_->post(fb_, clientTarget_);
                ++clientFrames_;
                canvasCurrent_ = false;
            }
            return Error::NONE;
        }

        // Sort active layers bottom-to-top by zOrder.
        std::vector<LayerState*> ordered;
        ordered.reserve(layers_.size());
        for (auto& kv : layers_) ordered.push_back(&kv.second);
        std::sort(ordered.begin(), ordered.end(), [](const LayerState* a, const LayerState* b) {
            return a->zOrder != b->zOrder ? a->zOrder < b->zOrder : a->id < b->id;
        });

        // Track appeared/disappeared layers by persistent Layer ID to clear ghosting once.
        std::unordered_map<Layer, duet::Rect> curFrames;
        for (const auto* ls : ordered) {
            curFrames[ls->id] = {ls->displayFrame.left, ls->displayFrame.top,
                                 ls->displayFrame.right, ls->displayFrame.bottom};
        }
        if (canvasCurrent_) {
            const bool softOverlay =
                    property_get_bool("sys.kindle.epd.no_flash_overlay", false) ||
                    property_get_bool("sys.kindle.epd.no_flash_dialog", false);
            auto skipGc16Replace = [&](const duet::Rect& r) {
                if (softOverlay) return true;
                // Transient full-width strips along an edge (navigation bar at the
                // bottom, volume at the top): show/hide with a normal exact update
                // instead of flashing GC16 black.
                const int h = r.bottom - r.top;
                return canvas_.width > 0 && r.left == 0 && r.right == canvas_.width
                        && (r.top == 0 || r.bottom == canvas_.height) && h > 0 && h <= 128;
            };
            std::vector<duet::Rect> replacedRects;
            for (const auto& kv : curFrames) {
                if (prevFrames_.find(kv.first) == prevFrames_.end()
                        && !skipGc16Replace(kv.second))
                    replacedRects.push_back(kv.second);
            }
            for (const auto& kv : prevFrames_) {
                if (curFrames.find(kv.first) == curFrames.end()
                        && !skipGc16Replace(kv.second))
                    replacedRects.push_back(kv.second);
            }
            if (!replacedRects.empty())
                panel_->replaced(fb_, replacedRects.data(), replacedRects.size());
        }

        // Build duet::Layer list and lock gralloc buffers.
        std::vector<duet::Layer> dlayers(ordered.size());
        std::vector<buffer_handle_t> locked;
        locked.reserve(ordered.size());
        bool ok = true;
        for (size_t i = 0; i < ordered.size(); ++i) {
            auto* ls = ordered[i];
            waitAndCloseFence(ls->acquireFence);
            if (!toDuetLayer(*ls, &dlayers[i])) { ok = false; break; }
            if (!dlayers[i].dim) {
                void* vaddr = nullptr;
                if (gralloc_->lock(gralloc_, ls->buffer, GRALLOC_USAGE_SW_READ_OFTEN,
                                   0, 0, dlayers[i].image.width, dlayers[i].image.height, &vaddr) != 0 ||
                    !vaddr) {
                    ok = false;
                    break;
                }
                dlayers[i].image.pixels = static_cast<const uint8_t*>(vaddr);
                locked.push_back(ls->buffer);
            }
        }

        if (ok) {
            const duet::Rect screen{0, 0, canvas_.width, canvas_.height};
            duet::Rect damage[kMaxDamage];
            size_t dcount = 0;
            bool full = geometryChanged_ || !canvasCurrent_ || panel_->needsFull(fb_);
            if (!full) {
                for (size_t i = 0; i < ordered.size(); ++i) {
                    const auto* ls = ordered[i];
                    if (dlayers[i].dim) continue;
                    if (ls->surfaceDamage.empty()) {
                        if (ls->bufferChanged) {
                            addDamage(damage, &dcount, screen, dlayers[i].frame);
                        }
                    } else {
                        for (const auto& r : ls->surfaceDamage) {
                            if (r.right <= r.left || r.bottom <= r.top) continue;
                            addDamage(damage, &dcount, screen,
                                      duet::onScreen(dlayers[i], {r.left, r.top, r.right, r.bottom}));
                        }
                    }
                }
                long long total = 0;
                for (size_t i = 0; i < dcount; ++i) total += duet::area(damage[i]);
                if (total * 8 >= duet::area(screen) * 7) full = true;
            }
            if (full) {
                damage[0] = screen;
                dcount = 1;
            }

            duet::Rect changed[kMaxDamage];
            size_t ccount = 0;
            for (size_t i = 0; i < dcount; ++i) {
                if (duet::compose(dlayers.data(), dlayers.size(), canvas_, damage[i]) || full) {
                    changed[ccount++] = damage[i];
                }
            }
            if (property_get_bool("debug.duet.composer.log", false)) {
                ALOGI("compose full=%d geom=%d canvas=%d dcount=%zu damage0=[%d,%d][%d,%d] ccount=%zu changed0=[%d,%d][%d,%d]",
                      full ? 1 : 0, geometryChanged_ ? 1 : 0, canvasCurrent_ ? 1 : 0, dcount,
                      dcount ? damage[0].left : 0, dcount ? damage[0].top : 0,
                      dcount ? damage[0].right : 0, dcount ? damage[0].bottom : 0,
                      ccount, ccount ? changed[0].left : 0, ccount ? changed[0].top : 0,
                      ccount ? changed[0].right : 0, ccount ? changed[0].bottom : 0);
            }

            // Optional animation filter (sys.kindle.epd.anim_filter_ms, 0..500 ms).
            const int32_t animMs = property_get_int32("sys.kindle.epd.anim_filter_ms", 0);
            const int64_t now = nowNs();
            if (ccount == 0) {
                ++unchangedFrames_;
            } else {
                for (size_t i = 0; i < ccount; ++i)
                    pendingAnimRect_ = duet::bounds(pendingAnimRect_, changed[i]);
                if (animMs > 0 && !full && lastPresentNs_ != 0 &&
                    (now - lastPresentNs_) < int64_t(animMs) * 1000000LL) {
                    ++filteredFrames_;
                } else {
                    duet::Rect flushRects[kMaxDamage];
                    size_t fcount = ccount;
                    if (!duet::isEmpty(pendingAnimRect_) && filteredFrames_ > 0) {
                        flushRects[0] = duet::intersect(pendingAnimRect_, screen);
                        fcount = 1;
                    } else {
                        for (size_t i = 0; i < ccount; ++i) flushRects[i] = changed[i];
                    }
                    pendingAnimRect_ = {0, 0, 0, 0};
                    panel_->present(fb_, flushRects, fcount);
                    lastPresentNs_ = now;
                    ++cpuFrames_;
                }
            }
            canvasCurrent_ = true;
            geometryChanged_ = false;
            prevFrames_ = std::move(curFrames);
            for (auto* ls : ordered) ls->bufferChanged = false;
            if (cpuFrames_ == 1) {
                ALOGI("first native HWC 2.1 CPU frame presented (%zu layers)", ordered.size());
            }
        } else {
            ALOGW("CPU present aborted (layers=%zu), falling back if clientTarget present",
                  ordered.size());
            if (clientTarget_) {
                waitAndCloseFence(clientTargetFence_);
                fb_->post(fb_, clientTarget_);
                ++clientFrames_;
                canvasCurrent_ = false;
                ok = true;
            }
        }

        for (auto h : locked) gralloc_->unlock(gralloc_, h);
        return ok ? Error::NONE : Error::NO_RESOURCES;
    }

    Error setLayerCursorPosition(Display display, Layer layer, int32_t, int32_t) override {
        return checkLayer(display, layer);
    }

    Error setLayerBuffer(Display display, Layer layer, buffer_handle_t buffer,
                         int32_t acquireFence) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        auto it = layers_.find(layer);
        if (it == layers_.end()) {
            int fd = acquireFence;
            waitAndCloseFence(fd);
            return Error::BAD_LAYER;
        }
        waitAndCloseFence(it->second.acquireFence);
        it->second.buffer = buffer;
        it->second.acquireFence = acquireFence;
        it->second.bufferChanged = true;
        return Error::NONE;
    }

    Error setLayerSurfaceDamage(Display display, Layer layer,
                                const std::vector<hwc_rect_t>& damage) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        auto it = layers_.find(layer);
        if (it == layers_.end()) return Error::BAD_LAYER;
        it->second.surfaceDamage = damage;
        return Error::NONE;
    }

    Error setLayerBlendMode(Display display, Layer layer, int32_t mode) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        auto it = layers_.find(layer);
        if (it == layers_.end()) return Error::BAD_LAYER;
        if (it->second.blendMode != mode) { it->second.blendMode = mode; geometryChanged_ = true; }
        return Error::NONE;
    }

    Error setLayerColor(Display display, Layer layer, IComposerClient::Color color) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        auto it = layers_.find(layer);
        if (it == layers_.end()) return Error::BAD_LAYER;
        it->second.color = color;
        geometryChanged_ = true;
        return Error::NONE;
    }

    Error setLayerCompositionType(Display display, Layer layer, int32_t type) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        auto it = layers_.find(layer);
        if (it == layers_.end()) return Error::BAD_LAYER;
        auto c = static_cast<IComposerClient::Composition>(type);
        if (it->second.requestedType != c) { it->second.requestedType = c; geometryChanged_ = true; }
        return Error::NONE;
    }

    Error setLayerDataspace(Display display, Layer layer, int32_t) override {
        return checkLayer(display, layer);
    }

    Error setLayerDisplayFrame(Display display, Layer layer, const hwc_rect_t& frame) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        auto it = layers_.find(layer);
        if (it == layers_.end()) return Error::BAD_LAYER;
        if (std::memcmp(&it->second.displayFrame, &frame, sizeof(frame)) != 0) {
            it->second.displayFrame = frame;
            geometryChanged_ = true;
        }
        return Error::NONE;
    }

    Error setLayerPlaneAlpha(Display display, Layer layer, float alpha) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        auto it = layers_.find(layer);
        if (it == layers_.end()) return Error::BAD_LAYER;
        if (it->second.planeAlpha != alpha) { it->second.planeAlpha = alpha; geometryChanged_ = true; }
        return Error::NONE;
    }

    Error setLayerSidebandStream(Display display, Layer layer, buffer_handle_t) override {
        return checkLayer(display, layer);
    }

    Error setLayerSourceCrop(Display display, Layer layer, const hwc_frect_t& crop) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        auto it = layers_.find(layer);
        if (it == layers_.end()) return Error::BAD_LAYER;
        if (std::memcmp(&it->second.sourceCrop, &crop, sizeof(crop)) != 0) {
            it->second.sourceCrop = crop;
            geometryChanged_ = true;
        }
        return Error::NONE;
    }

    Error setLayerTransform(Display display, Layer layer, int32_t transform) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        auto it = layers_.find(layer);
        if (it == layers_.end()) return Error::BAD_LAYER;
        if (it->second.transform != transform) { it->second.transform = transform; geometryChanged_ = true; }
        return Error::NONE;
    }

    Error setLayerVisibleRegion(Display display, Layer layer,
                                const std::vector<hwc_rect_t>& visible) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        auto it = layers_.find(layer);
        if (it == layers_.end()) return Error::BAD_LAYER;
        it->second.visibleRegion = visible;
        geometryChanged_ = true;
        return Error::NONE;
    }

    Error setLayerZOrder(Display display, Layer layer, uint32_t z) override {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        auto it = layers_.find(layer);
        if (it == layers_.end()) return Error::BAD_LAYER;
        if (it->second.zOrder != z) { it->second.zOrder = z; geometryChanged_ = true; }
        return Error::NONE;
    }

  private:
    Error checkLayer(Display display, Layer layer) {
        if (display != kPrimaryDisplay) return Error::BAD_DISPLAY;
        std::lock_guard<std::mutex> lk(lock_);
        return layers_.find(layer) != layers_.end() ? Error::NONE : Error::BAD_LAYER;
    }

    static void addDamage(duet::Rect* list, size_t* count, const duet::Rect& screen, duet::Rect r) {
        r = duet::intersect(r, screen);
        if (duet::isEmpty(r)) return;
        if (*count == kMaxDamage) {
            for (size_t i = 1; i < kMaxDamage; ++i) list[0] = duet::bounds(list[0], list[i]);
            *count = 1;
        }
        list[(*count)++] = r;
    }

    bool toDuetLayer(const LayerState& in, duet::Layer* out) const {
        *out = {};
        // A layer SurfaceFlinger asks to draw itself must stay CLIENT (HWC 2.1).
        if (in.requestedType == IComposerClient::Composition::CLIENT ||
            in.requestedType == IComposerClient::Composition::SIDEBAND ||
            in.requestedType == IComposerClient::Composition::CURSOR)
            return false;
        out->frame = {in.displayFrame.left, in.displayFrame.top,
                      in.displayFrame.right, in.displayFrame.bottom};
        const float clampedAlpha = std::max(0.0f, std::min(1.0f, in.planeAlpha));
        out->alpha = uint8_t(std::lround(clampedAlpha * 255.0f));
        // Clamp visible rects to panel bounds and ensure non-empty fallback to displayFrame.
        in.clampedVisible.clear();
        if (in.visibleRegion.empty()) {
            duet::Rect df = duet::intersect(out->frame, {0, 0, canvas_.width, canvas_.height});
            if (!duet::isEmpty(df)) in.clampedVisible.push_back(df);
        } else {
            for (const auto& r : in.visibleRegion) {
                duet::Rect cr = duet::intersect({r.left, r.top, r.right, r.bottom},
                                                {0, 0, canvas_.width, canvas_.height});
                if (!duet::isEmpty(cr)) in.clampedVisible.push_back(cr);
            }
        }
        out->visible = in.clampedVisible.data();
        out->visibleCount = in.clampedVisible.size();

        switch (in.blendMode) {
            case HWC2_BLEND_MODE_NONE: out->blend = duet::Blend::Opaque; break;
            case HWC2_BLEND_MODE_PREMULTIPLIED: out->blend = duet::Blend::Premultiplied; break;
            case HWC2_BLEND_MODE_COVERAGE: out->blend = duet::Blend::Coverage; break;
            default: return false;
        }

        if (in.requestedType == IComposerClient::Composition::SOLID_COLOR) {
            out->dim = true;
            uint8_t rgba[4] = {in.color.r, in.color.g, in.color.b, in.color.a};
            out->solidLuma = duet::lumaOf(rgba, false);
            out->alpha = uint8_t((unsigned(out->alpha) * unsigned(in.color.a) + 127u) / 255u);
            return duet::supported(*out, canvas_.width, canvas_.height);
        }

        if (!in.buffer || private_handle_t::validate(in.buffer)) return false;
        const auto* h = static_cast<const private_handle_t*>(in.buffer);
        duet::PixelFormat fmt;
        if (!duet::bufferFormat(h->format, &fmt)) return false;
        out->image = {nullptr, size_t(h->size), h->width, h->height, h->stride, fmt};
        out->transform = uint32_t(in.transform);
        out->crop = {
            int(std::floor(in.sourceCrop.left)),
            int(std::floor(in.sourceCrop.top)),
            int(std::ceil(in.sourceCrop.right)),
            int(std::ceil(in.sourceCrop.bottom)),
        };
        return duet::supported(*out, canvas_.width, canvas_.height);
    }

    void vsyncLoop() {
        int64_t next = nowNs();
        std::unique_lock<std::mutex> lk(vsyncLock_);
        while (!stopping_) {
            if (!vsyncEnabled_ || !callback_) {
                vsyncCv_.wait(lk, [&] { return stopping_ || (vsyncEnabled_ && callback_); });
                next = nowNs();
                continue;
            }
            next += vsyncPeriodNs_;
            const int64_t now = nowNs();
            if (next < now) next = now + vsyncPeriodNs_;
            const auto sleepNs = std::chrono::nanoseconds(next - now);
            vsyncCv_.wait_for(lk, sleepNs, [&] { return stopping_ || !vsyncEnabled_; });
            if (stopping_ || !vsyncEnabled_ || !callback_) continue;
            auto* cb = callback_;
            const int64_t ts = nowNs();
            lk.unlock();
            cb->onVsync(kPrimaryDisplay, ts);
            lk.lock();
        }
    }

    const gralloc_module_t* gralloc_ = nullptr;
    framebuffer_device_t* fb_ = nullptr;
    const DuetPanelOps* panel_ = nullptr;
    duet::Canvas canvas_{};
    int blankFd_ = -1;
    int64_t vsyncPeriodNs_ = 66666666LL;  // 15 Hz default

    std::mutex lock_;
    std::map<Layer, LayerState> layers_;
    std::unordered_map<Layer, duet::Rect> prevFrames_;
    Layer nextLayerId_ = 1;
    bool displayOn_ = true;
    bool colorTransformIdentity_ = true;
    bool useCpu_ = true;
    bool canvasCurrent_ = false;
    bool geometryChanged_ = true;
    buffer_handle_t clientTarget_ = nullptr;
    int clientTargetFence_ = -1;
    int64_t lastPresentNs_ = 0;
    duet::Rect pendingAnimRect_{0, 0, 0, 0};
    uint64_t cpuFrames_ = 0, clientFrames_ = 0, unchangedFrames_ = 0, filteredFrames_ = 0;

    std::mutex vsyncLock_;
    std::condition_variable vsyncCv_;
    std::thread vsyncThread_;
    EventCallback* callback_ = nullptr;
    bool vsyncEnabled_ = false;
    bool stopping_ = false;
};

}  // namespace

}  // namespace hal
}  // namespace V2_1
}  // namespace composer
}  // namespace graphics
}  // namespace hardware
}  // namespace android

int main() {
    android::ProcessState::initWithDriver("/dev/vndbinder");
    android::ProcessState::self()->setThreadPoolMaxThreadCount(4);
    android::ProcessState::self()->startThreadPool();
    android::hardware::configureRpcThreadpool(4, true);

    using android::hardware::graphics::composer::V2_1::hal::Composer;
    using android::hardware::graphics::composer::V2_1::hal::DuetComposerHal;
    auto service = Composer::create(std::make_unique<DuetComposerHal>());
    if (!service || service->registerAsService() != android::OK) {
        ALOGE("failed to register native HWC 2.1 composer service");
        return 1;
    }
    android::hardware::joinRpcThreadpool();
    return 0;
}
