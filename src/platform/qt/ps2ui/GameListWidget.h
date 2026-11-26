/* PS2-style game list page: header bar + list/grid library.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#pragma once

#include <QWidget>

#include "library/LibraryEntry.h"

class QLabel;
class QLineEdit;
class QSlider;
class QStackedWidget;
class QToolButton;

namespace QGBA {

class ConfigController;
class LibraryController;

class GameListWidget : public QWidget {
Q_OBJECT

public:
	GameListWidget(LibraryController* library, ConfigController* config, QWidget* parent = nullptr);

	LibraryController* library() const { return m_library; }
	void focusSearch();

signals:
	void addFolderRequested();
	void openFileRequested();
	void startGameRequested();
	void statusMessage(const QString&);

public slots:
	void updateViewButtons();
	void updateCount();

protected:
	void keyPressEvent(QKeyEvent*) override;

private slots:
	void showContextMenu(const QPoint& pos, const LibraryEntry& entry);
	void refreshIcons();

private:
	void setGrid(bool grid);

	LibraryController* m_library;
	ConfigController* m_config;

	QStackedWidget* m_pages;
	QWidget* m_emptyPage;
	QLabel* m_count;
	QLineEdit* m_search;
	QToolButton* m_listButton;
	QToolButton* m_gridButton;
	QWidget* m_gridControls;
	QSlider* m_coverSlider;
	QToolButton* m_titlesButton;
	QToolButton* m_coversButton;
	QToolButton* m_addButton;
	QLabel* m_emptyIcon;
	QAction* m_searchAction;
};

}
