/* Cover art and play-time tracking for the PS2-style game list.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */
#include "ps2ui/CoverManager.h"

#include "ConfigController.h"
#include "ps2ui/Theme.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QLinearGradient>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QPointer>
#include <QProgressDialog>
#include <QSettings>
#include <QUrl>

#include <memory>

using namespace QGBA;

namespace {

const QStringList kImageExtensions{"png", "jpg", "jpeg", "webp", "bmp"};

QString crcKey(const LibraryEntry& entry) {
	return QStringLiteral("%1").arg(entry.crc32, 8, 16, QChar('0'));
}

QString fileStem(const LibraryEntry& entry) {
	return QFileInfo(entry.filename).completeBaseName();
}

// libretro-thumbnails replaces these characters with underscores.
QString libretroName(QString name) {
	static const QString bad = QStringLiteral("&*/:`<>?\\|\"");
	for (QChar& c : name) {
		if (bad.contains(c)) {
			c = '_';
		}
	}
	return name;
}

}

CoverManager* CoverManager::instance() {
	static CoverManager* manager = new CoverManager;
	return manager;
}

QString CoverManager::coversDir() {
	QString dir = ConfigController::configDir() + QStringLiteral("/covers");
	QDir().mkpath(dir);
	return dir;
}

QString CoverManager::libretroSystem(const LibraryEntry& entry) {
	QString platform = entry.displayPlatform();
	if (platform == QLatin1String("GBA")) {
		return QStringLiteral("Nintendo - Game Boy Advance");
	}
	if (platform == QLatin1String("GBC") || entry.filename.endsWith(QLatin1String(".gbc"), Qt::CaseInsensitive)) {
		return QStringLiteral("Nintendo - Game Boy Color");
	}
	return QStringLiteral("Nintendo - Game Boy");
}

QColor CoverManager::platformColor(const QString& platform) {
	if (platform == QLatin1String("GBA")) {
		return QColor("#5b3fd6");
	}
	if (platform == QLatin1String("GBC")) {
		return QColor("#d6336c");
	}
	if (platform == QLatin1String("SGB")) {
		return QColor("#c2410c");
	}
	return QColor("#3f7d4a");
}

QString CoverManager::coverPath(const LibraryEntry& entry) {
	auto cached = m_pathCache.constFind(entry.fullpath);
	if (cached != m_pathCache.constEnd()) {
		return *cached;
	}
	QDir dir(coversDir());
	QStringList stems{crcKey(entry), fileStem(entry)};
	if (!entry.title.isEmpty()) {
		stems << entry.title << libretroName(entry.title);
	}
	QString found;
	for (const QString& stem : stems) {
		for (const QString& ext : kImageExtensions) {
			QString candidate = dir.filePath(stem + '.' + ext);
			if (QFile::exists(candidate)) {
				found = candidate;
				break;
			}
		}
		if (!found.isEmpty()) {
			break;
		}
	}
	m_pathCache.insert(entry.fullpath, found);
	return found;
}

QPixmap CoverManager::cover(const LibraryEntry& entry, const QSize& size, bool* isPlaceholder) {
	QString path = coverPath(entry);
	if (isPlaceholder) {
		*isPlaceholder = path.isEmpty();
	}
	QString key = QStringLiteral("ps2cover:%1:%2:%3x%4:%5:%6")
		.arg(m_generation).arg(entry.fullpath).arg(size.width()).arg(size.height())
		.arg(ThemeManager::instance()->current()).arg(path.isEmpty());
	QPixmap pixmap;
	if (QPixmapCache::find(key, &pixmap)) {
		return pixmap;
	}
	if (!path.isEmpty()) {
		QImageReader reader(path);
		reader.setAutoTransform(true);
		QImage image = reader.read();
		if (!image.isNull()) {
			pixmap = QPixmap::fromImage(image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
		}
	}
	if (pixmap.isNull()) {
		if (isPlaceholder) {
			*isPlaceholder = true;
		}
		pixmap = placeholder(entry, size);
	}
	QPixmapCache::insert(key, pixmap);
	return pixmap;
}

QPixmap CoverManager::placeholder(const LibraryEntry& entry, const QSize& size) {
	QPixmap pixmap(size);
	pixmap.fill(Qt::transparent);
	QPainter painter(&pixmap);
	painter.setRenderHint(QPainter::Antialiasing);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);

	QString platform = entry.displayPlatform();
	QColor base = platformColor(platform);
	// Vary the hue slightly per game so the grid is not a wall of identical tiles.
	int shift = int(entry.crc32 % 40) - 20;
	QColor top = QColor::fromHsv((base.hue() + shift + 360) % 360, qMin(255, base.saturation()), qMin(255, base.value() + 20));
	QColor bottom = QColor::fromHsv((base.hue() + shift + 360) % 360, base.saturation(), base.value() / 3);

	QRectF rect(0, 0, size.width(), size.height());
	QPainterPath clip;
	clip.addRoundedRect(rect, 10, 10);
	painter.setClipPath(clip);
	QLinearGradient gradient(rect.topLeft(), rect.bottomRight());
	gradient.setColorAt(0, top);
	gradient.setColorAt(1, bottom);
	painter.fillRect(rect, gradient);

	// Diagonal sheen
	QLinearGradient sheen(rect.topLeft(), QPointF(rect.width() * 0.6, rect.height() * 0.6));
	sheen.setColorAt(0, QColor(255, 255, 255, 50));
	sheen.setColorAt(1, QColor(255, 255, 255, 0));
	painter.fillRect(rect, sheen);

	// Platform badge icon
	QString iconPath = QStringLiteral(":/res/%1-icon-256.png").arg(platform.toLower());
	QPixmap icon(iconPath);
	if (!icon.isNull()) {
		int iconSize = int(qMin(rect.width(), rect.height()) * 0.42);
		painter.setOpacity(0.9);
		painter.drawPixmap(QRect(int(rect.center().x()) - iconSize / 2, int(rect.height() * 0.16), iconSize, iconSize), icon);
		painter.setOpacity(1);
	}

	// Title text
	QString title = entry.title.isEmpty() ? fileStem(entry) : entry.title;
	int paren = title.indexOf(QLatin1String(" ("));
	if (paren > 0) {
		title = title.left(paren);
	}
	QFont font = painter.font();
	font.setBold(true);
	font.setPixelSize(qMax(10, int(rect.width() / 11)));
	painter.setFont(font);
	painter.setPen(Qt::white);
	QRectF textRect(rect.width() * 0.08, rect.height() * 0.62, rect.width() * 0.84, rect.height() * 0.32);
	int direction = title.isRightToLeft() ? Qt::TextForceRightToLeft : Qt::TextForceLeftToRight;
	painter.drawText(textRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWrapAnywhere | direction, title);

	// Platform label
	QFont small = font;
	small.setPixelSize(qMax(8, int(rect.width() / 16)));
	small.setLetterSpacing(QFont::AbsoluteSpacing, 1.5);
	painter.setFont(small);
	painter.setPen(QColor(255, 255, 255, 170));
	painter.drawText(QRectF(0, rect.height() * 0.05, rect.width(), rect.height() * 0.1), Qt::AlignCenter, platform);
	return pixmap;
}

void CoverManager::invalidate() {
	m_pathCache.clear();
	++m_generation;
	emit coversChanged();
}

bool CoverManager::setCover(const LibraryEntry& entry, const QString& imageFile) {
	QImage image(imageFile);
	if (image.isNull()) {
		return false;
	}
	removeCover(entry);
	bool ok = image.save(QDir(coversDir()).filePath(crcKey(entry) + QStringLiteral(".png")));
	invalidate();
	return ok;
}

void CoverManager::removeCover(const LibraryEntry& entry) {
	QString path;
	while (!(path = coverPath(entry)).isEmpty()) {
		if (!QFile::remove(path)) {
			break;
		}
		m_pathCache.remove(entry.fullpath);
	}
	invalidate();
}

void CoverManager::downloadCovers(const QList<LibraryEntry>& entries, QWidget* parent) {
	QList<LibraryEntry> missing;
	for (const LibraryEntry& entry : entries) {
		if (coverPath(entry).isEmpty()) {
			missing.append(entry);
		}
	}
	if (!m_network) {
		m_network = new QNetworkAccessManager(this);
	}

	auto* progress = new QProgressDialog(tr("Downloading covers..."), tr("Cancel"), 0, missing.size(), parent);
	progress->setWindowTitle(tr("Download Covers"));
	progress->setAttribute(Qt::WA_DeleteOnClose);
	progress->setMinimumDuration(0);
	progress->setMinimumWidth(420);
	progress->setValue(0);
	progress->show();

	struct Job {
		QList<LibraryEntry> entries;
		int index = 0;
		int candidate = 0;
		int found = 0;
		QPointer<QProgressDialog> progress;
	};
	auto job = std::make_shared<Job>();
	job->entries = missing;
	job->progress = progress;

	auto next = std::make_shared<std::function<void()>>();
	*next = [this, job, next]() {
		if (!job->progress || job->progress->wasCanceled() || job->index >= job->entries.size()) {
			if (job->progress) {
				job->progress->setValue(job->entries.size());
				job->progress->close();
			}
			invalidate();
			return;
		}
		const LibraryEntry& entry = job->entries[job->index];
		QStringList names;
		if (!entry.title.isEmpty()) {
			names << libretroName(entry.title);
		}
		names << libretroName(fileStem(entry));
		names.removeDuplicates();
		if (job->candidate >= names.size()) {
			job->candidate = 0;
			++job->index;
			job->progress->setValue(job->index);
			QMetaObject::invokeMethod(this, [next]() { (*next)(); }, Qt::QueuedConnection);
			return;
		}
		job->progress->setLabelText(tr("Looking up cover %1 of %2\n%3").arg(job->index + 1).arg(job->entries.size()).arg(names[job->candidate]));

		QString url = QStringLiteral("https://thumbnails.libretro.com/%1/Named_Boxarts/%2.png")
			.arg(QString::fromUtf8(QUrl::toPercentEncoding(libretroSystem(entry), " -")),
			     QString::fromUtf8(QUrl::toPercentEncoding(names[job->candidate])));
		QNetworkRequest request{QUrl(url)};
		request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
		request.setTransferTimeout(15000);
		QNetworkReply* reply = m_network->get(request);
		connect(reply, &QNetworkReply::finished, this, [this, reply, job, next, entry]() {
			reply->deleteLater();
			QImage image;
			if (reply->error() == QNetworkReply::NoError) {
				image.loadFromData(reply->readAll());
			}
			if (!image.isNull()) {
				image.save(QDir(coversDir()).filePath(crcKey(entry) + QStringLiteral(".png")));
				m_pathCache.remove(entry.fullpath);
				++job->found;
				job->candidate = 0;
				++job->index;
				if (job->progress) {
					job->progress->setValue(job->index);
				}
			} else {
				++job->candidate;
			}
			(*next)();
		});
	};
	(*next)();
}

// ---------------------------------------------------------------------------

namespace {
QString g_currentPath;
QElapsedTimer g_sessionTimer;

QSettings& playSettings() {
	static QSettings settings(ConfigController::configDir() + QStringLiteral("/playtime.ini"), QSettings::IniFormat);
	return settings;
}

QString playKey(const QString& path) {
	QString normalized = QDir::cleanPath(QDir::fromNativeSeparators(path));
	return QString::fromLatin1(normalized.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}
}

void PlayTracker::gameStarted(const QString& path) {
	gameStopped();
	if (path.isEmpty()) {
		return;
	}
	g_currentPath = path;
	g_sessionTimer.start();
	QSettings& s = playSettings();
	s.setValue(playKey(path) + QStringLiteral("/last"), QDateTime::currentDateTime());
	s.sync();
}

void PlayTracker::gameStopped() {
	if (g_currentPath.isEmpty() || !g_sessionTimer.isValid()) {
		return;
	}
	QSettings& s = playSettings();
	QString key = playKey(g_currentPath) + QStringLiteral("/seconds");
	s.setValue(key, s.value(key, 0).toLongLong() + g_sessionTimer.elapsed() / 1000);
	s.setValue(playKey(g_currentPath) + QStringLiteral("/last"), QDateTime::currentDateTime());
	s.sync();
	g_currentPath.clear();
	g_sessionTimer.invalidate();
}

qint64 PlayTracker::secondsPlayed(const QString& path) {
	qint64 seconds = playSettings().value(playKey(path) + QStringLiteral("/seconds"), 0).toLongLong();
	if (!g_currentPath.isEmpty() && g_sessionTimer.isValid() && playKey(g_currentPath) == playKey(path)) {
		seconds += g_sessionTimer.elapsed() / 1000;
	}
	return seconds;
}

QDateTime PlayTracker::lastPlayed(const QString& path) {
	return playSettings().value(playKey(path) + QStringLiteral("/last")).toDateTime();
}

QString PlayTracker::formatDuration(qint64 seconds) {
	if (seconds <= 0) {
		return QString();
	}
	if (seconds < 60) {
		return seconds == 1 ? QObject::tr("1 second") : QObject::tr("%1 seconds").arg(seconds);
	}
	if (seconds < 3600) {
		qint64 minutes = seconds / 60;
		return minutes == 1 ? QObject::tr("1 minute") : QObject::tr("%1 minutes").arg(minutes);
	}
	return QObject::tr("%1h %2m").arg(seconds / 3600).arg((seconds % 3600) / 60);
}

QString PlayTracker::formatLastPlayed(const QDateTime& when) {
	if (!when.isValid()) {
		return QObject::tr("Never");
	}
	QDate today = QDate::currentDate();
	if (when.date() == today) {
		return QObject::tr("Today");
	}
	if (when.date() == today.addDays(-1)) {
		return QObject::tr("Yesterday");
	}
	return QLocale().toString(when.date(), QLocale::ShortFormat);
}
