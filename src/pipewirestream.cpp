#include "pipewirestream.h"

#include <QLibrary>
#include <QPointer>
#include <chrono>
#include <functional>
#include <unistd.h>

#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>
// Older PipeWire (0.3.48 in Ubuntu 22.04) keeps the buffer keys in param.h.
#if __has_include(<spa/param/buffers.h>)
#include <spa/param/buffers.h>
#else
#include <spa/param/param.h>
#endif

namespace {

// libpipewire, loaded at run time. Only the declarations come from the
// headers; the SPA helpers used to build and read formats are inline.
struct Api {
    decltype(&::pw_init) init = nullptr;
    decltype(&::pw_thread_loop_new) threadLoopNew = nullptr;
    decltype(&::pw_thread_loop_get_loop) threadLoopGetLoop = nullptr;
    decltype(&::pw_thread_loop_start) threadLoopStart = nullptr;
    decltype(&::pw_thread_loop_stop) threadLoopStop = nullptr;
    decltype(&::pw_thread_loop_lock) threadLoopLock = nullptr;
    decltype(&::pw_thread_loop_unlock) threadLoopUnlock = nullptr;
    decltype(&::pw_thread_loop_destroy) threadLoopDestroy = nullptr;
    decltype(&::pw_context_new) contextNew = nullptr;
    decltype(&::pw_context_connect_fd) contextConnectFd = nullptr;
    decltype(&::pw_context_destroy) contextDestroy = nullptr;
    decltype(&::pw_core_disconnect) coreDisconnect = nullptr;
    decltype(&::pw_properties_new) propertiesNew = nullptr;
    decltype(&::pw_stream_new) streamNew = nullptr;
    decltype(&::pw_stream_add_listener) streamAddListener = nullptr;
    decltype(&::pw_stream_connect) streamConnect = nullptr;
    decltype(&::pw_stream_update_params) streamUpdateParams = nullptr;
    decltype(&::pw_stream_dequeue_buffer) streamDequeueBuffer = nullptr;
    decltype(&::pw_stream_queue_buffer) streamQueueBuffer = nullptr;
    decltype(&::pw_stream_destroy) streamDestroy = nullptr;
    bool loaded = false;
    QString error;
};

const Api &api() {
    static const Api loaded = [] {
        Api a;
        QLibrary library("pipewire-0.3", 0);
        if (!library.load()) {
            a.error = "PipeWire isn't installed (libpipewire-0.3.so.0 not found)";
            return a;
        }
        bool ok = true;
        const auto get = [&](auto &slot, const char *name) {
            slot = reinterpret_cast<std::remove_reference_t<decltype(slot)>>(library.resolve(name));
            ok = ok && slot;
        };
        get(a.init, "pw_init");
        get(a.threadLoopNew, "pw_thread_loop_new");
        get(a.threadLoopGetLoop, "pw_thread_loop_get_loop");
        get(a.threadLoopStart, "pw_thread_loop_start");
        get(a.threadLoopStop, "pw_thread_loop_stop");
        get(a.threadLoopLock, "pw_thread_loop_lock");
        get(a.threadLoopUnlock, "pw_thread_loop_unlock");
        get(a.threadLoopDestroy, "pw_thread_loop_destroy");
        get(a.contextNew, "pw_context_new");
        get(a.contextConnectFd, "pw_context_connect_fd");
        get(a.contextDestroy, "pw_context_destroy");
        get(a.coreDisconnect, "pw_core_disconnect");
        get(a.propertiesNew, "pw_properties_new");
        get(a.streamNew, "pw_stream_new");
        get(a.streamAddListener, "pw_stream_add_listener");
        get(a.streamConnect, "pw_stream_connect");
        get(a.streamUpdateParams, "pw_stream_update_params");
        get(a.streamDequeueBuffer, "pw_stream_dequeue_buffer");
        get(a.streamQueueBuffer, "pw_stream_queue_buffer");
        get(a.streamDestroy, "pw_stream_destroy");
        if (!ok) {
            a.error = "This PipeWire is too old for Lumen";
            return a;
        }
        a.init(nullptr, nullptr);
        a.loaded = true;
        return a;
    }();
    return loaded;
}

// Fewer grids than the screen's frames: the LEDs update every 33 ms anyway.
constexpr auto GridInterval = std::chrono::milliseconds(30);

} // namespace

struct PipeWireStream::Private {
    QPointer<PipeWireStream> owner;
    pw_thread_loop *loop = nullptr;
    pw_context *context = nullptr;
    pw_core *core = nullptr;
    pw_stream *stream = nullptr;
    spa_hook listener{};
    pw_stream_events events{};
    // Only touched on PipeWire's thread once the stream runs.
    int width = 0, height = 0;
    ScreenGrid::Order order = ScreenGrid::Bgrx;
    std::chrono::steady_clock::time_point lastGrid;

    void post(std::function<void(PipeWireStream *)> call) {
        PipeWireStream *target = owner.data();
        if (!target)
            return;
        // Runs on the GUI thread; dropped if the stream is gone by then.
        QMetaObject::invokeMethod(target, [target, call] { call(target); }, Qt::QueuedConnection);
    }

    static void onStateChanged(void *data, pw_stream_state, pw_stream_state state, const char *error) {
        auto *self = static_cast<Private *>(data);
        if (state == PW_STREAM_STATE_ERROR) {
            const QString detail = QString("PipeWire: %1").arg(error ? error : "the stream failed");
            self->post([detail](PipeWireStream *s) { emit s->failed(detail); });
        } else if (state == PW_STREAM_STATE_UNCONNECTED) {
            self->post([](PipeWireStream *s) { emit s->failed("The screen stream ended"); });
        }
    }

    static void onParamChanged(void *data, uint32_t id, const spa_pod *param) {
        auto *self = static_cast<Private *>(data);
        if (!param || id != SPA_PARAM_Format)
            return;
        spa_video_info_raw info{};
        if (spa_format_video_raw_parse(param, &info) < 0)
            return;
        self->width = int(info.size.width);
        self->height = int(info.size.height);
        self->order = info.format == SPA_VIDEO_FORMAT_RGBx || info.format == SPA_VIDEO_FORMAT_RGBA ? ScreenGrid::Rgbx
                                                                                                   : ScreenGrid::Bgrx;
        // Frames in plain memory Lumen can read, not on the graphics card.
        uint8_t buffer[256];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
        const spa_pod *params[] = {static_cast<const spa_pod *>(spa_pod_builder_add_object(
            &b, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, SPA_PARAM_BUFFERS_dataType,
            SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemPtr) | (1 << SPA_DATA_MemFd))))};
        api().streamUpdateParams(self->stream, params, 1);
    }

    static void onProcess(void *data) {
        auto *self = static_cast<Private *>(data);
        pw_buffer *buffer = api().streamDequeueBuffer(self->stream);
        if (!buffer)
            return;
        const auto now = std::chrono::steady_clock::now();
        const spa_data &plane = buffer->buffer->datas[0];
        if (now - self->lastGrid >= GridInterval && plane.data && plane.chunk && plane.chunk->size > 0
            && self->width > 0 && self->height > 0) {
            self->lastGrid = now;
            const int stride = plane.chunk->stride > 0 ? plane.chunk->stride : self->width * 4;
            const auto *pixels = static_cast<const uchar *>(plane.data) + plane.chunk->offset;
            if (qint64(stride) * self->height <= qint64(plane.maxsize)) {
                const ScreenGrid grid = ScreenGrid::shrink(pixels, self->width, self->height, stride, self->order);
                self->post([grid](PipeWireStream *s) { emit s->grid(grid); });
            }
        }
        api().streamQueueBuffer(self->stream, buffer);
    }
};

PipeWireStream::PipeWireStream(QObject *parent) : QObject(parent) {}

PipeWireStream::~PipeWireStream() { stop(); }

bool PipeWireStream::start(int fd, quint32 node) {
    stop();
    const Api &pw = api();
    if (!pw.loaded) {
        m_error = pw.error;
        ::close(fd);
        return false;
    }
    d = std::make_unique<Private>();
    d->owner = this;
    d->loop = pw.threadLoopNew("lumen-screen", nullptr);
    d->context = d->loop ? pw.contextNew(pw.threadLoopGetLoop(d->loop), nullptr, 0) : nullptr;
    if (!d->context) {
        m_error = "PipeWire wouldn't start";
        ::close(fd);
        stop();
        return false;
    }
    // From here the core owns the descriptor, connected or not.
    d->core = pw.contextConnectFd(d->context, fd, nullptr, 0);
    if (!d->core) {
        m_error = "Couldn't connect to the screen stream";
        stop();
        return false;
    }
    d->stream = pw.streamNew(d->core, "Lumen screen glow",
                             pw.propertiesNew(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture",
                                              PW_KEY_MEDIA_ROLE, "Screen", nullptr));
    if (!d->stream) {
        m_error = "Couldn't open the screen stream";
        stop();
        return false;
    }
    d->events.version = PW_VERSION_STREAM_EVENTS;
    d->events.state_changed = &Private::onStateChanged;
    d->events.param_changed = &Private::onParamChanged;
    d->events.process = &Private::onProcess;
    pw.streamAddListener(d->stream, &d->listener, &d->events, d.get());

    // Any size and rate; four-byte pixels Lumen knows the order of.
    uint8_t buffer[1024];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
    spa_rectangle size{1920, 1080}, minSize{1, 1}, maxSize{16384, 16384};
    spa_fraction rate{30, 1}, minRate{0, 1}, maxRate{1000, 1};
    const spa_pod *params[] = {static_cast<const spa_pod *>(spa_pod_builder_add_object(
        &b, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video),
        SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), SPA_FORMAT_VIDEO_format,
        SPA_POD_CHOICE_ENUM_Id(5, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_RGBx,
                               SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBA),
        SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&size, &minSize, &maxSize), SPA_FORMAT_VIDEO_framerate,
        SPA_POD_CHOICE_RANGE_Fraction(&rate, &minRate, &maxRate)))};
    const auto flags = pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS);
    if (pw.streamConnect(d->stream, PW_DIRECTION_INPUT, node, flags, params, 1) < 0) {
        m_error = "Couldn't read the screen stream";
        stop();
        return false;
    }
    if (pw.threadLoopStart(d->loop) < 0) {
        m_error = "PipeWire wouldn't start";
        stop();
        return false;
    }
    m_error.clear();
    return true;
}

void PipeWireStream::stop() {
    if (!d)
        return;
    const Api &pw = api();
    // Stopping the loop waits for its thread, so no callback runs after.
    if (d->loop)
        pw.threadLoopStop(d->loop);
    if (d->stream)
        pw.streamDestroy(d->stream);
    if (d->core)
        pw.coreDisconnect(d->core);
    if (d->context)
        pw.contextDestroy(d->context);
    if (d->loop)
        pw.threadLoopDestroy(d->loop);
    d.reset();
}
