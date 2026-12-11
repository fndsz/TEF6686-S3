#pragma once
/* 双 EC11 · 1 ms 正交轮询 · 短按 / 双击 / 长按区分 · 正反向可设
 * 旋钮A 旋转：FM/AM 调谐、网络换台；A 键手势按页面分派（§8.37）：
 *   FM  单击切存台 / 双击切 AM / 长按全局搜台
 *   AM  单击 短波→中波→长波 / 双击切网络 / 长按无动作
 *   网络 单击无动作 / 双击切 FM / 长按无动作
 * 旋钮B：旋转音量 0–100（100=MAX）；短按静音 / 解除；长按不进设置页
 * GPIO45 功放 MUTE 与静音状态同步 */
#include "config.h"

void encoders_init();
void encoders_poll();                  /* loop() 内每轮调用，内部 1 ms 节流 */
void encoders_set_reverse(bool aReverse, bool bReverse);
