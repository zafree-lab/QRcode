#include "QRCode.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#define CHECK(cond, msg)                                                          \
	do {                                                                          \
		if (!(cond)) {                                                            \
			std::fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, (msg)); \
			return 1;                                                             \
		}                                                                         \
	} while (0)

static bool checkFinderPattern(const qrcode::Code& qr, uint8_t ox, uint8_t oy)
{
	/* 7x7 finder pattern: outer ring dark, inner ring light, 3x3 center dark */
	for (uint8_t dy = 0; dy < 7; ++dy)
	{
		for (uint8_t dx = 0; dx < 7; ++dx)
		{
			bool expected = (dx == 0 || dx == 6 || dy == 0 || dy == 6) ||
			                (dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4);
			if (qr.getModule(static_cast<uint8_t>(ox + dx), static_cast<uint8_t>(oy + dy)) != expected)
				return false;
		}
	}
	return true;
}

int main()
{
	std::printf("=== qrcode v%d.%d.%d C++17 Test Suite ===\n",
		qrcode::VERSION_MAJOR, qrcode::VERSION_MINOR, qrcode::VERSION_PATCH);

	/* 1. Low-level backward-compatible API + argument validation */
	CHECK(qrcode::getBufferSize(0) == 0, "version 0 buffer size is 0");
	CHECK(qrcode::getBufferSize(41) == 0, "version 41 buffer size is 0");
	CHECK(qrcode::getBufferSize(1) == 56, "version 1 buffer size is 56 bytes ((21*21+7)/8)");

	qrcode::QRCode raw{};
	std::vector<uint8_t> buf(qrcode::getBufferSize(1));
	CHECK(qrcode::initText(&raw, buf.data(), 1, qrcode::ECC_MEDIUM, "HELLO") == 0, "initText v1 HELLO");
	CHECK(raw.size == 21 && raw.version == 1 && raw.mode == qrcode::MODE_ALPHANUMERIC, "v1 metadata");

	/* Overflow protection: 100 bytes must NOT fit in version 1 (previously heap overflowed!) */
	std::string tooBig(100, 'x');
	CHECK(qrcode::initText(&raw, buf.data(), 1, qrcode::ECC_MEDIUM, tooBig.c_str()) == -1, "rejects data exceeding v1 capacity");
	CHECK(qrcode::initText(&raw, buf.data(), 0, qrcode::ECC_LOW, "A") == -1, "rejects version 0");
	CHECK(qrcode::initText(&raw, buf.data(), 41, qrcode::ECC_LOW, "A") == -1, "rejects version 41");
	CHECK(qrcode::initText(&raw, buf.data(), 1, 9, "A") == -1, "rejects invalid ECC");
	CHECK(qrcode::initText(nullptr, buf.data(), 1, qrcode::ECC_LOW, "A") == -1, "rejects null qrcode");
	CHECK(qrcode::initText(&raw, nullptr, 1, qrcode::ECC_LOW, "A") == -1, "rejects null modules");
	CHECK(!qrcode::getModule(&raw, 255, 255), "out-of-bounds getModule returns false");
	printf("[OK] Low-level API & overflow/bounds validation\n");

	/* 2. Mode detection & Auto-version via qrcode::Code */
	auto numQr = qrcode::Code::encodeText("0123456789", qrcode::Ecc::Low);
	CHECK(numQr && numQr->version() == 1 && numQr->mode() == qrcode::MODE_NUMERIC, "numeric mode");

	auto alphaQr = qrcode::Code::encodeText("HTTPS://GITHUB.COM/ZAFREE-LAB", qrcode::Ecc::Medium);
	CHECK(alphaQr && alphaQr->mode() == qrcode::MODE_ALPHANUMERIC, "alphanumeric mode");

	/* UTF-8 (Thai + emoji-like bytes >= 0x80) */
	auto utf8Qr = qrcode::Code::encodeText("https://zafree-lab.dev/\xe0\xb8\x97\xe0\xb8\x94\xe0\xb8\xaa\xe0\xb8\xad\xe0\xb8\x9a", qrcode::Ecc::Quartile);
	CHECK(utf8Qr && utf8Qr->mode() == qrcode::MODE_BYTE, "UTF-8 byte mode");
	CHECK(checkFinderPattern(*utf8Qr, 0, 0), "top-left finder pattern");
	CHECK(checkFinderPattern(*utf8Qr, static_cast<uint8_t>(utf8Qr->size() - 7), 0), "top-right finder pattern");
	CHECK(checkFinderPattern(*utf8Qr, 0, static_cast<uint8_t>(utf8Qr->size() - 7)), "bottom-left finder pattern");
	printf("[OK] Auto-version, modes (Numeric/Alphanumeric/UTF-8 Byte) & finder patterns\n");

	/* 3. Version >= 28 regression test (previously overflowed int8_t size in drawVersion!) */
	std::string bigPayload(1600, 'A');
	auto vBig = qrcode::Code::encodeText(bigPayload, qrcode::Ecc::High);
	CHECK(vBig && vBig->version() >= 28 && vBig->size() >= 129, "version >= 28 generated cleanly");
	CHECK(checkFinderPattern(*vBig, 0, 0), "v>=28 top-left finder intact");
	CHECK(checkFinderPattern(*vBig, static_cast<uint8_t>(vBig->size() - 7), 0), "v>=28 top-right finder intact");
	CHECK(checkFinderPattern(*vBig, 0, static_cast<uint8_t>(vBig->size() - 7)), "v>=28 bottom-left finder intact");
	printf("[OK] Version >= 28 regression test (v=%u, size=%u)\n", vBig->version(), vBig->size());

	/* 4. Copy & Move semantics */
	qrcode::Code copied = *utf8Qr;
	CHECK(copied.valid() && copied.raw().modules != utf8Qr->raw().modules, "copy owns independent buffer");
	CHECK(copied.getModule(0, 0) == utf8Qr->getModule(0, 0), "copy module matches");
	qrcode::Code moved = std::move(copied);
	CHECK(moved.valid() && !copied.valid(), "move transfers ownership");
	printf("[OK] Copy & move semantics\n");

	/* 5. RGBA / SVG / ASCII Renderers */
	int pxSize = 0;
	auto rgba = numQr->toRgba(2, 4, 0x000000FFu, 0xFFFFFFFFu, &pxSize);
	CHECK(pxSize == (21 + 8) * 2, "RGBA pixel size == (21 + 2*4) * 2 == 58");
	CHECK(rgba.size() == static_cast<size_t>(pxSize * pxSize * 4), "RGBA byte length");
	/* Border pixel (0,0) must be white (0xFF, 0xFF, 0xFF, 0xFF) */
	CHECK(rgba[0] == 0xFF && rgba[1] == 0xFF && rgba[2] == 0xFF && rgba[3] == 0xFF, "RGBA border is light");
	/* Finder corner (module 0,0 -> pixel 8,8) must be dark (0x00, 0x00, 0x00, 0xFF) */
	size_t fIdx = (static_cast<size_t>(8) * static_cast<size_t>(pxSize) + 8u) * 4u;
	CHECK(rgba[fIdx] == 0x00 && rgba[fIdx + 1] == 0x00 && rgba[fIdx + 2] == 0x00 && rgba[fIdx + 3] == 0xFF, "RGBA finder pixel is dark");

	std::string svg = numQr->toSvg(4);
	CHECK(svg.find("<svg ") != std::string::npos && svg.find("</svg>") != std::string::npos, "SVG well-formed");

	std::string ascii = numQr->toAscii(1);
	CHECK(ascii.find("##") != std::string::npos && ascii.find("  ") != std::string::npos, "ASCII output non-empty");
	printf("[OK] RGBA (%dx%d), SVG (%zu bytes), ASCII (%zu bytes)\n", pxSize, pxSize, svg.size(), ascii.size());

	std::printf("=== ALL QRCODE TESTS PASSED ===\n");
	return 0;
}
