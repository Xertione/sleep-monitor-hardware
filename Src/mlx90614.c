#include "mlx90614.h"

/**
 * @brief  读取 MLX90614 的目标温度
 * @param  hi2c: I2C句柄指针 (例如 &hi2c2)
 * @retval 摄氏度温度值 (float)，如果读取失败返回 -273.15
 */
float MLX90614_Read_Temp(I2C_HandleTypeDef *hi2c)
{
    uint8_t rx_data[3] = {0}; // 接收缓存: 数据低八位, 数据高八位, 校验码
    uint16_t raw_temp = 0;
    float temp_C = 0.0f;

    // 使用 HAL 库的内存读取函数，向 0x07 寄存器连读 3 个字节
    if (HAL_I2C_Mem_Read(hi2c, MLX90614_ADDR, MLX90614_TOBJ1, I2C_MEMADD_SIZE_8BIT, rx_data, 3, 100) == HAL_OK)
    {
        // 拼接高低八位数据
        raw_temp = (rx_data[1] << 8) | rx_data[0];
        
        // 根据 MLX90614 官方数据手册的公式计算摄氏度: Temp = (Raw * 0.02) - 273.15
        temp_C = (raw_temp * 0.02f) - 273.15f;
        
        return temp_C;
    }
    
    return -273.15f; // 返回绝对零度代表读取失败，方便你在 main 函数里排错
}