#!/usr/bin/python
# 
# \file 3_install.py
# \brief Install ig_light
# \date 2009-03-11-15-16-GMT
# \author Jan Boon (Kaetemi)
# Python port of game data build pipeline.
# Install ig_light
# 
# NeL - MMORPG Framework <https://wiki.ryzom.dev/>
# Copyright (C) 2009-2014  by authors
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as
# published by the Free Software Foundation, either version 3 of the
# License, or (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.
# 

import time, sys, os, shutil, subprocess, struct
sys.path.append("../../configuration")

if os.path.isfile("log.log"):
	os.remove("log.log")
log = open("log.log", "w")
from scripts import *
from buildsite_local import *
from process import *
from tools import *
from directories import *

printLog(log, "")
printLog(log, "-------")
printLog(log, "--- Install ig_light")
printLog(log, "-------")
printLog(log, time.strftime("%Y-%m-%d %H:%MGMT", time.gmtime(time.time())))
printLog(log, "")

printLog(log, ">>> Install ig_light <<<")
srcDir = ExportBuildDirectory + "/" + IgOtherLightedBuildDirectory
mkPath(log, srcDir)
destDir = InstallDirectory + "/" + IgInstallDirectory
mkPath(log, destDir)
copyFilesNoTreeIfNeeded(log, srcDir, destDir)

# Set VisibleFromFather on the clusters that have FatherVisible (the outdoor clusters) of an instance group.
# Without it, what stands in such a cluster is not drawn when the camera is outside of the cluster, e.g. above it.
def setOutdoorClustersVisible(log, fileName):
	with open(fileName, "rb") as f:
		data = bytearray(f.read())
	total = 0
	changed = 0
	pos = data.find(b"cluster_")
	while pos >= 0:
		# CCluster::serial: name, planes of the volume (4 floats each), bounding box (version, 6 floats), flags
		pos += struct.unpack_from("<I", data, pos - 4)[0]
		pos += 4 + 16 * struct.unpack_from("<I", data, pos)[0] + 25
		if data[pos] > 1 or data[pos + 1] > 1:
			raise Exception("Unexpected cluster format in " + fileName)
		total += 1
		if data[pos] == 1 and data[pos + 1] == 0:
			data[pos + 1] = 1
			changed += 1
		pos = data.find(b"cluster_", pos)
	if total == 0:
		raise Exception("No cluster found in " + fileName)
	if changed:
		with open(fileName, "wb") as f:
			f.write(data)
	printLog(log, "OUTDOOR CLUSTERS " + fileName + ": " + str(changed) + " of " + str(total) + " changed")

# Optional list of the process.py of the project
for igName in globals().get("IgOutdoorClustersVisible", [ ]):
	setOutdoorClustersVisible(log, destDir + "/" + igName)

printLog(log, "")
log.close()


# end of file
