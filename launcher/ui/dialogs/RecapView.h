// SPDX-License-Identifier: GPL-3.0-only
/*
 *  picklelauncher - the slides of the look back at a year (pickle-playtime)
 *
 *  Drawn on a canvas of at least 1120 x 700 that is scaled to the widget. Every slide has the colors of one of the packs played
 *  most, with that pack's icon as large blocks behind it.
 */

#pragma once

#include <QColor>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QVariantAnimation>
#include <QWidget>

#include "PlaySessions.h"

class RecapView : public QWidget {
    Q_OBJECT

   public:
    /** @param recap with at least one row */
    RecapView(PlaySessions::Recap recap, QWidget* parent);

    int count() const { return static_cast<int>(m_slides.size()); }
    int current() const { return m_current; }
    void show(int slide);

   protected:
    void paintEvent(QPaintEvent* event) override;

   private:
    using Slide = void (RecapView::*)(QPainter&);
    struct Look {
        QColor background;
        QColor bright;
        QImage blocks;
    };
    struct Fact {
        QString label;
        QString value;
        QString note;
    };

    void total(QPainter& p);
    void calendar(QPainter& p);
    void months(QPainter& p);
    void mostPlayed(QPainter& p);
    void clock(QPainter& p);
    void sessions(QPainter& p);
    void top(QPainter& p);
    void worlds(QPainter& p);
    void servers(QPainter& p);
    void multiplayer(QPainter& p);
    void summary(QPainter& p);

    void backdrop(QPainter& p);
    void write(QPainter& p,
               const QRectF& area,
               const QString& text,
               int size,
               QFont::Weight weight,
               const QColor& color,
               Qt::Alignment align = Qt::AlignLeft);
    void headline(QPainter& p, const QString& above, const QString& large, const QString& note = {});
    void facts(QPainter& p, const QList<Fact>& list, double top, double height, int valueSize);
    void icon(QPainter& p, const QString& key, const QRectF& area);
    void bar(QPainter& p, const QRectF& area, const QColor& color);
    /** 0 to 1 for the item'th thing of a slide: they come in one after the other. */
    double in(int item) const;

    PlaySessions::Recap m_recap;
    QList<Slide> m_slides;
    QList<Look> m_looks;
    QHash<QString, QPixmap> m_icons;
    QVariantAnimation m_animation;
    int m_current = 0;
    double m_at = 1;
    double m_width = 0;  // of the canvas
    double m_height = 0;
};
