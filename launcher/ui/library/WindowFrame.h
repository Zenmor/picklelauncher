// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - our own title bar on Windows (pickle-library)
 *
 *  The window keeps the native frame styles, so resizing, snapping, the shadow and the minimize/maximize animations
 *  stay Windows' own; only the system title bar is gone. WM_NCCALCSIZE gives the whole window to the client area and
 *  WM_NCHITTEST says which of our widgets act as the title bar: a widget marked with markCaption() drags the window
 *  (and maximizes it on a double click), the button named "windowMaximize" is reported as the maximize button, so
 *  Windows 11 shows Snap Layouts over it.
 *
 *  Qt maximizes a frameless window by resizing it to the screen, which is not a real maximized window (no snap, no
 *  restore size). Maximize and restore therefore always go through ShowWindow().
 *
 *  Other systems keep their native title bar: create() returns nullptr there.
 */

#pragma once

#include <QAbstractNativeEventFilter>
#include <QList>
#include <QObject>
#include <QPointer>

class QMainWindow;
class QToolButton;
class QWidget;

class WindowFrame : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
   public:
    /** Takes over the title bar of the window, or returns nullptr where the system title bar stays. */
    static WindowFrame* create(QMainWindow* window);
    ~WindowFrame() override;

    /** Minimize, Maximize / Restore Down and Close, each button 46 px wide and height px tall. */
    QWidget* createButtons(QWidget* parent, int height);

    /** The widget (not its child buttons) drags the window like a title bar. */
    static void markCaption(QWidget* widget);

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

   protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    explicit WindowFrame(QMainWindow* window);
    void applyFrameStyle();
    void toggleMaximized();
    void updateMaximizeButtons();
    void setMaximizeHover(bool hover);

    QMainWindow* m_window;
    QList<QPointer<QToolButton>> m_maximizeButtons;
    bool m_maximizeHover = false;
    bool m_shown = false;
};
