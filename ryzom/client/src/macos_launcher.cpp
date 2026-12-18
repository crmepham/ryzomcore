// Classic+ macOS client: see macos_launcher.h

#include "stdpch.h"
#include "macos_launcher.h"

#ifdef NL_OS_MAC

#include "app_bundle_utils.h"

#include <mach-o/dyld.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#ifndef RYZOM_CLIENT_APP_DIRECTORY
#error RYZOM_CLIENT_APP_DIRECTORY is not defined: the launcher would look for the profile in the wrong directory
#endif

namespace {

const char *EnvApp = "RYZOM_CLASSICPLUS_APP";
const char *EnvTest = "RYZOM_CLASSICPLUS_LAUNCH_TEST";

bool testMode()
{
	const char *t = getenv(EnvTest);
	return t && strcmp(t, "1") == 0;
}

std::string realPath(const std::string &path)
{
	char buf[PATH_MAX];
	if (!realpath(path.c_str(), buf)) return std::string();
	return buf;
}

bool isDir(const std::string &path)
{
	struct stat st;
	return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool isFile(const std::string &path)
{
	struct stat st;
	return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool pathExists(const std::string &path)
{
	struct stat st;
	return lstat(path.c_str(), &st) == 0;
}

// first field of a version file ("<commit epoch> <short sha>") as a number: 0 for a missing file or garbage
unsigned long long readEpoch(const std::string &file)
{
	FILE *f = fopen(file.c_str(), "r");
	if (!f) return 0;
	char line[128] = { 0 };
	char *r = fgets(line, sizeof(line), f);
	fclose(f);
	if (!r) return 0;
	const char *p = line;
	while (*p == ' ' || *p == '\t') ++p;
	if (*p < '0' || *p > '9') return 0;
	unsigned long long v = 0;
	for (; *p >= '0' && *p <= '9'; ++p)
	{
		if (v > 100000000000000000ULL) return 0;
		v = v * 10 + (unsigned long long)(*p - '0');
	}
	// the first field must end there
	if (*p != 0 && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') return 0;
	return v;
}

// The path of the running executable, without links.
std::string ownExecutable()
{
	uint32_t size = 0;
	_NSGetExecutablePath(NULL, &size);
	if (size == 0) return std::string();
	std::vector<char> buf(size + 1, 0);
	if (_NSGetExecutablePath(&buf[0], &size) != 0) return std::string();
	return realPath(&buf[0]);
}

std::string dirName(const std::string &p)
{
	std::string::size_type s = p.rfind('/');
	return s == std::string::npos ? std::string(".") : (s == 0 ? std::string("/") : p.substr(0, s));
}

std::string baseName(const std::string &p)
{
	std::string::size_type s = p.rfind('/');
	return s == std::string::npos ? p : p.substr(s + 1);
}

// .../X.app/Contents/MacOS/name -> .../X.app, empty when it is not in a bundle
std::string bundleOfExecutable(const std::string &exe)
{
	std::string macos = dirName(exe);
	if (baseName(macos) != "MacOS") return std::string();
	std::string contents = dirName(macos);
	if (baseName(contents) != "Contents") return std::string();
	std::string app = dirName(contents);
	std::string name = baseName(app);
	if (name.size() < 5 || name.compare(name.size() - 4, 4, ".app") != 0) return std::string();
	return app;
}

void removeTree(const std::string &path)
{
	struct stat st;
	if (lstat(path.c_str(), &st) != 0) return;
	if (S_ISDIR(st.st_mode))
	{
		DIR *d = opendir(path.c_str());
		if (d)
		{
			std::vector<std::string> names;
			while (struct dirent *e = readdir(d))
			{
				if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0) names.push_back(e->d_name);
			}
			closedir(d);
			for (size_t i = 0; i < names.size(); ++i) removeTree(path + "/" + names[i]);
		}
		rmdir(path.c_str());
	}
	else
	{
		unlink(path.c_str());
	}
}

// Copies a file to dst (made, with the mode, new).
bool copyFile(const std::string &src, const std::string &dst, mode_t mode)
{
	int in = open(src.c_str(), O_RDONLY);
	if (in < 0) return false;
	int out = open(dst.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (out < 0)
	{
		close(in);
		return false;
	}
	bool ok = true;
	char buf[65536];
	for (;;)
	{
		ssize_t n = read(in, buf, sizeof(buf));
		if (n < 0)
		{
			ok = false;
			break;
		}
		if (n == 0) break;
		const char *p = buf;
		while (n > 0)
		{
			ssize_t w = write(out, p, (size_t)n);
			if (w < 0)
			{
				ok = false;
				break;
			}
			p += w;
			n -= w;
		}
		if (!ok) break;
	}
	close(in);
	if (ok && fchmod(out, mode) != 0) ok = false;
	if (close(out) != 0) ok = false;
	if (!ok) unlink(dst.c_str());
	return ok;
}

bool readWhole(const std::string &file, std::string &out)
{
	out.clear();
	FILE *f = fopen(file.c_str(), "rb");
	if (!f) return false;
	char buf[8192];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
	bool ok = !ferror(f);
	fclose(f);
	return ok;
}

bool writeWhole(const std::string &file, const std::string &data)
{
	FILE *f = fopen(file.c_str(), "wb");
	if (!f) return false;
	bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
	if (fclose(f) != 0) ok = false;
	return ok;
}

// size and modification time of a file, as text ("-" when missing)
std::string statText(const std::string &file)
{
	struct stat st;
	if (stat(file.c_str(), &st) != 0) return "-";
	char buf[128];
	snprintf(buf, sizeof(buf), "%lld.%lld.%ld", (long long)st.st_size, (long long)st.st_mtimespec.tv_sec, (long)st.st_mtimespec.tv_nsec);
	return buf;
}

// The directory where the client keeps its files, as client.cpp chooses it. Empty when the client does not use it.
// Only the forms "-p id", "--profile id" and "--profile=id" are known: any other form of the option is left to the
// client of the .app.
bool profileDirectory(int argc, char **argv, std::string &profile, std::string &why)
{
	const char *home = getenv("HOME");
	std::string dir = (home && *home) ? home : ".";
	if (dir[dir.size() - 1] != '/') dir += '/';
	dir += "Library/Application Support/";
	dir += RYZOM_CLIENT_APP_DIRECTORY;

	bool haveProfile = false;
	std::string id;
	for (int i = 1; i < argc; ++i)
	{
		const char *a = argv[i];
		if (strcmp(a, "-p") == 0 || strcmp(a, "--profile") == 0)
		{
			if (i + 1 >= argc)
			{
				why = "option -p without a profile id";
				return false;
			}
			haveProfile = true;
			id = argv[++i];
		}
		else if (strncmp(a, "--profile=", 10) == 0)
		{
			haveProfile = true;
			id = a + 10;
		}
		else if (strncmp(a, "-p", 2) == 0 || strncmp(a, "--p", 3) == 0)
		{
			// -pXXX or --prof...: not a form this knows
			why = std::string("unknown form of the profile option: ") + a;
			return false;
		}
	}

	if (haveProfile)
	{
		if (id.empty() || id.find('/') != std::string::npos || id == "." || id == "..")
		{
			why = "unusable profile id";
			return false;
		}
		dir += "/" + id;
	}
	else
	{
		// client.cpp keeps its files in the startup directory when that holds client_default.cfg
		struct stat st;
		if (stat("client_default.cfg", &st) == 0)
		{
			why = "the startup directory holds client_default.cfg";
			return false;
		}
	}
	profile = dir;
	return true;
}

// True when a directory made, or it was there already.
bool makeDir(const std::string &path)
{
	if (mkdir(path.c_str(), 0755) == 0) return true;
	return isDir(path);
}

void removeStale(const std::string &osxDir, const std::string &keepName)
{
	DIR *d = opendir(osxDir.c_str());
	if (!d) return;
	std::vector<std::string> names;
	while (struct dirent *e = readdir(d))
	{
		std::string n = e->d_name;
		if (n.compare(0, 9, ".app-tmp.") == 0 || n.compare(0, 9, ".app-old.") == 0) names.push_back(n);
	}
	closedir(d);
	for (size_t i = 0; i < names.size(); ++i)
	{
		if (names[i] != keepName) removeTree(osxDir + "/" + names[i]);
	}
}

// Makes <osxDir>/<appName> a bundle copy running <osxDir>/ryzom_client. Returns true when it is ready, and
// whether it had to be built.
bool prepareCopy(const std::string &origBundle, const std::string &osxDir, const std::string &appName, const std::string &exeName, bool &rebuilt, std::string &reason)
{
	rebuilt = false;
	const std::string patched = osxDir + "/ryzom_client";
	const std::string copy = osxDir + "/" + appName;
	const std::string copyExe = copy + "/Contents/MacOS/" + exeName;
	const std::string copyPlist = copy + "/Contents/Info.plist";
	const std::string stampFile = copy + "/Contents/.launcher-stamp";

	const std::string origPlist = origBundle + "/Contents/Info.plist";
	const std::string origIcon = origBundle + "/Contents/Resources/ryzom.icns";

	// what the copy is made of: the program, and the files taken from the .app
	std::string stamp = "program " + statText(patched) + "\nplist " + statText(origPlist) + "\nicon " + statText(origIcon)
	    + "\napp " + origBundle + "\nexe " + exeName + "\n";

	std::string current;
	if (isFile(copyExe) && isFile(copyPlist) && readWhole(stampFile, current) && current == stamp)
		return true;

	char pid[32];
	snprintf(pid, sizeof(pid), "%d", (int)getpid());
	const std::string tmpName = std::string(".app-tmp.") + pid;
	const std::string oldName = std::string(".app-old.") + pid;
	const std::string tmp = osxDir + "/" + tmpName;

	// leftovers of a start that was cut short
	removeStale(osxDir, "");

	if (!makeDir(tmp) || !makeDir(tmp + "/Contents") || !makeDir(tmp + "/Contents/MacOS") || !makeDir(tmp + "/Contents/Resources"))
	{
		reason = "can't create " + tmp;
		removeTree(tmp);
		return false;
	}
	if (!copyFile(origPlist, tmp + "/Contents/Info.plist", 0644))
	{
		reason = "can't copy Info.plist";
		removeTree(tmp);
		return false;
	}
	// the icon is for the Dock: a bundle without it still runs
	copyFile(origIcon, tmp + "/Contents/Resources/ryzom.icns", 0644);
	if (!copyFile(patched, tmp + "/Contents/MacOS/" + exeName, 0755))
	{
		reason = "can't copy the program";
		removeTree(tmp);
		return false;
	}
	// the libraries the program loads from the bundle are the ones of the .app
	const char *shared[] = { "Frameworks", "PlugIns" };
	for (size_t i = 0; i < sizeof(shared) / sizeof(shared[0]); ++i)
	{
		std::string target = origBundle + "/Contents/" + shared[i];
		if (isDir(target) && symlink(target.c_str(), (tmp + "/Contents/" + shared[i]).c_str()) != 0)
		{
			reason = std::string("can't link ") + shared[i];
			removeTree(tmp);
			return false;
		}
	}
	if (!writeWhole(tmp + "/Contents/.launcher-stamp", stamp))
	{
		reason = "can't write the stamp";
		removeTree(tmp);
		return false;
	}

	// put it in place, the old copy aside first and deleted once the new one is there
	bool hadOld = pathExists(copy);
	if (hadOld && rename(copy.c_str(), (osxDir + "/" + oldName).c_str()) != 0)
	{
		reason = "can't move the old copy away";
		removeTree(tmp);
		return false;
	}
	if (rename(tmp.c_str(), copy.c_str()) != 0)
	{
		reason = "can't rename the new copy into place";
		removeTree(tmp);
		if (hadOld) rename((osxDir + "/" + oldName).c_str(), copy.c_str());
		return false;
	}
	if (hadOld) removeTree(osxDir + "/" + oldName);
	rebuilt = true;
	return true;
}

} // namespace

bool macIsPatchedCopy()
{
	static int cached = -1;
	if (cached < 0)
	{
		cached = 0;
		const char *env = getenv(EnvApp);
		if (env && *env)
		{
			std::string orig = realPath(env);
			std::string own = bundleOfExecutable(ownExecutable());
			// the restart script of a patched program inherits the variable and starts the .app itself
			cached = (!orig.empty() && isDir(orig) && !own.empty() && own != orig) ? 1 : 0;
		}
	}
	return cached == 1;
}

void macLaunchPatchedProgram(int argc, char **argv)
{
	const bool test = testMode();

	if (macIsPatchedCopy())
	{
		// no loop: this is already the copy
		if (test)
		{
			printf("launcher: already the patched copy\n");
			exit(0);
		}
		return;
	}

	// A restart script that was started by a patched program leaves the variable behind: it must not outlive its meaning
	unsetenv(EnvApp);

	std::string exe = ownExecutable();
	std::string bundle = bundleOfExecutable(exe);
	std::string profile, why;

	if (bundle.empty())
	{
		why = "not run from an app bundle";
	}
	else if (profileDirectory(argc, argv, profile, why))
	{
		const std::string osxDir = profile + "/osx";
		const std::string patched = osxDir + "/ryzom_client";
		const unsigned long long ownEpoch = readEpoch(bundle + "/Contents/Resources/ryzom_client.version");

		if (!isFile(patched))
		{
			if (test) printf("launcher: original (no patched program) own_epoch=%llu\n", ownEpoch);
		}
		else
		{
			const unsigned long long patchedEpoch = readEpoch(osxDir + "/ryzom_client.version");
			if (patchedEpoch < ownEpoch)
			{
				if (test) printf("launcher: original (patched program is older) own_epoch=%llu patched_epoch=%llu\n", ownEpoch, patchedEpoch);
			}
			else
			{
				const std::string appName = baseName(bundle);
				const std::string exeName = baseName(exe);
				bool rebuilt = false;
				std::string reason;
				if (!prepareCopy(bundle, osxDir, appName, exeName, rebuilt, reason))
				{
					fprintf(stderr, "Classic+: the patched program is not used: %s\n", reason.c_str());
					if (test) printf("launcher: original (copy failed: %s) own_epoch=%llu patched_epoch=%llu\n", reason.c_str(), ownEpoch, patchedEpoch);
				}
				else
				{
					const std::string copyExe = osxDir + "/" + appName + "/Contents/MacOS/" + exeName;
					if (test)
					{
						printf("launcher: patched binary=%s own_epoch=%llu patched_epoch=%llu rebuilt=%s\n", copyExe.c_str(), ownEpoch, patchedEpoch, rebuilt ? "yes" : "no");
						exit(0);
					}
					setenv(EnvApp, bundle.c_str(), 1);
					execv(copyExe.c_str(), argv);
					fprintf(stderr, "Classic+: can't start the patched program %s: %s\n", copyExe.c_str(), strerror(errno));
					unsetenv(EnvApp);
				}
			}
		}
	}

	if (test)
	{
		if (!why.empty()) printf("launcher: original (%s)\n", why.c_str());
		exit(0);
	}
}

void macSyncProfileConfig()
{
	char cwd[PATH_MAX];
	if (!getcwd(cwd, sizeof(cwd))) return;
	const std::string profile = cwd;
	const std::string dst = profile + "/client_default.cfg";

	std::string src = getAppBundlePath() + "/Contents/Resources/client_default.cfg";
	if (macIsPatchedCopy() && isFile(profile + "/osx/client_default.cfg")) src = profile + "/osx/client_default.cfg";

	std::string want, have;
	if (!readWhole(src, want)) return; // nothing to keep
	if (readWhole(dst, have) && have == want) return;

	const std::string tmp = profile + "/.client_default.cfg.tmp";
	if (!writeWhole(tmp, want) || rename(tmp.c_str(), dst.c_str()) != 0)
	{
		fprintf(stderr, "Classic+: can't keep client_default.cfg in %s\n", profile.c_str());
		unlink(tmp.c_str());
	}
}

#endif // NL_OS_MAC
