#pragma once

#include "main.h"

#include <ncl_math/color.h>
#include <goldsrc/client_api.h>

using namespace std;

namespace DrawUtils {

static inline ncl_math::Color UnpackRGB(const unsigned long ulRGB) {
	return ncl_math::Color::FromPacked(ulRGB);
}

static inline ncl_math::Color ScaleColors(ncl_math::Color c, const int a) {
	const float scale = a / 255.0f;
	return {
		(int)ncl_math::Clamp(c.r * scale, 0.0f, 255.0f),
		(int)ncl_math::Clamp(c.g * scale, 0.0f, 255.0f),
		(int)ncl_math::Clamp(c.b * scale, 0.0f, 255.0f),
		c.a
	};
}

} // namespace DrawUtils
