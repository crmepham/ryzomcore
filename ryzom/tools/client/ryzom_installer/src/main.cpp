// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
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
#include "mainwindow.h"
#include "configfile.h"
#include "migratedialog.h"
#include "installdialog.h"
#include "uninstalldialog.h"
#include "operationdialog.h"
#include "downloader.h"
#include "installerupdater.h"
#include "utils.h"

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#if defined(QT_STATICPLUGIN) && QT_VERSION < QT_VERSION_CHECK(6, 0, 0)

// Qt 6: the plugins are linked as CMake targets, which import them
#include <QtPlugin>

#if defined(Q_OS_WIN32)
	Q_IMPORT_PLUGIN(QWindowsIntegrationPlugin)
#elif defined(Q_OS_MAC)
	Q_IMPORT_PLUGIN(QCocoaIntegrationPlugin)
#elif defined(Q_OS_UNIX)
	Q_IMPORT_PLUGIN(QXcbIntegrationPlugin)
#endif

	Q_IMPORT_PLUGIN(QICOPlugin)

#endif

#ifdef DEBUG_NEW
	#define new DEBUG_NEW
#endif

// copy all specified files from current directory to destination directory
bool copyInstallerFiles(const QStringList &files, const QString &destination)
{
	QString path = QApplication::applicationDirPath();

	foreach(const QString &file, files)
	{
		// convert to absolute path
		QString srcPath = path + "/" + file;
		QString dstPath = destination + "/" + file;

		if (QFile::exists(srcPath))
		{
			if (QFile::exists(dstPath))
			{
				if (!QFile::remove(dstPath))
				{
					nlwarning("Unable to delete %s", Q2C(dstPath));
				}
			}

			if (!QFile::copy(srcPath, dstPath))
			{
				nlwarning("Unable to copy %s to %s", Q2C(srcPath), Q2C(dstPath));

				return false;
			}
		}
	}

	return true;
}

// Version of this installer: RYZOM_VERSION, with its last number replaced by the build number when the installer is built with
// RYZOM_INSTALLER_BUILD_NUMBER (CMake cache variable of the same name), so that each build of it has its own, growing, version
static QString getInstallerVersion()
{
	QString version = RYZOM_VERSION;

#ifdef RYZOM_INSTALLER_BUILD_NUMBER
	version = version.section('.', 0, 2) + "." + QString::number(RYZOM_INSTALLER_BUILD_NUMBER);
#endif

	return version;
}

// what --check-update prints, without changing anything
static int checkInstallerUpdate(const QString &updateUrl)
{
	printf("current version: %s\n", Q2C(QApplication::applicationVersion()));

	if (updateUrl.isEmpty())
	{
		printf("update url: none\ndecision: no update (installer_update_url is empty)\n");
		return 0;
	}

	printf("update url: %s%s\n", Q2C(QUrl(updateUrl).toString(QUrl::RemoveUserInfo)), QUrl(updateUrl).userInfo().isEmpty() ? "":" (with credentials)");

	SInstallerUpdate update;
	QString error;

	if (!CInstallerUpdater::fetch(updateUrl, update, error))
	{
		printf("remote version: unknown (%s)\ndecision: no update (check failed)\n", Q2C(error));
		return 1;
	}

	printf("remote version: %s\nremote archive: %s\n", Q2C(update.version), Q2C(update.url.toString(QUrl::RemoveUserInfo)));
	printf("decision: %s\n", CInstallerUpdater::compareVersions(update.version, QApplication::applicationVersion()) > 0 ? "update available":"up to date");

	return 0;
}

// Downloads with the same code and the same URLs (credentials included) as the installer, for --test-download
class CTestDownloadListener : public IOperationProgressListener
{
public:
	CTestDownloadListener(): failed(false), total(0) {}

	virtual void operationPrepare() {}
	virtual void operationInit(qint64 current, qint64 size) { total = size; Q_UNUSED(current); }
	virtual void operationStart() {}
	virtual void operationStop() { failed = true; printf("stopped\n"); QCoreApplication::exit(1); }
	virtual void operationProgress(qint64, const QString &) {}
	virtual void operationSuccess(qint64) {}
	virtual void operationFail(const QString &error) { failed = true; printf("FAILED: %s\n", Q2C(error)); fflush(stdout); QCoreApplication::exit(1); }
	virtual void operationContinue() {}
	virtual bool operationShouldStop() { return false; }

	bool failed;
	qint64 total;
};

// what is "data" or "client" (HEAD only) or "cfg" (HEAD and download of the whole file)
static int testDownload(const QString &what, CConfigFile &config)
{
	const CServer &server = config.getServer();

	QString url;

	if (what == "data") url = config.expandVariables(server.dataDownloadUrl);
	else if (what == "client") url = config.expandVariables(server.clientDownloadUrl);
	else if (what == "cfg") url = config.expandVariables(QSettings(":/templates/ryzom_installer.ini", QSettings::IniFormat).value("server_0/cfg_download_url").toString());

	if (url.isEmpty())
	{
		printf("Unknown or empty download '%s' (data, client or cfg)\n", Q2C(what));
		return 2;
	}

	QString file = QDir::tempPath() + "/ryzom_installer_test_download_" + what;
	QFile::remove(file);

	printf("%s: %s%s\n", Q2C(what), Q2C(QUrl(url).toString(QUrl::RemoveUserInfo)), QUrl(url).userInfo().isEmpty() ? "":" (with credentials)");
	fflush(stdout);

	CTestDownloadListener listener;
	CDownloader downloader(NULL, &listener);

	int result = 0;
	const bool download = what == "cfg";

	QObject::connect(&downloader, &CDownloader::downloadPrepared, [&]() {
		printf("HEAD ok: size %lld bytes, resume %s\n", (long long)listener.total, downloader.supportsResume() ? "supported (Accept-Ranges bytes)":"not supported");
		fflush(stdout);

		if (download) downloader.getFile();
		else QCoreApplication::exit(0);
	});

	QObject::connect(&downloader, &CDownloader::downloadDone, [&]() {
		printf("GET ok: %lld bytes in %s\n", (long long)QFileInfo(file).size(), Q2C(file));
		fflush(stdout);
		QCoreApplication::exit(0);
	});

	downloader.prepareFile(url, file);

	QTimer::singleShot(60000, []() { printf("TIMEOUT\n"); QCoreApplication::exit(3); });

	result = QCoreApplication::exec();

	if (download) QFile::remove(file);

	return result;
}

int main(int argc, char *argv[])
{
#if defined(_MSC_VER) && defined(_DEBUG)
	_CrtSetDbgFlag (_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

#ifdef Q_OS_WIN
	CCOMHelper comHelper;
#endif

	NLMISC::CApplicationContext appContext;

	QApplication app(argc, argv);

	// the application name decides where Qt puts the installation, profiles and config of this installer, and the names of its shortcuts,
	// so it is the product name of the embedded ryzom_installer.ini (a fork with its own name doesn't share any with the official Ryzom)
	QApplication::setApplicationName(CConfigFile::getEmbeddedProductName());
	QApplication::setApplicationVersion(getInstallerVersion());
	QApplication::setWindowIcon(QIcon(":/icons/ryzom.ico"));

	// remove first argument because it's not really an argument
	QStringList args = QApplication::arguments();
	args.removeFirst();

	QLocale locale = QLocale::system();

	// load application translations
	QTranslator localTranslator;
	if (localTranslator.load(locale, "ryzom_installer", "_", ":/translations"))
	{
		QApplication::installTranslator(&localTranslator);
	}

	// load Qt default translations
	QTranslator qtTranslator;
	if (qtTranslator.load(locale, "qtbase", "_", ":/translations"))
	{
		QApplication::installTranslator(&qtTranslator);
	}

	// define commandline arguments
	QCommandLineParser parser;
	parser.setApplicationDescription(QApplication::tr("Installation and launcher tool for Ryzom"));
	parser.addHelpOption();

	QCommandLineOption uninstallOption(QStringList() << "u" << "uninstall", QApplication::tr("Uninstall"));
	parser.addOption(uninstallOption);

	QCommandLineOption silentOption(QStringList() << "s" << "silent", QApplication::tr("Silent mode"));
	parser.addOption(silentOption);

	QCommandLineOption versionOption(QStringList() << "v" << "version", QApplication::tr("Version"));
	parser.addOption(versionOption);

	QCommandLineOption installOption(QStringList() << "i" << "install", QApplication::tr("Install itself"));
	parser.addOption(installOption);

	QCommandLineOption printConfigOption("print-config", QApplication::tr("Print the loaded configuration (without credentials) and exit"));
	parser.addOption(printConfigOption);

	QCommandLineOption noUpdateOption("no-update", QApplication::tr("Don't look for a newer installer"));
	parser.addOption(noUpdateOption);

	QCommandLineOption checkUpdateOption("check-update", QApplication::tr("Print the current and the published installer versions and exit"));
	parser.addOption(checkUpdateOption);

	QCommandLineOption testDownloadOption("test-download", QApplication::tr("Download test: data and client only ask for the size, cfg downloads the file"), "data|client|cfg");
	parser.addOption(testDownloadOption);

	// process the actual command line arguments given by the user
	parser.process(app);

	// don't need to load config file for version
	if (parser.isSet(versionOption))
	{
		printf("%s %s (built on %s)\nCopyright (C) %s\n", Q2C(getInstallerProductName()), Q2C(getInstallerVersion()), BUILD_DATE, COPYRIGHT);

		return 0;
	}

	// instanciate ConfigFile
	CConfigFile config;

	bool res = config.load();

	if (parser.isSet(printConfigOption))
	{
		printf("%s", Q2C(config.describe()));

		return res ? 0 : 1;
	}

	if (parser.isSet(checkUpdateOption))
	{
		return checkInstallerUpdate(CConfigFile::getEmbeddedInstallerUpdateUrl());
	}

	if (parser.isSet(testDownloadOption))
	{
		return res ? testDownload(parser.value(testDownloadOption), config) : 1;
	}

	// init log
	CLogHelper logHelper(config.getInstallationDirectory().isEmpty() ? config.getNewInstallationDirectory():config.getInstallationDirectory());

	nlinfo("Launched %s", Q2C(config.getInstallerCurrentFilePath()));

	OperationStep step = res ? config.getInstallNextStep():DisplayNoServerError;

	if (step == DisplayNoServerError)
	{
		QMessageBox::critical(NULL, QApplication::tr("Error"), QApplication::tr("Unable to find ryzom_installer.ini"));
		return 1;
	}

	// self-update: when a newer installer is published, run it instead of this one. It is then the more recent installer,
	// so it copies itself over the installed one (CopyInstaller). Any problem and we carry on with this installer.
	const QString updateUrl = CConfigFile::getEmbeddedInstallerUpdateUrl();

	if (!updateUrl.isEmpty() && !parser.isSet(noUpdateOption) && !parser.isSet(uninstallOption))
	{
		QString newExecutable;

		if (CInstallerUpdater::downloadNewerInstaller(updateUrl, newExecutable))
		{
			// the new one doesn't look for an update, whatever it finds there it can't loop
			QStringList newArgs = args;
			newArgs << "--no-update";

			nlinfo("Launching the new installer %s", Q2C(newExecutable));

			if (QProcess::startDetached(newExecutable, newArgs, QFileInfo(newExecutable).absolutePath())) return 0;

			nlwarning("Unable to launch the new installer %s", Q2C(newExecutable));
		}
	}

	// this launch has looked, the copies of this installer started below (in TEMP, the installed one) don't look again
	if (!updateUrl.isEmpty() && !args.contains("--no-update")) args << "--no-update";

#if defined(Q_OS_WIN) && !defined(_DEBUG)
	// under Windows, Ryzom Installer should always be copied in TEMP directory
	QString tempPath = QStandardPaths::writableLocation(QStandardPaths::TempLocation);

	// check if launched from TEMP directory
	if (step == Done && !config.getInstallerCurrentDirPath().startsWith(tempPath))
	{
		nlinfo("Not launched from TEMP directory");

		// try to delete all temporary installers
		QDir tempDir(tempPath);

		// own prefix for a fork, so it never deletes the temporary copy of an official installer that is running
		const QString tempPrefix = CConfigFile::getInstallerTempPrefix();

		QStringList filter;
		filter << tempPrefix + "*";

		QStringList dirs = tempDir.entryList(filter, QDir::Dirs);

		foreach(const QString &dir, dirs)
		{
			// delete each directory
			QDir dirToRemove(tempDir);
			dirToRemove.cd(dir);
			dirToRemove.removeRecursively();

			nlinfo("Delete directory %s", Q2C(dir));
		}

		tempPath += QString("/%1%2").arg(tempPrefix).arg(QDateTime::currentMSecsSinceEpoch());

		nlinfo("Creating directory %s", Q2C(tempPath));

		// copy installer and required files to TEMP directory
		if (QDir().mkdir(tempPath) && copyInstallerFiles(config.getInstallerRequiredFiles(), tempPath))
		{
			QString tempFile = tempPath + "/" + QFileInfo(config.getInstallerCurrentFilePath()).fileName();

			nlinfo("Launching %s", Q2C(tempFile));

			// launch copy in TEMP directory with same arguments
			if (QProcess::startDetached(tempFile, args, tempPath)) return 0;

			nlwarning("Unable to launch %s", Q2C(tempFile));
		}
	}
#endif

	// use product name from ryzom_installer.ini
	if (!config.getProductName().isEmpty()) QApplication::setApplicationName(config.getProductName());

	if (parser.isSet(uninstallOption))
	{
		nlinfo("Uninstalling...");

		SComponents components;

		// add all servers by default
		for (int i = 0; i < config.getServersCount(); ++i)
		{
			components.servers << config.getServer(i).id;
		}

		// show uninstall wizard dialog if not in silent mode
		if (!parser.isSet(silentOption))
		{
			CUninstallDialog dialog;

			dialog.setSelectedComponents(components);

			// exit if press Cancel button or close dialog
			if (!dialog.exec()) return 0;

			components = dialog.getSelectedCompenents();
		}

		COperationDialog dialog;

		dialog.setCurrentServerId(config.getProfile().server);
		dialog.setOperation(OperationUninstall);
		dialog.setUninstallComponents(components);

		// TODO: set all components to uninstall

		return dialog.exec() ? 0 : 1;
	}

	if (step == ShowMigrateWizard)
	{
		nlinfo("Display migration dialog");
#ifdef Q_OS_WIN32
		CMigrateDialog dialog;

		if (!dialog.exec()) return 1;

		step = config.getInstallNextStep();
#else
		nlwarning("Migration disabled under Linux and OS X");
#endif
	}
	else if (step == ShowInstallWizard)
	{
		nlinfo("Display installation dialog");

		CInstallDialog dialog;

		if (!dialog.exec()) return 1;

		step = config.getInstallNextStep();
	}

	nlinfo("Next step is %s", Q2C(stepToString(step)));

	bool restartInstaller = false;
	
	if (step != Done)
	{
		COperationDialog dialog;
		dialog.setCurrentServerId(config.getProfile().server);
		dialog.setOperation(config.getSrcServerDirectory().isEmpty() ? OperationInstall:OperationMigrate);

		if (!dialog.exec()) return 1;

		step = config.getInstallNextStep();

		nlinfo("Last step is %s", Q2C(stepToString(step)));

		if (step == LaunchInstalledInstaller)
		{
			// restart more recent installed Installer version
			restartInstaller = true;
		}
		else if (step == Done)
		{
#if defined(Q_OS_WIN) && !defined(_DEBUG)
			// restart Installer, so it could be copied in TEMP and allowed to update itself
			restartInstaller = true;
#endif
		}
	}

	if (restartInstaller)
	{
#ifndef _DEBUG
		nlinfo("Restart Installer %s", Q2C(config.getInstallerInstalledFilePath()));

#ifndef Q_OS_WIN32
		// fix executable permissions under UNIX
		QFile::setPermissions(config.getInstallerInstalledFilePath(), QFile::permissions(config.getInstallerInstalledFilePath()) | QFile::ExeGroup | QFile::ExeUser | QFile::ExeOther);
#endif

		if (QProcess::startDetached(config.getInstallerInstalledFilePath(), args, config.getInstallationDirectory())) return 0;

		nlwarning("Unable to restart Installer %s", Q2C(config.getInstallerInstalledFilePath()));
#endif
	}

	CMainWindow mainWindow;
	mainWindow.show();

	return QApplication::exec();
}
