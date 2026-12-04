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

#ifndef INSTALLERUPDATER_H
#define INSTALLERUPDATER_H

/**
 * Description of a newer installer, from the update ini (installer_update_url of ryzom_installer.ini):
 *
 *   version=4.1.0.486129
 *   url=RyzomClassicPlusInstaller_update.7z   (absolute, or relative to the URL of the update ini)
 *   size=1234567                              (optional, bytes of the archive)
 *   sha256=...                                (optional, hexadecimal SHA-256 of the archive)
 *
 * The URLs may hold user:password@, which is sent as a Basic authorization to that host only and is never logged or shown.
 */
struct SInstallerUpdate
{
	QString version;
	QUrl url;
	qint64 size;
	QString sha256;

	SInstallerUpdate(): size(-1) {}
};

class CInstallerUpdater
{
public:
	// get the update description, false and an error (without credentials) if it can't be read within the timeout
	static bool fetch(const QString &updateUrl, SInstallerUpdate &update, QString &error, int timeoutMs = 10000);

	// returns 1 if version a is greater than version b, 0 if same, -1 if lower
	static int compareVersions(const QString &a, const QString &b);

	// If a newer installer is published: shows a progress dialog, downloads, verifies and extracts it in a new
	// temporary directory and returns its executable in newExecutable. Any failure returns false (logged), the
	// caller carries on with the current installer.
	static bool downloadNewerInstaller(const QString &updateUrl, QString &newExecutable);
};

#endif
