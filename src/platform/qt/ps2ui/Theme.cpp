/* PS2-style frontend theme for mGBA.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "ps2ui/Theme.h"

#include <QApplication>
#include <QFile>
#include <QHash>
#include <QPainter>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QSvgRenderer>

using namespace QGBA;

namespace {

struct Scheme {
	bool dark;
	QColor window;   // main background
	QColor base;     // list / input background
	QColor panel;    // toolbars, headers
	QColor card;     // grid cards
	QColor border;
	QColor text;
	QColor muted;
	QColor accent;
	QColor accentText;
};

Scheme schemeFor(const QString& id) {
	// Dark schemes share the same neutral greys and only swap the accent.
	Scheme dark{true, QColor("#1a1d23"), QColor("#14161b"), QColor("#21252d"), QColor("#252a33"),
	            QColor("#2f3540"), QColor("#e6e9ef"), QColor("#8b93a3"), QColor("#3d8bfd"), QColor("#ffffff")};
	if (id == QLatin1String("purple")) {
		dark.window = QColor("#1c1a24");
		dark.base = QColor("#15131c");
		dark.panel = QColor("#24212e");
		dark.card = QColor("#2a2635");
		dark.border = QColor("#363044");
		dark.accent = QColor("#a66bff");
	} else if (id == QLatin1String("emerald")) {
		dark.window = QColor("#181e1c");
		dark.base = QColor("#121715");
		dark.panel = QColor("#1f2724");
		dark.card = QColor("#232d29");
		dark.border = QColor("#2e3a35");
		dark.accent = QColor("#2fc77f");
	} else if (id == QLatin1String("crimson")) {
		dark.window = QColor("#1f1a1b");
		dark.base = QColor("#181314");
		dark.panel = QColor("#282122");
		dark.card = QColor("#2e2627");
		dark.border = QColor("#3b3031");
		dark.accent = QColor("#f0505f");
	} else if (id == QLatin1String("light")) {
		return Scheme{false, QColor("#eef1f5"), QColor("#ffffff"), QColor("#f7f8fa"), QColor("#ffffff"),
		              QColor("#d5dae2"), QColor("#1d2330"), QColor("#667085"), QColor("#2f6fe4"), QColor("#ffffff")};
	}
	return dark;
}

QString styleSheetFor(const Scheme& s) {
	QString css = QStringLiteral(R"CSS(
QMainWindow, QDialog { background: %window; }
QMainWindow::separator { background: %border; width: 1px; height: 1px; }

QMenuBar { background: %panel; color: %text; border-bottom: 1px solid %border; padding: 2px 4px; }
QMenuBar::item { padding: 5px 10px; border-radius: 6px; background: transparent; }
QMenuBar::item:selected { background: %hover; }
QMenu { background: %panel; color: %text; border: 1px solid %border; border-radius: 8px; padding: 6px; }
QMenu::item { padding: 6px 28px 6px 24px; border-radius: 6px; }
QMenu::item:selected { background: %accent; color: %accentText; }
QMenu::item:disabled { color: %muted; }
QMenu::separator { height: 1px; background: %border; margin: 5px 8px; }

QToolBar#ps2MainToolBar { background: %panel; border: none; border-bottom: 1px solid %border; padding: 4px 8px; spacing: 2px; }
QToolBar#ps2MainToolBar QToolButton { color: %text; padding: 5px 9px; border-radius: 8px; border: 1px solid transparent; }
QToolBar#ps2MainToolBar QToolButton:hover { background: %hover; border-color: %border; }
QToolBar#ps2MainToolBar QToolButton:pressed, QToolBar#ps2MainToolBar QToolButton:checked { background: %accentSoft; border-color: %accent; }
QToolBar#ps2MainToolBar QToolButton:disabled { color: %muted; }
QToolBar::separator { background: %border; width: 1px; margin: 6px 6px; }

QStatusBar { background: %panel; color: %muted; border-top: 1px solid %border; }
QStatusBar::item { border: none; }
QStatusBar QLabel { color: %muted; padding: 0 8px; }
QStatusBar QLabel#ps2StatusAccent { color: %accent; font-weight: 600; }

QWidget#ps2GameListHeader { background: %window; }
QLabel#ps2GameListTitle { color: %text; font-size: 18px; font-weight: 700; }
QLabel#ps2GameListCount { color: %muted; }

QToolButton#ps2Segment { background: %panel; color: %text; border: 1px solid %border; padding: 5px 12px; }
QToolButton#ps2Segment:hover { background: %hover; }
QToolButton#ps2Segment:checked { background: %accent; color: %accentText; border-color: %accent; }
QToolButton#ps2SegmentLeft { background: %panel; color: %text; border: 1px solid %border; border-top-left-radius: 8px; border-bottom-left-radius: 8px; padding: 5px 9px; }
QToolButton#ps2SegmentRight { background: %panel; color: %text; border: 1px solid %border; border-left: none; border-top-right-radius: 8px; border-bottom-right-radius: 8px; padding: 5px 9px; }
QToolButton#ps2SegmentLeft:hover, QToolButton#ps2SegmentRight:hover { background: %hover; }
QToolButton#ps2SegmentLeft:checked, QToolButton#ps2SegmentRight:checked { background: %accent; color: %accentText; border-color: %accent; }
QToolButton#ps2Flat { background: %panel; color: %text; border: 1px solid %border; border-radius: 8px; padding: 5px 10px; }
QToolButton#ps2Flat:hover { background: %hover; border-color: %accent; }

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit, QKeySequenceEdit {
	background: %base; color: %text; border: 1px solid %border; border-radius: 7px; padding: 4px 8px;
	selection-background-color: %accent; selection-color: %accentText;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus, QTextEdit:focus { border-color: %accent; }
QLineEdit#ps2Search { border-radius: 15px; padding: 5px 10px; }
QComboBox::drop-down { border: none; width: 22px; }
QComboBox QAbstractItemView { background: %panel; border: 1px solid %border; border-radius: 6px; selection-background-color: %accent; outline: 0; }

QPushButton { background: %panel; color: %text; border: 1px solid %border; border-radius: 7px; padding: 6px 14px; }
QPushButton:hover { background: %hover; border-color: %accent; }
QPushButton:pressed { background: %accentSoft; }
QPushButton:default { border-color: %accent; }
QPushButton:disabled { color: %muted; }

QTreeView, QListView, QTableView, QTreeWidget, QListWidget, QTableWidget {
	background: %base; alternate-background-color: %alt; color: %text; border: none; outline: 0;
	selection-background-color: %accent; selection-color: %accentText;
}
QTreeView::item, QTableView::item { padding: 4px 2px; }
QTreeView::item:hover, QListView::item:hover { background: %hover; }
QTreeView::item:selected, QListView::item:selected, QTableView::item:selected { background: %accent; color: %accentText; }
QListView#ps2Grid { background: %window; }
QListView#ps2Grid::item, QListView#ps2Grid::item:hover, QListView#ps2Grid::item:selected { background: transparent; }

QHeaderView { background: %panel; border: none; }
QHeaderView::section { background: %panel; color: %muted; border: none; border-right: 1px solid %border; border-bottom: 1px solid %border; padding: 6px 8px; font-weight: 600; }

QTabWidget::pane { border: 1px solid %border; border-radius: 8px; top: -1px; }
QTabBar::tab { background: transparent; color: %muted; padding: 7px 14px; border-bottom: 2px solid transparent; }
QTabBar::tab:selected { color: %text; border-bottom: 2px solid %accent; }
QTabBar::tab:hover { color: %text; }

QGroupBox { border: 1px solid %border; border-radius: 8px; margin-top: 14px; padding-top: 6px; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: %accent; font-weight: 600; }

QScrollBar:vertical { background: transparent; width: 11px; margin: 2px; }
QScrollBar:horizontal { background: transparent; height: 11px; margin: 2px; }
QScrollBar::handle { background: %scroll; border-radius: 4px; min-height: 30px; min-width: 30px; }
QScrollBar::handle:hover { background: %muted; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QSlider::groove:horizontal { height: 4px; background: %border; border-radius: 2px; }
QSlider::sub-page:horizontal { background: %accent; border-radius: 2px; }
QSlider::handle:horizontal { background: %text; width: 14px; height: 14px; margin: -5px 0; border-radius: 7px; }
QSlider::handle:horizontal:hover { background: %accent; }

QToolTip { background: %panel; color: %text; border: 1px solid %border; border-radius: 6px; padding: 5px 8px; }
QProgressBar { background: %base; border: 1px solid %border; border-radius: 6px; text-align: center; color: %text; }
QProgressBar::chunk { background: %accent; border-radius: 5px; }
)CSS");

	QColor hover = s.dark ? s.panel.lighter(125) : s.panel.darker(106);
	QColor alt = s.dark ? s.base.lighter(112) : QColor("#f6f8fb");
	QColor scroll = s.dark ? s.border.lighter(130) : s.border.darker(110);
	QColor accentSoft = s.accent;
	accentSoft.setAlpha(70);
	auto rgba = [](const QColor& c) {
		return QStringLiteral("rgba(%1, %2, %3, %4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
	};

	css.replace("%window", s.window.name());
	css.replace("%base", s.base.name());
	css.replace("%panel", s.panel.name());
	css.replace("%border", s.border.name());
	css.replace("%text", s.text.name());
	css.replace("%muted", s.muted.name());
	css.replace("%accentText", s.accentText.name());
	css.replace("%accentSoft", rgba(accentSoft));
	css.replace("%accent", s.accent.name());
	css.replace("%hover", hover.name());
	css.replace("%alt", alt.name());
	css.replace("%scroll", scroll.name());
	return css;
}

QPalette paletteFor(const Scheme& s) {
	QPalette p;
	p.setColor(QPalette::Window, s.window);
	p.setColor(QPalette::WindowText, s.text);
	p.setColor(QPalette::Base, s.base);
	p.setColor(QPalette::AlternateBase, s.dark ? s.base.lighter(112) : QColor("#f6f8fb"));
	p.setColor(QPalette::ToolTipBase, s.panel);
	p.setColor(QPalette::ToolTipText, s.text);
	p.setColor(QPalette::PlaceholderText, s.muted);
	p.setColor(QPalette::Text, s.text);
	p.setColor(QPalette::Button, s.panel);
	p.setColor(QPalette::ButtonText, s.text);
	p.setColor(QPalette::BrightText, Qt::white);
	p.setColor(QPalette::Highlight, s.accent);
	p.setColor(QPalette::HighlightedText, s.accentText);
	p.setColor(QPalette::Link, s.accent);
	p.setColor(QPalette::Light, s.dark ? s.panel.lighter(140) : Qt::white);
	p.setColor(QPalette::Midlight, s.dark ? s.panel.lighter(120) : s.panel);
	p.setColor(QPalette::Mid, s.border);
	p.setColor(QPalette::Dark, s.dark ? s.base.darker(130) : s.border.darker(120));
	p.setColor(QPalette::Shadow, Qt::black);
	p.setColor(QPalette::Disabled, QPalette::WindowText, s.muted);
	p.setColor(QPalette::Disabled, QPalette::Text, s.muted);
	p.setColor(QPalette::Disabled, QPalette::ButtonText, s.muted);
	p.setColor(QPalette::Disabled, QPalette::Highlight, s.border);
	return p;
}

}

ThemeManager* ThemeManager::instance() {
	static ThemeManager* manager = new ThemeManager;
	return manager;
}

QList<ThemeInfo> ThemeManager::themes() {
	return {
		{QStringLiteral("midnight"), tr("Midnight Blue")},
		{QStringLiteral("purple"), tr("Purple Haze")},
		{QStringLiteral("emerald"), tr("Emerald")},
		{QStringLiteral("crimson"), tr("Crimson")},
		{QStringLiteral("light"), tr("Daylight")},
		{QStringLiteral("classic"), tr("Classic (system)")},
	};
}

void ThemeManager::apply(const QString& requested) {
	QString id = requested.isEmpty() ? QStringLiteral("midnight") : requested;
	static QString defaultStyle;
	static QPalette defaultPalette;
	static bool savedDefaults = false;
	if (!savedDefaults) {
		defaultStyle = qApp->style()->name();
		defaultPalette = qApp->palette();
		savedDefaults = true;
	}

	m_current = id;
	if (id == QLatin1String("classic")) {
		qApp->setStyleSheet(QString());
		qApp->setStyle(QStyleFactory::create(defaultStyle));
		qApp->setPalette(defaultPalette);
		QPalette p = qApp->palette();
		m_accent = p.color(QPalette::Highlight);
		m_iconColor = p.color(QPalette::ButtonText);
		m_text = p.color(QPalette::Text);
		m_muted = p.color(QPalette::Disabled, QPalette::Text);
		m_card = p.color(QPalette::Button);
		m_cardHover = p.color(QPalette::Midlight);
	} else {
		Scheme s = schemeFor(id);
		qApp->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
		qApp->setPalette(paletteFor(s));
		qApp->setStyleSheet(styleSheetFor(s));
		m_accent = s.accent;
		m_iconColor = s.text;
		m_text = s.text;
		m_muted = s.muted;
		m_card = s.card;
		m_cardHover = s.dark ? s.card.lighter(118) : s.card.darker(104);
	}
	emit themeChanged();
}

QPixmap ThemeManager::iconPixmap(const QString& name, int size, const QColor& color) const {
	static QHash<QString, QByteArray> sources;
	if (!sources.contains(name)) {
		QFile file(QStringLiteral(":/ps2ui/icons/%1.svg").arg(name));
		file.open(QIODevice::ReadOnly);
		sources[name] = file.readAll();
	}
	QByteArray svg = sources[name];
	svg.replace("currentColor", (color.isValid() ? color : m_iconColor).name().toLatin1());

	qreal dpr = qApp->devicePixelRatio();
	QPixmap pixmap(QSize(size, size) * dpr);
	pixmap.fill(Qt::transparent);
	QSvgRenderer renderer(svg);
	QPainter painter(&pixmap);
	painter.setRenderHint(QPainter::Antialiasing);
	renderer.render(&painter);
	painter.end();
	pixmap.setDevicePixelRatio(dpr);
	return pixmap;
}

QIcon ThemeManager::icon(const QString& name, const QColor& color) const {
	QIcon icon;
	for (int size : {16, 20, 24, 32, 48}) {
		icon.addPixmap(iconPixmap(name, size, color), QIcon::Normal);
		icon.addPixmap(iconPixmap(name, size, m_muted), QIcon::Disabled);
	}
	return icon;
}
