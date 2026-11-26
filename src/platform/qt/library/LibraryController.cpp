/* Copyright (c) 2014-2017 waddlesplash
 * Copyright (c) 2014-2020 Jeffrey Pfau
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "library/LibraryController.h"
#include "library/moc_LibraryController.cpp"

#include "ConfigController.h"
#include "GBAApp.h"
#include "LibraryModel.h"
#include "ps2ui/CoverManager.h"
#include "ps2ui/GameGridDelegate.h"
#include "utils.h"

#include <QHeaderView>
#include <QListView>
#include <QSortFilterProxyModel>
#include <QTimer>
#include <QTreeView>

using namespace QGBA;

LibraryController::LibraryController(QWidget* parent, const QString& path, ConfigController* config)
	: QStackedWidget(parent)
	, m_config(config)
{
	if (!path.isNull()) {
		// This can return NULL if the library is already open
		m_library = std::shared_ptr<mLibrary>(mLibraryLoad(path.toUtf8().constData()), mLibraryDestroy);
	}
	if (!m_library) {
		m_library = std::shared_ptr<mLibrary>(mLibraryCreateEmpty(), mLibraryDestroy);
	}

	mLibraryAttachGameDB(m_library.get(), GBAApp::app()->gameDB());

	m_libraryModel = new LibraryModel(this);

	m_treeView = new QTreeView(this);
	addWidget(m_treeView);
	m_treeModel = new QSortFilterProxyModel(this);
	m_treeModel->setSourceModel(m_libraryModel);
	m_treeModel->setSortRole(Qt::EditRole);
	m_treeView->setModel(m_treeModel);
	m_treeView->setSortingEnabled(true);
	m_treeView->setAlternatingRowColors(true);
	m_treeView->setUniformRowHeights(true);
	m_treeView->setRootIsDecorated(false);
	m_treeView->setIconSize(QSize(20, 20));
	m_treeView->header()->setHighlightSections(false);
	m_treeView->header()->moveSection(LibraryModel::COL_LOCATION, LibraryModel::MAX_COLUMN);
	m_treeView->header()->setStretchLastSection(false);
	m_treeView->header()->setMinimumSectionSize(60);
	for (int column = 0; column <= LibraryModel::MAX_COLUMN; ++column) {
		m_treeView->header()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
	}
	m_treeView->header()->setSectionResizeMode(LibraryModel::COL_NAME, QHeaderView::Stretch);
	m_treeView->header()->setSectionResizeMode(LibraryModel::COL_LOCATION, QHeaderView::Interactive);
	m_treeView->header()->resizeSection(LibraryModel::COL_LOCATION, 260);
	m_treeModel->setFilterCaseSensitivity(Qt::CaseInsensitive);
	m_treeModel->setFilterKeyColumn(LibraryModel::COL_NAME);
	m_treeModel->setRecursiveFilteringEnabled(true);

	m_listView = new QListView(this);
	m_listView->setObjectName(QStringLiteral("ps2Grid"));
	addWidget(m_listView);
	m_listModel = new QSortFilterProxyModel(this);
	m_listModel->setSourceModel(m_libraryModel);
	m_listModel->setSortRole(Qt::EditRole);
	m_listModel->setFilterCaseSensitivity(Qt::CaseInsensitive);
	m_listModel->setFilterKeyColumn(LibraryModel::COL_NAME);
	m_listView->setModel(m_listModel);

	// Cover grid, PCSX2 style
	m_gridDelegate = new GameGridDelegate(m_libraryModel, this);
	m_listView->setItemDelegate(m_gridDelegate);
	m_listView->setViewMode(QListView::IconMode);
	m_listView->setResizeMode(QListView::Adjust);
	m_listView->setMovement(QListView::Static);
	m_listView->setUniformItemSizes(true);
	m_listView->setSelectionRectVisible(false);
	m_listView->setMouseTracking(true);
	m_listView->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	m_listView->setSpacing(4);
	m_listView->viewport()->installEventFilter(this);
	updateGridLayout();

	for (QAbstractItemView* view : std::initializer_list<QAbstractItemView*>{m_treeView, m_listView}) {
		view->setContextMenuPolicy(Qt::CustomContextMenu);
		QObject::connect(view, &QWidget::customContextMenuRequested, this, [this, view](const QPoint& pos) {
			QModelIndex index = view->indexAt(pos);
			if (index.isValid()) {
				view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
			}
			emit contextMenuRequested(view->viewport()->mapToGlobal(pos), selectedEntry());
		});
		QObject::connect(view->selectionModel(), &QItemSelectionModel::currentChanged, this, [this]() {
			emit selectionChanged(selectedEntry());
		});
	}
	QObject::connect(CoverManager::instance(), &CoverManager::coversChanged, this, &LibraryController::repaintViews);

	QObject::connect(m_treeView, &QAbstractItemView::activated, this, &LibraryController::startGame);
	QObject::connect(m_listView, &QAbstractItemView::activated, this, &LibraryController::startGame);
	QObject::connect(m_treeView->header(), &QHeaderView::sortIndicatorChanged, this, &LibraryController::sortChanged);

	m_expandThrottle.setInterval(100);
	m_expandThrottle.setSingleShot(true);
	QObject::connect(&m_expandThrottle, &QTimer::timeout, this, qOverload<>(&LibraryController::resizeTreeView));
	QObject::connect(m_libraryModel, &QAbstractItemModel::modelReset, &m_expandThrottle, qOverload<>(&QTimer::start));
	QObject::connect(m_libraryModel, &QAbstractItemModel::rowsInserted, &m_expandThrottle, qOverload<>(&QTimer::start));

	QVariant librarySort, librarySortOrder;
	if (m_config) {
		LibraryStyle libraryStyle = LibraryStyle(m_config->getOption("libraryStyle", int(LibraryStyle::STYLE_LIST)).toInt());
		updateViewStyle(libraryStyle);
		librarySort = m_config->getQtOption("librarySort");
		librarySortOrder = m_config->getQtOption("librarySortOrder");
	} else {
		updateViewStyle(LibraryStyle::STYLE_LIST);
	}

	if (librarySort.isNull() || !librarySort.canConvert<int>()) {
		librarySort = 0;
	}
	if (librarySortOrder.isNull() || !librarySortOrder.canConvert<Qt::SortOrder>()) {
		librarySortOrder = Qt::AscendingOrder;
	}
	m_treeModel->sort(librarySort.toInt(), librarySortOrder.value<Qt::SortOrder>());
	m_listModel->sort(0, Qt::AscendingOrder);
	refresh();
}

LibraryController::~LibraryController() {
}

void LibraryController::setViewStyle(LibraryStyle newStyle) {
	if (m_currentStyle == newStyle) {
		return;
	}
	updateViewStyle(newStyle);
}

void LibraryController::updateViewStyle(LibraryStyle newStyle) {
	QString selected;
	if (m_currentView) {
		QModelIndex selectedIndex = m_currentView->selectionModel()->currentIndex();
		if (selectedIndex.isValid()) {
			selected = selectedIndex.data(LibraryModel::FullPathRole).toString();
		}
	}

	m_currentStyle = newStyle;
	m_libraryModel->setTreeMode(newStyle == LibraryStyle::STYLE_TREE);

	QAbstractItemView* newView = m_listView;
	if (newStyle == LibraryStyle::STYLE_LIST || newStyle == LibraryStyle::STYLE_TREE) {
		newView = m_treeView;
		m_treeView->setRootIsDecorated(newStyle == LibraryStyle::STYLE_TREE);
	}

	setCurrentWidget(newView);
	m_currentView = newView;
	selectEntry(selected);
}

void LibraryController::sortChanged(int column, Qt::SortOrder order) {
	if (m_config) {
		m_config->setQtOption("librarySort", column);
		m_config->setQtOption("librarySortOrder", order);
	}
}

void LibraryController::selectEntry(const QString& fullpath) {
	if (!m_currentView) {
		return;
	}
	QModelIndex index = m_libraryModel->index(fullpath);

	// If the model is proxied in the current view, map the index to the proxy
	QAbstractProxyModel* proxy = qobject_cast<QAbstractProxyModel*>(m_currentView->model());
	if (proxy) {
		index = proxy->mapFromSource(index);
	}

	if (index.isValid()) {
		m_currentView->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Current);
	}
}

LibraryEntry LibraryController::selectedEntry() {
	if (!m_currentView) {
		return {};
	}
	QModelIndex index = m_currentView->selectionModel()->currentIndex();
	if (!index.isValid()) {
		return {};
	}
	QString fullpath = index.data(LibraryModel::FullPathRole).toString();
	return m_libraryModel->entry(fullpath);
}

VFile* LibraryController::selectedVFile() {
	LibraryEntry entry = selectedEntry();
	if (!entry.isNull()) {
		mLibraryEntry libentry = {0};
		QByteArray baseUtf8(entry.base.toUtf8());
		QByteArray filenameUtf8(entry.filename.toUtf8());
		libentry.base = baseUtf8.constData();
		libentry.filename = filenameUtf8.constData();
		libentry.platform = mPLATFORM_NONE;
		libentry.platformModels = M_LIBRARY_MODEL_UNKNOWN;
		return mLibraryOpenVFile(m_library.get(), &libentry);
	} else {
		return nullptr;
	}
}

QPair<QString, QString> LibraryController::selectedPath() {
	LibraryEntry entry = selectedEntry();
	if (!entry.isNull()) {
		return qMakePair(QString(entry.base), QString(entry.filename));
	} else {
		return qMakePair(QString(), QString());
	}
}

void LibraryController::addDirectory(const QString& dir, bool recursive) {
	// The worker thread temporarily owns the library
	std::shared_ptr<mLibrary> library = m_library;
	m_libraryJob = GBAApp::app()->submitWorkerJob(std::bind(&LibraryController::loadDirectory, this, dir, recursive), this, [this, library]() {
		refresh();
	});
}

void LibraryController::clear() {
	if (m_libraryJob > 0) {
		return;
	}

	mLibraryClear(m_library.get());
	refresh();
}

void LibraryController::refresh() {
	if (m_libraryJob > 0) {
		return;
	}

	setDisabled(true);

	QSet<QString> removedEntries(qListToSet(m_knownGames.keys()));
	QList<LibraryEntry> updatedEntries;
	QList<LibraryEntry> newEntries;

	mLibraryListing listing;
	mLibraryListingInit(&listing, 0);
	mLibraryGetEntries(m_library.get(), &listing, 0, 0, nullptr);
	for (size_t i = 0; i < mLibraryListingSize(&listing); i++) {
		const mLibraryEntry* entry = mLibraryListingGetConstPointer(&listing, i);
		uint64_t checkHash = LibraryEntry::checkHash(entry);
		QString fullpath = QStringLiteral("%1/%2").arg(entry->base, entry->filename);
		if (!m_knownGames.contains(fullpath)) {
			newEntries.append(entry);
		} else if (checkHash != m_knownGames[fullpath]) {
			updatedEntries.append(entry);
		}
		removedEntries.remove(fullpath);
		m_knownGames[fullpath] = checkHash;
	}

	// Check for entries that were removed
	for (const QString& path : removedEntries) {
		m_knownGames.remove(path);
	}

	m_libraryModel->removeEntries(removedEntries.values());
	m_libraryModel->updateEntries(updatedEntries);
	m_libraryModel->addEntries(newEntries);

	for (size_t i = 0; i < mLibraryListingSize(&listing); ++i) {
		mLibraryEntryFree(mLibraryListingGetPointer(&listing, i));
	}
	mLibraryListingDeinit(&listing);

	setDisabled(false);
	selectLastBootedGame();
	emit doneLoading();
}

void LibraryController::selectLastBootedGame() {
	if (!m_config || m_config->getMRU().isEmpty()) {
		return;
	}
	const QString lastfile = m_config->getMRU().first();
	if (m_knownGames.contains(lastfile)) {
		selectEntry(lastfile);
	}
}

void LibraryController::loadDirectory(const QString& dir, bool recursive) {
	// This class can get deleted during this function (sigh) so we need to hold onto this
	std::shared_ptr<mLibrary> library = m_library;
	qint64 libraryJob = m_libraryJob;
	mLibraryLoadDirectory(library.get(), dir.toUtf8().constData(), recursive);
	m_libraryJob.testAndSetOrdered(libraryJob, -1);
}

void LibraryController::setFilterText(const QString& text) {
	m_treeModel->setFilterFixedString(text);
	m_listModel->setFilterFixedString(text);
	if (m_currentStyle == LibraryStyle::STYLE_TREE) {
		m_treeView->expandAll();
	}
}

void LibraryController::setCoverSize(int size) {
	m_gridDelegate->setCoverSize(size);
	updateGridLayout();
	m_listView->doItemsLayout();
}

int LibraryController::coverSize() const {
	return m_gridDelegate->coverSize();
}

void LibraryController::setShowGridTitles(bool show) {
	m_gridDelegate->setShowTitles(show);
	setCoverSize(m_gridDelegate->coverSize());
}

int LibraryController::visibleCount() const {
	if (m_currentView == m_listView) {
		return m_listModel->rowCount();
	}
	if (m_currentStyle == LibraryStyle::STYLE_TREE) {
		int count = 0;
		for (int i = 0; i < m_treeModel->rowCount(); ++i) {
			count += m_treeModel->rowCount(m_treeModel->index(i, 0));
		}
		return count;
	}
	return m_treeModel->rowCount();
}

QList<LibraryEntry> LibraryController::entries() const {
	QList<LibraryEntry> list;
	for (auto iter = m_knownGames.constBegin(); iter != m_knownGames.constEnd(); ++iter) {
		LibraryEntry entry = m_libraryModel->entry(iter.key());
		if (!entry.isNull()) {
			list.append(entry);
		}
	}
	return list;
}

LibraryEntry LibraryController::entryForPath(const QString& path) const {
	return m_libraryModel->entry(path);
}

void LibraryController::repaintViews() {
	m_treeView->viewport()->update();
	m_listView->viewport()->update();
}

void LibraryController::setShowFilename(bool showFilename) {
	if (showFilename == m_showFilename) {
		return;
	}
	m_showFilename = showFilename;
	m_libraryModel->setShowFilename(m_showFilename);
	refresh();
}

void LibraryController::updateGridLayout() {
	// Spread columns evenly over the available width instead of leaving a ragged gap
	QSize cell = m_gridDelegate->cellSize() + QSize(8, 8);
	int available = m_listView->viewport()->width() - m_listView->spacing() * 2;
	int columns = qMax(1, available / cell.width());
	int width = qMax(cell.width(), available / columns);
	QSize grid(width, cell.height());
	if (m_listView->gridSize() != grid) {
		m_listView->setGridSize(grid);
	}
}

bool LibraryController::eventFilter(QObject* object, QEvent* event) {
	if (object == m_listView->viewport() && event->type() == QEvent::Resize) {
		updateGridLayout();
	}
	return QStackedWidget::eventFilter(object, event);
}

void LibraryController::showEvent(QShowEvent*) {
	resizeTreeView(false);
}

void LibraryController::resizeEvent(QResizeEvent*) {
	resizeTreeView(false);
}

// This function automatically reallocates the horizontal space between the
// columns in the view in a useful way when the window is resized.
void LibraryController::resizeTreeView(bool expand) {
	// When new items are added to the model, make sure they are revealed.
	if (expand) {
		m_treeView->expandAll();
	}
	// Column widths are handled by the header resize modes in the PS2-style list
	return;

	// Start off by asking the view how wide it thinks each column should be.
	int viewportWidth = m_treeView->viewport()->width();
	int totalWidth = m_treeView->header()->sectionSizeHint(LibraryModel::MAX_COLUMN);
	for (int column = 0; column < LibraryModel::MAX_COLUMN; column++) {
		totalWidth += m_treeView->columnWidth(column);
	}

	// If there would be empty space, ask the view to redistribute it.
	// The final column is set to fill any remaining width, so this
	// should (at least) fill the window.
	if (totalWidth < viewportWidth) {
		totalWidth = 0;
		for (int column = 0; column <= LibraryModel::MAX_COLUMN; column++) {
			m_treeView->resizeColumnToContents(column);
			totalWidth += m_treeView->columnWidth(column);
		}
	}

	// If the columns would be too wide for the view now, try shrinking the
	// "Location" column down to reduce horizontal scrolling, with a fixed
	// minimum width of 100px.
	if (totalWidth > viewportWidth) {
		int locationWidth = m_treeView->columnWidth(LibraryModel::COL_LOCATION);
		if (locationWidth > 100) {
			int newLocationWidth = m_treeView->viewport()->width() - (totalWidth - locationWidth);
			if (newLocationWidth < 100) {
				newLocationWidth = 100;
			}
			m_treeView->setColumnWidth(LibraryModel::COL_LOCATION, newLocationWidth);
		}
	}
}
