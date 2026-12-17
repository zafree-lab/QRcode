/**
 * The MIT License (MIT)
 *
 * Originally derived from Richard Moore's QRCode (https://github.com/ricmoo/QRCode)
 * and Project Nayuki's QR Code generator library.
 *
 * Copyright (c) 2017 Richard Moore
 * Copyright (c) 2017 Project Nayuki
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#ifndef QRCODE_API
	#if defined(QRCODE_SHARED)
		#if defined(_WIN32)
			#if defined(QRCODE_BUILD_DLL)
				#define QRCODE_API __declspec(dllexport)
			#else
				#define QRCODE_API __declspec(dllimport)
			#endif
		#elif defined(__GNUC__) || defined(__clang__)
			#define QRCODE_API __attribute__((__visibility__("default")))
		#else
			#define QRCODE_API
		#endif
	#else
		#define QRCODE_API
	#endif
#endif

namespace qrcode
{

constexpr int VERSION_MAJOR = 2;
constexpr int VERSION_MINOR = 0;
constexpr int VERSION_PATCH = 0;

constexpr uint8_t MIN_VERSION = 1;
constexpr uint8_t MAX_VERSION = 40;

// QR Code Format Encoding
constexpr int MODE_NUMERIC      = 0;
constexpr int MODE_ALPHANUMERIC = 1;
constexpr int MODE_BYTE         = 2;

// Error Correction Code Levels
constexpr uint8_t ECC_LOW      = 0;
constexpr uint8_t ECC_MEDIUM   = 1;
constexpr uint8_t ECC_QUARTILE = 2;
constexpr uint8_t ECC_HIGH     = 3;

enum class Ecc : uint8_t
{
	Low      = ECC_LOW,
	Medium   = ECC_MEDIUM,
	Quartile = ECC_QUARTILE,
	High     = ECC_HIGH,
};

constexpr int LOCK_VERSION = 0;

// =========================================================================
// Low-level C-style Struct & API (100% backward-compatible)
// =========================================================================
struct QRCode
{
	uint8_t version;
	uint8_t size;
	uint8_t ecc;
	uint8_t mode;
	uint8_t mask;
	uint8_t* modules;
};

/** Returns required module buffer size in bytes for version 1..40 (0 if invalid). */
QRCODE_API uint16_t getBufferSize(uint8_t version);

/** Returns minimum QR version (1..40) that can hold data with the given ECC, or 0 if too large. */
QRCODE_API uint8_t findMinVersion(const uint8_t* data, size_t length, uint8_t ecc);
QRCODE_API uint8_t findMinVersionText(const char* text, uint8_t ecc);

/**
 * Encodes text/bytes into caller-provided `modules` buffer (size >= getBufferSize(version)).
 * Returns 0 on success, -1 on invalid arguments or if data exceeds version capacity.
 */
QRCODE_API int8_t initText(QRCode* qrcode, uint8_t* modules, uint8_t version, uint8_t ecc, const char* data);
QRCODE_API int8_t initBytes(QRCode* qrcode, uint8_t* modules, uint8_t version, uint8_t ecc, const uint8_t* data, uint16_t length);

QRCODE_API bool getModule(const QRCode* qrcode, uint8_t x, uint8_t y);

// =========================================================================
// Modern C++17 RAII Wrapper (Auto-version + RGBA / SVG / ASCII Renderers)
// =========================================================================
class QRCODE_API Code
{
public:
	Code() = default;

	Code(const Code& other) : m_qr(other.m_qr), m_buffer(other.m_buffer)
	{
		m_qr.modules = m_buffer.empty() ? nullptr : m_buffer.data();
	}

	Code& operator=(const Code& other)
	{
		if (this != &other)
		{
			m_qr = other.m_qr;
			m_buffer = other.m_buffer;
			m_qr.modules = m_buffer.empty() ? nullptr : m_buffer.data();
		}
		return *this;
	}

	Code(Code&& other) noexcept : m_qr(other.m_qr), m_buffer(std::move(other.m_buffer))
	{
		m_qr.modules = m_buffer.empty() ? nullptr : m_buffer.data();
		other.m_qr = {};
	}

	Code& operator=(Code&& other) noexcept
	{
		if (this != &other)
		{
			m_qr = other.m_qr;
			m_buffer = std::move(other.m_buffer);
			m_qr.modules = m_buffer.empty() ? nullptr : m_buffer.data();
			other.m_qr = {};
		}
		return *this;
	}

	/** Auto-selects the smallest version in [minVersion..maxVersion] that fits `text`. */
	static std::optional<Code> encodeText(
		std::string_view text,
		Ecc ecc = Ecc::Medium,
		uint8_t minVersion = MIN_VERSION,
		uint8_t maxVersion = MAX_VERSION);

	/** Auto-selects the smallest version in [minVersion..maxVersion] that fits `data`. */
	static std::optional<Code> encodeBytes(
		const uint8_t* data,
		size_t length,
		Ecc ecc = Ecc::Medium,
		uint8_t minVersion = MIN_VERSION,
		uint8_t maxVersion = MAX_VERSION);

	bool valid() const noexcept { return m_qr.size > 0 && !m_buffer.empty(); }
	explicit operator bool() const noexcept { return valid(); }

	uint8_t version() const noexcept { return m_qr.version; }
	uint8_t size() const noexcept { return m_qr.size; }
	uint8_t ecc() const noexcept { return m_qr.ecc; }
	uint8_t mode() const noexcept { return m_qr.mode; }
	uint8_t mask() const noexcept { return m_qr.mask; }

	bool getModule(uint8_t x, uint8_t y) const noexcept;
	const QRCode& raw() const noexcept { return m_qr; }

	/**
	 * Renders QR code into an RGBA8888 pixel buffer (width = height = (size + 2*border) * scale).
	 * Colors are packed 0xRRGGBBAA (default: opaque black on opaque white).
	 */
	std::vector<uint8_t> toRgba(
		int scale = 1,
		int border = 4,
		uint32_t darkRgba = 0x000000FFu,
		uint32_t lightRgba = 0xFFFFFFFFu,
		int* outPixelSize = nullptr) const;

	/** Renders QR code as a standalone SVG string. */
	std::string toSvg(
		int border = 4,
		const char* darkColor = "#000000",
		const char* lightColor = "#FFFFFF") const;

	/** Renders QR code as ASCII text (`##` / `  `) for terminals/logs. */
	std::string toAscii(int border = 2) const;

private:
	QRCode m_qr{};
	std::vector<uint8_t> m_buffer;
};

} // namespace qrcode
