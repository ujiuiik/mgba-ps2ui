/* Cover art and play-time tracking for the PS2-style game list.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPixmap>
#include <QString>

#include "library/LibraryEntry.h"

class QNetworkAccessManager;
class QWidget;

namespace QGBA {

class CoverManager : public QObject {
Q_OBJECT

public:
	static CoverManager* instance();

	static QString coversDir();

	// Path of a cover image for this entry, or empty if none is present.
	QString coverPath(const LibraryEntry& entry);
	// Cover scaled to fit size; falls back to a generated placeholder.
	QPixmap cover(const LibraryEntry& entry, const QSize& size, bool* isPlaceholder = nullptr);

	bool setCover(const LibraryEntry& entry, const QString& imageFile);
	void removeCover(const LibraryEntry& entry);

	void downloadCovers(const QList<LibraryEntry>& entries, QWidget* parent);

	static QString libretroSystem(const LibraryEntry& entry);
	static QColor platformColor(const QString& platform);

signals:
	void coversChanged();

private:
	CoverManager() = default;
	QPixmap placeholder(const LibraryEntry& entry, const QSize& size);
	void invalidate();

	QHash<QString, QString> m_pathCache;
	QNetworkAccessManager* m_network = nullptr;
	int m_generation = 0;
};

class PlayTracker {
public:
	static void gameStarted(const QString& path);
	static void gameStopped();

	static qint64 secondsPlayed(const QString& path);
	static QDateTime lastPlayed(const QString& path);

	static QString formatDuration(qint64 seconds);
	static QString formatLastPlayed(const QDateTime&);
};

}
