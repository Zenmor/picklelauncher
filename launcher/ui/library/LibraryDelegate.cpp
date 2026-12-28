// SPDX-License-Identifier: GPL-3.0-only

#include "LibraryDelegate.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCursor>
#include <QPainter>
#include <QPainterPath>
#include <QTextLayout>
#include <QWidget>

#include "BaseInstance.h"
#include "InstanceList.h"
#include "InstanceSummary.h"
#include "RoundedIcon.h"
#include "ui/instanceview/InstanceView.h"

namespace {

// Card metrics (logical px). Keep in step with the mockup.
constexpr int CardWidth = 200;
constexpr int CardInset = 4;  // half the visual gap between cards
constexpr int CardPadding = 10;
constexpr int CardIcon = 40;
constexpr int CardGap = 10;  // icon to text
constexpr int CardRadius = 12;

constexpr int CompactWidth = 108;
constexpr int CompactInset = 2;
constexpr int CompactIcon = 48;
constexpr int CompactRadius = 10;

constexpr int RowIcon = 32;
constexpr int RowPadding = 7;  // 46 px rows, touching (the view has no spacing in list mode)
constexpr int RowRadius = 10;
// the view gives a list row its whole width from x = 0 (spacing 0) to 10 px short of the right edge; these put the
// painted row on the header's 28 px gutter at both ends, like the cards (5 spacing + 4 inset)
constexpr int RowInsetLeft = 9;
constexpr int RowOutsetRight = 1;

QColor blend(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

bool isDark(const QPalette& palette)
{
    return palette.color(QPalette::Base).lightness() < 128;
}

struct Colors {
    QColor surface, border, text, muted, dim, accent, selectedSurface, running, update;
};

Colors colorsFor(const QStyleOptionViewItem& option)
{
    const QPalette& p = option.palette;
    Colors c;
    c.surface = p.color(QPalette::Base);
    c.text = p.color(QPalette::Text);
    c.border = blend(c.surface, c.text, 0.09);
    c.muted = blend(c.text, c.surface, 0.32);
    c.dim = blend(c.text, c.surface, 0.45);
    c.accent = p.color(QPalette::Link);
    c.selectedSurface = blend(c.surface, c.accent, 0.10);
    c.running = c.accent;
    c.update = QColor(0xe8, 0xcf, 0x6a);
    if (!isDark(p)) {
        c.running = c.running.darker(150);
        c.update = QColor(0x9a, 0x74, 0x00);
    }
    return c;
}

BaseInstance* instanceOf(const QModelIndex& index)
{
    return static_cast<BaseInstance*>(index.data(InstanceList::InstancePointerRole).value<void*>());
}

QIcon iconOf(const QModelIndex& index)
{
    return index.data(Qt::DecorationRole).value<QIcon>();
}

// The text fonts come from the application font, not from option.font: a live theme switch leaves the item view itself
// with the system font pinned by the style sheet (hinted, not Inter) while the application font is right.
// type sizes of the mockup (px): names 14 semibold, details 12, list cells 13
QFont sized(const QFont& base, int pixels, QFont::Weight weight = QFont::Normal)
{
    QFont f(base);
    f.setPixelSize(pixels);
    f.setWeight(weight);
    return f;
}

QFont boldFont(const QFont& base)
{
    return sized(base, 14, QFont::DemiBold);
}

QFont smallFont(const QFont& base)
{
    return sized(base, 12);
}

void fillRounded(QPainter* painter, const QRectF& rect, qreal radius, const QColor& fill, const QColor& border)
{
    painter->setPen(border.isValid() ? QPen(border, 1) : Qt::NoPen);
    painter->setBrush(fill);
    painter->drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
}

void drawDot(QPainter* painter, const QPoint& center, const QColor& color, const QColor& ring)
{
    painter->setPen(QPen(ring, 2));
    painter->setBrush(color);
    painter->drawEllipse(center, 5, 5);
}

// thin bar along the bottom while an instance is being created or updated
void drawProgress(QPainter* painter, const QRect& rect, const QModelIndex& index, const QColor& accent, const QColor& track)
{
    const int max = index.data(InstanceViewRoles::ProgressMaximumRole).toInt();
    if (max <= 0)
        return;
    const int value = qBound(0, index.data(InstanceViewRoles::ProgressValueRole).toInt(), max);
    QRect bar(rect.left() + 8, rect.bottom() - 6, rect.width() - 16, 3);
    painter->setPen(Qt::NoPen);
    painter->setBrush(track);
    painter->drawRoundedRect(bar, 1.5, 1.5);
    bar.setWidth(bar.width() * value / max);
    painter->setBrush(accent);
    painter->drawRoundedRect(bar, 1.5, 1.5);
}

// the view repaints items on hover (WA_Hover on its viewport); the item under the mouse gets a lighter fill
bool isHovered(const QStyleOptionViewItem& option)
{
    const auto* view = qobject_cast<const QAbstractItemView*>(option.widget);
    if (!view || !view->viewport()->underMouse())
        return false;
    return option.rect.contains(view->viewport()->mapFromGlobal(QCursor::pos()));
}

// a tile's name: one line, or two with the rest elided on the second; breaks between words, inside a word only when it must
QStringList nameLines(const QString& name, const QFont& font, int width)
{
    QTextLayout layout(name, font);
    QTextOption wrap;
    wrap.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(wrap);
    layout.beginLayout();
    QTextLine first = layout.createLine();
    if (first.isValid())
        first.setLineWidth(width);
    layout.endLayout();
    const int end = first.isValid() ? first.textStart() + first.textLength() : name.size();
    if (end >= name.size())
        return { name };
    return { name.left(end).trimmed(), QFontMetrics(font).elidedText(name.mid(end).trimmed(), Qt::ElideRight, width) };
}

// the tile fits two name lines and the details line; every tile has that height, so the grid stays even
int cardContentHeight(const QFontMetrics& bold, const QFontMetrics& small)
{
    return qMax(CardIcon, bold.height() * 2 + 2 + small.height());
}

QIcon::Mode iconMode(const QStyleOptionViewItem& option)
{
    return (option.state & QStyle::State_Enabled) ? QIcon::Normal : QIcon::Disabled;
}

}  // namespace

LibraryDelegate::LibraryDelegate(QObject* parent) : ListViewDelegate(parent) {}

int LibraryDelegate::minItemWidth() const
{
    switch (m_mode) {
        case Mode::Compact:
            return CompactWidth;
        case Mode::List:
            return CardWidth;  // the view stretches list rows to its width
        case Mode::Cards:
        default:
            return CardWidth;
    }
}

LibraryDelegate::Mode LibraryDelegate::modeFromString(const QString& text)
{
    if (text == QLatin1String("compact"))
        return Mode::Compact;
    if (text == QLatin1String("list"))
        return Mode::List;
    return Mode::Cards;
}

QString LibraryDelegate::modeToString(Mode mode)
{
    switch (mode) {
        case Mode::Compact:
            return QStringLiteral("compact");
        case Mode::List:
            return QStringLiteral("list");
        case Mode::Cards:
        default:
            return QStringLiteral("cards");
    }
}

QSize LibraryDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    const QFontMetrics bold(boldFont(QApplication::font()));
    const QFontMetrics small(smallFont(QApplication::font()));
    switch (m_mode) {
        case Mode::Compact: {
            // one or two lines of name, like the mockup's clamped label; the view sizes each row to its tallest tile
            const int lines =
                int(nameLines(index.data(Qt::DisplayRole).toString(), smallFont(QApplication::font()), itemWidth() - CompactInset * 2 - 8)
                        .size());
            return { itemWidth(), CompactInset * 2 + 10 + CompactIcon + 6 + small.lineSpacing() * lines + 8 };
        }
        case Mode::List:
            return { CardWidth, qMax(RowIcon, bold.height()) + RowPadding * 2 };
        case Mode::Cards:
        default:
            return { itemWidth(), CardInset * 2 + CardPadding * 2 + cardContentHeight(bold, small) };
    }
}

void LibraryDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    switch (m_mode) {
        case Mode::Compact:
            paintCompact(painter, option, index);
            break;
        case Mode::List:
            paintRow(painter, option, index);
            break;
        case Mode::Cards:
        default:
            paintCard(painter, option, index);
            break;
    }
    painter->restore();
}

void LibraryDelegate::paintCard(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    const Colors c = colorsFor(option);
    const bool selected = option.state & QStyle::State_Selected;
    const QRect card = option.rect.adjusted(CardInset, CardInset, -CardInset, -CardInset);
    const QColor fill = selected ? c.selectedSurface : (isHovered(option) ? blend(c.surface, c.text, 0.04) : c.surface);
    fillRounded(painter, card, CardRadius, fill, selected ? c.accent : c.border);

    const QRect content = card.adjusted(CardPadding, CardPadding, -CardPadding, -CardPadding);
    const QRect iconRect(content.left(), content.top() + (content.height() - CardIcon) / 2, CardIcon, CardIcon);
    Library::paintRoundedIcon(painter, iconRect, iconOf(index), iconMode(option));

    auto* instance = instanceOf(index);
    if (instance) {  // the same dots as Compact; the pills do not fit a short tile
        if (instance->isRunning())
            drawDot(painter, iconRect.bottomRight() + QPoint(-1, -1), c.running, fill);
        if (instance->hasUpdateAvailable())
            drawDot(painter, iconRect.topRight() + QPoint(-1, 1), c.update, fill);
    }

    const QFont bold = boldFont(QApplication::font());
    const QFont small = smallFont(QApplication::font());
    const QFontMetrics boldFm(bold);
    const QFontMetrics smallFm(small);
    const int textLeft = iconRect.right() + 1 + CardGap;
    const int textWidth = content.right() + 1 - textLeft;
    const QStringList name = nameLines(index.data(Qt::DisplayRole).toString(), bold, textWidth);
    int y = content.top() + (content.height() - (boldFm.height() * int(name.size()) + 2 + smallFm.height())) / 2;

    painter->setFont(bold);
    painter->setPen(c.text);
    for (const QString& line : name) {
        painter->drawText(QRect(textLeft, y, textWidth, boldFm.height()), Qt::AlignLeft | Qt::AlignVCenter, line);
        y += boldFm.height();
    }
    y += 2;

    if (instance) {
        // the version on the left, the playtime on the right of the same line (like the List columns), no separator between
        // them; the short form ("30m"): "30m played" does not fit next to the version in a 122 px column
        const QString version = Library::versionLine(Library::summaryOf(*instance));
        const QString played = instance->totalTimePlayed() > 0 ? Library::shortDuration(instance->totalTimePlayed()) : QString();
        const int playedWidth = played.isEmpty() ? 0 : smallFm.horizontalAdvance(played);
        const int versionWidth = qMax(0, textWidth - (playedWidth > 0 ? playedWidth + 8 : 0));
        const QRect line(textLeft, y, textWidth, smallFm.height());
        painter->setFont(small);
        painter->setPen(c.muted);
        painter->drawText(line.adjusted(0, 0, versionWidth - textWidth, 0), Qt::AlignLeft | Qt::AlignVCenter,
                          smallFm.elidedText(version, Qt::ElideRight, versionWidth));
        if (!played.isEmpty())
            painter->drawText(line, Qt::AlignRight | Qt::AlignVCenter, played);
    }
    drawProgress(painter, card, index, c.accent, c.border);
}

void LibraryDelegate::paintCompact(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    const Colors c = colorsFor(option);
    const bool selected = option.state & QStyle::State_Selected;
    const QRect tile = option.rect.adjusted(CompactInset, CompactInset, -CompactInset, -CompactInset);
    if (selected)
        fillRounded(painter, tile, CompactRadius, c.selectedSurface, c.accent);
    else if (isHovered(option))
        fillRounded(painter, tile, CompactRadius, blend(option.palette.color(QPalette::Window), c.text, 0.05), QColor());

    const QRect iconRect(tile.left() + (tile.width() - CompactIcon) / 2, tile.top() + 10, CompactIcon, CompactIcon);
    Library::paintRoundedIcon(painter, iconRect, iconOf(index), iconMode(option));

    const QColor ring = selected ? c.selectedSurface : option.palette.color(QPalette::Window);
    if (auto* instance = instanceOf(index)) {
        if (instance->isRunning())
            drawDot(painter, iconRect.bottomRight() + QPoint(-1, -1), c.running, ring);
        if (instance->hasUpdateAvailable())
            drawDot(painter, iconRect.topRight() + QPoint(-1, 1), c.update, ring);
    }

    const QFont small = smallFont(QApplication::font());
    const QFontMetrics fm(small);
    // two lines at most, broken between words like the cards
    QRect line(tile.left() + 4, iconRect.bottom() + 1 + 6, tile.width() - 8, fm.lineSpacing());
    painter->setFont(small);
    painter->setPen(c.text);
    for (const QString& text : nameLines(index.data(Qt::DisplayRole).toString(), small, line.width())) {
        painter->drawText(line, Qt::AlignHCenter | Qt::AlignTop, text);
        line.translate(0, fm.lineSpacing());
    }
    drawProgress(painter, tile, index, c.accent, c.border);
}

void LibraryDelegate::paintRow(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    const Colors c = colorsFor(option);
    const bool selected = option.state & QStyle::State_Selected;
    const QRect row = option.rect.adjusted(RowInsetLeft, 0, RowOutsetRight, 0);
    if (selected)
        fillRounded(painter, row, RowRadius, c.selectedSurface, QColor());
    else if (isHovered(option))
        fillRounded(painter, row, RowRadius, blend(option.palette.color(QPalette::Window), c.text, 0.05), QColor());

    const QRect iconRect(row.left() + 10, row.top() + (row.height() - RowIcon) / 2, RowIcon, RowIcon);
    Library::paintRoundedIcon(painter, iconRect, iconOf(index), iconMode(option));

    auto* instance = instanceOf(index);
    QString loader, version, last, played;
    if (instance) {
        const auto summary = Library::summaryOf(*instance);
        loader = summary.minecraft.isEmpty() ? QString() : (summary.loader.isEmpty() ? tr("Vanilla") : summary.loader);
        version = summary.minecraft;
        last = Library::lastPlayedText(*instance);
        played = instance->totalTimePlayed() > 0 ? Library::shortDuration(instance->totalTimePlayed()) : QString();
    }

    // columns like the mockup: name 2.4, loader 1, version 0.8, last played 1.1, playtime fixed
    const int gap = 14;
    const QFont cellFont = sized(QApplication::font(), 13);
    const QFontMetrics fm(cellFont);
    const int playWidth = fm.horizontalAdvance(QStringLiteral("0000h 00m"));
    const int left = iconRect.right() + 1 + gap;
    const int available = qMax(0, row.right() - 10 - playWidth - gap * 4 - left);
    const qreal unit = available / (2.4 + 1.0 + 0.8 + 1.1);
    int x = left;
    auto column = [&](qreal weight) {
        QRect r(x, row.top(), int(unit * weight), row.height());
        x = r.right() + 1 + gap;
        return r;
    };
    const QRect nameRect = column(2.4);
    const QRect loaderRect = column(1.0);
    const QRect versionRect = column(0.8);
    const QRect lastRect = column(1.1);
    const QRect playRect(row.right() - 10 - playWidth, row.top(), playWidth, row.height());

    const QFont bold = boldFont(QApplication::font());
    painter->setFont(bold);
    painter->setPen(c.text);
    QString name = index.data(Qt::DisplayRole).toString();
    if (instance && instance->isRunning())
        name = tr("%1 (Running)").arg(name);
    painter->drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(bold).elidedText(name, Qt::ElideRight, nameRect.width()));

    painter->setFont(cellFont);
    painter->setPen(c.muted);
    auto cell = [&](const QRect& r, const QString& text, Qt::Alignment align = Qt::AlignLeft) {
        painter->drawText(r, align | Qt::AlignVCenter, fm.elidedText(text, Qt::ElideRight, r.width()));
    };
    cell(loaderRect, loader);
    cell(versionRect, version);
    cell(lastRect, last);
    cell(playRect, played, Qt::AlignRight);

    if (instance && instance->hasUpdateAvailable())
        drawDot(painter, iconRect.topRight() + QPoint(-1, 1), c.update,
                selected ? c.selectedSurface : option.palette.color(QPalette::Window));
    drawProgress(painter, row, index, c.accent, c.border);
}

void LibraryDelegate::updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    const QFontMetrics bold(boldFont(QApplication::font()));
    const QFontMetrics small(smallFont(QApplication::font()));
    switch (m_mode) {
        case Mode::Compact: {
            const QRect tile = option.rect.adjusted(CompactInset, CompactInset, -CompactInset, -CompactInset);
            editor->setGeometry(tile.left(), tile.top() + 10 + CompactIcon + 2, tile.width(), small.lineSpacing() * 2 + 8);
            break;
        }
        case Mode::List: {
            const QRect row = option.rect.adjusted(RowInsetLeft, 0, RowOutsetRight, 0);
            editor->setGeometry(row.left() + 10 + RowIcon + 10, row.top() + 2, qMin(320, row.width() / 3), row.height() - 4);
            break;
        }
        case Mode::Cards:
        default: {
            // over the name lines, where paintCard puts them
            const QRect card = option.rect.adjusted(CardInset, CardInset, -CardInset, -CardInset);
            const QRect content = card.adjusted(CardPadding, CardPadding, -CardPadding, -CardPadding);
            const int textLeft = content.left() + CardIcon + CardGap;
            const int lines = int(
                nameLines(index.data(Qt::DisplayRole).toString(), boldFont(QApplication::font()), content.right() + 1 - textLeft).size());
            const int top = content.top() + (content.height() - (bold.height() * lines + 2 + small.height())) / 2;
            // upstream's editor wraps the text, so it gets as many lines as the name took
            editor->setGeometry(textLeft - 4, top - 5, content.right() + 4 - (textLeft - 4), bold.height() * lines + 10);
            break;
        }
    }
}
