// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - a button that puts a link to the playtime on the clipboard (pickle-playtime)
 */

#pragma once

#include <QPushButton>
#include <functional>

class CopyLinkButton : public QPushButton {
    Q_OBJECT

   public:
    /** @param request what the page shows, see PlaytimeShare::toRequest(); asked for at every click */
    CopyLinkButton(std::function<QByteArray()> request, QWidget* parent);

   private:
    void copyLink();
    void showResult(const QString& text);

    std::function<QByteArray()> m_request;
};
