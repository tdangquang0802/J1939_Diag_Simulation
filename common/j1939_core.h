/*
 * j1939_core.h - Ghép và tách CAN ID 29 bit theo J1939.
 *
 *   bit 28..26  Priority (3 bit)
 *   bit 25      R  (Reserved)   \
 *   bit 24      DP (Data Page)   |  cùng PF, PS tạo thành PGN 18 bit (bit 25..8)
 *   bit 23..16  PF (PDU Format)  |
 *   bit 15..8   PS (PDU Specific)/
 *   bit  7..0   SA (Source Address)
 *
 *   PF < 240  -> PDU1: PS là ĐỊA CHỈ ĐÍCH (DA). PGN được quy ước có byte PS = 0.
 *   PF >= 240 -> PDU2: PS là một phần của PGN (group extension), luôn là broadcast.
 *
 * File này KHÔNG include HAL: test được bằng gcc trên PC (tests/test_common.c).
 */
#ifndef J1939_CORE_H
#define J1939_CORE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t  priority;   /* 0..7                                              */
    uint32_t pgn;        /* 18 bit; với PDU1 byte thấp = 0                    */
    uint8_t  da;         /* địa chỉ đích; với PDU2 luôn = 0xFF (broadcast)    */
    uint8_t  sa;         /* địa chỉ nguồn                                     */
} j1939_id_t;

/* true nếu PGN thuộc dạng PDU1 (có địa chỉ đích) */
static inline bool j1939_is_pdu1(uint32_t pgn)
{
    return ((pgn >> 8) & 0xFFu) < 240u;
}

/* Tạo CAN ID 29 bit. 'da' bị bỏ qua nếu PGN là PDU2. */
uint32_t j1939_make_id(uint8_t priority, uint32_t pgn, uint8_t da, uint8_t sa);

/* Tách CAN ID 29 bit thành các trường. */
void j1939_parse_id(uint32_t id, j1939_id_t *out);

/* true nếu frame này dành cho node có địa chỉ my_sa (đích là mình hoặc broadcast). */
bool j1939_accepts(const j1939_id_t *id, uint8_t my_sa);

#endif /* J1939_CORE_H */
