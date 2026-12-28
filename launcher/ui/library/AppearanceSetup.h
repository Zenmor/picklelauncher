// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QList>
#include <QPointer>
#include <QWidget>

class QVBoxLayout;
class QPushButton;

/**
 * The first-run look setup, in the style of Gale's welcome dialog: a card in the middle of the launcher window, over a dimmed and blurred
 * window, with two steps (accent color, background and presets, then where the menu bar sits with a closing note) and Back / Next. The choices
 * apply live, so the window behind the card shows them. It cannot be closed before the last step. Shown once (setting
 * AppearanceSetupDone) for new installs and for installs that come from Prism or an older Pickle Launcher.
 */
class AppearanceSetup : public QWidget {
    Q_OBJECT

   public:
    /** Opens the setup over the window of \a shell unless it was finished before. The shell, the menu bar and the status bar are blurred
     *  while it is up. */
    static void showIfNeeded(QWidget* shell);

   private:
    AppearanceSetup(QWidget* shell, QWidget* window);
    void addPresets(QWidget* parent, QVBoxLayout* column);
    void addMenuBar(QWidget* parent, QVBoxLayout* column, QWidget* window);
    void showStep(bool last);
    void finish();
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

    QList<QPointer<QWidget>> m_blurred;
    QWidget* m_looks = nullptr;
    QWidget* m_end = nullptr;
    QPushButton* m_next = nullptr;
    QPushButton* m_finish = nullptr;
};
