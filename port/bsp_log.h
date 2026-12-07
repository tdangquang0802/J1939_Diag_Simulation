/*
 * bsp_log.h - printf() ra cổng ITM/SWO của ST-LINK.
 *
 * STM32F4-Discovery KHÔNG có cổng COM ảo qua ST-LINK, nhưng chân SWO (PB3) đã nối sẵn
 * với ST-LINK. Nên ta in log qua ITM và xem trong CubeIDE: "SWV ITM Data Console".
 * Không cần thêm dây hay module USB-UART. Hạn chế: chỉ thấy log khi đang debug.
 */
#ifndef BSP_LOG_H
#define BSP_LOG_H

void bsp_log_init(void);

#endif /* BSP_LOG_H */
