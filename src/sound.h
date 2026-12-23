#pragma once
// 扬声器（M5Unified Speaker）——音量由 setupinfo 的 SPEAKER 键控制：0=关，10=最大
void sound_begin();
// v: 0..10（0=静音）
void sound_set_volume(int v);
int sound_volume();
// 非阻塞单音：freq Hz，持续 ms
void sound_beep(int freq, int ms);
void sound_stop();
