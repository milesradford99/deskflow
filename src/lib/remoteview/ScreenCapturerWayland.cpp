/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

// Remote view capture in a Wayland session. The desktop's ScreenCast portal asks the user which
// displays to share (once: the answer is kept with a restore token) and PipeWire delivers the pictures.

#include "remoteview/ScreenCapturerWayland.h"

#include "base/Log.h"
#include "common/Settings.h"

#include <QElapsedTimer>
#include <QThread>

// Qt's "signals" and "slots" macros clash with names in the GLib headers
#undef signals
#undef slots
#include <libportal/portal.h>
#include <libportal/remote.h>

#include <pipewire/pipewire.h>
#include <spa/param/video/format-utils.h>

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstring>
#include <mutex>

namespace deskflow::remote {

namespace {

//! How long displays() may block for the portal; the capture thread has to notice when it should stop
constexpr int kPortalWaitMs = 300;
constexpr int kCancelWaitMs = 1000;
constexpr int kMaxPictureSide = 16384;

//! One PipeWire stream: the pictures of one display
class PipeWireStream
{
public:
  PipeWireStream()
  {
    static std::once_flag initialized;
    std::call_once(initialized, [] { pw_init(nullptr, nullptr); });
  }

  PipeWireStream(const PipeWireStream &) = delete;
  PipeWireStream &operator=(const PipeWireStream &) = delete;

  ~PipeWireStream()
  {
    if (m_loop != nullptr)
      pw_thread_loop_stop(m_loop);
    if (m_stream != nullptr)
      pw_stream_destroy(m_stream);
    if (m_core != nullptr)
      pw_core_disconnect(m_core);
    if (m_context != nullptr)
      pw_context_destroy(m_context);
    if (m_loop != nullptr)
      pw_thread_loop_destroy(m_loop);
  }

  //! Takes over \c fd, the portal's PipeWire connection
  bool open(int fd, uint32_t node, int fps)
  {
    m_loop = pw_thread_loop_new("deskflow-capture", nullptr);
    if (m_loop != nullptr)
      m_context = pw_context_new(pw_thread_loop_get_loop(m_loop), nullptr, 0);
    if (m_context == nullptr) {
      ::close(fd);
      return false;
    }
    m_core = pw_context_connect_fd(m_context, fd, nullptr, 0);
    if (m_core == nullptr)
      return false;
    m_stream = pw_stream_new(
        m_core, "deskflow remote view",
        pw_properties_new(
            PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Screen", nullptr
        )
    );
    if (m_stream == nullptr)
      return false;

    static const pw_stream_events events = [] {
      pw_stream_events e{};
      e.version = PW_VERSION_STREAM_EVENTS;
      e.state_changed = [](void *self, pw_stream_state, pw_stream_state state, const char *error) {
        static_cast<PipeWireStream *>(self)->stateChanged(state, error);
      };
      e.param_changed = [](void *self, uint32_t id, const spa_pod *param) {
        static_cast<PipeWireStream *>(self)->paramChanged(id, param);
      };
      e.process = [](void *self) { static_cast<PipeWireStream *>(self)->process(); };
      return e;
    }();
    pw_stream_add_listener(m_stream, &m_listener, &events, this);

    std::array<uint8_t, 1024> buffer;
    spa_pod_builder builder = SPA_POD_BUILDER_INIT(buffer.data(), static_cast<uint32_t>(buffer.size()));
    const spa_pod *format = buildFormat(&builder, static_cast<uint32_t>(std::max(fps, 1)));
    const auto flags = static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS);
    if (pw_stream_connect(m_stream, PW_DIRECTION_INPUT, node, flags, &format, 1) < 0)
      return false;
    return pw_thread_loop_start(m_loop) == 0;
  }

  //! The newest picture not handed out yet; null when there is none within \c timeoutMs
  QImage take(int timeoutMs)
  {
    std::unique_lock lock{m_mutex};
    m_arrived.wait_for(lock, std::chrono::milliseconds(timeoutMs), [this] { return m_fresh || m_failed; });
    if (!m_fresh)
      return {};
    m_fresh = false;
    return m_picture;
  }

  //! Hand the current picture out again: an unchanged screen doesn't send another one
  void repeat()
  {
    std::scoped_lock lock{m_mutex};
    m_fresh = !m_picture.isNull();
  }

  bool failed()
  {
    std::scoped_lock lock{m_mutex};
    return m_failed;
  }

private:
  static const spa_pod *buildFormat(spa_pod_builder *builder, uint32_t fps)
  {
    // no modifiers, so the compositor hands out plain memory rather than GPU buffers
    const spa_rectangle size = SPA_RECTANGLE(1920, 1080);
    const spa_rectangle minSize = SPA_RECTANGLE(1, 1);
    const spa_rectangle maxSize = SPA_RECTANGLE(kMaxPictureSide, kMaxPictureSide);
    const spa_fraction variable = SPA_FRACTION(0, 1);
    const spa_fraction rate = SPA_FRACTION(fps, 1);
    const spa_fraction minRate = SPA_FRACTION(1, 1);
    spa_pod_frame frame;
    spa_pod_builder_push_object(builder, &frame, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
    spa_pod_builder_add(
        builder, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype,
        SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), SPA_FORMAT_VIDEO_format,
        SPA_POD_CHOICE_ENUM_Id(
            5, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBx,
            SPA_VIDEO_FORMAT_RGBA
        ),
        SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&size, &minSize, &maxSize), SPA_FORMAT_VIDEO_framerate,
        SPA_POD_Fraction(&variable), SPA_FORMAT_VIDEO_maxFramerate,
        SPA_POD_CHOICE_RANGE_Fraction(&rate, &minRate, &rate), 0
    );
    return static_cast<const spa_pod *>(spa_pod_builder_pop(builder, &frame));
  }

  void stateChanged(pw_stream_state state, const char *error)
  {
    LOG_DEBUG("remote view: pipewire stream is %s", pw_stream_state_as_string(state));
    if (state != PW_STREAM_STATE_ERROR && state != PW_STREAM_STATE_UNCONNECTED)
      return;
    if (error != nullptr)
      LOG_WARN("remote view: pipewire stream failed: %s", error);
    std::scoped_lock lock{m_mutex};
    m_failed = true;
    m_arrived.notify_all();
  }

  void paramChanged(uint32_t id, const spa_pod *param)
  {
    if (id != SPA_PARAM_Format || param == nullptr || spa_format_video_raw_parse(param, &m_format) < 0)
      return;
    LOG_DEBUG("remote view: pipewire sends %ux%u", m_format.size.width, m_format.size.height);
    std::array<uint8_t, 256> buffer;
    spa_pod_builder builder = SPA_POD_BUILDER_INIT(buffer.data(), static_cast<uint32_t>(buffer.size()));
    const auto *buffers = static_cast<const spa_pod *>(spa_pod_builder_add_object(
        &builder, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, SPA_PARAM_BUFFERS_dataType,
        SPA_POD_CHOICE_FLAGS_Int((1 << SPA_DATA_MemPtr) | (1 << SPA_DATA_MemFd))
    ));
    pw_stream_update_params(m_stream, &buffers, 1);
  }

  void process()
  {
    pw_buffer *newest = nullptr;
    while (pw_buffer *buffer = pw_stream_dequeue_buffer(m_stream)) {
      if (!hasPicture(buffer)) { // e.g. only the cursor moved
        pw_stream_queue_buffer(m_stream, buffer);
        continue;
      }
      if (newest != nullptr)
        pw_stream_queue_buffer(m_stream, newest);
      newest = buffer;
    }
    if (newest == nullptr)
      return;
    QImage picture = toQImage(newest->buffer->datas[0]);
    pw_stream_queue_buffer(m_stream, newest);
    if (picture.isNull())
      return;
    std::scoped_lock lock{m_mutex};
    m_picture = std::move(picture);
    m_fresh = true;
    m_arrived.notify_all();
  }

  static bool hasPicture(const pw_buffer *buffer)
  {
    if (buffer->buffer->n_datas == 0)
      return false;
    const spa_data &data = buffer->buffer->datas[0];
    return data.data != nullptr && data.chunk->size > 0 && (data.chunk->flags & SPA_CHUNK_FLAG_CORRUPTED) == 0;
  }

  QImage toQImage(const spa_data &data) const
  {
    const auto width = static_cast<int>(m_format.size.width);
    const auto height = static_cast<int>(m_format.size.height);
    const qsizetype stride = data.chunk->stride;
    if (width <= 0 || height <= 0 || width > kMaxPictureSide || height > kMaxPictureSide || stride < width * 4 ||
        data.chunk->offset + static_cast<quint64>(stride) * (height - 1) + width * 4 > data.maxsize)
      return {};

    const bool swapped = m_format.format == SPA_VIDEO_FORMAT_RGBx || m_format.format == SPA_VIDEO_FORMAT_RGBA;
    const auto *pixels = static_cast<const uchar *>(data.data) + data.chunk->offset;
    // a screen has no transparency; the alpha byte may hold anything
    const QImage view(pixels, width, height, stride, swapped ? QImage::Format_RGBX8888 : QImage::Format_RGB32);
    if (swapped)
      return view.convertToFormat(QImage::Format_RGB32);
    QImage picture(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
      const auto *from = reinterpret_cast<const QRgb *>(view.constScanLine(y));
      auto *to = reinterpret_cast<QRgb *>(picture.scanLine(y));
      std::transform(from, from + width, to, [](QRgb pixel) { return pixel | 0xff000000; });
    }
    return picture;
  }

  pw_thread_loop *m_loop = nullptr;
  pw_context *m_context = nullptr;
  pw_core *m_core = nullptr;
  pw_stream *m_stream = nullptr;
  spa_hook m_listener{};
  spa_video_info_raw m_format{}; //!< PipeWire thread only

  std::mutex m_mutex;
  std::condition_variable m_arrived;
  QImage m_picture;
  bool m_fresh = false;
  bool m_failed = false;
};

class WaylandCapturer : public ScreenCapturer
{
public:
  WaylandCapturer() : m_context(g_main_context_new())
  {
  }

  ~WaylandCapturer() override
  {
    m_stream.reset();
    closeSession();
    if (m_portal != nullptr)
      g_object_unref(m_portal);
    g_main_context_unref(m_context);
  }

  std::vector<QRect> displays() override
  {
    if (m_state == State::Idle)
      openSession();
    QElapsedTimer timer;
    timer.start();
    iterate();
    while (m_state == State::Asking && timer.elapsed() < kPortalWaitMs) {
      QThread::msleep(10);
      iterate();
    }
    std::vector<QRect> rects;
    for (const auto &source : m_sources)
      rects.push_back(source.rect);
    return rects;
  }

  Status start(int index, const QSize &, int fps) override
  {
    switch (m_state) {
      using enum State;
    case Asking:
      m_detail = QStringLiteral("waiting for an answer to the screen sharing dialog");
      return Status::Waiting;
    case Refused:
      return Status::Denied;
    case Idle:
      return Status::Failed;
    default:
      break;
    }

    const int source = std::clamp(index, 0, static_cast<int>(m_sources.size()) - 1);
    if (m_stream && !m_stream->failed() && source == m_source && fps == m_fps) {
      m_stream->repeat();
      return Status::Ok;
    }
    m_stream = std::make_unique<PipeWireStream>();
    m_source = source;
    m_fps = fps;
    const int fd = xdp_session_open_pipewire_remote(m_session);
    if (fd < 0 || !m_stream->open(fd, m_sources[static_cast<size_t>(source)].node, fps)) {
      m_stream.reset();
      m_detail = QStringLiteral("can't connect to PipeWire");
      return Status::Failed;
    }
    return Status::Ok;
  }

  QImage grab(int timeoutMs) override
  {
    iterate();
    return m_stream ? m_stream->take(timeoutMs) : QImage();
  }

  void stop() override
  {
    m_stream.reset();
  }

  bool ended() override
  {
    return !m_stream || m_stream->failed();
  }

  QString detail() const override
  {
    return m_detail;
  }

private:
  enum class State
  {
    Idle,
    Asking, //!< the portal is working, or the user hasn't answered yet
    Refused,
    Open
  };

  struct Source
  {
    uint32_t node = 0;
    QRect rect;
  };

  //! Handed to the portal's callbacks, which may come after this object is gone
  struct Request
  {
    WaylandCapturer *owner = nullptr;
  };

  //! Makes the portal's answers arrive in our own context; the core's belongs to other threads
  class ContextScope
  {
  public:
    explicit ContextScope(GMainContext *context) : m_context(context)
    {
      g_main_context_push_thread_default(m_context);
    }
    ~ContextScope()
    {
      g_main_context_pop_thread_default(m_context);
    }
    ContextScope(const ContextScope &) = delete;
    ContextScope &operator=(const ContextScope &) = delete;

  private:
    GMainContext *m_context;
  };

  void iterate()
  {
    ContextScope scope(m_context);
    while (g_main_context_iteration(m_context, FALSE)) {
      // keep going until nothing is waiting
    }
  }

  void openSession()
  {
    ContextScope scope(m_context);
    closeSession();
    if (m_portal == nullptr)
      m_portal = xdp_portal_new();
    m_state = State::Asking;
    m_cancellable = g_cancellable_new();
    m_request = new Request{this};
    const auto token = Settings::value(Settings::Client::XdpScreenCastToken).toString().toUtf8();
    xdp_portal_create_screencast_session(
        m_portal, XDP_OUTPUT_MONITOR, XDP_SCREENCAST_FLAG_MULTIPLE, XDP_CURSOR_MODE_EMBEDDED,
        XDP_PERSIST_MODE_PERSISTENT, token.isEmpty() ? nullptr : token.constData(), m_cancellable,
        [](GObject *portal, GAsyncResult *result, gpointer data) {
          GError *error = nullptr;
          auto *session = xdp_portal_create_screencast_session_finish(XDP_PORTAL(portal), result, &error);
          auto *request = static_cast<Request *>(data);
          if (request->owner != nullptr) {
            request->owner->sessionCreated(session, error);
          } else {
            if (session != nullptr)
              g_object_unref(session);
            delete request;
          }
          g_clear_error(&error);
        },
        m_request
    );
  }

  void sessionCreated(XdpSession *session, const GError *error)
  {
    if (session == nullptr) {
      requestFailed(error);
      return;
    }
    m_session = session;
    m_closedSignal = g_signal_connect(
        session, "closed",
        G_CALLBACK(+[](XdpSession *, gpointer self) { static_cast<WaylandCapturer *>(self)->sessionClosed(); }), this
    );
    xdp_session_start(
        session, nullptr, m_cancellable,
        [](GObject *object, GAsyncResult *result, gpointer data) {
          GError *failure = nullptr;
          const bool started = xdp_session_start_finish(XDP_SESSION(object), result, &failure);
          auto *request = static_cast<Request *>(data);
          if (request->owner != nullptr)
            request->owner->sessionStarted(started, failure);
          else
            delete request;
          g_clear_error(&failure);
        },
        m_request
    );
  }

  void sessionStarted(bool started, const GError *error)
  {
    if (!started) {
      requestFailed(error);
      return;
    }
    finishRequest();
    if (char *token = xdp_session_get_restore_token(m_session); token != nullptr) {
      Settings::setValue(Settings::Client::XdpScreenCastToken, QString::fromUtf8(token));
      g_free(token);
    }
    readSources();
    if (m_sources.empty()) {
      m_state = State::Idle;
      m_detail = QStringLiteral("the desktop shared no display");
      return;
    }
    LOG_INFO("remote view: the desktop shares %d display(s)", static_cast<int>(m_sources.size()));
    m_state = State::Open;
  }

  void readSources()
  {
    m_sources.clear();
    GVariant *streams = xdp_session_get_streams(m_session);
    if (streams == nullptr)
      return;
    GVariantIter iter;
    g_variant_iter_init(&iter, streams);
    guint32 node = 0;
    GVariant *properties = nullptr;
    while (g_variant_iter_next(&iter, "(u@a{sv})", &node, &properties)) {
      gint32 x = 0;
      gint32 y = 0;
      gint32 width = 0;
      gint32 height = 0;
      g_variant_lookup(properties, "position", "(ii)", &x, &y);
      g_variant_lookup(properties, "size", "(ii)", &width, &height);
      m_sources.push_back({node, QRect(x, y, width, height)});
      g_variant_unref(properties);
    }
    // the portal doesn't say which display is the main one; keep the order steady at least
    std::ranges::sort(m_sources, {}, [](const Source &source) { return std::pair(source.rect.x(), source.rect.y()); });
  }

  void requestFailed(const GError *error)
  {
    finishRequest();
    const bool refused = error != nullptr && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
    // ask again only when the view is opened again, not every time the sender retries
    m_state = refused ? State::Refused : State::Idle;
    m_detail = refused ? QString::fromLatin1(kSharingDeclined)
                       : QStringLiteral("the desktop's screen sharing failed: %1")
                             .arg(error != nullptr ? QString::fromUtf8(error->message) : QStringLiteral("unknown"));
  }

  void finishRequest()
  {
    delete m_request;
    m_request = nullptr;
    g_clear_object(&m_cancellable);
  }

  //! The user stopped sharing from the desktop's own indicator, or the desktop did
  void sessionClosed()
  {
    if (m_state != State::Open)
      return;
    LOG_INFO("remote view: the desktop stopped sharing the screen");
    m_stream.reset();
    m_sources.clear();
    m_state = State::Refused;
    m_detail = QString::fromLatin1(kSharingDeclined);
  }

  void closeSession()
  {
    if (m_request != nullptr) {
      // takes the dialog off the screen
      g_cancellable_cancel(m_cancellable);
      QElapsedTimer timer;
      timer.start();
      iterate();
      while (m_request != nullptr && timer.elapsed() < kCancelWaitMs) {
        QThread::msleep(10);
        iterate();
      }
      if (m_request != nullptr) {
        m_request->owner = nullptr; // the late answer frees it
        m_request = nullptr;
      }
      g_clear_object(&m_cancellable);
    }
    if (m_session != nullptr) {
      g_signal_handler_disconnect(m_session, m_closedSignal);
      xdp_session_close(m_session);
      g_clear_object(&m_session);
    }
    m_sources.clear();
  }

  GMainContext *m_context;
  XdpPortal *m_portal = nullptr;
  XdpSession *m_session = nullptr;
  GCancellable *m_cancellable = nullptr;
  Request *m_request = nullptr;
  gulong m_closedSignal = 0;

  State m_state = State::Idle;
  std::vector<Source> m_sources;
  std::unique_ptr<PipeWireStream> m_stream;
  int m_source = 0;
  int m_fps = 0;
  QString m_detail;
};

} // namespace

std::unique_ptr<ScreenCapturer> createWaylandScreenCapturer()
{
  return std::make_unique<WaylandCapturer>();
}

} // namespace deskflow::remote
