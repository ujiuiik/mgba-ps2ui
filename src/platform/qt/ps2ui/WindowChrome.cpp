/* PS2-style window chrome for mGBA: toolbar, status bar and View menu.
 * These are Window member functions kept apart from Window.cpp.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "Window.h"

#include "ConfigController.h"
#include "CoreController.h"
#include "ps2ui/CoverManager.h"
#include "ps2ui/GameListWidget.h"
#include "ps2ui/Theme.h"
#ifdef USE_SQLITE3
#include "library/LibraryController.h"
#endif

#include <QCursor>
#include <QDesktopServices>
#include <QMenu>
#include <QMessageBox>
#include <QStatusBar>
#include <QUrl>

using namespace QGBA;

void Window::setupToolBar() {
	m_toolBar = new QToolBar(tr("Toolbar"), this);
	m_toolBar->setObjectName(QStringLiteral("ps2MainToolBar"));
	m_toolBar->setMovable(false);
	m_toolBar->setFloatable(false);
	m_toolBar->setIconSize(QSize(20, 20));
	m_toolBar->setContextMenuPolicy(Qt::PreventContextMenu);
	addToolBar(Qt::TopToolBarArea, m_toolBar);

	auto add = [this](const QString& text, const QString& icon, const QString& actionName, const QString& tip = {}) {
		QAction* qaction = m_toolBar->addAction(text);
		qaction->setToolTip(tip.isEmpty() ? text : tip);
		m_toolActions.append(qMakePair(qaction, icon));
		std::shared_ptr<Action> action = m_actions.getAction(actionName);
		if (!action) {
			qaction->setEnabled(false);
			return qaction;
		}
		bool checkable = bool(action->booleanAction());
		qaction->setCheckable(checkable);
		qaction->setEnabled(action->isEnabled());
		qaction->setChecked(checkable && action->isActive());
		if (icon != QLatin1String("pause")) {
			connect(action.get(), &Action::enabled, qaction, &QAction::setEnabled);
		}
		if (checkable) {
			connect(action.get(), &Action::activated, qaction, &QAction::setChecked);
		}
		connect(qaction, &QAction::triggered, action.get(), [action, checkable](bool checked) {
			action->trigger(checkable ? checked : true);
		});
		return qaction;
	};
	auto addFn = [this](const QString& text, const QString& icon, std::function<void()> fn, const QString& tip = {}) {
		QAction* qaction = m_toolBar->addAction(text);
		qaction->setToolTip(tip.isEmpty() ? text : tip);
		m_toolActions.append(qMakePair(qaction, icon));
		connect(qaction, &QAction::triggered, this, fn);
		return qaction;
	};

	add(tr("Open ROM"), "open", "loadROM", tr("Open a ROM file (Ctrl+O)"));
	add(tr("Start BIOS"), "chip", "bootBIOS", tr("Boot into the BIOS"));
	m_toolBar->addSeparator();
	add(tr("Shut Down"), "power", "shutdown");
	add(tr("Reset"), "reset", "reset");
	add(tr("Pause"), "pause", "pause");
	add(tr("Turbo"), "fast-forward", "fastForward", tr("Toggle fast forward"));
	m_toolBar->addSeparator();
	add(tr("Load State"), "load-state", "loadState");
	add(tr("Save State"), "save-state", "saveState");
	add(tr("Screenshot"), "screenshot", "screenshot");
	m_toolBar->addSeparator();
	add(tr("Fullscreen"), "fullscreen", "fullscreen");
	addFn(tr("Settings"), "settings", [this]() { openSettingsWindow(); });
	addFn(tr("Controllers"), "gamepad", [this]() { openSettingsWindow(SettingsView::Page::KEYBOARD); });

	auto* spacer = new QWidget;
	spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	m_toolBar->addWidget(spacer);
	QAction* themeAction = addFn(tr("Theme"), "palette", {}, tr("Change the interface theme"));
	connect(themeAction, &QAction::triggered, this, [this, themeAction]() {
		QMenu menu(this);
		for (const ThemeInfo& info : ThemeManager::themes()) {
			QAction* a = menu.addAction(info.name);
			a->setCheckable(true);
			a->setChecked(ThemeManager::instance()->current() == info.id);
			QString id = info.id;
			connect(a, &QAction::triggered, this, [this, id]() {
				m_config->setQtOption("ps2Theme", id);
				ThemeManager::instance()->apply(id);
				if (auto action = m_actions.getAction(QStringLiteral("ps2Theme.") + id)) {
					action->setActive(true);
				}
			});
		}
		QWidget* button = m_toolBar->widgetForAction(themeAction);
		menu.exec(button ? button->mapToGlobal(QPoint(0, button->height())) : QCursor::pos());
	});

	QVariant style = m_config->getQtOption("ps2ToolbarStyle");
	m_toolBar->setToolButtonStyle(style.isNull() ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonStyle(style.toInt()));

	connect(ThemeManager::instance(), &ThemeManager::themeChanged, this, &Window::refreshToolBarIcons);
	refreshToolBarIcons();
	updateChromeVisibility();
}

void Window::refreshToolBarIcons() {
	ThemeManager* theme = ThemeManager::instance();
	for (const auto& pair : m_toolActions) {
		pair.first->setIcon(theme->icon(pair.second));
	}
}

void Window::setupStatusBar() {
	QStatusBar* bar = statusBar();
	bar->setSizeGripEnabled(false);
	m_statusMessage = new QLabel;
	m_statusGame = new QLabel;
	m_statusGame->setObjectName(QStringLiteral("ps2StatusAccent"));
	m_statusPlatform = new QLabel;
	m_statusResolution = new QLabel;
	m_statusSpeed = new QLabel;
	m_statusFps = new QLabel;
	bar->addWidget(m_statusGame);
	bar->addWidget(m_statusMessage, 1);
	bar->addPermanentWidget(m_statusPlatform);
	bar->addPermanentWidget(m_statusResolution);
	bar->addPermanentWidget(m_statusSpeed);
	bar->addPermanentWidget(m_statusFps);
	updateStatusBar();
	updateChromeVisibility();
}

void Window::updateStatusBar(float fps) {
	for (const auto& pair : m_toolActions) {
		if (pair.second == QLatin1String("pause")) {
			// Like PCSX2, pausing only makes sense while a game runs
			pair.first->setEnabled(bool(m_controller));
		}
	}
	if (!m_statusMessage) {
		return;
	}
	if (!m_controller) {
		m_statusGame->clear();
		m_statusGame->setVisible(false);
		m_statusPlatform->clear();
		m_statusResolution->clear();
		m_statusSpeed->clear();
		m_statusFps->clear();
		m_statusMessage->setText(tr("Ready"));
		return;
	}
	m_statusGame->setVisible(true);
	bool paused = m_controller->isPaused();
	m_statusGame->setText(paused ? tr("Paused") : tr("Running"));
	m_statusMessage->setText(m_controller->title());
	switch (m_controller->platform()) {
#ifdef M_CORE_GBA
	case mPLATFORM_GBA:
		m_statusPlatform->setText(tr("Game Boy Advance"));
		break;
#endif
#ifdef M_CORE_GB
	case mPLATFORM_GB:
		m_statusPlatform->setText(tr("Game Boy"));
		break;
#endif
	default:
		m_statusPlatform->clear();
		break;
	}
	QSize dims = m_controller->screenDimensions();
	m_statusResolution->setText(QStringLiteral("%1×%2").arg(dims.width()).arg(dims.height()));
	if (paused) {
		m_statusSpeed->setText(tr("Speed: 0%"));
		m_statusFps->setText(tr("FPS: 0"));
	} else if (fps >= 0) {
		const double native = 59.7275;
		m_statusSpeed->setText(tr("Speed: %1%").arg(qRound(fps / native * 100.0)));
		m_statusFps->setText(tr("FPS: %1").arg(fps, 0, 'f', 1));
	}
}

void Window::updateChromeVisibility() {
	bool fullscreen = isFullScreen();
	QVariant tb = m_config->getQtOption("ps2ShowToolbar");
	QVariant sb = m_config->getQtOption("ps2ShowStatusBar");
	bool showToolbar = tb.isNull() || tb.toBool();
	bool showStatus = sb.isNull() || sb.toBool();
	if (m_toolBar) {
		m_toolBar->setVisible(showToolbar && !fullscreen);
	}
	if (m_statusMessage) {
		statusBar()->setVisible(showStatus && !fullscreen);
	}
}

void Window::setupViewMenu() {
	m_actions.addMenu(tr("&View"), "ps2view");

	auto toolbar = m_actions.addBooleanAction(tr("Show &toolbar"), "ps2ShowToolbar", [this](bool show) {
		m_config->setQtOption("ps2ShowToolbar", show);
		updateChromeVisibility();
	}, "ps2view");
	QVariant tb = m_config->getQtOption("ps2ShowToolbar");
	toolbar->setActive(tb.isNull() || tb.toBool());

	auto status = m_actions.addBooleanAction(tr("Show &status bar"), "ps2ShowStatusBar", [this](bool show) {
		m_config->setQtOption("ps2ShowStatusBar", show);
		updateChromeVisibility();
	}, "ps2view");
	QVariant sb = m_config->getQtOption("ps2ShowStatusBar");
	status->setActive(sb.isNull() || sb.toBool());

	m_actions.addMenu(tr("Toolbar style"), "ps2ToolbarStyle", "ps2view");
	struct StyleOption {
		QString name;
		QString key;
		Qt::ToolButtonStyle style;
	};
	QList<StyleOption> styles{
		{tr("Icons and labels"), "ps2ToolbarStyle.under", Qt::ToolButtonTextUnderIcon},
		{tr("Labels beside icons"), "ps2ToolbarStyle.beside", Qt::ToolButtonTextBesideIcon},
		{tr("Icons only"), "ps2ToolbarStyle.icons", Qt::ToolButtonIconOnly},
	};
	QVariant currentStyle = m_config->getQtOption("ps2ToolbarStyle");
	int current = currentStyle.isNull() ? int(Qt::ToolButtonTextUnderIcon) : currentStyle.toInt();
	for (const StyleOption& option : styles) {
		Qt::ToolButtonStyle style = option.style;
		auto action = m_actions.addAction(option.name, option.key, [this, style]() {
			m_config->setQtOption("ps2ToolbarStyle", int(style));
			if (m_toolBar) {
				m_toolBar->setToolButtonStyle(style);
			}
		}, "ps2ToolbarStyle");
		action->setExclusive();
		action->setActive(int(style) == current);
	}

	m_actions.addMenu(tr("T&heme"), "ps2Theme", "ps2view");
	QString theme = m_config->getQtOption("ps2Theme").toString();
	if (theme.isEmpty()) {
		theme = QStringLiteral("midnight");
	}
	for (const ThemeInfo& info : ThemeManager::themes()) {
		QString id = info.id;
		auto action = m_actions.addAction(info.name, QStringLiteral("ps2Theme.") + id, [this, id]() {
			m_config->setQtOption("ps2Theme", id);
			ThemeManager::instance()->apply(id);
		}, "ps2Theme");
		action->setExclusive();
		action->setActive(id == theme);
	}

#ifdef USE_SQLITE3
	m_actions.addSeparator("ps2view");
	ConfigOption* libraryStyle = m_config->addOption("libraryStyle");
	libraryStyle->addValue(tr("Game &List"), int(LibraryStyle::STYLE_LIST), &m_actions, "ps2view");
	libraryStyle->addValue(tr("Game &Grid"), int(LibraryStyle::STYLE_GRID), &m_actions, "ps2view");
	libraryStyle->addValue(tr("Game &Tree (by folder)"), int(LibraryStyle::STYLE_TREE), &m_actions, "ps2view");
	m_actions.addAction(tr("Search Library"), "ps2SearchLibrary", [this]() {
		if (!m_controller && m_gameList) {
			m_gameList->focusSearch();
		}
	}, "ps2view", QKeySequence::Find);
	m_actions.addAction(tr("Download Missing Covers…"), "ps2DownloadCovers", [this]() {
		QList<LibraryEntry> entries = m_libraryView->entries();
		if (entries.isEmpty()) {
			return;
		}
		if (QMessageBox::question(this, tr("Download Covers"),
		        tr("Look up box art for games without a cover on thumbnails.libretro.com?\n\nOnly game names are sent.")) == QMessageBox::Yes) {
			CoverManager::instance()->downloadCovers(entries, this);
		}
	}, "ps2view");
	m_actions.addAction(tr("Open Covers Folder"), "ps2OpenCovers", []() {
		QDesktopServices::openUrl(QUrl::fromLocalFile(CoverManager::coversDir()));
	}, "ps2view");
#endif
}
