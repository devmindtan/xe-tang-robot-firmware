// Giao tiếp giữa xe_xich.ino và cam_net.cpp (chỉ dùng khi build ESP32-CAM).
#pragma once
#include <Arduino.h>

void handleCmd(const String &cmd);   // xe_xich.ino
void logLine(const String &s);       // xe_xich.ino: in 1 dòng log có mốc thời gian

void netSetup();
size_t netClients();                 // 1 nếu điện thoại đang giữ kết nối điều khiển
void netSendTel(const char *txt);
uint32_t netFrames();               // số khung hình đã gửi (UI dùng để phát hiện video bị treo)
int8_t netRssi();                    // sóng Wi-Fi của điện thoại (dBm), 0 = chưa có
void netLog(const char *line);       // cam_net.cpp: ghi vào log vòng cho trang /log
void netLoop();                      // cam_net.cpp: gọi trong loop() (OTA)
