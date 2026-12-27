/**
 * @file FinalsListDelegate.cpp
 * @brief Draws the rows of the plan list on "Pläne": touch-sized, with state plates
 */
#include "multipack/ui/FinalsListDelegate.h"

#include "multipack/ui/Theme.h"

#include <QColor>
#include <QFontMetrics>
#include <QPainter>
#include <QPen>
#include <QStringList>

namespace multipack {
namespace ui {

namespace {

constexpr int CARD_GAP = 6;        // vertical space between two rows
constexpr int CARD_RADIUS = 6;     // a row is a control
constexpr int CARD_PADDING = 14;
constexpr int MARK_SIZE = 24;      // selection mark
constexpr int CHIP_HEIGHT = 30;
constexpr int CHIP_PADDING = 10;
constexpr int CHIP_SPACING = 6;
constexpr int CHIP_RADIUS = 4;     // state plate
constexpr int TAG_HEIGHT = 24;
constexpr int TAG_PADDING = 7;

/// A state plate. Filled: the row needs a look (running, error, new version).
/// Outlined: for information only.
struct ChipColors {
    QColor background;
    QColor text;
    QColor outline;  // invalid for a filled plate
};

ChipColors chipColors(const QString& tone)
{
    const QColor surface(QString::fromLatin1(Theme::SURFACE));
    if (tone == QLatin1String(FinalsChip::Success)) {
        return {QColor(QString::fromLatin1(Theme::SUCCESS)), surface, QColor()};
    }
    if (tone == QLatin1String(FinalsChip::Warning)) {
        return {QColor(QString::fromLatin1(Theme::ATTENTION)), QColor(QString::fromLatin1(Theme::ATTENTION_TEXT)),
                QColor()};
    }
    if (tone == QLatin1String(FinalsChip::Danger)) {
        return {QColor(QString::fromLatin1(Theme::DANGER)), surface, QColor()};
    }
    if (tone == QLatin1String(FinalsChip::Info)) {
        const QColor primary(QString::fromLatin1(Theme::PRIMARY));
        return {surface, primary, primary};
    }
    return {surface, QColor(QString::fromLatin1(Theme::TEXT_MUTED)), QColor(QString::fromLatin1(Theme::OUTLINE))};
}

QFont sized(const QFont& base, int pixelSize, QFont::Weight weight)
{
    QFont font(base);
    font.setPixelSize(pixelSize);
    font.setWeight(weight);
    return font;
}

} // namespace

namespace FinalsChip {

QString encode(const char* tone, const QString& text)
{
    return QString::fromLatin1(tone) + QLatin1Char('|') + text;
}

QString text(const QString& encoded)
{
    return encoded.section(QLatin1Char('|'), 1);
}

} // namespace FinalsChip

FinalsListDelegate::FinalsListDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

QSize FinalsListDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    Q_UNUSED(index);
    return QSize(option.rect.width(), ROW_HEIGHT);
}

void FinalsListDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                               const QModelIndex& index) const
{
    const bool selected = option.state.testFlag(QStyle::State_Selected);
    const bool loadable = index.data(FinalsRole::Downloaded).toBool();
    const QColor primary(QString::fromLatin1(Theme::PRIMARY));
    const QColor surface(QString::fromLatin1(Theme::SURFACE));
    const QColor outline(QString::fromLatin1(Theme::OUTLINE));
    const QColor muted(QString::fromLatin1(Theme::TEXT_MUTED));

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    // The row: outlined like every control, navy when selected. Half-pixel
    // inset keeps a one-pixel line sharp.
    const qreal inset = selected ? 1.0 : 0.5;
    const QRectF card = QRectF(option.rect).adjusted(inset, inset, -inset, -inset - CARD_GAP);
    painter->setPen(selected ? QPen(primary, 2) : QPen(outline, 1));
    painter->setBrush(selected ? QColor(QString::fromLatin1(Theme::PRIMARY_TINT)) : surface);
    painter->drawRoundedRect(card, CARD_RADIUS, CARD_RADIUS);
    const qreal centerY = card.center().y();

    // Selection mark: ring, filled with a dot when selected
    const QRectF mark(card.left() + CARD_PADDING, centerY - MARK_SIZE / 2.0, MARK_SIZE, MARK_SIZE);
    painter->setPen(QPen(selected ? primary : QColor(QStringLiteral("#6b7686")), 2));
    painter->setBrush(surface);
    painter->drawEllipse(mark);
    if (selected) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(primary);
        painter->drawEllipse(mark.adjusted(6, 6, -6, -6));
    }

    const qreal textLeft = mark.right() + 12;
    qreal textRight = card.right() - CARD_PADDING + 2;

    // State plates, right-aligned
    const QFont chipFont = sized(option.font, Theme::FONT_SECONDARY, QFont::DemiBold);
    const QFontMetrics chipMetrics(chipFont);
    const QStringList chips = index.data(FinalsRole::Chips).toStringList();
    painter->setFont(chipFont);
    for (int i = chips.size() - 1; i >= 0; --i) {
        const QString tone = chips.at(i).section(QLatin1Char('|'), 0, 0);
        const QString label = FinalsChip::text(chips.at(i));
        const qreal width = chipMetrics.horizontalAdvance(label) + 2 * CHIP_PADDING;
        const QRectF chip(textRight - width, centerY - CHIP_HEIGHT / 2.0, width, CHIP_HEIGHT);
        const ChipColors colors = chipColors(tone);
        if (colors.outline.isValid()) {
            painter->setPen(QPen(colors.outline, 1));
            painter->setBrush(colors.background);
            painter->drawRoundedRect(chip.adjusted(0.5, 0.5, -0.5, -0.5), CHIP_RADIUS, CHIP_RADIUS);
        } else {
            painter->setPen(Qt::NoPen);
            painter->setBrush(colors.background);
            painter->drawRoundedRect(chip, CHIP_RADIUS, CHIP_RADIUS);
        }
        painter->setPen(colors.text);
        painter->drawText(chip, Qt::AlignCenter, label);
        textRight = chip.left() - CHIP_SPACING;
    }

    // Name, followed by the small source hint; the hint keeps its place when the name is cut.
    const QString tag = index.data(FinalsRole::SourceTag).toString();
    const QFont tagFont = sized(option.font, Theme::FONT_META, QFont::Normal);
    const qreal tagWidth = tag.isEmpty() ? 0 : QFontMetrics(tagFont).horizontalAdvance(tag) + 2 * TAG_PADDING;
    const qreal tagGap = tag.isEmpty() ? 0 : 10;

    const QFont nameFont = sized(option.font, Theme::FONT_TEXT, QFont::DemiBold);
    const QFontMetrics nameMetrics(nameFont);
    const int nameSpace = static_cast<int>(qMax<qreal>(0, textRight - 6 - textLeft - tagWidth - tagGap));
    const QString name = nameMetrics.elidedText(index.data(FinalsRole::Name).toString(), Qt::ElideRight, nameSpace);
    painter->setFont(nameFont);
    painter->setPen(loadable ? QColor(QString::fromLatin1(Theme::TEXT)) : muted);
    painter->drawText(QRectF(textLeft, centerY - 18, nameSpace, 36), Qt::AlignLeft | Qt::AlignVCenter, name);

    if (!tag.isEmpty()) {
        const QRectF tagRect(textLeft + nameMetrics.horizontalAdvance(name) + tagGap, centerY - TAG_HEIGHT / 2.0 + 1,
                             tagWidth, TAG_HEIGHT);
        painter->setPen(QPen(QColor(QString::fromLatin1(Theme::BORDER)).darker(112), 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(tagRect.adjusted(0.5, 0.5, -0.5, -0.5), CHIP_RADIUS, CHIP_RADIUS);
        painter->setFont(tagFont);
        painter->setPen(muted);
        painter->drawText(tagRect, Qt::AlignCenter, tag);
    }

    painter->restore();
}

} // namespace ui
} // namespace multipack
