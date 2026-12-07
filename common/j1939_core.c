#include "j1939_core.h"

#define PGN_MASK_18BIT   0x3FFFFu
#define PGN_MASK_PDU1    0x3FF00u   /* R, DP, PF - bỏ byte PS */

uint32_t j1939_make_id(uint8_t priority, uint32_t pgn, uint8_t da, uint8_t sa)
{
    uint32_t p = pgn & PGN_MASK_18BIT;

    if (j1939_is_pdu1(p)) {
        p = (p & PGN_MASK_PDU1) | da;     /* byte PS mang địa chỉ đích */
    }
    return ((uint32_t)(priority & 0x7u) << 26) | (p << 8) | sa;
}

void j1939_parse_id(uint32_t id, j1939_id_t *out)
{
    uint32_t pgn = (id >> 8) & PGN_MASK_18BIT;

    out->priority = (uint8_t)((id >> 26) & 0x7u);
    out->sa       = (uint8_t)(id & 0xFFu);

    if (j1939_is_pdu1(pgn)) {
        out->da  = (uint8_t)(pgn & 0xFFu);
        out->pgn = pgn & PGN_MASK_PDU1;
    } else {
        out->da  = 0xFFu;
        out->pgn = pgn;
    }
}

bool j1939_accepts(const j1939_id_t *id, uint8_t my_sa)
{
    return (id->da == my_sa) || (id->da == 0xFFu);
}
