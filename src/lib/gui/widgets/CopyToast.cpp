/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "CopyToast.h"

#include <QCursor>
#include <QDateTime>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QTimer>

#if defined(Q_OS_MACOS)
#include "gui/OSXHelpers.h"
#endif

namespace {
constexpr qint64 kFadeIn = 120;
constexpr qint64 kFadeOut = 280;
constexpr int kTitlePixelSize = 14;
constexpr int kDetailPixelSize = 13;
constexpr int kPaddingX = 16;
constexpr int kPaddingY = 11;
constexpr int kIconSize = 26;
constexpr int kGap = 12;
constexpr int kLineGap = 2;
constexpr int kPreviewHeight = 40;
constexpr int kMaxPreviewWidth = 72;
constexpr int kMaxTextWidth = 420;
constexpr int kMinTextWidth = 140;
//! Distance from the bottom of the screen's usable area (above the Dock).
constexpr int kBottomMargin = 72;
//! Room around the pill for its shadow.
constexpr int kShadow = 12;
constexpr int kBackgroundAlpha = 215;
constexpr int kMaxDetailLines = 3;

qint64 now()
{
  return QDateTime::currentMSecsSinceEpoch();
}

QColor accentFor(CopyToast::State state)
{
  switch (state) {
  case CopyToast::State::Warning:
    return QColor(0xff, 0xb3, 0x40);
  case CopyToast::State::Failure:
    return QColor(0xff, 0x5f, 0x57);
  case CopyToast::State::Success:
  default:
    return QColor(0x34, 0xc7, 0x59);
  }
}
} // namespace

CopyToast::CopyToast(QWidget *parent)
    : QWidget(
          parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput |
                      Qt::WindowDoesNotAcceptFocus | Qt::X11BypassWindowManagerHint
      ),
      m_timer{new QTimer(this)}
{
  setAttribute(Qt::WA_TranslucentBackground);
  setAttribute(Qt::WA_ShowWithoutActivating);
  setAttribute(Qt::WA_TransparentForMouseEvents);
  // Tool windows are hidden on macOS when the app is not active, which is nearly always for deskflow.
  setAttribute(Qt::WA_MacAlwaysShowToolWindow);
  setFocusPolicy(Qt::NoFocus);
  setWindowTitle(QStringLiteral("Deskflow copy hint"));

  m_timer->setInterval(16);
  connect(m_timer, &QTimer::timeout, this, &CopyToast::tick);
}

void CopyToast::present(const Content &content, int lifetimeMs)
{
  const bool wasShowing = isShowing();
  m_content = content;

  layoutForScreen();
  if (!isVisible()) {
    show();
#if defined(Q_OS_MACOS)
    macMakeFloatingOverlay(this);
    macOSOrderFrontWithoutActivating(this);
#endif
  }

  // count from when it is on screen: the first layout and show can take a while (fonts)
  const auto t = now();
  // replacing a hint on screen doesn't fade in again, it just changes
  if (!wasShowing)
    m_shownAt = t;
  m_expiresAt = t + lifetimeMs;
  if (!m_timer->isActive())
    m_timer->start();
  update();
}

void CopyToast::setTitle(const QString &title)
{
  if (!isShowing() || m_content.title == title)
    return;
  m_content.title = title;
  layoutForScreen();
  update();
}

bool CopyToast::isShowing() const
{
  return isVisible() && now() < m_expiresAt;
}

void CopyToast::tick()
{
  const auto t = now();

  // stay while the pointer rests on it, so there is time to read a long preview
  if (m_pill.isValid() && m_expiresAt - t < kFadeOut * 2 &&
      m_pill.translated(geometry().topLeft()).contains(QCursor::pos())) {
    m_expiresAt = t + kFadeOut * 2;
  }

  if (t >= m_expiresAt) {
    m_timer->stop();
    hide();
    m_content = {};
    return;
  }
  update();
}

QFont CopyToast::titleFont() const
{
  QFont f = font();
  f.setPixelSize(kTitlePixelSize);
  f.setWeight(QFont::DemiBold);
  return f;
}

QFont CopyToast::detailFont() const
{
  QFont f = font();
  f.setPixelSize(kDetailPixelSize);
  return f;
}

QSize CopyToast::contentSize(int *textWidthOut) const
{
  const QFontMetrics titleMetrics(titleFont());
  const QFontMetrics detailMetrics(detailFont());

  int textWidth = titleMetrics.horizontalAdvance(m_content.title);
  if (!m_content.detail.isEmpty())
    textWidth = qMax(textWidth, detailMetrics.horizontalAdvance(m_content.detail));
  textWidth = qBound(kMinTextWidth, textWidth, kMaxTextWidth);
  if (textWidthOut)
    *textWidthOut = textWidth;

  int textHeight = titleMetrics.height();
  if (!m_content.detail.isEmpty())
    textHeight += kLineGap + detailHeight(textWidth);

  int width = kPaddingX + kIconSize + kGap + textWidth + kPaddingX;
  int height = qMax(kIconSize, textHeight);
  if (!m_content.thumbnail.isNull() || m_content.swatch.isValid()) {
    int previewWidth = kPreviewHeight;
    if (!m_content.thumbnail.isNull()) {
      const auto size = m_content.thumbnail.size().scaled(kMaxPreviewWidth, kPreviewHeight, Qt::KeepAspectRatio);
      previewWidth = size.width();
    }
    width += kGap + previewWidth;
    height = qMax(height, kPreviewHeight);
  }
  return {width, height + 2 * kPaddingY};
}

int CopyToast::detailHeight(int textWidth) const
{
  const QFontMetrics metrics(detailFont());
  if (!m_content.wrapDetail)
    return metrics.height();
  const auto bounds = metrics.boundingRect(QRect(0, 0, textWidth, 10000), Qt::TextWordWrap, m_content.detail);
  return qMin(bounds.height(), metrics.lineSpacing() * kMaxDetailLines);
}

void CopyToast::layoutForScreen()
{
  // the screen being worked on: where the pointer is
  QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
  if (!screen)
    screen = QGuiApplication::primaryScreen();
  if (!screen)
    return;

  const auto size = contentSize(&m_textWidth);
  const auto area = screen->availableGeometry();
  const int width = qMin(size.width(), area.width() - 2 * kShadow);
  m_pill = QRect(kShadow, kShadow, width, size.height());

  const int windowWidth = width + 2 * kShadow;
  const int windowHeight = size.height() + 2 * kShadow;
  const int x = area.x() + (area.width() - windowWidth) / 2;
  const int y = area.y() + area.height() - windowHeight - kBottomMargin + kShadow;
  setGeometry(x, y, windowWidth, windowHeight);
}

qreal CopyToast::opacity() const
{
  const auto t = now();
  qreal value = 1.0;
  if (t - m_shownAt < kFadeIn)
    value = qreal(t - m_shownAt) / kFadeIn;
  const auto remaining = m_expiresAt - t;
  if (remaining < kFadeOut)
    value = qMin(value, qMax<qreal>(0, qreal(remaining) / kFadeOut));
  return value;
}

void CopyToast::paintEvent(QPaintEvent *)
{
  if (!m_pill.isValid())
    return;

  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setRenderHint(QPainter::TextAntialiasing);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  painter.setOpacity(opacity());

  const qreal radius = m_pill.height() / 2.0 > 22 ? 22 : m_pill.height() / 2.0;

  // soft shadow: a few widening, fainter outlines
  for (int i = kShadow; i > 0; i -= 3) {
    QPainterPath shadow;
    shadow.addRoundedRect(QRectF(m_pill).adjusted(-i, -i + 3, i, i + 3), radius + i, radius + i);
    painter.fillPath(shadow, QColor(0, 0, 0, 7));
  }

  QPainterPath pill;
  pill.addRoundedRect(QRectF(m_pill), radius, radius);
  painter.fillPath(pill, QColor(28, 28, 30, kBackgroundAlpha));
  painter.setPen(QPen(QColor(255, 255, 255, 30), 1));
  painter.drawPath(pill);

  // status icon: a filled circle with a check, an exclamation mark or a cross
  const QColor accent = accentFor(m_content.state);
  const QRectF icon(m_pill.left() + kPaddingX, m_pill.center().y() - kIconSize / 2.0 + 0.5, kIconSize, kIconSize);
  painter.setPen(Qt::NoPen);
  painter.setBrush(accent);
  painter.drawEllipse(icon);
  QPen mark(Qt::white, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
  painter.setPen(mark);
  painter.setBrush(Qt::NoBrush);
  const auto c = icon.center();
  const qreal u = kIconSize / 26.0;
  switch (m_content.state) {
  case State::Success: {
    QPainterPath check;
    check.moveTo(c.x() - 5.5 * u, c.y() + 0.5 * u);
    check.lineTo(c.x() - 1.5 * u, c.y() + 4.5 * u);
    check.lineTo(c.x() + 6 * u, c.y() - 4 * u);
    painter.drawPath(check);
    break;
  }
  case State::Warning:
    painter.drawLine(QPointF(c.x(), c.y() - 6 * u), QPointF(c.x(), c.y() + 1.5 * u));
    painter.drawPoint(QPointF(c.x(), c.y() + 5.5 * u));
    break;
  case State::Failure:
    painter.drawLine(QPointF(c.x() - 4.5 * u, c.y() - 4.5 * u), QPointF(c.x() + 4.5 * u, c.y() + 4.5 * u));
    painter.drawLine(QPointF(c.x() + 4.5 * u, c.y() - 4.5 * u), QPointF(c.x() - 4.5 * u, c.y() + 4.5 * u));
    break;
  }

  // preview on the right: image thumbnail or colour swatch
  int textRight = m_pill.right() - kPaddingX;
  if (!m_content.thumbnail.isNull() || m_content.swatch.isValid()) {
    QSize previewSize(kPreviewHeight, kPreviewHeight);
    if (!m_content.thumbnail.isNull())
      previewSize = m_content.thumbnail.size().scaled(kMaxPreviewWidth, kPreviewHeight, Qt::KeepAspectRatio);
    const QRectF preview(
        textRight - previewSize.width() + 1, m_pill.center().y() - previewSize.height() / 2.0 + 0.5,
        previewSize.width(), previewSize.height()
    );
    QPainterPath clip;
    clip.addRoundedRect(preview, 6, 6);
    painter.save();
    painter.setClipPath(clip);
    if (!m_content.thumbnail.isNull()) {
      painter.drawImage(preview, m_content.thumbnail);
    } else {
      painter.fillRect(preview, m_content.swatch);
    }
    painter.restore();
    painter.setPen(QPen(QColor(255, 255, 255, 60), 1));
    painter.drawPath(clip);
    textRight = int(preview.left()) - kGap;
  }

  // title and detail
  const int textLeft = int(icon.right()) + kGap;
  const int textWidth = qMax(0, qMin(m_textWidth, textRight - textLeft + 2));
  const QFont tFont = titleFont();
  const QFont dFont = detailFont();
  const QFontMetrics titleMetrics(tFont);
  const QFontMetrics detailMetrics(dFont);
  const int detailTextHeight = m_content.detail.isEmpty() ? 0 : detailHeight(textWidth);
  int textHeight = titleMetrics.height();
  if (!m_content.detail.isEmpty())
    textHeight += kLineGap + detailTextHeight;
  int y = m_pill.center().y() - textHeight / 2 + 1;

  painter.setFont(tFont);
  painter.setPen(Qt::white);
  painter.drawText(
      QRect(textLeft, y, textWidth, titleMetrics.height()), Qt::AlignLeft | Qt::AlignVCenter,
      titleMetrics.elidedText(m_content.title, Qt::ElideRight, textWidth)
  );
  if (!m_content.detail.isEmpty()) {
    y += titleMetrics.height() + kLineGap;
    painter.setFont(dFont);
    painter.setPen(QColor(255, 255, 255, 170));
    if (m_content.wrapDetail) {
      painter.drawText(
          QRect(textLeft, y, textWidth, detailTextHeight), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
          m_content.detail
      );
    } else {
      painter.drawText(
          QRect(textLeft, y, textWidth, detailMetrics.height()), Qt::AlignLeft | Qt::AlignVCenter,
          detailMetrics.elidedText(m_content.detail, Qt::ElideRight, textWidth)
      );
    }
  }
}
