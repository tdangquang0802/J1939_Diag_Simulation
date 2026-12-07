/*
 * can_drv.h - Driver CAN: lớp DUY NHẤT (ngoài code Cube sinh ra) được phép dùng HAL CAN.
 *
 * Luồng dữ liệu:
 *
 *   NHẬN :  bus -> bxCAN FIFO0 (3 frame) -> ngắt -> [rx queue 64 frame] -> can_drv_recv() ở main
 *   GỬI  :  can_drv_send() ở main -> [tx queue 64 frame] -> can_drv_poll() -> 3 mailbox -> bus
 *
 * Mọi hàm (trừ callback ngắt) gọi từ vòng lặp main, KHÔNG gọi từ ngắt khác.
 * Dùng chung cho F407 và F103 (HAL CAN của hai dòng có cùng tên hàm).
 */
#ifndef CAN_DRV_H
#define CAN_DRV_H

#include <stdbool.h>
#include <stdint.h>

#if defined(STM32F407xx)
#include "stm32f4xx_hal.h"
#elif defined(STM32F103xB)
#include "stm32f1xx_hal.h"
#else
#error "Chua khai bao dong chip (STM32F407xx hoac STM32F103xB)"
#endif

#include "can_types.h"

typedef struct {
    uint32_t rx_frames;      /* frame đã đưa vào rx queue                    */
    uint32_t rx_dropped;     /* frame bị mất vì rx queue đầy                 */
    uint32_t tx_frames;      /* frame đã giao cho mailbox                    */
    uint32_t tx_queue_full;  /* lần can_drv_send() bị từ chối vì tx queue đầy */
    uint32_t hal_errors;     /* lỗi trả về từ HAL                            */
} can_drv_stats_t;

/*
 * Khởi động CAN. Gọi SAU MX_CAN1_Init() (Cube sinh ra).
 *   mode = CAN_MODE_LOOPBACK : tự nghe chính mình, không cần transceiver/bus (Step 1a)
 *   mode = CAN_MODE_NORMAL   : chạy thật trên bus                           (Step 1b)
 *   mode = CAN_MODE_SILENT   : chỉ nghe, không phát, không ACK (soi bus an toàn)
 */
bool can_drv_init(CAN_HandleTypeDef *h, uint32_t mode);

/* Đưa frame vào hàng đợi gửi. Không chặn. false nếu hàng đợi đầy. */
bool can_drv_send(const can_frame_t *f);

/* Đẩy hàng đợi gửi xuống mailbox phần cứng. PHẢI gọi đều đặn trong vòng lặp main. */
void can_drv_poll(void);

/* Lấy 1 frame đã nhận. false nếu không có. */
bool can_drv_recv(can_frame_t *f);

const can_drv_stats_t *can_drv_stats(void);

/* Chẩn đoán lỗi bus: bộ đếm lỗi truyền/nhận của bxCAN và cờ bus-off. */
uint8_t can_drv_tec(void);
uint8_t can_drv_rec(void);
bool    can_drv_bus_off(void);

#endif /* CAN_DRV_H */
