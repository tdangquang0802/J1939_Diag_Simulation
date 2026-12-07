/*
 * app_step1.h - Step 1: kiểm tra driver CAN.
 *
 * Gọi từ main.c (chỉ trong các khối USER CODE):
 *     app_step1_init(&hcan1);   // trước vòng while(1)
 *     app_step1_loop();         // bên trong while(1)
 */
#ifndef APP_STEP1_H
#define APP_STEP1_H

#include "can_drv.h"

/* Step 1a: CAN_MODE_LOOPBACK (không cần transceiver).
 * Step 1b: đổi thành CAN_MODE_NORMAL khi đã nối transceiver và USB-CAN. */
#define APP_CAN_MODE   CAN_MODE_LOOPBACK

void app_step1_init(CAN_HandleTypeDef *h);
void app_step1_loop(void);

#endif /* APP_STEP1_H */
