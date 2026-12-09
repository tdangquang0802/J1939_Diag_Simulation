/*
 * Unit test chạy trên PC (gcc), không cần board. Kiểm tra code trong common/.
 * Chạy:  cd tests && make test
 */
#include <stdio.h>
#include <string.h>
#include "can_queue.h"
#include "j1939_core.h"
#include "j1939_pgn.h"

static int g_fail;
static int g_checks;

#define CHECK(cond) do { g_checks++; if (!(cond)) { g_fail++; \
    printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

/* ---------------- can_queue ---------------- */
static can_frame_t mk(uint32_t id)
{
    can_frame_t f;
    memset(&f, 0, sizeof f);
    f.id = id; f.ext = true; f.dlc = 8;
    return f;
}

static void test_queue_basic(void)
{
    can_queue_t q; can_frame_t f, o;
    can_queue_init(&q);
    CHECK(!can_queue_pop(&q, &o));                 /* rỗng */
    CHECK(can_queue_count(&q) == 0);
    for (uint32_t i = 1; i <= 5; i++) { f = mk(i); CHECK(can_queue_push(&q, &f)); }
    CHECK(can_queue_count(&q) == 5);
    for (uint32_t i = 1; i <= 5; i++) { CHECK(can_queue_pop(&q, &o)); CHECK(o.id == i); } /* FIFO */
    CHECK(!can_queue_pop(&q, &o));
}

static void test_queue_full_and_wrap(void)
{
    can_queue_t q; can_frame_t f, o;
    can_queue_init(&q);
    /* sức chứa thực = SIZE-1 vì luôn chừa 1 ô */
    for (uint32_t i = 0; i < CAN_QUEUE_SIZE - 1u; i++) { f = mk(i); CHECK(can_queue_push(&q, &f)); }
    f = mk(999);
    CHECK(!can_queue_push(&q, &f));                /* đầy: bỏ frame mới */
    CHECK(q.dropped == 1);
    CHECK(can_queue_pop(&q, &o) && o.id == 0);     /* frame cũ còn nguyên */
    CHECK(can_queue_push(&q, &f));                 /* giờ có chỗ */
    /* chạy nhiều vòng để chỉ số quay qua biên nhiều lần */
    uint32_t next_expected = 1, next_push = 1000;
    for (int k = 0; k < 10000; k++) {
        CHECK(can_queue_pop(&q, &o));
        if (next_expected < CAN_QUEUE_SIZE - 1u) { CHECK(o.id == next_expected); next_expected++; }
        f = mk(next_push++);
        CHECK(can_queue_push(&q, &f));
    }
}

/* ---------------- j1939_core ---------------- */
static void check_id(uint8_t pri, uint32_t pgn, uint8_t da, uint8_t sa, uint32_t expect)
{
    uint32_t got = j1939_make_id(pri, pgn, da, sa);
    if (got != expect) printf("  make_id(%u,0x%X,0x%02X,0x%02X)=0x%08X expect 0x%08X\n",
                              pri, (unsigned)pgn, da, sa, (unsigned)got, (unsigned)expect);
    CHECK(got == expect);
    /* và chiều ngược lại: parse phải trả đúng các trường (da chỉ có nghĩa với PDU1) */
    j1939_id_t p;
    j1939_parse_id(expect, &p);
    CHECK(p.priority == pri);
    CHECK(p.sa == sa);
    CHECK(p.pgn == (pgn & (j1939_is_pdu1(pgn) ? 0x3FF00u : 0x3FFFFu)));
    CHECK(p.da == (j1939_is_pdu1(pgn) ? da : 0xFFu));
}

static void test_j1939_ids(void)
{
    /* Các giá trị dưới đây lấy từ bảng CAN matrix / DBC (đã đối chiếu bằng cantools). */
    check_id(7, J1939_PGN_TP_CM, 0x81, 0x80, 0x1CEC8180u);          /* RTS A->B (v0.1)      */
    check_id(7, J1939_PGN_TP_CM, 0xFF, 0x80, 0x1CECFF80u);          /* BAM HYD              */
    check_id(7, J1939_PGN_TP_DT, 0xFF, 0x80, 0x1CEBFF80u);          /* BAM DT HYD           */
    check_id(7, J1939_PGN_TP_CM, 0xF9, 0x00, 0x1CECF900u);          /* TP.CM ENG -> TOOL    */
    check_id(7, J1939_PGN_TP_CM, 0x80, 0xF9, 0x1CEC80F9u);          /* TP.CM TOOL -> HYD    */
    check_id(6, J1939_PGN_REQUEST, 0x80, 0xF9, 0x18EA80F9u);        /* REQ TOOL -> HYD      */
    check_id(6, J1939_PGN_REQUEST, 0xFF, 0xF9, 0x18EAFFF9u);        /* REQ global           */
    check_id(6, J1939_PGN_ADDRESS_CLAIMED, 0xFF, 0x17, 0x18EEFF17u);/* Address claim CLU    */
    check_id(6, J1939_PGN_ACK, 0xFF, 0x80, 0x18E8FF80u);            /* ACK HYD              */
    check_id(7, J1939_PGN_DM14, 0x80, 0xF9, 0x1CD980F9u);           /* DM14 TOOL -> HYD     */
    check_id(6, J1939_PGN_DM15, 0xF9, 0x80, 0x18D8F980u);           /* DM15 HYD -> TOOL     */
    /* PDU2: da bị bỏ qua, truyền giá trị bất kỳ vẫn ra cùng ID */
    check_id(6, J1939_PGN_DM1, 0xFF, 0x00, 0x18FECA00u);            /* DM1 ENG              */
    check_id(6, J1939_PGN_DM1, 0x55, 0x80, 0x18FECA80u);            /* DM1 HYD, da rác      */
    check_id(3, J1939_PGN_EEC1, 0xFF, 0x00, 0x0CF00400u);           /* EEC1 ENG             */
    check_id(6, J1939_PGN_HYD_DATA, 0xFF, 0x80, 0x18FF3080u);       /* HYD_DATA             */
    check_id(6, J1939_PGN_FW_IMG_INFO, 0xFF, 0xF9, 0x18FF50F9u);    /* FW_IMG_INFO          */
}

static void test_j1939_dp_bit(void)
{
    /* DP = 1: PGN 0x1F004 -> bit 24 của ID được set. */
    uint32_t id = j1939_make_id(6, 0x1F004u, 0xFF, 0x00);
    CHECK(id == 0x19F00400u);
    j1939_id_t p;
    j1939_parse_id(id, &p);
    CHECK(p.pgn == 0x1F004u);
}

static void test_j1939_accepts(void)
{
    j1939_id_t p;
    j1939_parse_id(0x1CEC8180u, &p);            /* gửi tới 0x81 */
    CHECK(j1939_accepts(&p, 0x81));
    CHECK(!j1939_accepts(&p, 0x00));
    CHECK(!j1939_accepts(&p, 0x17));
    j1939_parse_id(0x1CECFF80u, &p);            /* broadcast */
    CHECK(j1939_accepts(&p, 0x00));
    CHECK(j1939_accepts(&p, 0x17));
    j1939_parse_id(0x18FECA00u, &p);            /* PDU2 luôn broadcast */
    CHECK(j1939_accepts(&p, 0x17));
}

int main(void)
{
    test_queue_basic();
    test_queue_full_and_wrap();
    test_j1939_ids();
    test_j1939_dp_bit();
    test_j1939_accepts();
    printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
