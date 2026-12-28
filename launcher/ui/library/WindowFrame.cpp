// SPDX-License-Identifier: GPL-3.0-only

#include "WindowFrame.h"

#include <QApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QIcon>
#include <QMainWindow>
#include <QStyle>
#include <QToolButton>
#include <QWindow>

#include "Application.h"
#include "settings/SettingsObject.h"

#ifdef Q_OS_WIN
#include <dwmapi.h>
#include <windows.h>
#include <windowsx.h>
#endif

namespace {

constexpr const char* CaptionProperty = "windowCaption";
constexpr int ButtonWidth = 46;  // the width of Windows' own caption buttons

QIcon glyph(const char* name)
{
    // the light glyph for the normal state, a white one while hovered (it sits on red for Close)
    QIcon icon(QStringLiteral(":/themes/pickle/library/%1.svg").arg(QLatin1String(name)));
    icon.addFile(QStringLiteral(":/themes/pickle/library/%1-hover.svg").arg(QLatin1String(name)), QSize(), QIcon::Active);
    return icon;
}

#ifdef Q_OS_WIN
HWND hwndOf(const QWidget* window)
{
    return reinterpret_cast<HWND>(window->internalWinId());
}

// the part of the window frame Windows hides off-screen when maximized, in device pixels
int frameThickness(HWND hwnd, bool vertical)
{
    const UINT dpi = GetDpiForWindow(hwnd);
    return GetSystemMetricsForDpi(vertical ? SM_CYFRAME : SM_CXFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}
#endif

}  // namespace

WindowFrame* WindowFrame::create([[maybe_unused]] QMainWindow* window)
{
#ifdef Q_OS_WIN
    if (APPLICATION->settings()->get("SystemTitleBar").toBool())
        return nullptr;  // the user's choice: the system title bar, like Linux and macOS
    return new WindowFrame(window);
#else
    return nullptr;
#endif
}

WindowFrame::WindowFrame(QMainWindow* window) : QObject(window), m_window(window)
{
    window->setWindowFlag(Qt::FramelessWindowHint, true);
    // Qt still reports the hidden title bar as a 31 px safe area and would push the nav bar down by it
    window->setAttribute(Qt::WA_ContentsMarginsRespectsSafeArea, false);
    window->winId();  // the native window now, so it has the frame styles before Qt shows (and maybe maximizes) it
    applyFrameStyle();
    window->installEventFilter(this);
    qApp->installNativeEventFilter(this);
}

WindowFrame::~WindowFrame()
{
    qApp->removeNativeEventFilter(this);
}

void WindowFrame::markCaption(QWidget* widget)
{
    widget->setProperty(CaptionProperty, true);
}

QWidget* WindowFrame::createButtons(QWidget* parent, int height)
{
    auto* box = new QWidget(parent);
    box->setObjectName(QStringLiteral("windowButtons"));
    markCaption(box);
    auto* layout = new QHBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    const auto button = [box, layout, height](const QString& name, const char* icon, const QString& tip) {
        auto* b = new QToolButton(box);
        b->setObjectName(name);
        b->setIcon(glyph(icon));
        b->setIconSize(QSize(10, 10));
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setFocusPolicy(Qt::NoFocus);
        b->setAutoRaise(true);
        b->setFixedSize(ButtonWidth, height);
        layout->addWidget(b);
        return b;
    };
    connect(button(QStringLiteral("windowMinimize"), "win-minimize", tr("Minimize")), &QToolButton::clicked, this, [this] {
#ifdef Q_OS_WIN
        ShowWindow(hwndOf(m_window), SW_MINIMIZE);
#endif
    });
    auto* maximize = button(QStringLiteral("windowMaximize"), "win-maximize", tr("Maximize"));
    connect(maximize, &QToolButton::clicked, this, &WindowFrame::toggleMaximized);  // clicks reach it only without Snap Layouts
    m_maximizeButtons.append(maximize);
    connect(button(QStringLiteral("windowClose"), "win-close", tr("Close")), &QToolButton::clicked, m_window, &QWidget::close);
    updateMaximizeButtons();
    return box;
}

void WindowFrame::applyFrameStyle()
{
#ifdef Q_OS_WIN
    const HWND hwnd = hwndOf(m_window);
    if (!hwnd)
        return;
    // Qt gives a frameless window WS_POPUP only; these bring back resizing, Aero Snap, the animations and the shadow
    const LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    const LONG_PTR wanted = style | WS_THICKFRAME | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    if (wanted != style)
        SetWindowLongPtr(hwnd, GWL_STYLE, wanted);
    const MARGINS shadow{ 0, 0, 1, 0 };  // one pixel of DWM frame keeps the drop shadow (and rounded corners on Windows 11)
    DwmExtendFrameIntoClientArea(hwnd, &shadow);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
#endif
}

void WindowFrame::toggleMaximized()
{
#ifdef Q_OS_WIN
    const HWND hwnd = hwndOf(m_window);
    if (IsZoomed(hwnd))
        ShowWindow(hwnd, SW_RESTORE);
    else if (m_window->isMaximized())
        m_window->showNormal();  // maximized by Qt (a restored window state), not by Windows
    else
        ShowWindow(hwnd, SW_MAXIMIZE);
#endif
}

void WindowFrame::updateMaximizeButtons()
{
    const bool maximized = m_window->isMaximized();
    for (const auto& button : m_maximizeButtons) {
        if (!button)
            continue;
        button->setIcon(glyph(maximized ? "win-restore" : "win-maximize"));
        button->setToolTip(maximized ? tr("Restore Down") : tr("Maximize"));
        button->setAccessibleName(button->toolTip());
    }
}

void WindowFrame::setMaximizeHover(bool hover)
{
    // Windows sends the maximize button non-client messages, so Qt never sees the mouse over it
    if (hover == m_maximizeHover)
        return;
    m_maximizeHover = hover;
    for (const auto& button : m_maximizeButtons) {
        if (!button)
            continue;
        button->setProperty("hover", hover);
        button->style()->unpolish(button);
        button->style()->polish(button);
        button->update();
    }
}

bool WindowFrame::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_window) {
        if (event->type() == QEvent::WindowStateChange) {
            updateMaximizeButtons();
        } else if (event->type() == QEvent::WinIdChange) {
            applyFrameStyle();
        } else if (event->type() == QEvent::Show && !m_shown) {
            m_shown = true;
#ifdef Q_OS_WIN
            // a restored maximized state was applied by Qt's frameless emulation; make it a real maximized window
            if (m_window->isMaximized() && !IsZoomed(hwndOf(m_window))) {
                m_window->setWindowState(m_window->windowState() & ~Qt::WindowMaximized);
                ShowWindow(hwndOf(m_window), SW_MAXIMIZE);
            }
#endif
        }
    }
    return QObject::eventFilter(watched, event);
}

bool WindowFrame::nativeEventFilter([[maybe_unused]] const QByteArray& eventType,
                                    [[maybe_unused]] void* message,
                                    [[maybe_unused]] qintptr* result)
{
#ifdef Q_OS_WIN
    auto* msg = static_cast<MSG*>(message);
    const HWND hwnd = hwndOf(m_window);
    if (!msg || !hwnd || msg->hwnd != hwnd)
        return false;
    // posted messages (all mouse input) come from the event dispatcher, which passes no result
    const auto answer = [result](LRESULT value) {
        if (result)
            *result = value;
        return true;
    };

    switch (msg->message) {
        case WM_NCCALCSIZE: {
            if (!msg->wParam)
                return false;
            // the client area is the whole window; a maximized window hangs over the screen edges by its frame
            if (IsZoomed(hwnd)) {
                auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam);
                const int x = frameThickness(hwnd, false);
                const int y = frameThickness(hwnd, true);
                params->rgrc[0].left += x;
                params->rgrc[0].right -= x;
                params->rgrc[0].top += y;
                params->rgrc[0].bottom -= y;
            }
            return answer(0);
        }
        case WM_NCHITTEST: {
            const POINT screen{ GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam) };
            if (!IsZoomed(hwnd)) {
                RECT r;
                GetWindowRect(hwnd, &r);
                const int band = MulDiv(6, int(GetDpiForWindow(hwnd)), 96);
                const bool left = screen.x < r.left + band, right = screen.x >= r.right - band;
                const bool top = screen.y < r.top + band, bottom = screen.y >= r.bottom - band;
                if (top)
                    return answer(left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP);
                if (bottom)
                    return answer(left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM);
                if (left || right)
                    return answer(left ? HTLEFT : HTRIGHT);
            }
            POINT client = screen;
            ScreenToClient(hwnd, &client);
            const qreal ratio = m_window->devicePixelRatioF();
            const QWidget* child = m_window->childAt(QPoint(qRound(client.x / ratio), qRound(client.y / ratio)));
            if (!child)
                return false;
            if (child->objectName() == QLatin1String("windowMaximize"))
                return answer(HTMAXBUTTON);
            if (child->property(CaptionProperty).toBool())
                return answer(HTCAPTION);
            return false;
        }
        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONDBLCLK:
            if (msg->wParam != HTMAXBUTTON)
                return false;
            return answer(0);  // Windows would draw its old caption button and track the mouse itself
        case WM_NCLBUTTONUP:
            if (msg->wParam != HTMAXBUTTON)
                return false;
            toggleMaximized();
            return answer(0);
        case WM_NCMOUSEMOVE:
            setMaximizeHover(msg->wParam == HTMAXBUTTON);
            if (m_maximizeHover) {
                TRACKMOUSEEVENT track{ sizeof(TRACKMOUSEEVENT), TME_LEAVE | TME_NONCLIENT, hwnd, 0 };
                TrackMouseEvent(&track);
            }
            return false;
        case WM_NCMOUSELEAVE:
        case WM_MOUSEMOVE:
            setMaximizeHover(false);
            return false;
        default:
            return false;
    }
#else
    return false;
#endif
}
