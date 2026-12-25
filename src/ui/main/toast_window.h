// Clash Verge Native · 右下角自定义提示卡（自绘，不抢焦点）
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <unknwn.h>
#include <windows.h>

namespace cvn::ui {

// 在屏幕右下角弹出一张提示卡（“已经启动”），约 3.5 秒后自动消失；点卡片可打开主窗口。
void ShowStartupToast(HWND mainWindow);
void HideStartupToast();

}  // namespace cvn::ui
