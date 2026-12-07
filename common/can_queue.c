#include "can_queue.h"

#define MASK (CAN_QUEUE_SIZE - 1u)

/*
 * Rào chắn trình biên dịch.
 * Trình biên dịch được phép đảo thứ tự các lệnh ghi bộ nhớ thường. Ta cần đảm bảo
 * "chép dữ liệu frame xong" xảy ra TRƯỚC "công bố head mới". Nếu không, consumer có thể
 * thấy head đã tăng nhưng nội dung frame chưa kịp ghi. 'volatile' chỉ giữ thứ tự giữa
 * các biến volatile với nhau, không giữ thứ tự với buf[], nên cần rào chắn này.
 * (Cortex-M4 một lõi, không có cache dữ liệu -> rào chắn trình biên dịch là đủ.)
 */
#define COMPILER_BARRIER() __asm__ volatile ("" ::: "memory")

void can_queue_init(can_queue_t *q)
{
    q->head = 0u;
    q->tail = 0u;
    q->dropped = 0u;
}

bool can_queue_push(can_queue_t *q, const can_frame_t *f)
{
    uint32_t head = q->head;
    uint32_t next = (head + 1u) & MASK;

    if (next == q->tail) {          /* đầy (luôn chừa 1 ô trống để phân biệt đầy/rỗng) */
        q->dropped++;
        return false;
    }
    q->buf[head] = *f;
    COMPILER_BARRIER();
    q->head = next;                 /* công bố cho consumer */
    return true;
}

bool can_queue_pop(can_queue_t *q, can_frame_t *f)
{
    uint32_t tail = q->tail;

    if (tail == q->head) {          /* rỗng */
        return false;
    }
    *f = q->buf[tail];
    COMPILER_BARRIER();
    q->tail = (tail + 1u) & MASK;   /* trả ô lại cho producer */
    return true;
}

uint32_t can_queue_count(const can_queue_t *q)
{
    return (q->head - q->tail) & MASK;
}
