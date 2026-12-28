// SPDX-License-Identifier: GPL-3.0-only

#include "DialogHost.h"

#include <QApplication>
#include <QDialog>
#include <QEvent>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariantAnimation>

#include <algorithm>

#include "ui/library/WindowFrame.h"

namespace {

constexpr int SideMargin = 32;  // between the card and the window edge
constexpr int EndMargin = 24;   // the same above and below
constexpr int MinCardWidth = 420;
constexpr int LargeDialog = 700;  // a dialog asking for this width or more is a big one (New Instance, Download Mods): it gets the room
const QSize LargeCard(1180, 820);
constexpr int BackdropAlpha = 150;

const QString CardName = QStringLiteral("sheetCard");

}  // namespace

// ---------------------------------------------------------------- DialogHost

void DialogHost::install(QMainWindow* window)
{
    if (window)
        new DialogHost(window);
}

DialogHost::DialogHost(QMainWindow* window) : QObject(window), m_window(window)
{
    qApp->installEventFilter(this);
}

bool DialogHost::wants(QDialog* dialog) const
{
    if (!dialog->isWindow() || dialog->windowType() != Qt::Dialog || dialog->testAttribute(Qt::WA_DontShowOnScreen))
        return false;
    if (qobject_cast<QFileDialog*>(dialog))
        return false;
    QWidget* parent = dialog->parentWidget();
    if (!parent || parent->property(KeepDialogs).toBool())
        return false;
    return parent->window() == m_window && m_window->isVisible();
}

void DialogHost::adopt(QDialog* dialog)
{
    // a dialog made with the card of another dialog as its parent (code that passes its own parentWidget() on) belongs to that dialog's
    // parent
    QWidget* realParent = dialog->parentWidget();
    if (realParent->objectName() == CardName)
        if (auto* sheet = qobject_cast<DialogSheet*>(realParent->parentWidget()))
            realParent = sheet->realParent();
    auto* sheet = new DialogSheet(dialog, realParent, m_window);
    connect(sheet, &DialogSheet::shown, this, &DialogHost::sheetShown);
    connect(sheet, &DialogSheet::hidden, this, &DialogHost::sheetHidden);
    connect(sheet, &QObject::destroyed, this,
            [this](QObject* gone) { m_visible.removeIf([gone](DialogSheet* s) { return static_cast<QObject*>(s) == gone; }); });
}

void DialogHost::sheetShown(DialogSheet* sheet)
{
    if (m_visible.contains(sheet))
        return;
    if (m_visible.isEmpty()) {
        // the rest of the window takes no input while a dialog is up: it is modal, like it was as a window
        m_focus = QApplication::focusWidget();
        for (auto* child : m_window->findChildren<QWidget*>(Qt::FindDirectChildrenOnly)) {
            if (qobject_cast<DialogSheet*>(child) || child->isWindow() || !child->isEnabled())
                continue;
            child->setEnabled(false);
            m_disabled << child;
        }
    } else {
        m_visible.last()->setInteractive(false);
    }
    sheet->setInteractive(true);
    m_visible << sheet;
}

void DialogHost::sheetHidden(DialogSheet* sheet)
{
    const qsizetype at = m_visible.indexOf(sheet);
    if (at < 0)
        return;
    const bool top = at == m_visible.size() - 1;
    m_visible.removeAt(at);
    if (!top)
        return;
    if (!m_visible.isEmpty()) {
        m_visible.last()->setInteractive(true);
        m_visible.last()->focusDialog();
        return;
    }
    for (const auto& widget : std::as_const(m_disabled))
        if (widget)
            widget->setEnabled(true);
    m_disabled.clear();
    if (m_focus)
        m_focus->setFocus(Qt::OtherFocusReason);
}

bool DialogHost::eventFilter(QObject* watched, QEvent* event)
{
    const QEvent::Type type = event->type();
    if ((type == QEvent::WindowTitleChange || type == QEvent::Polish) && watched->isWidgetType()) {
        // The dialog moves into a card before Qt makes a native window for it: taking a window that exists apart crashes Qt later on a
        // geometry event Windows had queued for it. Nearly every dialog sets its title while it is built (retranslateUi, QMessageBox,
        // QInputDialog), at a point where none of its children is half made; the first polish catches the rest. A dialog that already
        // has its native window stays a window.
        auto* widget = static_cast<QWidget*>(watched);
        if (widget->isWindow() && !widget->testAttribute(Qt::WA_WState_Created))
            if (auto* dialog = qobject_cast<QDialog*>(watched); dialog && wants(dialog))
                adopt(dialog);
    } else if (type == QEvent::Close && watched == m_window && event->spontaneous() && !m_visible.isEmpty()) {
        // Alt+F4 or Close in the taskbar closes the dialog on top, as it would with the dialog as a window of its own
        event->ignore();
        if (QDialog* dialog = m_visible.last()->dialog())
            dialog->close();
        return true;
    }
    return QObject::eventFilter(watched, event);
}

// ---------------------------------------------------------------- DialogSheet

DialogSheet::DialogSheet(QDialog* dialog, QWidget* realParent, QWidget* window)
    : QWidget(window), m_dialog(dialog), m_realParent(realParent)
{
    setObjectName(QStringLiteral("dialogSheet"));
    WindowFrame::markCaption(this);  // the dimmed backdrop still moves the window
    hide();

    m_card = new QFrame(this);
    m_card->setObjectName(CardName);
    m_layout = new QVBoxLayout(m_card);
    m_layout->setContentsMargins(14, 10, 10, 12);
    m_layout->setSpacing(2);

    m_header = new QWidget(m_card);
    auto* header = new QHBoxLayout(m_header);
    header->setContentsMargins(8, 0, 0, 0);
    header->setSpacing(8);
    m_title = new QLabel(dialog->windowTitle(), m_header);
    m_title->setObjectName(QStringLiteral("sheetTitle"));
    m_title->setTextFormat(Qt::PlainText);
    header->addWidget(m_title, 1);
    m_close = new QToolButton(m_header);
    m_close->setObjectName(QStringLiteral("sheetClose"));
    QIcon glyph(QStringLiteral(":/themes/pickle/library/win-close.svg"));
    glyph.addFile(QStringLiteral(":/themes/pickle/library/win-close-hover.svg"), QSize(), QIcon::Active);
    m_close->setIcon(glyph);
    m_close->setIconSize(QSize(10, 10));
    m_close->setFixedSize(30, 30);
    m_close->setFocusPolicy(Qt::NoFocus);
    m_close->setToolTip(tr("Close"));
    m_close->setAccessibleName(tr("Close"));
    m_close->setCursor(Qt::PointingHandCursor);
    header->addWidget(m_close);
    m_layout->addWidget(m_header);
    connect(m_close, &QToolButton::clicked, this, [this] {
        if (m_dialog)
            m_dialog->close();  // like the X of a window: the dialog decides (a message box without a way out stays)
    });

    m_fade = new QVariantAnimation(this);
    m_fade->setStartValue(0.0);
    m_fade->setEndValue(1.0);
    m_fade->setDuration(140);
    m_fade->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_fade, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_dim = value.toReal();
        update();
    });

    // the dialog becomes a child of the card; it is placed in the card's layout when it is first shown (a layout would show it at once).
    // Focus given inside it before it was shown (QInputDialog does) is dropped first: it would move into the main window with it
    if (QWidget* focus = dialog->focusWidget())
        focus->clearFocus();
    dialog->setParent(m_card, Qt::Widget);
    dialog->installEventFilter(this);
    m_card->installEventFilter(this);
    window->installEventFilter(this);
    connect(dialog, &QObject::destroyed, this, [this] {
        hideSheet();
        deleteLater();
    });
    // the dialog's old parent no longer owns it: it still goes when that parent goes, as before
    if (realParent && realParent != window)
        connect(realParent, &QObject::destroyed, dialog, [dialog] { delete dialog; });
}

DialogSheet::~DialogSheet()
{
    if (m_dialog) {
        m_dialog->removeEventFilter(this);
        disconnect(m_dialog, nullptr, this, nullptr);
    }
    if (m_up)
        emit hidden(this);
}

void DialogSheet::setInteractive(bool interactive)
{
    m_card->setEnabled(interactive);
}

void DialogSheet::focusDialog()
{
    if (!m_dialog || !m_up)
        return;
    QWidget* focus = QApplication::focusWidget();
    if (focus && m_dialog->isAncestorOf(focus))
        return;
    const auto usable = [this](QWidget* w) { return w && m_dialog->isAncestorOf(w) && w->isVisible() && w->isEnabled(); };
    // the child that asked for focus while the dialog was built, the message box's default button, or the first one Tab would reach
    QWidget* target = m_dialog->focusWidget();
    if (!usable(target))
        if (auto* box = qobject_cast<QMessageBox*>(m_dialog.data()))
            target = box->defaultButton();
    if (!usable(target)) {
        target = nullptr;
        for (QWidget* w = m_dialog->nextInFocusChain(); w && w != m_dialog; w = w->nextInFocusChain())
            if (usable(w) && (w->focusPolicy() & Qt::TabFocus)) {
                target = w;
                break;
            }
    }
    (target ? target : m_dialog.data())->setFocus(Qt::TabFocusReason);
}

void DialogSheet::showSheet()
{
    if (!m_dialog)
        return;
    if (!m_placed) {
        m_asked = m_dialog->testAttribute(Qt::WA_Resized) ? m_dialog->size() : QSize();
        // the system's blue question/info glyph clashes with the card; warnings and errors keep theirs, they tell how serious it is
        if (auto* box = qobject_cast<QMessageBox*>(m_dialog.data()))
            if (box->icon() == QMessageBox::Question || box->icon() == QMessageBox::Information)
                box->setIcon(QMessageBox::NoIcon);
        m_layout->addWidget(m_dialog, 1);
        m_placed = true;
    }
    m_dialog->setSizeGripEnabled(false);  // the grip of a child resizes the main window
    // a layout that pins the dialog to its size hint (QInputDialog) would leave a narrow field in the middle of the card
    if (QLayout* own = m_dialog->layout(); own && own->sizeConstraint() == QLayout::SetMinAndMaxSize) {
        own->setSizeConstraint(QLayout::SetMinimumSize);
        m_dialog->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);  // the layout already set it once
    }
    m_title->setText(m_dialog->windowTitle());
    if (m_up)
        return;
    m_up = true;
    setGeometry(parentWidget()->rect());
    layoutCard();
    emit shown(this);
    show();
    raise();
    m_dim = 0;
    m_fade->start();
    QTimer::singleShot(0, this, &DialogSheet::focusDialog);
}

void DialogSheet::hideSheet()
{
    if (!m_up)
        return;
    m_up = false;
    m_fade->stop();
    hide();
    emit hidden(this);
}

void DialogSheet::scheduleLayout()
{
    if (m_layoutPending || !m_up)
        return;
    m_layoutPending = true;
    QTimer::singleShot(0, this, [this] {
        m_layoutPending = false;
        if (m_up)
            layoutCard();
    });
}

void DialogSheet::layoutCard()
{
    if (!m_dialog)
        return;
    const QRect area = rect().adjusted(SideMargin, EndMargin, -SideMargin, -EndMargin);
    const QMargins margins = m_layout->contentsMargins();
    const QSize chrome(margins.left() + margins.right(),
                       margins.top() + margins.bottom() + m_header->sizeHint().height() + m_layout->spacing());

    QSize want = m_dialog->sizeHint();
    if (!want.isValid())
        want = QSize(480, 320);
    want = want.expandedTo(m_asked).expandedTo(m_dialog->minimumSizeHint()).expandedTo(m_dialog->minimumSize());
    QSize card = want + chrome;
    if (want.width() >= LargeDialog)  // the big ones get the room a window would have had
        card = card.expandedTo(LargeCard);
    const QSize most = m_dialog->maximumSize();  // a fixed size (message boxes) stays that size
    if (most.width() < QWIDGETSIZE_MAX)
        card.setWidth(std::min(card.width(), most.width() + chrome.width()));
    if (most.height() < QWIDGETSIZE_MAX)
        card.setHeight(std::min(card.height(), most.height() + chrome.height()));
    card.setWidth(std::max(card.width(), MinCardWidth));
    // a card that is up never gets narrower: text that changes (progress status) would make it jump. Not for a fixed size (message
    // boxes): theirs is only known once they are shown
    if (m_card->isVisible() && most.width() >= QWIDGETSIZE_MAX)
        card.setWidth(std::max(card.width(), m_card->width()));
    card = card.boundedTo(area.size());
    const bool centered = most.width() < QWIDGETSIZE_MAX;
    if (centered != m_centered) {  // setAlignment() asks for a layout pass every time
        m_centered = centered;
        m_layout->setAlignment(m_dialog.data(), centered ? Qt::AlignHCenter : Qt::Alignment());
    }

    QRect geometry(QPoint(), card);
    geometry.moveCenter(area.center());
    m_card->setGeometry(geometry);
}

bool DialogSheet::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_dialog) {
        switch (event->type()) {
            case QEvent::ShowToParent:
                showSheet();
                break;
            case QEvent::HideToParent:
                hideSheet();
                break;
            case QEvent::WindowTitleChange:
                m_title->setText(m_dialog->windowTitle());
                break;
            case QEvent::LayoutRequest:
                scheduleLayout();
                break;
            case QEvent::Resize:
                // a dialog that resizes itself (adjustSize) goes back to its place in the card; this settles after one pass, as the
                // layout gives it the same size again
                if (m_placed)
                    m_layout->invalidate();
                break;
            case QEvent::ParentChange:
                if (m_dialog->parentWidget() != m_card) {  // someone else placed it: it is not ours any more
                    m_dialog->removeEventFilter(this);
                    disconnect(m_dialog, nullptr, this, nullptr);
                    m_dialog = nullptr;
                    hideSheet();
                    deleteLater();
                }
                break;
            default:
                break;
        }
    } else if (watched == m_card && event->type() == QEvent::LayoutRequest) {
        scheduleLayout();
    } else if (watched == parentWidget() && event->type() == QEvent::Resize && m_up) {
        setGeometry(parentWidget()->rect());
        layoutCard();
    }
    return QWidget::eventFilter(watched, event);
}

void DialogSheet::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), QColor(0, 0, 0, qRound(BackdropAlpha * m_dim)));
}
