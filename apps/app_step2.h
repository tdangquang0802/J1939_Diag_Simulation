/*
 * app_step2.h - Step 2: dùng j1939_core để phát EEC1 đúng chuẩn và giải mã ID nhận được.
 *
 * Thay app_step1 bằng app_step2 trong main.c (cùng cách gọi):
 *     app_step2_init(&hcan1);
 *     app_step2_loop();
 */
#ifndef APP_STEP2_H
#define APP_STEP2_H

#include "can_drv.h"

#define APP2_CAN_MODE   CAN_MODE_NORMAL

void app_step2_init(CAN_HandleTypeDef *h);
void app_step2_loop(void);

#endif /* APP_STEP2_H */
