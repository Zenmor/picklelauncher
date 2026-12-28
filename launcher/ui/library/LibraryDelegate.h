// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - paints instances as cards, compact tiles or list rows (pickle-library)
 *
 *  Subclass of the upstream ListViewDelegate so inline renaming (editor, textChanged) keeps working.
 *  Colors come from the palette, so every theme works; the Pickle theme gives the designed look.
 */

#pragma once

#include "ui/instanceview/InstanceDelegate.h"

class LibraryDelegate : public ListViewDelegate {
    Q_OBJECT

   public:
    enum class Mode { Cards, Compact, List };

    explicit LibraryDelegate(QObject* parent = nullptr);

    void setMode(Mode mode) { m_mode = mode; }
    Mode mode() const { return m_mode; }

    /** Narrowest column of the current mode; the shell stretches columns to fill the row (setItemWidth). */
    int minItemWidth() const;
    /** Width the items are painted with; 0 means minItemWidth(). List rows take the full width anyway. */
    void setItemWidth(int width) { m_itemWidth = width; }
    int itemWidth() const { return m_itemWidth > 0 ? m_itemWidth : minItemWidth(); }

    /** "cards" / "compact" / "list" as stored in the LibraryViewMode setting. Unknown text gives Cards. */
    static Mode modeFromString(const QString& text);
    static QString modeToString(Mode mode);
    /** The view's gap between items: list rows touch like the mockup's, cards and tiles keep 5 px. */
    static int spacingFor(Mode mode) { return mode == Mode::List ? 0 : 5; }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    void updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option, const QModelIndex& index) const override;

   private:
    void paintCard(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const;
    void paintCompact(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const;
    void paintRow(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const;

    Mode m_mode = Mode::Cards;
    int m_itemWidth = 0;
};
