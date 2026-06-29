#include <ESP8266WiFi.h>
#include <AliyunIoTSDK.h>
#include "config.h"
// =======================================================
// ★ 1. 填入你的 WiFi 信息
// =======================================================

// =======================================================
// ★ 2. 填入你的三元组 (直接去阿里云控制台设备详情页复制)
// =======================================================
// ⚠️ 极其重要：这里填的是控制台里短短的 DeviceSecret！
// 千万不要填刚才网页生成的几十位超长密码了！！！


WiFiClient espClient;

void setup() {
  Serial.begin(115200); 
  Serial.println("\n正在连接 WiFi...");
  
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi 连接成功！");

  // ★ 核心魔法：官方库一键初始化，自动计算密码并连接
  Serial.println("准备连接阿里云...");
  AliyunIoTSDK::begin(espClient, PRODUCT_KEY, DEVICE_NAME, DEVICE_SECRET, REGION_ID);
  Serial.println("阿里云连接建立完成！");
}

void loop() {
  // 维持阿里云连接心跳
  AliyunIoTSDK::loop();

  // 监听来自 STM32 的串口数据
  if (Serial.available()) {
    String data = Serial.readStringUntil('\n'); // 读取一行
    
    int hr = 0, br = 0, mov = 0, pre = 0, up = 0, slp = 0;
    float temp = -999.0f; // 初始化为哨兵值；sscanf 成功后才会被覆盖
    
    // ★ 升级解析格式：增加 ,T:%f 用于解析体温
    if (data.startsWith("H:")) {
      sscanf(data.c_str(), "H:%d,B:%d,M:%d,P:%d,U:%d,S:%d,T:%f", 
             &hr, &br, &mov, &pre, &up, &slp, &temp);
      
      Serial.printf("\n收到数据: 心率%d 呼吸%d 体动%d 有人%d 运行%d 睡眠%d 体温%.1f\n", 
                    hr, br, mov, pre, up, slp, temp);

      // 发送到阿里云
      AliyunIoTSDK::send((char*)"HeartRate", hr);
      AliyunIoTSDK::send((char*)"BreathRate", br);
      AliyunIoTSDK::send((char*)"MotionValue", mov);
      AliyunIoTSDK::send((char*)"Presence", pre);
      AliyunIoTSDK::send((char*)"Uptime", up);
      AliyunIoTSDK::send((char*)"SleepTime", slp);
      // 只有体温在合理范围（>-100）才上传，过滤传感器故障时的 -273.15
      if (temp > -100.0f) {
        AliyunIoTSDK::send((char*)"Temperature", temp);
      }

      Serial.println("🎉 包含体温的数据已上传！");
    }
  }
}