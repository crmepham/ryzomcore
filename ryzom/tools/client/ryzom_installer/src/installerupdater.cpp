// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as
// published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include "stdpch.h"
#include "installerupdater.h"
#include "configfile.h"
#include "filesextractor.h"
#include "operation.h"
#include "utils.h"

#ifdef DEBUG_NEW
	#define new DEBUG_NEW
#endif

namespace {

// URL without user and password, for logs and messages
QString safeUrl(const QUrl &url)
{
	return url.toString(QUrl::RemoveUserInfo);
}

// GET with the user and password of the URL sent as Basic authorization, the credentials are not part of the request URL
QNetworkReply* startGet(QNetworkAccessManager &manager, const QUrl &url)
{
	QUrl cleanUrl(url);
	cleanUrl.setUserInfo(QString());

	QNetworkRequest request(cleanUrl);
	request.setHeader(QNetworkRequest::UserAgentHeader, QString("Ryzom Installer/%1").arg(QApplication::applicationVersion()));
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

	if (!url.userInfo().isEmpty())
	{
		request.setRawHeader("Authorization", "Basic " + (url.userName(QUrl::FullyDecoded) + ":" + url.password(QUrl::FullyDecoded)).toUtf8().toBase64());
	}

	return manager.get(request);
}

// extraction without any dialog
class CSilentListener : public IOperationProgressListener
{
public:
	virtual void operationPrepare() {}
	virtual void operationInit(qint64, qint64) {}
	virtual void operationStart() {}
	virtual void operationStop() {}
	virtual void operationProgress(qint64, const QString &) {}
	virtual void operationSuccess(qint64) {}
	virtual void operationFail(const QString &error) { nlwarning("Update extraction failed: %s", Q2C(error)); }
	virtual void operationContinue() {}
	virtual bool operationShouldStop() { return false; }
};

}

bool CInstallerUpdater::fetch(const QString &updateUrl, SInstallerUpdate &update, QString &error, int timeoutMs)
{
	const QUrl url(updateUrl);

	if (!url.isValid() || url.scheme().isEmpty())
	{
		error = "invalid update URL";
		return false;
	}

	QNetworkAccessManager manager;
	QNetworkReply *reply = startGet(manager, url);

	QEventLoop loop;
	QTimer timer;
	timer.setSingleShot(true);

	QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
	QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
	timer.start(timeoutMs);

	loop.exec();

	if (!reply->isFinished())
	{
		reply->abort();
		reply->deleteLater();
		error = QString("timeout after %1 ms").arg(timeoutMs);
		return false;
	}

	const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	const QByteArray data = reply->read(65536);
	const QNetworkReply::NetworkError networkError = reply->error();
	const QString networkErrorString = reply->errorString();
	reply->deleteLater();

	if (networkError != QNetworkReply::NoError || status != 200)
	{
		error = QString("HTTP status %1, %2").arg(status).arg(networkErrorString);
		// the error string of Qt holds the URL, which may hold the credentials in other versions of Qt
		error.replace(url.toString(), safeUrl(url));
		return false;
	}

	// plain key=value lines
	QMap<QString, QString> values;

	foreach(const QString &line, QString::fromUtf8(data).split('\n'))
	{
		const QString trimmed = line.trimmed();
		const int pos = trimmed.indexOf('=');

		if (pos < 1 || trimmed.startsWith(';') || trimmed.startsWith('#')) continue;

		values.insert(trimmed.left(pos).trimmed().toLower(), trimmed.mid(pos + 1).trimmed());
	}

	update = SInstallerUpdate();
	update.version = values.value("version");

	// relative to the update ini, so that the credentials are given once
	update.url = url.resolved(QUrl(values.value("url")));
	update.size = values.contains("size") ? values.value("size").toLongLong() : -1;
	update.sha256 = values.value("sha256").toLower();

	if (update.version.isEmpty() || values.value("url").isEmpty())
	{
		error = "the update description has no version or no url";
		return false;
	}

	return true;
}

int CInstallerUpdater::compareVersions(const QString &a, const QString &b)
{
	const QVersionNumber va = QVersionNumber::fromString(a);
	const QVersionNumber vb = QVersionNumber::fromString(b);

	if (va == vb) return 0;

	return va > vb ? 1:-1;
}

bool CInstallerUpdater::downloadNewerInstaller(const QString &updateUrl, QString &newExecutable)
{
	CConfigFile *config = CConfigFile::getInstance();

	SInstallerUpdate update;
	QString error;

	if (!fetch(updateUrl, update, error))
	{
		nlwarning("Unable to check for a newer installer: %s", Q2C(error));
		return false;
	}

	const QString current = QApplication::applicationVersion();

	if (compareVersions(update.version, current) <= 0)
	{
		nlinfo("Installer %s is up to date (published version is %s)", Q2C(current), Q2C(update.version));
		return false;
	}

	nlinfo("A newer installer %s is published (current is %s), downloading %s", Q2C(update.version), Q2C(current), Q2C(safeUrl(update.url)));

	QString dirPath = QDir::tempPath() + "/" + CConfigFile::getInstallerTempPrefix() + "update_" + QString::number(QDateTime::currentMSecsSinceEpoch());
	QString archive = dirPath + "/update.7z";

	if (!QDir().mkpath(dirPath))
	{
		nlwarning("Unable to create directory %s", Q2C(dirPath));
		return false;
	}

	// download, the only visible part
	QProgressDialog dialog(QApplication::tr("Downloading the new version %1 of %2 Installer...").arg(update.version, QApplication::applicationName()), QApplication::tr("Skip"), 0, 0);
	dialog.setWindowTitle(QApplication::applicationName());
	dialog.setWindowModality(Qt::ApplicationModal);
	dialog.setMinimumDuration(0);
	dialog.setAutoClose(false);
	dialog.setAutoReset(false);
	dialog.show();

	QFile file(archive);

	if (!file.open(QFile::WriteOnly | QFile::Truncate))
	{
		nlwarning("Unable to write %s", Q2C(archive));
		return false;
	}

	QNetworkAccessManager manager;
	QNetworkReply *reply = startGet(manager, update.url);

	QEventLoop loop;
	QTimer stalled;
	stalled.setSingleShot(true);

	bool cancelled = false;
	bool stalledOut = false;

	QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
	QObject::connect(reply, &QNetworkReply::readyRead, [&]() { file.write(reply->readAll()); stalled.start(30000); });
	QObject::connect(reply, &QNetworkReply::downloadProgress, [&](qint64 received, qint64 total) {
		if (total > 0)
		{
			dialog.setMaximum((int)(total / 1024));
			dialog.setValue((int)(received / 1024));
		}
	});
	QObject::connect(&dialog, &QProgressDialog::canceled, [&]() { cancelled = true; loop.quit(); });
	QObject::connect(&stalled, &QTimer::timeout, [&]() { stalledOut = true; loop.quit(); });

	stalled.start(30000);
	loop.exec();

	if (!reply->isFinished()) reply->abort();

	const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	const bool ok = reply->error() == QNetworkReply::NoError && status == 200 && !cancelled && !stalledOut;
	reply->deleteLater();

	file.close();
	dialog.hide();

	if (!ok)
	{
		nlwarning("Unable to download the new installer: HTTP status %d%s%s", status, cancelled ? ", skipped by the user":"", stalledOut ? ", no data for 30 seconds":"");
		return false;
	}

	// check what we got
	if (update.size >= 0 && QFileInfo(archive).size() != update.size)
	{
		nlwarning("The new installer has %lld bytes instead of %lld", (long long)QFileInfo(archive).size(), (long long)update.size);
		return false;
	}

	if (!update.sha256.isEmpty())
	{
		QFile checked(archive);
		QCryptographicHash hash(QCryptographicHash::Sha256);

		if (!checked.open(QFile::ReadOnly) || !hash.addData(&checked) || QString::fromLatin1(hash.result().toHex()) != update.sha256)
		{
			nlwarning("The SHA-256 of the new installer is not the published one");
			return false;
		}
	}

	// extract
	CSilentListener listener;
	CFilesExtractor extractor(&listener);
	extractor.setSourceFile(archive);
	extractor.setDestinationDirectory(dirPath);

	if (!extractor.exec())
	{
		nlwarning("Unable to extract the new installer");
		return false;
	}

	QFile::remove(archive);

	const QString executable = dirPath + "/" + QFileInfo(config->getInstallerCurrentFilePath()).fileName();

	if (!QFile::exists(executable))
	{
		nlwarning("The new installer archive has no %s", Q2C(QFileInfo(executable).fileName()));
		return false;
	}

	// it has to be what was announced and newer than this one, or it would be launched again and again
	const QString extractedVersion = getVersionFromExecutable(executable, dirPath);

	if (extractedVersion.isEmpty() || compareVersions(extractedVersion, current) <= 0)
	{
		nlwarning("The new installer reports version '%s', which is not newer than %s", Q2C(extractedVersion), Q2C(current));
		return false;
	}

	newExecutable = executable;

	return true;
}
