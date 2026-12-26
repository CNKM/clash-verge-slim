#pragma once
#include <cstdint>

namespace cvs {

struct Color {
  uint8_t r, g, b, a;
};

constexpr Color Hex(uint32_t rgb, uint8_t a = 255) {
  return Color{ static_cast<uint8_t>((rgb >> 16) & 0xFF), static_cast<uint8_t>((rgb >> 8) & 0xFF),
                static_cast<uint8_t>(rgb & 0xFF), a };
}

namespace theme {
constexpr Color BG         = Hex(0x0A0D13);
constexpr Color SIDEBAR_BG = Hex(0x0D1119);
constexpr Color CARD       = Hex(0x121824);
constexpr Color BORDER     = Hex(0x1E2735);
constexpr Color TEXT       = Hex(0xE9EEF8);
constexpr Color MUTED      = Hex(0x96A3B8);
constexpr Color DIM        = Hex(0x727E95);
constexpr Color ACCENT     = Hex(0x4C8DFF);
constexpr Color GREEN      = Hex(0x2FD48A);
constexpr Color AMBER      = Hex(0xF0C24B);
constexpr Color RED        = Hex(0xFF5E7D);
constexpr Color PURPLE     = Hex(0x9B8CFF);

// 整体界面缩放：布局按设计坐标（960×640 等）计算，绘制/命中统一乘这个系数。
constexpr float UI_SCALE = 0.88f;
// 缩放后字号跟着变小，这里把基准字号补回并略放大（0.88 × 1.22 ≈ 1.07）。
constexpr float UI_FONT_BOOST = 1.22f;

constexpr float WINDOW_RADIUS = 13.0f;
constexpr float TITLEBAR_H    = 46.0f;
constexpr float RESIZE_BORDER = 6.0f;

constexpr const wchar_t* FONT_FAMILY = L"Microsoft YaHei UI";
}  // namespace theme

}  // namespace cvs
