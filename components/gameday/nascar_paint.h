#pragma once
#include "league_switches.h"
#if LEAGUE_NASCAR()
#include <cstdint>
namespace espn {
struct CarPaint { uint32_t body, trim, ink; };
struct NascarPaint { uint8_t num; CarPaint paint; };
inline constexpr NascarPaint kNascarPaint[] = {
    {17, {0x0C46D7, 0xEBEBEB, 0xFFFFFF}}, {60, {0xE1E1E1, 0x005A3C, 0x005032}}, {6, {0x0A196E, 0xEBEBEB, 0xFFFFFF}},
    {5, {0xEBEBEB, 0x143CBE, 0xC8141E}}, {24, {0xBE0C12, 0x1432AA, 0xFFDC28}}, {45, {0xC80A16, 0xEBEBEB, 0xFFFFFF}},
    {12, {0xFFCD00, 0x0E0E0E, 0x0A0A0A}}, {23, {0x0E0E12, 0xC80A16, 0xFFFFFF}}, {22, {0xFFCD00, 0xCD0F0F, 0x0F0F0F}},
    {19, {0xBE0A16, 0xEBEBEB, 0xFFFFFF}}};
}
#endif
