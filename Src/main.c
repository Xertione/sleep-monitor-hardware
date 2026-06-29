/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "i2c.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "mlx90614.h"
#include "u8g2.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define HEART_SPEED 100
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */
/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
uint8_t rx_data;          
uint8_t radar_buf[32];    
int radar_index = 0;      
int radar_state = 0;      

uint8_t lastHR = 0;
uint8_t lastBR = 0;
uint8_t lastMotionValue = 0;
uint8_t personPresent = 0; // 0=无人, 1=有人

// 雷达和UI动画的时间控制变量
static char uptimeStr[28];
unsigned long startTime = 0;
unsigned long lastDisplayTime = 0;
unsigned long lastRadarTime = 0;
int radarFrame = 0;

static uint8_t u8g2_buf[1024];
u8g2_t u8g2;

static const unsigned char heart_large[] __attribute__((aligned(4))) = {
  0x00, 0x00, 0x6C, 0x36, 0xFE, 0x7F, 0xFE, 0x7F,
  0xFE, 0x7F, 0xFC, 0x3F, 0xF8, 0x1F, 0xF0, 0x0F,
  0xE0, 0x07, 0xC0, 0x03, 0x80, 0x01, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const unsigned char heart_medium[] __attribute__((aligned(4))) = {
  0x00, 0x00, 0xCC, 0x00, 0xFE, 0x01, 0xFF, 0x03,
  0xFF, 0x03, 0xFE, 0x01, 0xFC, 0x00, 0x78, 0x00,
  0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static const unsigned char heart_small[] __attribute__((aligned(4))) = {
  0x66, 0xFF, 0xFF, 0x7E, 0x3C, 0x18, 0x00, 0x00
};
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
uint8_t u8x8_byte_hw_i2c(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr);
uint8_t u8x8_gpio_and_delay(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr);
void drawRadar(int cx, int cy, int frame);
void drawHeart(int hx, int hy);
void updateOLED(void);
char* formatUptime(unsigned long ms);
void u8g2_Setup_ssd1306_i2c_128x64_noname_f(u8g2_t *u8g2, const u8g2_cb_t *rotation, u8x8_msg_cb byte_cb, u8x8_msg_cb gpio_and_delay_cb);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
void u8g2_Setup_ssd1306_i2c_128x64_noname_f(u8g2_t *u8g2, const u8g2_cb_t *rotation, u8x8_msg_cb byte_cb, u8x8_msg_cb gpio_and_delay_cb)
{
  uint8_t tile_buf_height;
  u8g2_SetupDisplay(u8g2, u8x8_d_ssd1306_128x64_noname, u8x8_cad_ssd13xx_fast_i2c, byte_cb, gpio_and_delay_cb);
  tile_buf_height = 8;
  u8g2_SetupBuffer(u8g2, u8g2_buf, tile_buf_height, u8g2_ll_hvline_vertical_top_lsb, rotation);
}
float current_temp = 0.0f; // 存放当前体温
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */
  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */
  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */
  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART1_UART_Init();
  MX_I2C1_Init();
  MX_USART2_UART_Init();
  MX_I2C2_Init();
  /* USER CODE BEGIN 2 */
  HAL_UART_Receive_IT(&huart1, &rx_data, 1);
  
  u8g2_Setup_ssd1306_i2c_128x64_noname_f(&u8g2, U8G2_R0, u8x8_byte_hw_i2c, u8x8_gpio_and_delay);
  u8g2_InitDisplay(&u8g2);     
  u8g2_SetPowerSave(&u8g2, 0); 
  
  startTime = HAL_GetTick(); 
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  uint32_t lastDataUploadTime = 0;
  
  while (1)
  {
    uint32_t currentTick = HAL_GetTick();
    
    // 逻辑 1：每 2 秒向 ESP8266 发送一次云端数据
    if (currentTick - lastDataUploadTime >= 2000) {
        char wifi_payload[128]; // 数组开大一点

        // 算出运行时间(分钟)
        uint32_t up_min = HAL_GetTick() / 60000;

        // 睡眠时间：用真实毫秒差累计，再换算成分钟（原来每2秒+1分钟快了30倍）
        static uint32_t sleep_accum_ms = 0;  // 累计满足条件的毫秒数
        static uint32_t last_sleep_tick = 0; // 上次满足条件时的 tick
        static uint32_t sleep_min = 0;
        if (personPresent && lastMotionValue < 20) {
            if (last_sleep_tick != 0)
                sleep_accum_ms += (currentTick - last_sleep_tick);
            last_sleep_tick = currentTick;
            sleep_min = sleep_accum_ms / 60000; // ms → 分钟
        } else {
            last_sleep_tick = 0; // 条件中断，重置时间戳，不清零累计值
        }

		// ★ 新增：读取红外温度 (注意这里传的是 &hi2c2，因为我们开启的是 I2C2)
        current_temp = MLX90614_Read_Temp(&hi2c2);
        
        // ★ 升级格式：加入 T:%.1f (保留一位小数的体温)
        sprintf(wifi_payload, "H:%d,B:%d,M:%d,P:%d,U:%lu,S:%lu,T:%.1f\n", 
                lastHR, lastBR, lastMotionValue, personPresent, up_min, sleep_min, current_temp);
        HAL_UART_Transmit(&huart2, (uint8_t*)wifi_payload, strlen(wifi_payload), 100);
        lastDataUploadTime = currentTick;
    }

    if (currentTick - lastRadarTime >= 150) {  // 150ms一帧，16帧=2.4秒扫一圈
      radarFrame = (radarFrame + 1) % 16;
      lastRadarTime = currentTick;
    }

    if (currentTick - lastDisplayTime >= HEART_SPEED) {
      updateOLED();
      lastDisplayTime = currentTick;
    }
    
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */
char* formatUptime(unsigned long ms) {
  unsigned long s   = ms / 1000;
  unsigned long h   = s / 3600;
  unsigned long m   = (s % 3600) / 60;
  unsigned long sec = s % 60;
  if (h > 0) {
    snprintf(uptimeStr, sizeof(uptimeStr), "UP:%luh%02lum", h, m);
  } else {
    snprintf(uptimeStr, sizeof(uptimeStr), "UP:%02lum%02lus", m, sec);
  }
  return uptimeStr;
}

void drawHeart(int hx, int hy) {
  uint8_t phase = (HAL_GetTick() / HEART_SPEED) % 4;
  if (phase == 0) {
    u8g2_DrawXBM(&u8g2, hx,     hy,     16, 16, heart_large);
  } else if (phase == 1 || phase == 3) {
    u8g2_DrawXBM(&u8g2, hx + 2, hy + 2, 12, 12, heart_medium);
  } else {
    u8g2_DrawXBM(&u8g2, hx + 4, hy + 4,  8,  8, heart_small);
  }
}

void drawRadar(int cx, int cy, int frame) {
  // 三层同心半圆
  u8g2_DrawCircle(&u8g2, cx, cy,  4, U8G2_DRAW_UPPER_LEFT | U8G2_DRAW_UPPER_RIGHT);
  u8g2_DrawCircle(&u8g2, cx, cy,  8, U8G2_DRAW_UPPER_LEFT | U8G2_DRAW_UPPER_RIGHT);
  u8g2_DrawCircle(&u8g2, cx, cy, 12, U8G2_DRAW_UPPER_LEFT | U8G2_DRAW_UPPER_RIGHT);
  // 底部基线 + 中心点
  u8g2_DrawHLine(&u8g2, cx - 12, cy, 25);
  u8g2_DrawPixel(&u8g2, cx, cy);

  // 16步扫描角度表（上半圆，右→顶→左）
  // dx = round(12*cos(i*PI/15)), dy = round(-12*sin(i*PI/15))
  const int8_t dx[] = { 12, 12, 11, 10,  8,  6,  4,  1,  0, -1, -4, -6, -8,-10,-11,-12 };
  const int8_t dy[] = {  0, -3, -5, -7, -9,-10,-11,-12,-12,-12,-11,-10, -9, -7, -5, -3 };

  // 渐变拖尾：前2帧绘制更短的线（到达内圆和中圆）
  int f1 = (frame + 15) % 16;
  int f2 = (frame + 14) % 16;
  // 拖尾2 → 到内圆(r=4)
  u8g2_DrawLine(&u8g2, cx, cy,
                cx + (dx[f2] * 4) / 12,
                cy + (dy[f2] * 4) / 12);
  // 拖尾1 → 到中圆(r=8)
  u8g2_DrawLine(&u8g2, cx, cy,
                cx + (dx[f1] * 8) / 12,
                cy + (dy[f1] * 8) / 12);
  // 主扫描线 → 到外圆(r=12)
  u8g2_DrawLine(&u8g2, cx, cy, cx + dx[frame], cy + dy[frame]);
}

void updateOLED(void) {
  char strBuf[20];
  u8g2_ClearBuffer(&u8g2);

  // ── Zone 1: 状态栏 (y 0-10, 11px) ──────────────────────────────
  u8g2_SetFont(&u8g2, u8g2_font_6x10_tf);
  u8g2_DrawStr(&u8g2, 0, 10, formatUptime(HAL_GetTick() - startTime));
  // 存在指示：实心方块=有人 / 空心方块=无人
  if (personPresent) {
    u8g2_DrawBox(&u8g2, 100, 2, 6, 6);
    u8g2_DrawStr(&u8g2, 108, 10, "ON");
  } else {
    u8g2_DrawFrame(&u8g2, 100, 2, 6, 6);
    u8g2_DrawStr(&u8g2, 108, 10, "--");
  }
  u8g2_DrawHLine(&u8g2, 0, 11, 128);

  // ── Zone 2: 心率 + 雷达 (y 12-46, 34px) ────────────────────────
  // 心形图标在左上，垂直中心约 y=22
  drawHeart(2, 14);

  // 大字 HR：baseline y=43，字高约 20px → 字顶约 y=23，与心形垂直对齐
  u8g2_SetFont(&u8g2, u8g2_font_logisoso20_tn);
  sprintf(strBuf, "%d", lastHR);
  u8g2_DrawStr(&u8g2, 22, 43, strBuf);

  // BPM 标签：与大字底部对齐
  u8g2_SetFont(&u8g2, u8g2_font_6x10_tf);
  u8g2_DrawStr(&u8g2, 58, 43, "BPM");

  // 雷达：圆心 (109, 38)，上半圆顶端 y=26，基线 y=38，完整在 zone2 内
  drawRadar(109, 38, radarFrame);

  u8g2_DrawHLine(&u8g2, 0, 47, 128);

  // ── Zone 3: 紧凑单行数据 (y 48-63, 15px) ───────────────────────
  u8g2_DrawVLine(&u8g2, 42, 48, 16);
  u8g2_DrawVLine(&u8g2, 84, 48, 16);

  u8g2_SetFont(&u8g2, u8g2_font_6x10_tf);
  // 单行 label:value，baseline y=63，字顶约 y=55，有 7px 上边距
  sprintf(strBuf, "BR:%d", lastBR);
  u8g2_DrawStr(&u8g2, 2, 63, strBuf);                 // 列1: x=0..41

  sprintf(strBuf, "M:%d", lastMotionValue);
  u8g2_DrawStr(&u8g2, 46, 63, strBuf);                // 列2: x=43..83

  if (current_temp > -100.0f) {
    sprintf(strBuf, "T:%.1f", current_temp);
  } else {
    sprintf(strBuf, "T:--.-");
  }
  u8g2_DrawStr(&u8g2, 86, 63, strBuf);                // 列3: x=85..127

  u8g2_SendBuffer(&u8g2);
}


uint8_t u8x8_byte_hw_i2c(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr) {
    static uint8_t buffer[32];
    static uint8_t buf_idx;
    uint8_t *data;

    switch (msg) {
        case U8X8_MSG_BYTE_SEND:
            data = (uint8_t *)arg_ptr;
            while (arg_int > 0) {
                buffer[buf_idx++] = *data;
                data++;
                arg_int--;
            }
            break;
        case U8X8_MSG_BYTE_INIT:
            break;
        case U8X8_MSG_BYTE_SET_DC:
            break;
        case U8X8_MSG_BYTE_START_TRANSFER:
            buf_idx = 0;
            break;
        case U8X8_MSG_BYTE_END_TRANSFER:
            HAL_I2C_Master_Transmit(&hi2c1, (0x3C << 1), buffer, buf_idx, 1000);
            break;
        default:
            return 0;
    }
    return 1;
}

uint8_t u8x8_gpio_and_delay(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr) {
    switch (msg) {
        case U8X8_MSG_DELAY_100NANO: 
            __NOP();
            break;
        case U8X8_MSG_DELAY_10MICRO: 
            for (uint16_t n = 0; n < 320; n++) { __NOP(); }
            break;
        case U8X8_MSG_DELAY_MILLI:   
            HAL_Delay(arg_int);
            break;
        case U8X8_MSG_DELAY_I2C:     
            break;
        case U8X8_MSG_GPIO_I2C_CLOCK:
            break;
        case U8X8_MSG_GPIO_I2C_DATA:
            break;
        default:
            return 0;
    }
    return 1;
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if(huart->Instance == USART1)
    {
        switch(radar_state) {
            case 0: 
                if(rx_data == 0x53) radar_state = 1; 
                break;
            case 1:
                if(rx_data == 0x59) { 
                    radar_state = 2; radar_index = 0; 
                    radar_buf[0] = 0x53; radar_buf[1] = 0x59; radar_index = 2; 
                } 
                else if(rx_data == 0x53) { radar_state = 1; } 
                else { radar_state = 0; }
                break;
            case 2:
                radar_buf[radar_index++] = rx_data;
                if(radar_index >= 10 && radar_buf[radar_index-2] == 0x54 && radar_buf[radar_index-1] == 0x43) {
                    uint8_t sum = 0;
                    for (int i = 0; i < radar_index - 3; i++) sum += radar_buf[i];
                    
                    if (sum == radar_buf[radar_index-3]) {
                        uint8_t ctrl = radar_buf[2], cmd = radar_buf[3], data = radar_buf[6];
                        
                        if (ctrl == 0x80 && cmd == 0x01) {
                            personPresent = data;
                            if (!personPresent) { lastHR = 0; lastBR = 0; lastMotionValue = 0; }
                        }
                        else if (ctrl == 0x85 && cmd == 0x02) {
                            if (personPresent && data >= 40 && data <= 150) lastHR = data;
                        }
                        else if (ctrl == 0x81 && cmd == 0x02) {
                            if (personPresent && data >= 6 && data <= 30) lastBR = data;
                        }
                        else if (ctrl == 0x80 && cmd == 0x03) {
                            if (personPresent && data <= 100) lastMotionValue = data;
                        }
                    }
                    radar_state = 0; 
                }
                if(radar_index >= 32) radar_state = 0; 
                break;
        }
        HAL_UART_Receive_IT(&huart1, &rx_data, 1);
    }
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
