#include "app_step1.h"
#include "bsp_log.h"
#include "main.h"          /* LED_*_Pin / LED_*_GPIO_Port do Cube sinh từ User Label */
#include <stdio.h>

#define TEST_TX_ID    0x18FF0100u   /* ID 29 bit tùy ý để thử: Pri 6, PGN 0xFF01, SA 0x00 */
#define TEST_CMD_ID   0x18FF0200u   /* PC gửi ID này: data[0] = 1 bật LED cam, 0 tắt        */
#define TX_PERIOD_MS  500u
#define STAT_PERIOD_MS 1000u

static void print_frame(const char *tag, const can_frame_t *f)
{
    printf("%s id=0x%08lX %s dlc=%u data=", tag, (unsigned long)f->id,
           f->ext ? "EXT" : "STD", (unsigned)f->dlc);
    for (uint8_t i = 0; i < f->dlc; i++) {
        printf("%02X ", (unsigned)f->data[i]);
    }
    printf("\n");
}

void app_step1_init(CAN_HandleTypeDef *h)
{
    bsp_log_init();
    printf("\n=== Step 1: CAN driver test ===\n");
    if (can_drv_init(h, APP_CAN_MODE)) {
        printf("can_drv_init OK, mode=%s\n",
               (APP_CAN_MODE == CAN_MODE_LOOPBACK) ? "LOOPBACK" : "NORMAL");
        HAL_GPIO_WritePin(LED_GREEN_GPIO_Port, LED_GREEN_Pin, GPIO_PIN_SET);
    } else {
        printf("can_drv_init FAILED\n");
        HAL_GPIO_WritePin(LED_RED_GPIO_Port, LED_RED_Pin, GPIO_PIN_SET);
    }
}

void app_step1_loop(void)
{
    static uint32_t t_tx, t_stat, counter;
    uint32_t now = HAL_GetTick();
    can_frame_t rx;

    /* Luôn gọi đều đặn: đẩy hàng đợi gửi xuống mailbox. */
    can_drv_poll();

    /* (1) Gửi 1 frame mỗi 500 ms. Phép trừ unsigned an toàn khi HAL_GetTick() tràn 32 bit. */
    if ((now - t_tx) >= TX_PERIOD_MS) {
        t_tx = now;
        can_frame_t f = { .id = TEST_TX_ID, .ext = true, .dlc = 8 };
        f.data[0] = (uint8_t)(counter);
        f.data[1] = (uint8_t)(counter >> 8);
        f.data[2] = (uint8_t)(counter >> 16);
        f.data[3] = (uint8_t)(counter >> 24);
        f.data[4] = 0xDE; f.data[5] = 0xAD; f.data[6] = 0xBE; f.data[7] = 0xEF;
        if (can_drv_send(&f)) {
            counter++;
        }
    }

    /* (2) In và xử lý mọi frame nhận được. */
    while (can_drv_recv(&rx)) {
        print_frame("RX", &rx);
        HAL_GPIO_TogglePin(LED_BLUE_GPIO_Port, LED_BLUE_Pin);
        if (rx.ext && rx.id == TEST_CMD_ID && rx.dlc >= 1) {
            HAL_GPIO_WritePin(LED_ORANGE_GPIO_Port, LED_ORANGE_Pin,
                              rx.data[0] ? GPIO_PIN_SET : GPIO_PIN_RESET);
        }
    }

    /* (3) Mỗi giây in thống kê: nhìn TEC/REC để biết bus có khỏe không. */
    if ((now - t_stat) >= STAT_PERIOD_MS) {
        t_stat = now;
        const can_drv_stats_t *s = can_drv_stats();
        printf("stat rx=%lu tx=%lu rxdrop=%lu txfull=%lu herr=%lu TEC=%u REC=%u busoff=%u\n",
               (unsigned long)s->rx_frames, (unsigned long)s->tx_frames,
               (unsigned long)s->rx_dropped, (unsigned long)s->tx_queue_full,
               (unsigned long)s->hal_errors, (unsigned)can_drv_tec(),
               (unsigned)can_drv_rec(), (unsigned)can_drv_bus_off());
    }
}
