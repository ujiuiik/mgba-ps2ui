/* PS2-style frontend theme for mGBA.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#pragma once

#include <QColor>
#include <QIcon>
#include <QList>
#include <QObject>
#include <QString>

namespace QGBA {

struct ThemeInfo {
	QString id;
	QString name;
};

class ThemeManager : public QObject {
Q_OBJECT

public:
	static ThemeManager* instance();

	static QList<ThemeInfo> themes();

	void apply(const QString& id);
	QString current() const { return m_current; }
	bool isStyled() const { return m_current != QLatin1String("classic"); }

	QColor accent() const { return m_accent; }
	QColor iconColor() const { return m_iconColor; }
	QColor cardColor() const { return m_card; }
	QColor cardHoverColor() const { return m_cardHover; }
	QColor textColor() const { return m_text; }
	QColor mutedTextColor() const { return m_muted; }

	// Renders one of the bundled SVG icons in the theme's icon color.
	QIcon icon(const QString& name, const QColor& color = QColor()) const;
	QPixmap iconPixmap(const QString& name, int size, const QColor& color = QColor()) const;

signals:
	void themeChanged();

private:
	ThemeManager() = default;

	QString m_current;
	QColor m_accent = QColor(0x3d, 0x8b, 0xfd);
	QColor m_iconColor = QColor(0xe6, 0xe9, 0xef);
	QColor m_card = QColor(0x24, 0x28, 0x31);
	QColor m_cardHover = QColor(0x2d, 0x32, 0x3d);
	QColor m_text = QColor(0xe6, 0xe9, 0xef);
	QColor m_muted = QColor(0x8b, 0x93, 0xa3);
};

}
