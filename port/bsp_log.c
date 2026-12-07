#include "bsp_log.h"
#include <stdio.h>

#if defined(STM32F407xx)
#include "stm32f4xx.h"
#elif defined(STM32F103xB)
#include "stm32f1xx.h"
#else
#error "Chua khai bao dong chip"
#endif

/*
 * syscalls.c do CubeIDE sinh ra có _write() gọi __io_putchar() cho từng ký tự.
 * Ta định nghĩa __io_putchar() để mỗi ký tự của printf đi ra ITM kênh 0.
 * ITM_SendChar() tự bỏ qua nếu chưa bật trace, nên không treo khi chạy không debugger.
 */
int __io_putchar(int ch)
{
    ITM_SendChar((uint32_t)ch);
    return ch;
}

void bsp_log_init(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);   /* không đệm: ký tự ra ngay, khỏi phải đợi đủ dòng */
}
