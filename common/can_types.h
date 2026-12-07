/*
 * can_types.h - Kiểu dữ liệu frame CAN dùng chung cho TOÀN BỘ project.
 *
 * Tại sao có file này?
 *   Mọi tầng phía trên driver (j1939_core, j1939_tp, j1939_diag, ...) chỉ biết
 *   struct can_frame_t này, KHÔNG biết CAN_RxHeaderTypeDef hay bất cứ thứ gì của HAL.
 *   Nhờ vậy:
 *     - code J1939 biên dịch và test được trên PC bằng gcc (không cần board);
 *     - đổi từ F407 sang F103 chỉ phải sửa port/can_drv.c, không đụng tầng trên.
 */
#ifndef CAN_TYPES_H
#define CAN_TYPES_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t id;       /* 29 bit nếu ext = true, 11 bit nếu ext = false            */
    uint8_t  dlc;      /* số byte dữ liệu, 0..8                                     */
    bool     ext;      /* true = frame mở rộng 29 bit (J1939 luôn dùng loại này)    */
    uint8_t  data[8];
} can_frame_t;

#endif /* CAN_TYPES_H */
