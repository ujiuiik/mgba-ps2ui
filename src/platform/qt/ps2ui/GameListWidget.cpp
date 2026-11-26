/* PS2-style game list page: header bar + list/grid library.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "ps2ui/GameListWidget.h"

#include "ConfigController.h"
#include "GBAApp.h"
#include "library/LibraryController.h"
#include "ps2ui/CoverManager.h"
#include "ps2ui/Theme.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDesktopServices>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

using namespace QGBA;

GameListWidget::GameListWidget(LibraryController* library, ConfigController* config, QWidget* parent)
	: QWidget(parent)
	, m_library(library)
	, m_config(config)
{
	auto* outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->setSpacing(0);

	// ---- Header -----------------------------------------------------------
	auto* header = new QWidget;
	header->setObjectName(QStringLiteral("ps2GameListHeader"));
	header->setAttribute(Qt::WA_StyledBackground);
	auto* headerLayout = new QHBoxLayout(header);
	headerLayout->setContentsMargins(16, 12, 16, 10);
	headerLayout->setSpacing(8);

	auto* title = new QLabel(tr("Game Library"));
	title->setObjectName(QStringLiteral("ps2GameListTitle"));
	m_count = new QLabel;
	m_count->setObjectName(QStringLiteral("ps2GameListCount"));
	title->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
	headerLayout->addWidget(title);
	headerLayout->addSpacing(4);
	headerLayout->addWidget(m_count, 0, Qt::AlignBottom);
	headerLayout->addStretch(1);

	m_search = new QLineEdit;
	m_search->setObjectName(QStringLiteral("ps2Search"));
	m_search->setPlaceholderText(tr("Search games…"));
	m_search->setClearButtonEnabled(true);
	m_search->setMinimumWidth(170);
	m_search->setMaximumWidth(340);
	m_search->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	// LeadingPosition puts the icon on the correct side in both LTR and RTL layouts
	m_searchAction = m_search->addAction(QIcon(), QLineEdit::LeadingPosition);
	headerLayout->addWidget(m_search);
	connect(m_search, &QLineEdit::textChanged, this, [this](const QString& text) {
		m_library->setFilterText(text);
		updateCount();
	});

	headerLayout->addSpacing(6);
	m_listButton = new QToolButton;
	// The segmented control's rounded ends must follow the reading direction
	const bool rtl = QApplication::isRightToLeft();
	m_listButton->setObjectName(rtl ? QStringLiteral("ps2SegmentRight") : QStringLiteral("ps2SegmentLeft"));
	m_listButton->setCheckable(true);
	m_listButton->setToolTip(tr("Game List"));
	m_listButton->setText(tr("List"));
	m_listButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
	m_gridButton = new QToolButton;
	m_gridButton->setObjectName(rtl ? QStringLiteral("ps2SegmentLeft") : QStringLiteral("ps2SegmentRight"));
	m_gridButton->setCheckable(true);
	m_gridButton->setToolTip(tr("Game Grid"));
	m_gridButton->setText(tr("Grid"));
	m_gridButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
	auto* segment = new QHBoxLayout;
	segment->setSpacing(0);
	segment->addWidget(m_listButton);
	segment->addWidget(m_gridButton);
	headerLayout->addLayout(segment);
	connect(m_listButton, &QToolButton::clicked, this, [this]() { setGrid(false); });
	connect(m_gridButton, &QToolButton::clicked, this, [this]() { setGrid(true); });

	m_gridControls = new QWidget;
	auto* gridLayout = new QHBoxLayout(m_gridControls);
	gridLayout->setContentsMargins(6, 0, 0, 0);
	gridLayout->setSpacing(6);
	m_coverSlider = new QSlider(Qt::Horizontal);
	m_coverSlider->setRange(90, 300);
	m_coverSlider->setFixedWidth(110);
	m_coverSlider->setToolTip(tr("Cover size"));
	m_titlesButton = new QToolButton;
	m_titlesButton->setObjectName(QStringLiteral("ps2Flat"));
	m_titlesButton->setCheckable(true);
	m_titlesButton->setText(tr("Titles"));
	m_titlesButton->setToolTip(tr("Show titles under covers"));
	gridLayout->addWidget(m_coverSlider);
	gridLayout->addWidget(m_titlesButton);
	headerLayout->addWidget(m_gridControls);

	int coverSize = m_config->getQtOption(QStringLiteral("ps2CoverSize")).toInt();
	if (coverSize < 90) {
		coverSize = 150;
	}
	m_coverSlider->setValue(coverSize);
	m_library->setCoverSize(coverSize);
	QVariant showTitles = m_config->getQtOption(QStringLiteral("ps2GridTitles"));
	m_titlesButton->setChecked(showTitles.isNull() || showTitles.toBool());
	m_library->setShowGridTitles(m_titlesButton->isChecked());
	connect(m_coverSlider, &QSlider::valueChanged, this, [this](int value) {
		m_library->setCoverSize(value);
		m_config->setQtOption(QStringLiteral("ps2CoverSize"), value);
	});
	connect(m_titlesButton, &QToolButton::toggled, this, [this](bool show) {
		m_library->setShowGridTitles(show);
		m_config->setQtOption(QStringLiteral("ps2GridTitles"), show);
	});

	m_coversButton = new QToolButton;
	m_coversButton->setObjectName(QStringLiteral("ps2Flat"));
	m_coversButton->setToolTip(tr("Download cover art for games without one"));
	m_coversButton->setText(tr("Covers"));
	m_coversButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	connect(m_coversButton, &QToolButton::clicked, this, [this]() {
		QList<LibraryEntry> entries = m_library->entries();
		if (entries.isEmpty()) {
			return;
		}
		auto answer = QMessageBox::question(this, tr("Download Covers"),
			tr("Look up box art for games without a cover on thumbnails.libretro.com?\n\n"
			   "Only game names are sent. Covers are saved to:\n%1", nullptr, int(entries.size()))
			.arg(QDir::toNativeSeparators(CoverManager::coversDir())));
		if (answer == QMessageBox::Yes) {
			CoverManager::instance()->downloadCovers(entries, window());
		}
	});
	headerLayout->addWidget(m_coversButton);

	m_addButton = new QToolButton;
	m_addButton->setObjectName(QStringLiteral("ps2Flat"));
	m_addButton->setToolTip(tr("Add a folder of ROMs to the library"));
	m_addButton->setText(tr("Add Folder"));
	m_addButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	connect(m_addButton, &QToolButton::clicked, this, &GameListWidget::addFolderRequested);
	headerLayout->addWidget(m_addButton);

	outer->addWidget(header);

	// ---- Pages --------------------------------------------------------------
	m_pages = new QStackedWidget;
	m_emptyPage = new QWidget;
	auto* emptyLayout = new QVBoxLayout(m_emptyPage);
	emptyLayout->addStretch(1);
	m_emptyIcon = new QLabel;
	m_emptyIcon->setAlignment(Qt::AlignCenter);
	emptyLayout->addWidget(m_emptyIcon);
	auto* emptyTitle = new QLabel(tr("Your library is empty"));
	emptyTitle->setObjectName(QStringLiteral("ps2GameListTitle"));
	emptyTitle->setAlignment(Qt::AlignCenter);
	emptyLayout->addWidget(emptyTitle);
	auto* emptyText = new QLabel(tr("Add a folder with your Game Boy, Game Boy Color and Game Boy Advance games,\n"
	                                 "or drop a ROM onto this window to play it right away."));
	emptyText->setObjectName(QStringLiteral("ps2GameListCount"));
	emptyText->setAlignment(Qt::AlignCenter);
	emptyLayout->addWidget(emptyText);
	auto* emptyButtons = new QHBoxLayout;
	emptyButtons->addStretch(1);
	auto* addFolder = new QPushButton(tr("Add Game Folder…"));
	addFolder->setDefault(true);
	auto* openFile = new QPushButton(tr("Open a ROM…"));
	emptyButtons->addWidget(addFolder);
	emptyButtons->addWidget(openFile);
	emptyButtons->addStretch(1);
	emptyLayout->addSpacing(10);
	emptyLayout->addLayout(emptyButtons);
	emptyLayout->addStretch(2);
	connect(addFolder, &QPushButton::clicked, this, &GameListWidget::addFolderRequested);
	connect(openFile, &QPushButton::clicked, this, &GameListWidget::openFileRequested);

	m_pages->addWidget(m_emptyPage);
	m_pages->addWidget(m_library);
	outer->addWidget(m_pages, 1);

	connect(m_library, &LibraryController::doneLoading, this, &GameListWidget::updateCount);
	connect(m_library, &LibraryController::contextMenuRequested, this, &GameListWidget::showContextMenu);
	connect(m_library, &LibraryController::selectionChanged, this, [this](const LibraryEntry& entry) {
		if (entry.isNull()) {
			return;
		}
		QString played = PlayTracker::formatDuration(PlayTracker::secondsPlayed(entry.fullpath));
		emit statusMessage(played.isEmpty() ? entry.displayTitle() : tr("%1  —  played %2").arg(entry.displayTitle(), played));
	});
	connect(ThemeManager::instance(), &ThemeManager::themeChanged, this, &GameListWidget::refreshIcons);
	refreshIcons();
	updateViewButtons();
	updateCount();
}

void GameListWidget::refreshIcons() {
	ThemeManager* theme = ThemeManager::instance();
	m_listButton->setIcon(theme->icon(QStringLiteral("list")));
	m_gridButton->setIcon(theme->icon(QStringLiteral("grid")));
	m_coversButton->setIcon(theme->icon(QStringLiteral("download")));
	m_addButton->setIcon(theme->icon(QStringLiteral("folder-add")));
	m_searchAction->setIcon(theme->icon(QStringLiteral("search"), theme->mutedTextColor()));
	m_emptyIcon->setPixmap(theme->iconPixmap(QStringLiteral("gamepad"), 96, theme->accent()));
}

void GameListWidget::setGrid(bool grid) {
	LibraryStyle style = grid ? LibraryStyle::STYLE_GRID : LibraryStyle::STYLE_LIST;
	// Going through the config keeps the Settings dialog in sync.
	m_config->setOption("libraryStyle", int(style));
	m_config->updateOption("libraryStyle");
	updateViewButtons();
}

void GameListWidget::updateViewButtons() {
	bool grid = m_library->viewStyle() == LibraryStyle::STYLE_GRID || m_library->viewStyle() == LibraryStyle::STYLE_ICON;
	m_listButton->setChecked(!grid);
	m_gridButton->setChecked(grid);
	m_gridControls->setVisible(grid);
	updateCount();
}

void GameListWidget::updateCount() {
	int total = m_library->gameCount();
	int shown = m_library->visibleCount();
	if (total == 0) {
		m_count->setText(m_library->isLoading() ? tr("Scanning…") : QString());
	} else if (!m_search->text().isEmpty()) {
		m_count->setText(tr("%1 of %2 games").arg(shown).arg(total));
	} else {
		m_count->setText(total == 1 ? tr("1 game") : tr("%1 games").arg(total));
	}
	m_pages->setCurrentWidget(total == 0 && !m_library->isLoading() ? m_emptyPage : static_cast<QWidget*>(m_library));
	m_coversButton->setEnabled(total > 0);
}

void GameListWidget::focusSearch() {
	m_search->setFocus();
	m_search->selectAll();
}

void GameListWidget::keyPressEvent(QKeyEvent* event) {
	if (event->matches(QKeySequence::Find)) {
		focusSearch();
		return;
	}
	QWidget::keyPressEvent(event);
}

void GameListWidget::showContextMenu(const QPoint& pos, const LibraryEntry& entry) {
	QMenu menu(this);
	ThemeManager* theme = ThemeManager::instance();
	if (!entry.isNull()) {
		QAction* start = menu.addAction(theme->icon(QStringLiteral("play")), tr("Start Game"));
		QFont bold = start->font();
		bold.setBold(true);
		start->setFont(bold);
		connect(start, &QAction::triggered, this, &GameListWidget::startGameRequested);
		menu.addSeparator();

		menu.addAction(theme->icon(QStringLiteral("image")), tr("Set Cover Image…"), this, [this, entry]() {
			QString file = GBAApp::app()->getOpenFileName(this, tr("Select cover image"), tr("Images (*.png *.jpg *.jpeg *.bmp *.webp)"));
			if (!file.isEmpty() && !CoverManager::instance()->setCover(entry, file)) {
				QMessageBox::warning(this, tr("Set Cover Image"), tr("Could not read that image."));
			}
		});
		QAction* removeCover = menu.addAction(tr("Remove Cover"), this, [entry]() {
			CoverManager::instance()->removeCover(entry);
		});
		removeCover->setEnabled(!CoverManager::instance()->coverPath(entry).isEmpty());
		menu.addAction(theme->icon(QStringLiteral("download")), tr("Download Cover"), this, [this, entry]() {
			CoverManager::instance()->downloadCovers({entry}, window());
		});
		menu.addSeparator();
		menu.addAction(theme->icon(QStringLiteral("folder")), tr("Open Containing Folder"), this, [entry]() {
			QDesktopServices::openUrl(QUrl::fromLocalFile(entry.base));
		});
		menu.addAction(tr("Copy Title"), this, [entry]() {
			QApplication::clipboard()->setText(entry.displayTitle());
		});
		menu.addAction(tr("Copy File Path"), this, [entry]() {
			QApplication::clipboard()->setText(QDir::toNativeSeparators(entry.fullpath));
		});
		menu.addSeparator();
	}
	menu.addAction(theme->icon(QStringLiteral("folder-add")), tr("Add Folder to Library…"), this, &GameListWidget::addFolderRequested);
	menu.addAction(theme->icon(QStringLiteral("open")), tr("Open ROM…"), this, &GameListWidget::openFileRequested);
	menu.exec(pos);
}
