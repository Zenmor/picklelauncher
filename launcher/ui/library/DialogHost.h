// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - dialogs open inside the main window (pickle-library)
 *
 *  Every dialog whose parent lives in the main window is shown as a card in the middle of the window, over a dimmed
 *  backdrop, instead of as a window of its own. The dialog keeps working as before (exec(), open(), show(), Esc, the
 *  default button, its result): it only becomes a child widget of the card. That happens while it is built, before Qt
 *  makes a native window for it (when it sets its title, or at its first polish); one that has a native window already stays a
 *  window of its own.
 *
 *  While a card is up, the rest of the window is disabled, so the dialog is modal like before; a dialog opened from a
 *  dialog gets a card of its own on top. Closing the window (Alt+F4) closes the top dialog instead.
 *
 *  Not moved: dialogs of other windows (a popped-out instance window), file dialogs, and the dialogs of a widget that
 *  has the property KeepDialogs (pages that embed a dialog themselves).
 */

#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QWidget>

class QDialog;
class QFrame;
class QLabel;
class QMainWindow;
class QToolButton;
class QVariantAnimation;
class QVBoxLayout;
class DialogSheet;

class DialogHost : public QObject {
    Q_OBJECT

   public:
    /** Shows the dialogs of window inside it from now on. */
    static void install(QMainWindow* window);

    /** A widget with this property set to true keeps the dialogs it is the parent of as they are. */
    static constexpr const char* KeepDialogs = "keepDialogs";

   protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

   private:
    explicit DialogHost(QMainWindow* window);
    bool wants(QDialog* dialog) const;
    void adopt(QDialog* dialog);
    void sheetShown(DialogSheet* sheet);
    void sheetHidden(DialogSheet* sheet);

    QMainWindow* m_window;
    QList<DialogSheet*> m_visible;  // the cards on screen, the top one last
    QList<QPointer<QWidget>> m_disabled;
    QPointer<QWidget> m_focus;
};

/** One dialog inside the window: the dimmed backdrop over the whole window and the card with the title, a close button and the dialog. */
class DialogSheet : public QWidget {
    Q_OBJECT

   public:
    DialogSheet(QDialog* dialog, QWidget* realParent, QWidget* window);
    ~DialogSheet() override;

    QDialog* dialog() const { return m_dialog; }
    /** The parent the dialog had before it moved into the card. */
    QWidget* realParent() const { return m_realParent; }
    void setInteractive(bool interactive);
    void focusDialog();

   signals:
    void shown(DialogSheet* sheet);
    void hidden(DialogSheet* sheet);

   protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

   private:
    void showSheet();
    void hideSheet();
    void scheduleLayout();
    void layoutCard();

    QPointer<QDialog> m_dialog;
    QPointer<QWidget> m_realParent;
    QFrame* m_card = nullptr;
    QWidget* m_header = nullptr;
    QLabel* m_title = nullptr;
    QToolButton* m_close = nullptr;
    QVBoxLayout* m_layout = nullptr;
    QVariantAnimation* m_fade = nullptr;
    QSize m_asked;  // the size the dialog gave itself before it was first shown
    qreal m_dim = 0;
    bool m_placed = false;
    bool m_centered = false;
    bool m_up = false;
    bool m_layoutPending = false;
};
