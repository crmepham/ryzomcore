// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2026  Winch Gate Property Limited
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

// Classic+ armour dyes, see armour_dye_texture.h. Everything here runs on the texture loading thread as well as on
// the main one: the bank is read only after initArmourDyeTextures(), the cache has its own mutex, and nothing else
// is shared (this is why CHLSColorTexture, which works with statics, is not used).

#include "stdpch.h"

#include "armour_dye_texture.h"

#include "nel/3d/texture_file.h"
#include "nel/misc/bitmap.h"
#include "nel/misc/file.h"
#include "nel/misc/mutex.h"
#include "nel/misc/path.h"

#include <zlib.h>

#include <list>
#include <map>
#include <memory>

using namespace std;
using namespace NLMISC;

namespace
{

const uint NumColors = 32;
const uint NumBakedColors = 8;
/// the baked colour the others are made from: beige only rotates the hue and adds saturation, which can be undone
const uint BaseColor = 1;
const uint32 MaxCacheSize = 32 * 1024 * 1024;

/// the settings of a colour, as panoply_maker has them
struct CDyeColor
{
	float Hue, Lightness, Saturation, Luminosity, Contrast;
};

/// a texture of the bank: the statistics panoply_maker computes on it, and its user mask
struct CDyeMask
{
	uint16 Width, Height;
	float MeanHue;
	uint8 MeanGrey;
	uint32 Offset, Size;	// zlib data in the bank
};

// *** colour transform

void rgbToHls(const float *rgb, float &h, float &l, float &s)
{
	const float r = rgb[0] / 255.f, g = rgb[1] / 255.f, b = rgb[2] / 255.f;
	const float top = max(r, max(g, b));
	const float bottom = min(r, min(g, b));
	const float delta = top - bottom;
	l = (top + bottom) * 0.5f;
	if (delta <= 0.f)
	{
		h = s = 0.f;
		return;
	}
	s = delta / (l <= 0.5f ? top + bottom : 2.f - top - bottom);
	if (top == r) h = (g - b) / delta;
	else if (top == g) h = 2.f + (b - r) / delta;
	else h = 4.f + (r - g) / delta;
	h *= 60.f;
}

float hueChannel(float m1, float m2, float h)
{
	if (h >= 360.f) h -= 360.f;
	else if (h < 0.f) h += 360.f;
	if (h < 60.f) return m1 + (m2 - m1) * h / 60.f;
	if (h < 180.f) return m2;
	if (h < 240.f) return m1 + (m2 - m1) * (240.f - h) / 60.f;
	return m1;
}

void hlsToRgb(float h, float l, float s, float *rgb)
{
	clamp(l, 0.f, 1.f);
	clamp(s, 0.f, 1.f);
	// the callers stay within a few turns
	while (h >= 360.f) h -= 360.f;
	while (h < 0.f) h += 360.f;
	const float m2 = l <= 0.5f ? l * (1.f + s) : l + s - l * s;
	const float m1 = 2.f * l - m2;
	rgb[0] = 255.f * hueChannel(m1, m2, h + 120.f);
	rgb[1] = 255.f * hueChannel(m1, m2, h);
	rgb[2] = 255.f * hueChannel(m1, m2, h - 120.f);
}

/// from a pixel of the beige texture to the pixel of another colour
class CRecolour
{
public:
	CRecolour(const CDyeColor &base, const CDyeColor &target, const CDyeMask &mask)
		: _Base(base), _Target(target), _MeanHue(mask.MeanHue), _MeanGrey(mask.MeanGrey) {}

	/** \param mask value of the user mask for the pixel, not 0
	 *  Where the mask is full this is exactly what panoply_maker does to the pixel the beige one was made from. */
	void apply(const float *beige, uint8 mask, float *out) const
	{
		float h, l, s;
		rgbToHls(beige, h, l, s);
		// the pixel before panoply_maker made it beige
		const float srcHue = h - (_Base.Hue - _MeanHue);
		const float srcLightness = l - _Base.Lightness;
		float srcSaturation = s - _Base.Saturation;
		clamp(srcSaturation, 0.f, 1.f);

		if (mask == 255)
		{
			modify(_Target, srcHue, srcLightness, srcSaturation, out);
			return;
		}

		// partly masked: estimate the pixel between the two, and replace the share of beige by the share of colour
		const float amount = mask / 255.f;
		float source[3], asBase[3], asTarget[3];
		hlsToRgb(srcHue, srcLightness, srcSaturation, source);
		for (uint c = 0; c < 3; ++c)
			source[c] = beige[c] + amount * (source[c] - beige[c]);
		rgbToHls(source, h, l, s);
		modify(_Base, h, l, s, asBase);
		modify(_Target, h, l, s, asTarget);
		for (uint c = 0; c < 3; ++c)
		{
			out[c] = beige[c] + amount * (asTarget[c] - asBase[c]);
			clamp(out[c], 0.f, 255.f);
		}
	}

private:
	/// CColorModifier::convertBitmap for one pixel
	void modify(const CDyeColor &color, float h, float l, float s, float *out) const
	{
		hlsToRgb(h + color.Hue - _MeanHue, l + color.Lightness, s + color.Saturation, out);
		const float contrast = 0.01f * (color.Contrast + 100.f);
		for (uint c = 0; c < 3; ++c)
		{
			out[c] = color.Luminosity + _MeanGrey + contrast * (out[c] - _MeanGrey);
			clamp(out[c], 0.f, 255.f);
		}
	}

	const CDyeColor &_Base, &_Target;
	float _MeanHue, _MeanGrey;
};

// *** DXT colour blocks

/// weights of the channels in the error of a block
const float Weight[3] = { 3.f, 6.f, 1.f };
/// error of a block of 16 pixels, about one level on each channel of each pixel
const float InvisibleError = 16.f * 10.f;
/// share of the first end point in each of the palette entries, with 4 and with 3 colours
const float Share4[4] = { 1.f, 0.f, 2.f / 3.f, 1.f / 3.f };
const float Share3[3] = { 1.f, 0.f, 0.5f };

void expand565(const int *q, float *rgb)
{
	rgb[0] = (float)((q[0] << 3) | (q[0] >> 2));
	rgb[1] = (float)((q[1] << 2) | (q[1] >> 4));
	rgb[2] = (float)((q[2] << 3) | (q[2] >> 2));
}

void quantize565(const float *rgb, int *q)
{
	for (uint c = 0; c < 3; ++c)
	{
		const int top = c == 1 ? 63 : 31;
		q[c] = (int)(rgb[c] * top / 255.f + 0.5f);
		clamp(q[c], 0, top);
	}
}

uint16 pack565(const int *q) { return (uint16)((q[0] << 11) | (q[1] << 5) | q[2]); }

void unpack565(uint16 v, int *q)
{
	q[0] = v >> 11;
	q[1] = (v >> 5) & 63;
	q[2] = v & 31;
}

void buildPalette(const int *a, const int *b, bool threeColors, float palette[4][3])
{
	expand565(a, palette[0]);
	expand565(b, palette[1]);
	for (uint c = 0; c < 3; ++c)
	{
		if (threeColors)
		{
			palette[2][c] = (palette[0][c] + palette[1][c]) * 0.5f;
			palette[3][c] = 0.f;
		}
		else
		{
			palette[2][c] = (2.f * palette[0][c] + palette[1][c]) / 3.f;
			palette[3][c] = (palette[0][c] + 2.f * palette[1][c]) / 3.f;
		}
	}
}

/// the pixels of a block to encode, and the best end points found so far
struct CBlockEncoder
{
	float Pixels[16][3];
	uint Opaque;		// bit set for the pixels that are not transparent
	bool ThreeColors;
	int Best[2][3];
	uint8 BestIndex[16];
	float BestError;

	/// try a pair of end points, keep them when better
	bool test(const int *a, const int *b)
	{
		float palette[4][3];
		buildPalette(a, b, ThreeColors, palette);
		// the palette entries are in line: the nearest one is found from the projection of the pixel on the line
		static const uint8 order4[4] = { 0, 2, 3, 1 }, order3[3] = { 0, 2, 1 };
		const uint8 *order = ThreeColors ? order3 : order4;
		const float steps = ThreeColors ? 2.f : 3.f;
		float axis[3], length = 0.f;
		for (uint c = 0; c < 3; ++c)
		{
			const float d = palette[1][c] - palette[0][c];
			axis[c] = Weight[c] * d;
			length += axis[c] * d;
		}
		const float scale = length > 0.f ? steps / length : 0.f;
		float total = 0.f;
		uint8 index[16];
		for (uint p = 0; p < 16; ++p)
		{
			index[p] = 3;
			if (!(Opaque & (1u << p)))
				continue;
			float position = scale * ((Pixels[p][0] - palette[0][0]) * axis[0]
				+ (Pixels[p][1] - palette[0][1]) * axis[1] + (Pixels[p][2] - palette[0][2]) * axis[2]) + 0.5f;
			clamp(position, 0.f, steps);
			const uint8 i = order[(int)position];
			index[p] = i;
			const float dr = Pixels[p][0] - palette[i][0];
			const float dg = Pixels[p][1] - palette[i][1];
			const float db = Pixels[p][2] - palette[i][2];
			total += Weight[0] * dr * dr + Weight[1] * dg * dg + Weight[2] * db * db;
			if (total >= BestError)
				return false;
		}
		BestError = total;
		memcpy(Best[0], a, sizeof(Best[0]));
		memcpy(Best[1], b, sizeof(Best[1]));
		memcpy(BestIndex, index, sizeof(BestIndex));
		return true;
	}

	/// the least squares end points for a given assignment of the pixels to the palette entries
	void testLeastSquares(const uint8 *index)
	{
		const float *share = ThreeColors ? Share3 : Share4;
		float aa = 0.f, ab = 0.f, bb = 0.f;
		float ax[3] = { 0.f, 0.f, 0.f }, bx[3] = { 0.f, 0.f, 0.f };
		for (uint p = 0; p < 16; ++p)
		{
			if (!(Opaque & (1u << p)))
				continue;
			const float a = share[index[p]], b = 1.f - a;
			aa += a * a;
			ab += a * b;
			bb += b * b;
			for (uint c = 0; c < 3; ++c)
			{
				ax[c] += a * Pixels[p][c];
				bx[c] += b * Pixels[p][c];
			}
		}
		const float det = aa * bb - ab * ab;
		if (det < 1e-4f)
			return;
		float first[3], second[3];
		for (uint c = 0; c < 3; ++c)
		{
			first[c] = (bb * ax[c] - ab * bx[c]) / det;
			second[c] = (aa * bx[c] - ab * ax[c]) / det;
		}
		int a[3], b[3];
		quantize565(first, a);
		quantize565(second, b);
		test(a, b);
	}

	/// end points at the ends of the main axis of the colours
	void testPrincipalAxis()
	{
		float mean[3] = { 0.f, 0.f, 0.f };
		uint count = 0;
		for (uint p = 0; p < 16; ++p)
		{
			if (!(Opaque & (1u << p)))
				continue;
			for (uint c = 0; c < 3; ++c)
				mean[c] += Pixels[p][c];
			++count;
		}
		if (!count)
			return;
		for (uint c = 0; c < 3; ++c)
			mean[c] /= count;
		float cov[6] = { 0.f, 0.f, 0.f, 0.f, 0.f, 0.f };
		for (uint p = 0; p < 16; ++p)
		{
			if (!(Opaque & (1u << p)))
				continue;
			const float r = Pixels[p][0] - mean[0], g = Pixels[p][1] - mean[1], b = Pixels[p][2] - mean[2];
			cov[0] += r * r; cov[1] += r * g; cov[2] += r * b;
			cov[3] += g * g; cov[4] += g * b; cov[5] += b * b;
		}
		float axis[3] = { 0.55f, 0.75f, 0.35f };
		for (uint iteration = 0; iteration < 4; ++iteration)
		{
			const float x = cov[0] * axis[0] + cov[1] * axis[1] + cov[2] * axis[2];
			const float y = cov[1] * axis[0] + cov[3] * axis[1] + cov[4] * axis[2];
			const float z = cov[2] * axis[0] + cov[4] * axis[1] + cov[5] * axis[2];
			const float length = sqrtf(x * x + y * y + z * z);
			if (length < 1e-6f)
				break;
			axis[0] = x / length; axis[1] = y / length; axis[2] = z / length;
		}
		float low = 0.f, high = 0.f;
		for (uint p = 0; p < 16; ++p)
		{
			if (!(Opaque & (1u << p)))
				continue;
			const float d = (Pixels[p][0] - mean[0]) * axis[0] + (Pixels[p][1] - mean[1]) * axis[1] + (Pixels[p][2] - mean[2]) * axis[2];
			low = min(low, d);
			high = max(high, d);
		}
		float first[3], second[3];
		for (uint c = 0; c < 3; ++c)
		{
			first[c] = mean[c] + high * axis[c];
			second[c] = mean[c] + low * axis[c];
		}
		int a[3], b[3];
		quantize565(first, a);
		quantize565(second, b);
		test(a, b);
	}

	/// move each component of each end point by one step while that helps
	void refine()
	{
		for (uint pass = 0; pass < 2; ++pass)
		{
			bool better = false;
			for (uint e = 0; e < 2; ++e)
				for (uint c = 0; c < 3; ++c)
					for (int step = -1; step <= 1; step += 2)
					{
						int ends[2][3];
						memcpy(ends, Best, sizeof(ends));
						ends[e][c] += step;
						if (ends[e][c] < 0 || ends[e][c] > (c == 1 ? 63 : 31))
							continue;
						better |= test(ends[0], ends[1]);
					}
			if (!better)
				break;
		}
	}

	/// \param originalIndex the palette entries of the pixels before recolouring: a very good first guess
	void encode(const uint8 *originalIndex, uint8 *block)
	{
		BestError = FLT_MAX;
		memset(Best, 0, sizeof(Best));
		memset(BestIndex, 0, sizeof(BestIndex));
		testLeastSquares(originalIndex);
		testPrincipalAxis();
		// nothing to gain on a block whose error is already below what the eye sees
		if (BestError > InvisibleError)
		{
			testLeastSquares(BestIndex);
			refine();
		}

		uint16 c0 = pack565(Best[0]), c1 = pack565(Best[1]);
		// the order of the end points selects the mode
		const bool swapped = ThreeColors ? c0 > c1 : c0 < c1;
		if (swapped)
			swap(c0, c1);
		uint32 bits = 0;
		for (uint p = 0; p < 16; ++p)
		{
			uint index = BestIndex[p];
			if (swapped)
			{
				if (!ThreeColors)
					index ^= 1;
				else if (index < 2)
					index ^= 1;
			}
			// equal end points mean 3 colours, where entry 3 is transparent
			if (!ThreeColors && c0 == c1)
				index = 0;
			bits |= index << (2 * p);
		}
		block[0] = (uint8)c0; block[1] = (uint8)(c0 >> 8);
		block[2] = (uint8)c1; block[3] = (uint8)(c1 >> 8);
		for (uint i = 0; i < 4; ++i)
			block[4 + i] = (uint8)(bits >> (8 * i));
	}
};

/** Recolour a DXT colour block in place.
 *  \param mask the 16 values of the user mask
 *  \param dxt1 the block can be in the 3 colour mode (DXT3 and DXT5 blocks never are)
 */
void recolourBlock(uint8 *block, const uint8 *mask, bool dxt1, const CRecolour &recolour)
{
	const uint16 c0 = (uint16)(block[0] | (block[1] << 8));
	const uint16 c1 = (uint16)(block[2] | (block[3] << 8));
	const uint32 bits = block[4] | (block[5] << 8) | (block[6] << 16) | ((uint32)block[7] << 24);
	const bool threeColors = dxt1 && c0 <= c1;
	int ends[2][3];
	unpack565(c0, ends[0]);
	unpack565(c1, ends[1]);
	float palette[4][3];
	buildPalette(ends[0], ends[1], threeColors, palette);

	CBlockEncoder encoder;
	encoder.Opaque = 0;
	uint8 index[16];
	// the pixels of a block take at most 4 colours: each is only transformed once where the mask is full
	float full[4][3];
	uint fullDone = 0;
	for (uint p = 0; p < 16; ++p)
	{
		const uint8 i = (uint8)((bits >> (2 * p)) & 3);
		index[p] = i;
		if (threeColors && i == 3)
			continue;	// transparent
		encoder.Opaque |= 1u << p;
		if (mask[p] == 0)
		{
			memcpy(encoder.Pixels[p], palette[i], sizeof(palette[i]));
		}
		else if (mask[p] == 255)
		{
			if (!(fullDone & (1u << i)))
			{
				recolour.apply(palette[i], 255, full[i]);
				fullDone |= 1u << i;
			}
			memcpy(encoder.Pixels[p], full[i], sizeof(full[i]));
		}
		else
		{
			recolour.apply(palette[i], mask[p], encoder.Pixels[p]);
		}
	}
	if (!encoder.Opaque)
		return;
	// a block that only used 3 colours for precision needs no transparent entry
	encoder.ThreeColors = encoder.Opaque != 0xffff;
	if (threeColors != encoder.ThreeColors)
	{
		for (uint p = 0; p < 16; ++p)
			if (encoder.ThreeColors && index[p] > 2) index[p] = 2;
			else if (!encoder.ThreeColors && index[p] == 2) index[p] = 0;
	}
	encoder.encode(index, block);
}

// *** textures

/// recolour every mipmap of a DXT bitmap, leaving the blocks the mask does not touch as they are
bool recolourBitmap(CBitmap &bitmap, vector<uint8> &mask, uint maskWidth, uint maskHeight, const CRecolour &recolour)
{
	const CBitmap::TType format = bitmap.getPixelFormat();
	const bool dxt1 = format == CBitmap::DXTC1 || format == CBitmap::DXTC1Alpha;
	if (!dxt1 && format != CBitmap::DXTC3 && format != CBitmap::DXTC5)
		return false;
	const uint blockSize = dxt1 ? 8 : 16;
	const uint colorOffset = dxt1 ? 0 : 8;

	for (uint level = 0; level < bitmap.getMipMapCount(); ++level)
	{
		const uint width = bitmap.getWidth(level), height = bitmap.getHeight(level);
		if (!width || !height)
			break;
		// bring the mask to the size of the level
		while (maskWidth > width || maskHeight > height)
		{
			const uint w = max(1u, maskWidth / 2), h = max(1u, maskHeight / 2);
			const uint sx = maskWidth > 1 ? 2 : 1, sy = maskHeight > 1 ? 2 : 1;
			vector<uint8> half(w * h);
			for (uint y = 0; y < h; ++y)
				for (uint x = 0; x < w; ++x)
				{
					const uint8 *row0 = &mask[y * sy * maskWidth + x * sx];
					const uint8 *row1 = row0 + (sy - 1) * maskWidth;
					half[y * w + x] = (uint8)((row0[0] + row0[sx - 1] + row1[0] + row1[sx - 1] + 2) / 4);
				}
			mask.swap(half);
			maskWidth = w;
			maskHeight = h;
		}
		if (maskWidth != width || maskHeight != height)
			return level > 0;

		CObjectVector<uint8> &pixels = bitmap.getPixels(level);
		const uint blocksX = (width + 3) / 4, blocksY = (height + 3) / 4;
		if (pixels.size() < blocksX * blocksY * blockSize)
			return level > 0;
		for (uint by = 0; by < blocksY; ++by)
			for (uint bx = 0; bx < blocksX; ++bx)
			{
				uint8 values[16];
				uint8 any = 0;
				for (uint p = 0; p < 16; ++p)
				{
					const uint x = min(bx * 4 + (p & 3), width - 1), y = min(by * 4 + (p >> 2), height - 1);
					values[p] = mask[y * width + x];
					any |= values[p];
				}
				if (any)
					recolourBlock(&pixels[(by * blocksX + bx) * blockSize + colorOffset], values, dxt1, recolour);
			}
	}
	return true;
}

uint32 bitmapSize(const CBitmap &bitmap)
{
	uint32 size = 0;
	for (uint level = 0; level < bitmap.getMipMapCount(); ++level)
		size += bitmap.getPixels(level).size();
	return size;
}

/// is a part of a texture name a slot colour: a skin, user, hair or eyes one
bool isSlotId(const string &part)
{
	if (part == "fy" || part == "ma" || part == "tr" || part == "zo")
		return true;
	if (part.size() < 2 || (part[0] != 'u' && part[0] != 'h' && part[0] != 'e'))
		return false;
	return part.find_first_not_of("0123456789", 1) == string::npos;
}

class CArmourDyeTextures : public NL3D::ITextureFileGenerator
{
public:
	CArmourDyeTextures() : _Colors(), _CacheSize(0) {}

	bool load(const string &path)
	{
		CIFile file;
		if (!file.open(path))
			return false;
		try
		{
			char magic[4];
			file.serialBuffer((uint8 *)magic, 4);
			uint32 version, numColors, numTextures;
			file.serial(version);
			file.serial(numColors);
			if (memcmp(magic, "ADYE", 4) || version != 1 || numColors != NumColors)
			{
				nlwarning("Armour dyes: %s is not an armour dye bank of this version", path.c_str());
				return false;
			}
			for (uint i = 0; i < NumColors; ++i)
			{
				file.serial(_Colors[i].Hue);
				file.serial(_Colors[i].Lightness);
				file.serial(_Colors[i].Saturation);
				file.serial(_Colors[i].Luminosity);
				file.serial(_Colors[i].Contrast);
			}
			file.serial(numTextures);
			for (uint32 i = 0; i < numTextures; ++i)
			{
				uint8 nameSize;
				file.serial(nameSize);
				string name(nameSize, ' ');
				if (nameSize)
					file.serialBuffer((uint8 *)&name[0], nameSize);
				CDyeMask mask;
				file.serial(mask.Width);
				file.serial(mask.Height);
				file.serial(mask.MeanHue);
				file.serial(mask.MeanGrey);
				file.serial(mask.Size);
				mask.Offset = (uint32)_Data.size();
				_Data.resize(_Data.size() + mask.Size);
				file.serialBuffer(&_Data[mask.Offset], mask.Size);
				_Masks[name] = mask;
			}
		}
		catch (const Exception &e)
		{
			nlwarning("Armour dyes: cannot read %s: %s", path.c_str(), e.what());
			_Masks.clear();
			return false;
		}
		nlinfo("Armour dyes: %u textures in %s", (uint)_Masks.size(), path.c_str());
		return true;
	}

	bool generate(CBitmap &dest, const string &fileName, bool asyncload, uint8 mipMapSkip) NL_OVERRIDE
	{
		// name: <texture>[_<skin>]_U<colour>[_<hair>][_<eyes>].<ext>
		const string name = toLowerAscii(CFile::getFilenameWithoutExtension(fileName));
		size_t end = name.size(), userBegin = string::npos, userEnd = 0;
		uint color = 0;
		while (end > 0)
		{
			const size_t separator = name.rfind('_', end - 1);
			if (separator == string::npos)
				break;
			const string part = name.substr(separator + 1, end - separator - 1);
			if (!isSlotId(part))
				break;
			if (part[0] == 'u')
			{
				userBegin = separator + 2;
				userEnd = end;
				fromString(part.substr(1), color);
			}
			end = separator;
		}
		if (userBegin == string::npos || color < 1 || color > NumColors)
			return false;
		if (color <= NumBakedColors)
			return false;

		const string key = toString("%s|%u", name.c_str(), (uint)mipMapSkip);
		if (fromCache(key, dest))
			return true;

		const string baseName = name.substr(0, userBegin) + toString(BaseColor + 1) + name.substr(userEnd)
			+ "." + CFile::getExtension(fileName);
		NL3D::CTextureFile::buildBitmapFromFile(dest, baseName, asyncload, mipMapSkip);

		const map<string, CDyeMask>::const_iterator it = _Masks.find(name.substr(0, end));
		if (it == _Masks.end())
			return true;	// shown beige
		const CDyeMask &entry = it->second;
		vector<uint8> mask(entry.Width * entry.Height);
		uLongf size = (uLongf)mask.size();
		if (mask.empty() || uncompress(&mask[0], &size, &_Data[entry.Offset], entry.Size) != Z_OK || size != mask.size())
		{
			nlwarning("Armour dyes: bad mask for %s", name.c_str());
			return true;
		}
		const CRecolour recolour(_Colors[BaseColor], _Colors[color - 1], entry);
		if (!recolourBitmap(dest, mask, entry.Width, entry.Height, recolour))
		{
			nlwarning("Armour dyes: %s does not fit its mask", baseName.c_str());
			return true;
		}
		toCache(key, dest);
		return true;
	}

private:
	bool fromCache(const string &key, CBitmap &dest)
	{
		shared_ptr<const CBitmap> bitmap;
		{
			CAutoMutex<CMutex> lock(_Mutex);
			const TIndex::iterator it = _Index.find(key);
			if (it == _Index.end())
				return false;
			_Cache.splice(_Cache.begin(), _Cache, it->second);
			bitmap = it->second->second;
		}
		dest = *bitmap;
		return true;
	}

	void toCache(const string &key, const CBitmap &bitmap)
	{
		const shared_ptr<const CBitmap> copy = make_shared<CBitmap>(bitmap);
		CAutoMutex<CMutex> lock(_Mutex);
		if (_Index.count(key))
			return;
		_Cache.push_front(make_pair(key, copy));
		_Index[key] = _Cache.begin();
		_CacheSize += bitmapSize(*copy);
		while (_CacheSize > MaxCacheSize && _Cache.size() > 1)
		{
			_CacheSize -= bitmapSize(*_Cache.back().second);
			_Index.erase(_Cache.back().first);
			_Cache.pop_back();
		}
	}

	CDyeColor _Colors[NumColors];
	map<string, CDyeMask> _Masks;
	vector<uint8> _Data;

	/// the textures made lately, the most recently used first: players flick through the dyes in the previews
	typedef list<pair<string, shared_ptr<const CBitmap> > > TCache;
	typedef map<string, TCache::iterator> TIndex;
	TCache _Cache;
	TIndex _Index;
	uint32 _CacheSize;
	CMutex _Mutex;
};

CArmourDyeTextures ArmourDyeTextures;

} // anonymous namespace

//-----------------------------------------------
void initArmourDyeTextures()
{
	static bool done = false;
	if (done)
		return;
	done = true;
	const string path = CPath::lookup("armour_masks.bin", false, false);
	if (path.empty() || !ArmourDyeTextures.load(path))
		nlwarning("Armour dyes: no armour_masks.bin, dyed armour is shown beige");
	// without the bank the generator still stands in for the textures of the dyes
	NL3D::CTextureFile::setGenerator(&ArmourDyeTextures);
}
