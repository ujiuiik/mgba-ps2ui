/* Cover-card delegate for the PS2-style game grid.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "ps2ui/GameGridDelegate.h"

#include "library/LibraryModel.h"
#include "ps2ui/CoverManager.h"
#include "ps2ui/Theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QTextLayout>

using namespace QGBA;

namespace {
const int kPadding = 10;
const int kTitleLines = 2;
}

GameGridDelegate::GameGridDelegate(LibraryModel* model, QObject* parent)
	: QStyledItemDelegate(parent)
	, m_model(model)
{
}

QSize GameGridDelegate::cellSize() const {
	int height = kPadding * 2 + m_coverSize;
	if (m_showTitles) {
		height += 8 + 17 * kTitleLines + 16;
	}
	return QSize(m_coverSize + kPadding * 2, height);
}

QSize GameGridDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const {
	return cellSize();
}

void GameGridDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const {
	ThemeManager* theme = ThemeManager::instance();
	QString path = index.data(LibraryModel::FullPathRole).toString();
	LibraryEntry entry = m_model->entry(path);
	if (entry.isNull()) {
		return;
	}

	painter->save();
	painter->setRenderHint(QPainter::Antialiasing);
	painter->setRenderHint(QPainter::SmoothPixmapTransform);

	bool selected = option.state & QStyle::State_Selected;
	bool hovered = option.state & QStyle::State_MouseOver;

	QRectF card = QRectF(option.rect).adjusted(3, 3, -3, -3);
	if (selected || hovered) {
		QColor fill = selected ? theme->accent() : theme->cardHoverColor();
		if (selected) {
			fill.setAlpha(55);
		}
		painter->setPen(selected ? QPen(theme->accent(), 2) : Qt::NoPen);
		painter->setBrush(fill);
		painter->drawRoundedRect(card, 12, 12);
	}

	// Cover box
	QRect coverBox(option.rect.x() + kPadding, option.rect.y() + kPadding, m_coverSize, m_coverSize);
	bool placeholder = false;
	QPixmap cover = CoverManager::instance()->cover(entry, coverBox.size(), &placeholder);
	QSize drawn = cover.size() / cover.devicePixelRatio();
	QRect coverRect(QPoint(0, 0), drawn);
	coverRect.moveCenter(coverBox.center());
	coverRect.moveBottom(coverBox.bottom());

	// Soft drop shadow
	for (int i = 4; i > 0; --i) {
		painter->setPen(Qt::NoPen);
		painter->setBrush(QColor(0, 0, 0, 18));
		painter->drawRoundedRect(QRectF(coverRect).adjusted(-i + 2, -i + 4, i + 2, i + 4), 8 + i, 8 + i);
	}
	QPainterPath clip;
	clip.addRoundedRect(QRectF(coverRect), placeholder ? 10 : 6, placeholder ? 10 : 6);
	painter->setClipPath(clip);
	painter->drawPixmap(coverRect, cover);
	painter->setClipping(false);
	if (hovered && !selected) {
		painter->setPen(QPen(QColor(255, 255, 255, 60), 1));
		painter->setBrush(Qt::NoBrush);
		painter->drawPath(clip);
	}

	if (m_showTitles) {
		QRect textRect(option.rect.x() + kPadding, coverBox.bottom() + 8, m_coverSize, 17 * kTitleLines);
		QString title = entry.displayTitle(false);
		QFont font = option.font;
		font.setPixelSize(13);
		font.setBold(true);
		painter->setFont(font);
		painter->setPen(theme->textColor());

		// Manual two-line elision
		QFontMetrics fm(font);
		// Game names are usually Latin: lay them out in their own direction, not the UI's
		const Qt::LayoutDirection titleDirection = title.isRightToLeft() ? Qt::RightToLeft : Qt::LeftToRight;
		const int directionFlag = titleDirection == Qt::RightToLeft ? Qt::TextForceRightToLeft : Qt::TextForceLeftToRight;
		QTextLayout layout(title, font);
		QTextOption textOption;
		textOption.setTextDirection(titleDirection);
		layout.setTextOption(textOption);
		layout.beginLayout();
		QStringList lines;
		int consumed = 0;
		for (int i = 0; i < kTitleLines; ++i) {
			QTextLine line = layout.createLine();
			if (!line.isValid()) {
				break;
			}
			line.setLineWidth(textRect.width());
			if (i == kTitleLines - 1) {
				lines << fm.elidedText(title.mid(line.textStart()), Qt::ElideRight, textRect.width());
			} else {
				lines << title.mid(line.textStart(), line.textLength()).trimmed();
			}
			consumed = line.textStart() + line.textLength();
		}
		layout.endLayout();
		Q_UNUSED(consumed);
		for (int i = 0; i < lines.size(); ++i) {
			painter->drawText(QRect(textRect.x(), textRect.y() + i * 17, textRect.width(), 17), Qt::AlignHCenter | Qt::AlignVCenter | directionFlag, lines[i]);
		}

		QFont small = option.font;
		small.setPixelSize(11);
		painter->setFont(small);
		painter->setPen(theme->mutedTextColor());
		QString subtitle = entry.displayPlatform();
		QString played = PlayTracker::formatDuration(PlayTracker::secondsPlayed(entry.fullpath));
		if (!played.isEmpty()) {
			subtitle += QStringLiteral("  •  ") + played;
		}
		painter->drawText(QRect(textRect.x(), textRect.bottom() + 1, textRect.width(), 16), Qt::AlignHCenter | Qt::AlignVCenter, subtitle);
	}

	painter->restore();
}
