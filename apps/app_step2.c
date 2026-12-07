#include "app_step2.h"
#include "bsp_log.h"
#include "j1939_core.h"
#include "j1939_pgn.h"
#include "main.h"
#include <stdio.h>
#include <string.h>

#define MY_SA   J1939_SA_ENG        /* node này đóng vai ECU động cơ (SA 0x00) */

/*
 * Đóng gói EEC1 thủ công cho Step 2 (đối chiếu với DBC: message EEC1_ENG).
 *   byte 2      : Eng_ActualTorque, raw = % + 125
 *   byte 3..4   : Eng_Speed, raw = rpm / 0.125 = rpm * 8, little-endian
 * Các byte còn lại để 0xFF = "không có dữ liệu" (quy ước J1939).
 * Sau này tầng ECU sẽ có hàm đóng gói riêng; ở đây viết tay để thấy rõ từng byte.
 */
static void send_eec1(uint16_t rpm, int8_t torque_pct)
{
    can_frame_t f;

    f.ext = true;
    f.dlc = 8;
    f.id  = j1939_make_id(J1939_PRIO_EEC1, J1939_PGN_EEC1, J1939_ADDR_GLOBAL, MY_SA);
    memset(f.data, 0xFF, sizeof f.data);
    f.data[2] = (uint8_t)(torque_pct + 125);
    uint16_t raw = (uint16_t)(rpm * 8u);
    f.data[3] = (uint8_t)(raw & 0xFFu);
    f.data[4] = (uint8_t)(raw >> 8);
    (void)can_drv_send(&f);
}

void app_step2_init(CAN_HandleTypeDef *h)
{
    bsp_log_init();
    printf("\n=== Step 2: J1939 ID codec ===\n");
    printf("my SA=0x%02X, EEC1 id=0x%08lX (ky vong 0x0CF00400)\n", MY_SA,
           (unsigned long)j1939_make_id(J1939_PRIO_EEC1, J1939_PGN_EEC1,
                                        J1939_ADDR_GLOBAL, MY_SA));
    if (!can_drv_init(h, APP2_CAN_MODE)) {
        printf("can_drv_init FAILED\n");
        HAL_GPIO_WritePin(LED_RED_GPIO_Port, LED_RED_Pin, GPIO_PIN_SET);
        return;
    }
    HAL_GPIO_WritePin(LED_GREEN_GPIO_Port, LED_GREEN_Pin, GPIO_PIN_SET);
}

void app_step2_loop(void)
{
    static uint32_t t_eec1;
    static uint16_t rpm = 800;
    uint32_t now = HAL_GetTick();
    can_frame_t rx;

    can_drv_poll();

    /* EEC1 chu kỳ 20 ms, tốc độ máy tăng dần 800 -> 2400 rpm rồi quay lại. */
    if ((now - t_eec1) >= 20u) {
        t_eec1 = now;
        send_eec1(rpm, 50);
        rpm = (rpm >= 2400u) ? 800u : (uint16_t)(rpm + 5u);
    }

    /* Giải mã mọi frame nhận được (trừ chính EEC1 của mình, nếu đang loopback). */
    while (can_drv_recv(&rx)) {
        j1939_id_t id;
        if (!rx.ext) {
            continue;
        }
        j1939_parse_id(rx.id, &id);
        if (id.sa == MY_SA) {
            continue;
        }
        printf("RX pri=%u pgn=0x%05lX da=0x%02X sa=0x%02X %s dlc=%u\n",
               (unsigned)id.priority, (unsigned long)id.pgn, (unsigned)id.da,
               (unsigned)id.sa, j1939_accepts(&id, MY_SA) ? "FOR_ME" : "not_for_me",
               (unsigned)rx.dlc);
        HAL_GPIO_TogglePin(LED_BLUE_GPIO_Port, LED_BLUE_Pin);
    }
}
