/*
 * can_queue.h - Hàng đợi vòng (ring buffer) chứa can_frame_t.
 *
 * Quy ước "1 producer - 1 consumer" (SPSC):
 *   - đúng MỘT ngữ cảnh gọi can_queue_push()  (ví dụ ISR nhận CAN)
 *   - đúng MỘT ngữ cảnh gọi can_queue_pop()   (ví dụ vòng lặp main)
 *   Với quy ước này KHÔNG cần tắt ngắt (không cần mutex): producer chỉ ghi 'head',
 *   consumer chỉ ghi 'tail', không ai ghi biến của người kia.
 *
 * Tại sao cần hàng đợi giữa ISR và main?
 *   ISR phải ngắn. Nó chỉ chép frame ra khỏi FIFO phần cứng (chỉ sâu 3 frame!) rồi
 *   thoát. Việc xử lý (ghép gói TP, quyết định trả lời...) làm ở main khi rảnh.
 *   Nếu main bận 5 ms mà bus đang đầy, frame vẫn nằm an toàn trong hàng đợi 64 chỗ.
 */
#ifndef CAN_QUEUE_H
#define CAN_QUEUE_H

#include <stdbool.h>
#include <stdint.h>
#include "can_types.h"

#define CAN_QUEUE_SIZE 64u   /* phải là lũy thừa của 2 để dùng phép AND thay cho % */

#if (CAN_QUEUE_SIZE & (CAN_QUEUE_SIZE - 1u)) != 0u
#error "CAN_QUEUE_SIZE phai la luy thua cua 2"
#endif

typedef struct {
    can_frame_t        buf[CAN_QUEUE_SIZE];
    volatile uint32_t  head;      /* vị trí sẽ ghi tiếp  - chỉ producer ghi          */
    volatile uint32_t  tail;      /* vị trí sẽ đọc tiếp  - chỉ consumer ghi          */
    volatile uint32_t  dropped;   /* số frame bị bỏ vì đầy - chỉ producer ghi        */
} can_queue_t;

void     can_queue_init(can_queue_t *q);

/* Producer. Trả false (và tăng dropped) nếu đầy. Frame MỚI bị bỏ, frame cũ giữ nguyên. */
bool     can_queue_push(can_queue_t *q, const can_frame_t *f);

/* Consumer. Trả false nếu rỗng. */
bool     can_queue_pop(can_queue_t *q, can_frame_t *f);

/* Số frame đang chờ (chỉ mang tính tham khảo nếu gọi từ ngữ cảnh khác). */
uint32_t can_queue_count(const can_queue_t *q);

#endif /* CAN_QUEUE_H */
