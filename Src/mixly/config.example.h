#ifndef CONFIG_H
#define CONFIG_H

// ========== WiFi 配置 ==========
// 填写你的 WiFi 名称和密码
const char* WIFI_SSID     = "your_wifi_ssid";
const char* WIFI_PASSWORD = "your_wifi_password";

// ========== 阿里云 IoT 三元组 ==========
// 从阿里云控制台 -> 设备 -> 查看设备详情中复制
#define PRODUCT_KEY   "your_product_key"
#define DEVICE_NAME   "your_device_name"
#define DEVICE_SECRET "your_device_secret"
#define REGION_ID     "cn-shanghai"

#endif
