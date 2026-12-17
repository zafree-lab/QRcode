/**
 * The MIT License (MIT)
 *
 * Originally derived from Richard Moore's QRCode (https://github.com/ricmoo/QRCode)
 * and Project Nayuki's QR Code generator library.
 *
 * Copyright (c) 2017 Richard Moore
 * Copyright (c) 2017 Project Nayuki
 */

#include "QRCode.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace qrcode
{

using std::abs;
using std::max;

static const uint16_t NUM_ERROR_CORRECTION_CODEWORDS[4][40] = {
	// 1,  2,  3,  4,  5,   6,   7,   8,   9,  10,  11,  12,  13,  14,  15,  16,  17,  18,  19,  20,  21,  22,  23,  24,   25,  26,  27,  28,  29,  30,  31,  32,  33,  34,  35,  36,  37,  38,  39,  40
	{ 10, 16, 26, 36, 48,  64,  72,  88, 110, 130, 150, 176, 198, 216, 240, 280, 308, 338, 364, 416, 442, 476, 504, 560,  588,  644,  700,  728,  784,  812,  868,  924,  980, 1036, 1064, 1120, 1204, 1260, 1316, 1372}, // Medium (format 0)
	{  7, 10, 15, 20, 26,  36,  40,  48,  60,  72,  80,  96, 104, 120, 132, 144, 168, 180, 196, 224, 224, 252, 270, 300,  312,  336,  360,  390,  420,  450,  480,  510,  540,  570,  570,  600,  630,  660,  720,  750}, // Low (format 1)
	{ 17, 28, 44, 64, 88, 112, 130, 156, 192, 224, 264, 308, 352, 384, 432, 480, 532, 588, 650, 700, 750, 816, 900, 960, 1050, 1110, 1200, 1260, 1350, 1440, 1530, 1620, 1710, 1800, 1890, 1980, 2100, 2220, 2310, 2430}, // High (format 2)
	{ 13, 22, 36, 52, 72,  96, 108, 132, 160, 192, 224, 260, 288, 320, 360, 408, 448, 504, 546, 600, 644, 690, 750, 810,  870,  952, 1020, 1050, 1140, 1200, 1290, 1350, 1440, 1530, 1590, 1680, 1770, 1860, 1950, 2040}, // Quartile (format 3)
};

static const uint8_t NUM_ERROR_CORRECTION_BLOCKS[4][40] = {
	{  1, 1, 1, 2, 2, 4, 4, 4, 5, 5,  5,  8,  9,  9, 10, 10, 11, 13, 14, 16, 17, 17, 18, 20, 21, 23, 25, 26, 28, 29, 31, 33, 35, 37, 38, 40, 43, 45, 47, 49}, // Medium
	{  1, 1, 1, 1, 1, 2, 2, 2, 2, 4,  4,  4,  4,  4,  6,  6,  6,  6,  7,  8,  8,  9,  9, 10, 12, 12, 12, 13, 14, 15, 16, 17, 18, 19, 19, 20, 21, 22, 24, 25}, // Low
	{  1, 1, 2, 4, 4, 4, 5, 6, 8, 8, 11, 11, 16, 16, 18, 16, 19, 21, 25, 25, 25, 34, 30, 32, 35, 37, 40, 42, 45, 48, 51, 54, 57, 60, 63, 66, 70, 74, 77, 81}, // High
	{  1, 1, 2, 2, 4, 4, 6, 6, 8, 8,  8, 10, 12, 16, 12, 17, 16, 18, 21, 20, 23, 23, 25, 27, 29, 34, 34, 35, 38, 40, 43, 45, 48, 51, 53, 56, 59, 62, 65, 68}, // Quartile
};

static const uint16_t NUM_RAW_DATA_MODULES[40] = {
	  208,   359,   567,   807,  1079,  1383,  1568,  1936,  2336,  2768,
	 3232,  3728,  4256,  4651,  5243,  5867,  6523,  7211,  7931,  8683,
	 9252, 10068, 10916, 11796, 12708, 13652, 14628, 15371, 16411, 17483,
	18587, 19723, 20891, 22091, 23008, 24272, 25568, 26896, 28256, 29648
};

// Format bits packed into a single byte (each of the 4 ECC levels is 2 bits)
constexpr uint8_t ECC_FORMAT_BITS = (0x02 << 6) | (0x03 << 4) | (0x00 << 2) | (0x01 << 0);

static int8_t getAlphanumeric(uint8_t c)
{
	if (c >= '0' && c <= '9') return static_cast<int8_t>(c - '0');
	if (c >= 'A' && c <= 'Z') return static_cast<int8_t>(c - 'A' + 10);

	switch (c)
	{
		case ' ': return 36;
		case '$': return 37;
		case '%': return 38;
		case '*': return 39;
		case '+': return 40;
		case '-': return 41;
		case '.': return 42;
		case '/': return 43;
		case ':': return 44;
		default:  return -1;
	}
}

static bool isAlphanumeric(const uint8_t* data, size_t length)
{
	for (size_t i = 0; i < length; ++i)
	{
		if (getAlphanumeric(data[i]) == -1) return false;
	}
	return true;
}

static bool isNumeric(const uint8_t* data, size_t length)
{
	for (size_t i = 0; i < length; ++i)
	{
		if (data[i] < '0' || data[i] > '9') return false;
	}
	return true;
}

static uint8_t getModeBits(uint8_t version, uint8_t mode)
{
	unsigned int modeInfo = 0x7bbb80au;
	if (version > 9) modeInfo >>= 9;
	if (version > 26) modeInfo >>= 9;

	uint8_t result = static_cast<uint8_t>(8u + ((modeInfo >> (3u * mode)) & 0x07u));
	if (result == 15) result = 16;
	return result;
}

static uint8_t detectMode(const uint8_t* data, size_t length)
{
	if (length > 0 && isNumeric(data, length)) return static_cast<uint8_t>(MODE_NUMERIC);
	if (length > 0 && isAlphanumeric(data, length)) return static_cast<uint8_t>(MODE_ALPHANUMERIC);
	return static_cast<uint8_t>(MODE_BYTE);
}

static uint32_t calcEncodedBitLength(uint8_t version, uint8_t mode, size_t length)
{
	uint32_t bits = 4u + getModeBits(version, mode);
	if (mode == MODE_NUMERIC)
	{
		bits += static_cast<uint32_t>((length / 3) * 10);
		size_t rem = length % 3;
		if (rem == 1) bits += 4;
		else if (rem == 2) bits += 7;
	}
	else if (mode == MODE_ALPHANUMERIC)
	{
		bits += static_cast<uint32_t>((length / 2) * 11);
		if ((length % 2) != 0) bits += 6;
	}
	else
	{
		bits += static_cast<uint32_t>(length * 8);
	}
	return bits;
}

struct BitBucket
{
	uint32_t bitOffsetOrWidth;
	uint16_t capacityBytes;
	uint8_t* data;
};

constexpr uint16_t bb_getGridSizeBytes(uint8_t size)
{
	return static_cast<uint16_t>(((static_cast<uint32_t>(size) * size) + 7u) / 8u);
}

constexpr uint16_t bb_getBufferSizeBytes(uint32_t bits)
{
	return static_cast<uint16_t>((bits + 7u) / 8u);
}

static void bb_initBuffer(BitBucket* bitBuffer, uint8_t* data, uint16_t capacityBytes)
{
	bitBuffer->bitOffsetOrWidth = 0;
	bitBuffer->capacityBytes = capacityBytes;
	bitBuffer->data = data;
	std::memset(data, 0, capacityBytes);
}

static void bb_initGrid(BitBucket* bitGrid, uint8_t* data, uint8_t size)
{
	bitGrid->bitOffsetOrWidth = size;
	bitGrid->capacityBytes = bb_getGridSizeBytes(size);
	bitGrid->data = data;
	std::memset(data, 0, bitGrid->capacityBytes);
}

static void bb_appendBits(BitBucket* bitBuffer, uint32_t val, uint8_t length)
{
	uint32_t offset = bitBuffer->bitOffsetOrWidth;
	for (int8_t i = static_cast<int8_t>(length - 1); i >= 0; i--, offset++)
	{
		bitBuffer->data[offset >> 3] |= static_cast<uint8_t>(((val >> i) & 1u) << (7u - (offset & 7u)));
	}
	bitBuffer->bitOffsetOrWidth = offset;
}

static void bb_setBit(BitBucket* bitGrid, uint8_t x, uint8_t y, bool on)
{
	uint32_t offset = static_cast<uint32_t>(y) * bitGrid->bitOffsetOrWidth + x;
	uint8_t mask = static_cast<uint8_t>(1u << (7u - (offset & 0x07u)));
	if (on)
		bitGrid->data[offset >> 3] |= mask;
	else
		bitGrid->data[offset >> 3] &= static_cast<uint8_t>(~mask);
}

static void bb_invertBit(BitBucket* bitGrid, uint8_t x, uint8_t y, bool invert)
{
	if (!invert) return;
	uint32_t offset = static_cast<uint32_t>(y) * bitGrid->bitOffsetOrWidth + x;
	uint8_t mask = static_cast<uint8_t>(1u << (7u - (offset & 0x07u)));
	bitGrid->data[offset >> 3] ^= mask;
}

static bool bb_getBit(const BitBucket* bitGrid, uint8_t x, uint8_t y)
{
	uint32_t offset = static_cast<uint32_t>(y) * bitGrid->bitOffsetOrWidth + x;
	return (bitGrid->data[offset >> 3] & (1u << (7u - (offset & 0x07u)))) != 0;
}

static void applyMask(BitBucket* modules, const BitBucket* isFunction, uint8_t mask)
{
	uint8_t size = static_cast<uint8_t>(modules->bitOffsetOrWidth);

	for (uint8_t y = 0; y < size; y++)
	{
		for (uint8_t x = 0; x < size; x++)
		{
			if (bb_getBit(isFunction, x, y)) continue;

			bool invert = false;
			switch (mask)
			{
				case 0: invert = ((x + y) % 2) == 0; break;
				case 1: invert = (y % 2) == 0; break;
				case 2: invert = (x % 3) == 0; break;
				case 3: invert = ((x + y) % 3) == 0; break;
				case 4: invert = ((x / 3 + y / 2) % 2) == 0; break;
				case 5: invert = ((x * y) % 2 + (x * y) % 3) == 0; break;
				case 6: invert = (((x * y) % 2 + (x * y) % 3) % 2) == 0; break;
				case 7: invert = (((x + y) % 2 + (x * y) % 3) % 2) == 0; break;
				default: break;
			}
			bb_invertBit(modules, x, y, invert);
		}
	}
}

static void setFunctionModule(BitBucket* modules, BitBucket* isFunction, uint8_t x, uint8_t y, bool on)
{
	bb_setBit(modules, x, y, on);
	bb_setBit(isFunction, x, y, true);
}

static void drawFinderPattern(BitBucket* modules, BitBucket* isFunction, uint8_t x, uint8_t y)
{
	uint8_t size = static_cast<uint8_t>(modules->bitOffsetOrWidth);

	for (int8_t i = -4; i <= 4; i++)
	{
		for (int8_t j = -4; j <= 4; j++)
		{
			int dist = max(abs(i), abs(j));
			int16_t xx = static_cast<int16_t>(x + j);
			int16_t yy = static_cast<int16_t>(y + i);
			if (0 <= xx && xx < size && 0 <= yy && yy < size)
			{
				setFunctionModule(modules, isFunction, static_cast<uint8_t>(xx), static_cast<uint8_t>(yy), dist != 2 && dist != 4);
			}
		}
	}
}

static void drawAlignmentPattern(BitBucket* modules, BitBucket* isFunction, uint8_t x, uint8_t y)
{
	for (int8_t i = -2; i <= 2; i++)
	{
		for (int8_t j = -2; j <= 2; j++)
		{
			setFunctionModule(
				modules,
				isFunction,
				static_cast<uint8_t>(x + j),
				static_cast<uint8_t>(y + i),
				max(abs(i), abs(j)) != 1);
		}
	}
}

static void drawFormatBits(BitBucket* modules, BitBucket* isFunction, uint8_t ecc, uint8_t mask)
{
	uint8_t size = static_cast<uint8_t>(modules->bitOffsetOrWidth);

	uint32_t data = (static_cast<uint32_t>(ecc) << 3) | mask;
	uint32_t rem = data;
	for (int i = 0; i < 10; i++)
	{
		rem = (rem << 1) ^ ((rem >> 9) * 0x537u);
	}

	data = (data << 10) | rem;
	data ^= 0x5412u;

	// First copy
	for (uint8_t i = 0; i <= 5; i++)
		setFunctionModule(modules, isFunction, 8, i, ((data >> i) & 1u) != 0);

	setFunctionModule(modules, isFunction, 8, 7, ((data >> 6) & 1u) != 0);
	setFunctionModule(modules, isFunction, 8, 8, ((data >> 7) & 1u) != 0);
	setFunctionModule(modules, isFunction, 7, 8, ((data >> 8) & 1u) != 0);

	for (uint8_t i = 9; i < 15; i++)
		setFunctionModule(modules, isFunction, static_cast<uint8_t>(14 - i), 8, ((data >> i) & 1u) != 0);

	// Second copy
	for (uint8_t i = 0; i <= 7; i++)
		setFunctionModule(modules, isFunction, static_cast<uint8_t>(size - 1 - i), 8, ((data >> i) & 1u) != 0);

	for (uint8_t i = 8; i < 15; i++)
		setFunctionModule(modules, isFunction, 8, static_cast<uint8_t>(size - 15 + i), ((data >> i) & 1u) != 0);

	setFunctionModule(modules, isFunction, 8, static_cast<uint8_t>(size - 8), true);
}

// Fixed: size must be uint8_t (was int8_t, which overflowed for version >= 28 where size >= 129)
static void drawVersion(BitBucket* modules, BitBucket* isFunction, uint8_t version)
{
	if (version < 7) return;

	uint8_t size = static_cast<uint8_t>(modules->bitOffsetOrWidth);

	uint32_t rem = version;
	for (uint8_t i = 0; i < 12; i++)
	{
		rem = (rem << 1) ^ ((rem >> 11) * 0x1F25u);
	}

	uint32_t data = (static_cast<uint32_t>(version) << 12) | rem;

	for (uint8_t i = 0; i < 18; i++)
	{
		bool bit = ((data >> i) & 1u) != 0;
		uint8_t a = static_cast<uint8_t>(size - 11 + (i % 3));
		uint8_t b = static_cast<uint8_t>(i / 3);
		setFunctionModule(modules, isFunction, a, b, bit);
		setFunctionModule(modules, isFunction, b, a, bit);
	}
}

static void drawFunctionPatterns(BitBucket* modules, BitBucket* isFunction, uint8_t version, uint8_t ecc)
{
	uint8_t size = static_cast<uint8_t>(modules->bitOffsetOrWidth);

	for (uint8_t i = 0; i < size; i++)
	{
		setFunctionModule(modules, isFunction, 6, i, (i % 2) == 0);
		setFunctionModule(modules, isFunction, i, 6, (i % 2) == 0);
	}

	drawFinderPattern(modules, isFunction, 3, 3);
	drawFinderPattern(modules, isFunction, static_cast<uint8_t>(size - 4), 3);
	drawFinderPattern(modules, isFunction, 3, static_cast<uint8_t>(size - 4));

	if (version > 1)
	{
		uint8_t alignCount = static_cast<uint8_t>(version / 7 + 2);
		uint8_t step = (version != 32)
			? static_cast<uint8_t>(((version * 4 + alignCount * 2 + 1) / (2 * alignCount - 2)) * 2)
			: 26;

		uint8_t alignPositionIndex = static_cast<uint8_t>(alignCount - 1);
		std::vector<uint8_t> alignPosition(alignCount);
		alignPosition[0] = 6;

		for (uint8_t i = 0, pos = static_cast<uint8_t>(size - 7); i < alignCount - 1; i++, pos = static_cast<uint8_t>(pos - step))
		{
			alignPosition[alignPositionIndex--] = pos;
		}

		for (uint8_t i = 0; i < alignCount; i++)
		{
			for (uint8_t j = 0; j < alignCount; j++)
			{
				if ((i == 0 && j == 0) ||
				    (i == 0 && j == alignCount - 1) ||
				    (i == alignCount - 1 && j == 0))
				{
					continue;
				}
				drawAlignmentPattern(modules, isFunction, alignPosition[i], alignPosition[j]);
			}
		}
	}

	drawFormatBits(modules, isFunction, ecc, 0);
	drawVersion(modules, isFunction, version);
}

static void drawCodewords(BitBucket* modules, const BitBucket* isFunction, const BitBucket* codewords)
{
	uint32_t bitLength = codewords->bitOffsetOrWidth;
	const uint8_t* data = codewords->data;
	uint8_t size = static_cast<uint8_t>(modules->bitOffsetOrWidth);

	uint32_t i = 0;
	for (int16_t right = static_cast<int16_t>(size - 1); right >= 1; right -= 2)
	{
		if (right == 6) right = 5;

		for (uint8_t vert = 0; vert < size; vert++)
		{
			for (int j = 0; j < 2; j++)
			{
				uint8_t x = static_cast<uint8_t>(right - j);
				bool upwards = ((right & 2) == 0) ^ (x < 6);
				uint8_t y = upwards ? static_cast<uint8_t>(size - 1 - vert) : vert;
				if (!bb_getBit(isFunction, x, y) && i < bitLength)
				{
					bb_setBit(modules, x, y, ((data[i >> 3] >> (7u - (i & 7u))) & 1u) != 0);
					i++;
				}
			}
		}
	}
}

constexpr uint32_t PENALTY_N1 = 3;
constexpr uint32_t PENALTY_N2 = 3;
constexpr uint32_t PENALTY_N3 = 40;
constexpr uint32_t PENALTY_N4 = 10;

static uint32_t getPenaltyScore(const BitBucket* modules)
{
	uint32_t result = 0;
	uint8_t size = static_cast<uint8_t>(modules->bitOffsetOrWidth);

	// Adjacent modules in row having same color
	for (uint8_t y = 0; y < size; y++)
	{
		bool colorX = bb_getBit(modules, 0, y);
		for (uint8_t x = 1, runX = 1; x < size; x++)
		{
			bool cx = bb_getBit(modules, x, y);
			if (cx != colorX)
			{
				colorX = cx;
				runX = 1;
			}
			else
			{
				runX++;
				if (runX == 5) result += PENALTY_N1;
				else if (runX > 5) result++;
			}
		}
	}

	// Adjacent modules in column having same color
	for (uint8_t x = 0; x < size; x++)
	{
		bool colorY = bb_getBit(modules, x, 0);
		for (uint8_t y = 1, runY = 1; y < size; y++)
		{
			bool cy = bb_getBit(modules, x, y);
			if (cy != colorY)
			{
				colorY = cy;
				runY = 1;
			}
			else
			{
				runY++;
				if (runY == 5) result += PENALTY_N1;
				else if (runY > 5) result++;
			}
		}
	}

	uint32_t black = 0;
	for (uint8_t y = 0; y < size; y++)
	{
		uint16_t bitsRow = 0;
		uint16_t bitsCol = 0;
		for (uint8_t x = 0; x < size; x++)
		{
			bool color = bb_getBit(modules, x, y);

			if (x > 0 && y > 0)
			{
				bool colorUL = bb_getBit(modules, static_cast<uint8_t>(x - 1), static_cast<uint8_t>(y - 1));
				bool colorUR = bb_getBit(modules, x, static_cast<uint8_t>(y - 1));
				bool colorL = bb_getBit(modules, static_cast<uint8_t>(x - 1), y);
				if (color == colorUL && color == colorUR && color == colorL)
				{
					result += PENALTY_N2;
				}
			}

			bitsRow = static_cast<uint16_t>(((bitsRow << 1) & 0x7FFu) | (color ? 1u : 0u));
			bitsCol = static_cast<uint16_t>(((bitsCol << 1) & 0x7FFu) | (bb_getBit(modules, y, x) ? 1u : 0u));

			if (x >= 10)
			{
				if (bitsRow == 0x05Du || bitsRow == 0x5D0u) result += PENALTY_N3;
				if (bitsCol == 0x05Du || bitsCol == 0x5D0u) result += PENALTY_N3;
			}

			if (color) black++;
		}
	}

	// Balance of dark and light modules (O(1), no unsigned underflow)
	int32_t total = static_cast<int32_t>(size) * static_cast<int32_t>(size);
	int32_t diff = abs(static_cast<int32_t>(black) * 20 - total * 10);
	int32_t k = (diff + total - 1) / total - 1;
	if (k > 0)
	{
		result += static_cast<uint32_t>(k) * PENALTY_N4;
	}

	return result;
}

static uint8_t rs_multiply(uint8_t x, uint8_t y)
{
	uint16_t z = 0;
	for (int8_t i = 7; i >= 0; i--)
	{
		z = static_cast<uint16_t>((z << 1) ^ ((z >> 7) * 0x11Du));
		z ^= static_cast<uint16_t>(((y >> i) & 1u) * x);
	}
	return static_cast<uint8_t>(z);
}

static void rs_init(uint8_t degree, uint8_t* coeff)
{
	std::memset(coeff, 0, degree);
	coeff[degree - 1] = 1;

	uint16_t root = 1;
	for (uint8_t i = 0; i < degree; i++)
	{
		for (uint8_t j = 0; j < degree; j++)
		{
			coeff[j] = rs_multiply(coeff[j], static_cast<uint8_t>(root));
			if (j + 1 < degree)
			{
				coeff[j] ^= coeff[j + 1];
			}
		}
		root = static_cast<uint16_t>((root << 1) ^ ((root >> 7) * 0x11Du));
	}
}

static void rs_getRemainder(uint8_t degree, const uint8_t* coeff, const uint8_t* data, uint8_t length, uint8_t* result, uint8_t stride)
{
	for (uint8_t i = 0; i < length; i++)
	{
		uint8_t factor = static_cast<uint8_t>(data[i] ^ result[0]);
		for (uint8_t j = 1; j < degree; j++)
		{
			result[(j - 1) * stride] = result[j * stride];
		}
		result[(degree - 1) * stride] = 0;

		for (uint8_t j = 0; j < degree; j++)
		{
			result[j * stride] ^= rs_multiply(coeff[j], factor);
		}
	}
}

static int8_t encodeDataCodewords(BitBucket* dataCodewords, const uint8_t* data, uint16_t length, uint8_t version, uint16_t dataCapacityBytes)
{
	uint8_t mode = detectMode(data, length);
	uint32_t requiredBits = calcEncodedBitLength(version, mode, length);
	if (requiredBits > static_cast<uint32_t>(dataCapacityBytes) * 8u)
	{
		return -1;
	}

	if (mode == MODE_NUMERIC)
	{
		bb_appendBits(dataCodewords, 1u << MODE_NUMERIC, 4);
		bb_appendBits(dataCodewords, length, getModeBits(version, MODE_NUMERIC));

		uint16_t accumData = 0;
		uint8_t accumCount = 0;
		for (uint16_t i = 0; i < length; i++)
		{
			accumData = static_cast<uint16_t>(accumData * 10u + (data[i] - '0'));
			accumCount++;
			if (accumCount == 3)
			{
				bb_appendBits(dataCodewords, accumData, 10);
				accumData = 0;
				accumCount = 0;
			}
		}
		if (accumCount > 0)
		{
			bb_appendBits(dataCodewords, accumData, static_cast<uint8_t>(accumCount * 3u + 1u));
		}
	}
	else if (mode == MODE_ALPHANUMERIC)
	{
		bb_appendBits(dataCodewords, 1u << MODE_ALPHANUMERIC, 4);
		bb_appendBits(dataCodewords, length, getModeBits(version, MODE_ALPHANUMERIC));

		uint16_t accumData = 0;
		uint8_t accumCount = 0;
		for (uint16_t i = 0; i < length; i++)
		{
			accumData = static_cast<uint16_t>(accumData * 45u + static_cast<uint16_t>(getAlphanumeric(data[i])));
			accumCount++;
			if (accumCount == 2)
			{
				bb_appendBits(dataCodewords, accumData, 11);
				accumData = 0;
				accumCount = 0;
			}
		}
		if (accumCount > 0)
		{
			bb_appendBits(dataCodewords, accumData, 6);
		}
	}
	else
	{
		bb_appendBits(dataCodewords, 1u << MODE_BYTE, 4);
		bb_appendBits(dataCodewords, length, getModeBits(version, MODE_BYTE));
		for (uint16_t i = 0; i < length; i++)
		{
			bb_appendBits(dataCodewords, data[i], 8);
		}
	}

	return static_cast<int8_t>(mode);
}

static void performErrorCorrection(uint8_t version, uint8_t ecc, BitBucket* data)
{
	uint8_t numBlocks = NUM_ERROR_CORRECTION_BLOCKS[ecc][version - 1];
	uint16_t totalEcc = NUM_ERROR_CORRECTION_CODEWORDS[ecc][version - 1];
	uint16_t moduleCount = NUM_RAW_DATA_MODULES[version - 1];

	uint8_t blockEccLen = static_cast<uint8_t>(totalEcc / numBlocks);
	uint8_t numShortBlocks = static_cast<uint8_t>(numBlocks - (moduleCount / 8) % numBlocks);
	uint8_t shortBlockLen = static_cast<uint8_t>((moduleCount / 8) / numBlocks);
	uint8_t shortDataBlockLen = static_cast<uint8_t>(shortBlockLen - blockEccLen);

	std::vector<uint8_t> result(data->capacityBytes, 0);
	std::vector<uint8_t> coeff(blockEccLen);
	rs_init(blockEccLen, coeff.data());

	uint16_t offset = 0;
	const uint8_t* dataBytes = data->data;

	// Interleave all short blocks
	for (uint8_t i = 0; i < shortDataBlockLen; i++)
	{
		uint16_t index = i;
		uint8_t stride = shortDataBlockLen;
		for (uint8_t blockNum = 0; blockNum < numBlocks; blockNum++)
		{
			result[offset++] = dataBytes[index];
			if (blockNum == numShortBlocks) stride++;
			index = static_cast<uint16_t>(index + stride);
		}
	}

	// Interleave long blocks
	if (numBlocks > numShortBlocks)
	{
		uint16_t index = static_cast<uint16_t>(shortDataBlockLen * (numShortBlocks + 1));
		uint8_t stride = shortDataBlockLen;
		for (uint8_t blockNum = 0; blockNum < numBlocks - numShortBlocks; blockNum++)
		{
			result[offset++] = dataBytes[index];
			if (blockNum == 0) stride++;
			index = static_cast<uint16_t>(index + stride);
		}
	}

	// Interleave ECC blocks
	uint8_t blockSize = shortDataBlockLen;
	for (uint8_t blockNum = 0; blockNum < numBlocks; blockNum++)
	{
		if (blockNum == numShortBlocks) blockSize++;
		rs_getRemainder(blockEccLen, coeff.data(), dataBytes, blockSize, &result[offset + blockNum], numBlocks);
		dataBytes += blockSize;
	}

	std::memcpy(data->data, result.data(), data->capacityBytes);
	data->bitOffsetOrWidth = moduleCount;
}

// =========================================================================
// Public Low-Level API
// =========================================================================
uint16_t getBufferSize(uint8_t version)
{
	if (version < MIN_VERSION || version > MAX_VERSION) return 0;
	return bb_getGridSizeBytes(static_cast<uint8_t>(4u * version + 17u));
}

uint8_t findMinVersion(const uint8_t* data, size_t length, uint8_t ecc)
{
	if ((data == nullptr && length > 0) || ecc > ECC_HIGH || length > UINT16_MAX)
	{
		return 0;
	}

	uint8_t eccFormatBits = static_cast<uint8_t>((ECC_FORMAT_BITS >> (2u * ecc)) & 0x03u);
	uint8_t mode = detectMode(data, length);

	for (uint8_t v = MIN_VERSION; v <= MAX_VERSION; ++v)
	{
		uint16_t dataCapacityBytes = static_cast<uint16_t>(
			NUM_RAW_DATA_MODULES[v - 1] / 8u - NUM_ERROR_CORRECTION_CODEWORDS[eccFormatBits][v - 1]);
		if (calcEncodedBitLength(v, mode, length) <= static_cast<uint32_t>(dataCapacityBytes) * 8u)
		{
			return v;
		}
	}
	return 0;
}

uint8_t findMinVersionText(const char* text, uint8_t ecc)
{
	if (text == nullptr) return 0;
	return findMinVersion(reinterpret_cast<const uint8_t*>(text), std::strlen(text), ecc);
}

int8_t initBytes(QRCode* qrcode, uint8_t* modules, uint8_t version, uint8_t ecc, const uint8_t* data, uint16_t length)
{
	if (qrcode == nullptr || modules == nullptr || (data == nullptr && length > 0))
		return -1;
	if (version < MIN_VERSION || version > MAX_VERSION || ecc > ECC_HIGH)
		return -1;

	uint8_t size = static_cast<uint8_t>(version * 4u + 17u);
	uint8_t eccFormatBits = static_cast<uint8_t>((ECC_FORMAT_BITS >> (2u * ecc)) & 0x03u);
	uint16_t moduleCount = NUM_RAW_DATA_MODULES[version - 1];
	uint16_t dataCapacity = static_cast<uint16_t>(moduleCount / 8u - NUM_ERROR_CORRECTION_CODEWORDS[eccFormatBits][version - 1]);

	BitBucket codewords{};
	std::vector<uint8_t> codewordBytes(bb_getBufferSizeBytes(moduleCount));
	bb_initBuffer(&codewords, codewordBytes.data(), static_cast<uint16_t>(codewordBytes.size()));

	int8_t mode = encodeDataCodewords(&codewords, data, length, version, dataCapacity);
	if (mode < 0)
		return -1;

	qrcode->version = version;
	qrcode->size = size;
	qrcode->ecc = ecc;
	qrcode->mode = static_cast<uint8_t>(mode);
	qrcode->modules = modules;

	// Terminator and byte alignment padding
	uint32_t capacityBits = static_cast<uint32_t>(dataCapacity) * 8u;
	uint32_t padding = capacityBits - codewords.bitOffsetOrWidth;
	if (padding > 4u) padding = 4u;
	bb_appendBits(&codewords, 0, static_cast<uint8_t>(padding));
	bb_appendBits(&codewords, 0, static_cast<uint8_t>((8u - (codewords.bitOffsetOrWidth % 8u)) % 8u));

	// Alternate pad bytes until data capacity is reached
	for (uint8_t padByte = 0xECu; codewords.bitOffsetOrWidth < capacityBits; padByte ^= (0xECu ^ 0x11u))
	{
		bb_appendBits(&codewords, padByte, 8);
	}

	BitBucket modulesGrid{};
	bb_initGrid(&modulesGrid, modules, size);

	BitBucket isFunctionGrid{};
	std::vector<uint8_t> isFunctionGridBytes(bb_getGridSizeBytes(size));
	bb_initGrid(&isFunctionGrid, isFunctionGridBytes.data(), size);

	drawFunctionPatterns(&modulesGrid, &isFunctionGrid, version, eccFormatBits);
	performErrorCorrection(version, eccFormatBits, &codewords);
	drawCodewords(&modulesGrid, &isFunctionGrid, &codewords);

	uint8_t bestMask = 0;
	uint32_t minPenalty = UINT32_MAX;
	for (uint8_t i = 0; i < 8; i++)
	{
		drawFormatBits(&modulesGrid, &isFunctionGrid, eccFormatBits, i);
		applyMask(&modulesGrid, &isFunctionGrid, i);
		uint32_t penalty = getPenaltyScore(&modulesGrid);
		if (penalty < minPenalty)
		{
			bestMask = i;
			minPenalty = penalty;
		}
		applyMask(&modulesGrid, &isFunctionGrid, i); // Undo mask via XOR
	}

	qrcode->mask = bestMask;
	drawFormatBits(&modulesGrid, &isFunctionGrid, eccFormatBits, bestMask);
	applyMask(&modulesGrid, &isFunctionGrid, bestMask);

	return 0;
}

int8_t initText(QRCode* qrcode, uint8_t* modules, uint8_t version, uint8_t ecc, const char* data)
{
	if (data == nullptr) return -1;
	size_t len = std::strlen(data);
	if (len > UINT16_MAX) return -1;
	return initBytes(qrcode, modules, version, ecc, reinterpret_cast<const uint8_t*>(data), static_cast<uint16_t>(len));
}

bool getModule(const QRCode* qrcode, uint8_t x, uint8_t y)
{
	if (qrcode == nullptr || qrcode->modules == nullptr || x >= qrcode->size || y >= qrcode->size)
	{
		return false;
	}
	uint32_t offset = static_cast<uint32_t>(y) * qrcode->size + x;
	return (qrcode->modules[offset >> 3] & (1u << (7u - (offset & 0x07u)))) != 0;
}

// =========================================================================
// Modern C++17 RAII Wrapper & Renderers
// =========================================================================
std::optional<Code> Code::encodeBytes(
	const uint8_t* data,
	size_t length,
	Ecc ecc,
	uint8_t minVersion,
	uint8_t maxVersion)
{
	if (minVersion < MIN_VERSION) minVersion = MIN_VERSION;
	if (maxVersion > MAX_VERSION) maxVersion = MAX_VERSION;
	if (minVersion > maxVersion || length > UINT16_MAX) return std::nullopt;

	uint8_t eccRaw = static_cast<uint8_t>(ecc);
	uint8_t v = findMinVersion(data, length, eccRaw);
	if (v == 0) return std::nullopt;
	if (v < minVersion) v = minVersion;
	if (v > maxVersion) return std::nullopt;

	Code result;
	result.m_buffer.resize(getBufferSize(v));
	if (initBytes(&result.m_qr, result.m_buffer.data(), v, eccRaw, data, static_cast<uint16_t>(length)) != 0)
	{
		return std::nullopt;
	}
	return result;
}

std::optional<Code> Code::encodeText(
	std::string_view text,
	Ecc ecc,
	uint8_t minVersion,
	uint8_t maxVersion)
{
	return encodeBytes(
		reinterpret_cast<const uint8_t*>(text.data()),
		text.size(),
		ecc,
		minVersion,
		maxVersion);
}

bool Code::getModule(uint8_t x, uint8_t y) const noexcept
{
	return qrcode::getModule(&m_qr, x, y);
}

std::vector<uint8_t> Code::toRgba(
	int scale,
	int border,
	uint32_t darkRgba,
	uint32_t lightRgba,
	int* outPixelSize) const
{
	if (!valid() || scale < 1 || border < 0)
	{
		if (outPixelSize) *outPixelSize = 0;
		return {};
	}

	int totalModules = static_cast<int>(m_qr.size) + 2 * border;
	int pixelSize = totalModules * scale;
	if (outPixelSize) *outPixelSize = pixelSize;

	std::vector<uint8_t> pixels(static_cast<size_t>(pixelSize) * static_cast<size_t>(pixelSize) * 4u);

	uint8_t dark[4] = {
		static_cast<uint8_t>((darkRgba >> 24) & 0xFFu),
		static_cast<uint8_t>((darkRgba >> 16) & 0xFFu),
		static_cast<uint8_t>((darkRgba >> 8) & 0xFFu),
		static_cast<uint8_t>(darkRgba & 0xFFu),
	};
	uint8_t light[4] = {
		static_cast<uint8_t>((lightRgba >> 24) & 0xFFu),
		static_cast<uint8_t>((lightRgba >> 16) & 0xFFu),
		static_cast<uint8_t>((lightRgba >> 8) & 0xFFu),
		static_cast<uint8_t>(lightRgba & 0xFFu),
	};

	for (int py = 0; py < pixelSize; ++py)
	{
		int my = (py / scale) - border;
		for (int px = 0; px < pixelSize; ++px)
		{
			int mx = (px / scale) - border;
			bool isDark = (mx >= 0 && my >= 0 && mx < m_qr.size && my < m_qr.size) &&
			              getModule(static_cast<uint8_t>(mx), static_cast<uint8_t>(my));
			const uint8_t* col = isDark ? dark : light;
			size_t idx = (static_cast<size_t>(py) * static_cast<size_t>(pixelSize) + static_cast<size_t>(px)) * 4u;
			pixels[idx + 0] = col[0];
			pixels[idx + 1] = col[1];
			pixels[idx + 2] = col[2];
			pixels[idx + 3] = col[3];
		}
	}

	return pixels;
}

std::string Code::toSvg(int border, const char* darkColor, const char* lightColor) const
{
	if (!valid() || border < 0) return {};
	const char* dark = darkColor ? darkColor : "#000000";
	const char* light = lightColor ? lightColor : "#FFFFFF";

	int dim = static_cast<int>(m_qr.size) + 2 * border;
	std::string svg;
	svg.reserve(static_cast<size_t>(m_qr.size) * m_qr.size * 12u + 256u);
	svg += "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
	svg += "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 ";
	svg += std::to_string(dim) + " " + std::to_string(dim);
	svg += "\" shape-rendering=\"crispEdges\">\n";
	svg += "<rect width=\"100%\" height=\"100%\" fill=\"";
	svg += light;
	svg += "\"/>\n<path d=\"";

	for (uint8_t y = 0; y < m_qr.size; ++y)
	{
		for (uint8_t x = 0; x < m_qr.size; ++x)
		{
			if (getModule(x, y))
			{
				svg += "M" + std::to_string(x + border) + "," + std::to_string(y + border) + "h1v1h-1z";
			}
		}
	}

	svg += "\" fill=\"";
	svg += dark;
	svg += "\"/>\n</svg>\n";
	return svg;
}

std::string Code::toAscii(int border) const
{
	if (!valid() || border < 0) return {};
	int dim = static_cast<int>(m_qr.size) + 2 * border;
	std::string out;
	out.reserve(static_cast<size_t>(dim) * (static_cast<size_t>(dim) * 2u + 1u));

	for (int y = -border; y < static_cast<int>(m_qr.size) + border; ++y)
	{
		for (int x = -border; x < static_cast<int>(m_qr.size) + border; ++x)
		{
			bool dark = (x >= 0 && y >= 0 && x < m_qr.size && y < m_qr.size) &&
			            getModule(static_cast<uint8_t>(x), static_cast<uint8_t>(y));
			out += dark ? "##" : "  ";
		}
		out += '\n';
	}
	return out;
}

} // namespace qrcode
