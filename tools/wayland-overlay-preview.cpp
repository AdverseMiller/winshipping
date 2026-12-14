#include "ui/UiDrawList.hpp"
#include "wlr-layer-shell-client-protocol.h"

#include <wayland-client.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>

namespace {

std::atomic<bool> stopRequested{};

void onSignal(int) { stopRequested.store(true); }

std::uint32_t premultipliedArgb(std::uint32_t color) {
    const auto alpha = ((color >> 30U) & 3U) * 85U;
    const auto component = [alpha](std::uint32_t value) {
        return (((value * 255U + 511U) / 1023U) * alpha + 127U) / 255U;
    };
    return (alpha << 24U) | (component((color >> 20U) & 1023U) << 16U)
           | (component((color >> 10U) & 1023U) << 8U) | component(color & 1023U);
}

struct Frame {
    wl_buffer* buffer{};
    void* mapping{MAP_FAILED};
    std::size_t bytes{};
    unsigned width{};
    unsigned height{};
    bool released{};

    ~Frame() {
        if (buffer) wl_buffer_destroy(buffer);
        if (mapping != MAP_FAILED) munmap(mapping, bytes);
    }
};

void putPixel(void* context, int x, int y, std::uint32_t color) {
    auto& frame = *static_cast<Frame*>(context);
    if (x < 0 || y < 0 || static_cast<unsigned>(x) >= frame.width || static_cast<unsigned>(y) >= frame.height) return;
    static_cast<std::uint32_t*>(frame.mapping)[static_cast<std::size_t>(y) * frame.width + static_cast<unsigned>(x)] = premultipliedArgb(color);
}

void putSpan(void* context, int x, int y, unsigned length, std::uint32_t color) {
    auto& frame = *static_cast<Frame*>(context);
    if (x < 0 || y < 0 || static_cast<unsigned>(x) >= frame.width || static_cast<unsigned>(y) >= frame.height) return;
    const auto count = std::min(length, frame.width - static_cast<unsigned>(x));
    auto* start = static_cast<std::uint32_t*>(frame.mapping) + static_cast<std::size_t>(y) * frame.width + static_cast<unsigned>(x);
    std::fill_n(start, count, premultipliedArgb(color));
}

class Preview {
  public:
    ~Preview() {
        frames_.clear();
        if (layerSurface_) zwlr_layer_surface_v1_destroy(layerSurface_);
        if (surface_) wl_surface_destroy(surface_);
        if (shell_) zwlr_layer_shell_v1_destroy(shell_);
        if (shm_) wl_shm_destroy(shm_);
        if (compositor_) wl_compositor_destroy(compositor_);
        if (registry_) wl_registry_destroy(registry_);
        if (display_) wl_display_disconnect(display_);
    }

    bool start() {
        display_ = wl_display_connect(nullptr);
        if (!display_) { std::cerr << "cannot connect to the Wayland display\n"; return false; }
        registry_ = wl_display_get_registry(display_);
        static constexpr wl_registry_listener registryListener{global, globalRemove};
        wl_registry_add_listener(registry_, &registryListener, this);
        if (wl_display_roundtrip(display_) < 0) return false;
        if (!compositor_ || !shm_ || !shell_) {
            std::cerr << "Wayland compositor, shared memory, and layer-shell are required\n";
            return false;
        }
        surface_ = wl_compositor_create_surface(compositor_);
        if (!surface_) return false;
        // An empty input region lets the user interact with windows underneath.
        wl_region* emptyRegion = wl_compositor_create_region(compositor_);
        if (!emptyRegion) return false;
        wl_surface_set_input_region(surface_, emptyRegion);
        wl_region_destroy(emptyRegion);
        layerSurface_ = zwlr_layer_shell_v1_get_layer_surface(shell_, surface_, nullptr,
                                                               ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,
                                                               "winshipping-wayland-preview");
        if (!layerSurface_) return false;
        static constexpr zwlr_layer_surface_v1_listener layerListener{configure, closed};
        zwlr_layer_surface_v1_add_listener(layerSurface_, &layerListener, this);
        zwlr_layer_surface_v1_set_anchor(layerSurface_, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
                                                       ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
                                                       ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
                                                       ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
        zwlr_layer_surface_v1_set_size(layerSurface_, 0, 0);
        zwlr_layer_surface_v1_set_exclusive_zone(layerSurface_, -1);
        zwlr_layer_surface_v1_set_keyboard_interactivity(layerSurface_,
            ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
        wl_surface_commit(surface_);
        return wl_display_flush(display_) >= 0;
    }

    int run() {
        const int fd = wl_display_get_fd(display_);
        while (!stopRequested.load() && !closed_) {
            if (wl_display_dispatch_pending(display_) < 0 || wl_display_flush(display_) < 0) break;
            frames_.erase(std::remove_if(frames_.begin(), frames_.end(), [](const auto& frame) {
                return frame->released;
            }), frames_.end());
            pollfd pfd{fd, POLLIN, 0};
            const int ready = poll(&pfd, 1, 100);
            if (ready > 0 && wl_display_dispatch(display_) < 0) break;
            if (ready < 0 && errno != EINTR) break;
        }
        return stopRequested.load() || closed_ ? 0 : 1;
    }

  private:
    static void global(void* data, wl_registry* registry, std::uint32_t name, const char* interface, std::uint32_t version) {
        auto& self = *static_cast<Preview*>(data);
        if (std::strcmp(interface, wl_compositor_interface.name) == 0)
            self.compositor_ = static_cast<wl_compositor*>(wl_registry_bind(registry, name, &wl_compositor_interface, std::min(version, 4U)));
        else if (std::strcmp(interface, wl_shm_interface.name) == 0)
            self.shm_ = static_cast<wl_shm*>(wl_registry_bind(registry, name, &wl_shm_interface, 1));
        else if (std::strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0)
            self.shell_ = static_cast<zwlr_layer_shell_v1*>(wl_registry_bind(registry, name, &zwlr_layer_shell_v1_interface, std::min(version, 4U)));
    }

    static void globalRemove(void*, wl_registry*, std::uint32_t) {}

    static void released(void* data, wl_buffer*) { static_cast<Frame*>(data)->released = true; }

    static void configure(void* data, zwlr_layer_surface_v1* layer, std::uint32_t serial, std::uint32_t width, std::uint32_t height) {
        auto& self = *static_cast<Preview*>(data);
        zwlr_layer_surface_v1_ack_configure(layer, serial);
        if (!self.render(width, height)) {
            std::cerr << "failed to render the Wayland preview\n";
            self.closed_ = true;
        }
    }

    static void closed(void* data, zwlr_layer_surface_v1*) { static_cast<Preview*>(data)->closed_ = true; }

    bool render(unsigned width, unsigned height) {
        if (!width || !height || width > 8192 || height > 8192 || static_cast<std::uint64_t>(width) * height > 16ULL * 1024 * 1024) return false;
        auto frame = std::make_unique<Frame>();
        frame->width = width;
        frame->height = height;
        frame->bytes = static_cast<std::size_t>(width) * height * sizeof(std::uint32_t);
        const int fd = memfd_create("wayland-overlay-preview", MFD_CLOEXEC);
        if (fd < 0) return false;
        if (ftruncate(fd, static_cast<off_t>(frame->bytes)) < 0) { close(fd); return false; }
        frame->mapping = mmap(nullptr, frame->bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (frame->mapping == MAP_FAILED) { close(fd); return false; }
        std::memset(frame->mapping, 0, frame->bytes);
        wl_shm_pool* pool = wl_shm_create_pool(shm_, fd, static_cast<int>(frame->bytes));
        close(fd);
        if (!pool) return false;
        frame->buffer = wl_shm_pool_create_buffer(pool, 0, static_cast<int>(width), static_cast<int>(height),
                                                   static_cast<int>(width * sizeof(std::uint32_t)), WL_SHM_FORMAT_ARGB8888);
        wl_shm_pool_destroy(pool);
        if (!frame->buffer) return false;
        static constexpr wl_buffer_listener bufferListener{released};
        wl_buffer_add_listener(frame->buffer, &bufferListener, frame.get());

        Vancar::Ui::UiDrawList ui;
        ui.addRoundedRectangle(16, 16, 370, 58, 8, 0x80000000U);
        ui.addText(30, 26, 340, 36, "Wayland overlay preview", 0xFFFFFFFFU);
        Vancar::Ui::rasterizeUiWithSpans(ui, width, height, frame.get(), putPixel, putSpan);
        wl_surface_attach(surface_, frame->buffer, 0, 0);
        wl_surface_damage(surface_, 0, 0, static_cast<int>(width), static_cast<int>(height));
        wl_surface_commit(surface_);
        frames_.push_back(std::move(frame));
        std::cerr << "Wayland preview configured at " << width << 'x' << height << '\n';
        return true;
    }

    wl_display* display_{};
    wl_registry* registry_{};
    wl_compositor* compositor_{};
    wl_shm* shm_{};
    zwlr_layer_shell_v1* shell_{};
    wl_surface* surface_{};
    zwlr_layer_surface_v1* layerSurface_{};
    std::vector<std::unique_ptr<Frame>> frames_;
    bool closed_{};
};

} // namespace

int main() {
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    Preview preview;
    return preview.start() ? preview.run() : 1;
}
