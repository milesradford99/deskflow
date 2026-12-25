/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QColor>
#include <QImage>
#include <QWidget>

class QTimer;

/**
 * @brief Small pill at the bottom centre of the screen that says what was just copied.
 *
 * One hint at a time: a new one replaces the old. It fades away on its own, stays while the
 * pointer is over it, never takes focus and lets clicks through.
 */
class CopyToast : public QWidget
{
  Q_OBJECT

public:
  enum class State
  {
    Success,
    Warning,
    Failure
  };
  Q_ENUM(State)

  struct Content
  {
    State state = State::Success;
    QString title;
    QString detail;
    QImage thumbnail;
    //! Shown as a swatch when valid (a copied colour value).
    QColor swatch;
    //! Let the detail run over several lines (a reason worth reading) instead of eliding it.
    bool wrapDetail = false;
  };

  explicit CopyToast(QWidget *parent = nullptr);

  void present(const Content &content, int lifetimeMs);
  //! Change the text of the hint on screen without restarting it.
  void setTitle(const QString &title);
  bool isShowing() const;
  const Content &content() const
  {
    return m_content;
  }

protected:
  void paintEvent(QPaintEvent *event) override;

private:
  void tick();
  void layoutForScreen();
  qreal opacity() const;
  QSize contentSize(int *textWidth) const;
  int detailHeight(int textWidth) const;
  QFont titleFont() const;
  QFont detailFont() const;

  Content m_content;
  QTimer *m_timer;
  qint64 m_shownAt = 0;
  qint64 m_expiresAt = 0;
  QRect m_pill;
  //! Width of the text column, decided when laid out so wrapping matches the height.
  int m_textWidth = 0;
};
