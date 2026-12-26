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



// Classic+: the parts of the event notices that need nothing of the client (see event_notice.h)

#ifndef CL_EVENT_NOTICE_MATH_H
#define CL_EVENT_NOTICE_MATH_H

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace EventNoticeMath
{

/// "30s" under a minute, then "38m", then "1h 04m" (no seconds: the row text must stay short)
inline std::string shortTimeText(int seconds)
{
	char buffer[32];
	if (seconds < 0)
		seconds = 0;
	if (seconds >= 3600)
		std::snprintf(buffer, sizeof(buffer), "%dh %02dm", seconds / 3600, (seconds % 3600) / 60);
	else if (seconds >= 60)
		std::snprintf(buffer, sizeof(buffer), "%dm", seconds / 60);
	else
		std::snprintf(buffer, sizeof(buffer), "%ds", seconds);
	return buffer;
}

/// Size of a marker: sizeFar at farSeconds or more before the start, growing evenly to sizeNear at the start, then staying there
inline float markerSize(float secondsToStart, float sizeFar, float sizeNear, float farSeconds)
{
	if (secondsToStart <= 0.f || farSeconds <= 0.f)
		return sizeNear;
	if (secondsToStart >= farSeconds)
		return sizeFar;
	return sizeNear + (sizeFar - sizeNear) * (secondsToStart / farSeconds);
}

/// Difference b - a of two angles, in -pi..pi
inline float angleDiff(float a, float b)
{
	const float pi = 3.14159265358979f;
	float d = std::fmod(b - a, 2.f * pi);
	if (d > pi)
		d -= 2.f * pi;
	if (d < -pi)
		d += 2.f * pi;
	return d;
}

/** Markers on a circle of the given radius must not cover each other: in the order given, a marker covering an earlier one is
  * moved along the circle to the nearest free angle. Angles in radians, sizes and radius in pixels.
  */
inline void spreadAngles(const std::vector<float> &wanted, const std::vector<float> &sizes, float radius, std::vector<float> &result)
{
	result = wanted;
	if (radius <= 0.f)
		return;
	// the angle between two markers that just touch
	const auto separation = [&](size_t i, size_t j)
	{
		return 2.f * std::asin(std::min(1.f, (sizes[i] + sizes[j]) / (4.f * radius)));
	};
	const auto isFree = [&](size_t i, float angle)
	{
		for (size_t j = 0; j < i; ++j)
			if (std::fabs(angleDiff(result[j], angle)) < separation(i, j) - 0.001f)
				return false;
		return true;
	};
	for (size_t i = 1; i < wanted.size(); ++i)
	{
		if (isFree(i, wanted[i]))
			continue;
		float best = wanted[i];
		float bestMove = 10.f;
		for (size_t j = 0; j < i; ++j)
		{
			for (int side = -1; side <= 1; side += 2)
			{
				const float angle = result[j] + side * separation(i, j);
				const float move = std::fabs(angleDiff(wanted[i], angle));
				if (move < bestMove && isFree(i, angle))
				{
					best = angle;
					bestMove = move;
				}
			}
		}
		result[i] = best;
	}
}

} // EventNoticeMath

#endif // CL_EVENT_NOTICE_MATH_H
