/* Cover-card delegate for the PS2-style game grid.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#pragma once

#include <QStyledItemDelegate>

namespace QGBA {

class LibraryModel;

class GameGridDelegate : public QStyledItemDelegate {
Q_OBJECT

public:
	GameGridDelegate(LibraryModel* model, QObject* parent = nullptr);

	void setCoverSize(int size) { m_coverSize = size; }
	int coverSize() const { return m_coverSize; }
	void setShowTitles(bool show) { m_showTitles = show; }
	bool showTitles() const { return m_showTitles; }

	QSize cellSize() const;

	void paint(QPainter*, const QStyleOptionViewItem&, const QModelIndex&) const override;
	QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override;

private:
	LibraryModel* m_model;
	int m_coverSize = 160;
	bool m_showTitles = true;
};

}
