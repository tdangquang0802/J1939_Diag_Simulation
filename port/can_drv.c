#include "can_drv.h"
#include "can_queue.h"

static CAN_HandleTypeDef *s_hcan;
static can_queue_t        s_rxq;      /* producer = ngắt, consumer = main */
static can_queue_t        s_txq;      /* producer = main,  consumer = main */
static can_drv_stats_t    s_stats;

bool can_drv_init(CAN_HandleTypeDef *h, uint32_t mode)
{
    s_hcan = h;
    can_queue_init(&s_rxq);
    can_queue_init(&s_txq);

    /* Cube đã gọi HAL_CAN_Init() trong MX_CAN1_Init(). Nếu muốn mode khác với mode
     * đặt trong .ioc thì khởi tạo lại (an toàn vì CAN chưa Start). */
    if (h->Init.Mode != mode) {
        h->Init.Mode = mode;
        if (HAL_CAN_Init(h) != HAL_OK) {
            return false;
        }
    }

    /* Bộ lọc nhận: mask = 0 nghĩa là "không so sánh bit nào" -> nhận MỌI frame.
     * Giai đoạn đầu cần thấy tất cả để dễ debug. Sau này (Step ECU) mới siết lọc. */
    CAN_FilterTypeDef flt = {0};
    flt.FilterBank           = 0;
    flt.FilterMode           = CAN_FILTERMODE_IDMASK;
    flt.FilterScale          = CAN_FILTERSCALE_32BIT;
    flt.FilterIdHigh         = 0x0000;
    flt.FilterIdLow          = 0x0000;
    flt.FilterMaskIdHigh     = 0x0000;
    flt.FilterMaskIdLow      = 0x0000;
    flt.FilterFIFOAssignment = CAN_RX_FIFO0;
    flt.FilterActivation     = ENABLE;
    flt.SlaveStartFilterBank = 14;   /* F407 có 2 CAN dùng chung 28 bộ lọc; 0..13 thuộc CAN1 */
    if (HAL_CAN_ConfigFilter(h, &flt) != HAL_OK) {
        return false;
    }

    if (HAL_CAN_Start(h) != HAL_OK) {
        return false;
    }
    /* Ngắt "FIFO0 có frame". Nhớ bật CAN1 RX0 interrupt trong NVIC của .ioc! */
    if (HAL_CAN_ActivateNotification(h, CAN_IT_RX_FIFO0_MSG_PENDING) != HAL_OK) {
        return false;
    }
    return true;
}

bool can_drv_send(const can_frame_t *f)
{
    if (!can_queue_push(&s_txq, f)) {
        s_stats.tx_queue_full++;
        return false;
    }
    return true;
}

void can_drv_poll(void)
{
    can_frame_t f;

    /* Chỉ lấy frame ra khỏi hàng đợi khi CHẮC CHẮN còn mailbox trống. */
    while (HAL_CAN_GetTxMailboxesFreeLevel(s_hcan) > 0U) {
        if (!can_queue_pop(&s_txq, &f)) {
            break;
        }
        CAN_TxHeaderTypeDef hdr = {0};
        if (f.ext) {
            hdr.IDE   = CAN_ID_EXT;
            hdr.ExtId = f.id;
        } else {
            hdr.IDE   = CAN_ID_STD;
            hdr.StdId = f.id;
        }
        hdr.RTR = CAN_RTR_DATA;
        hdr.DLC = f.dlc;
        hdr.TransmitGlobalTime = DISABLE;

        uint32_t mailbox;
        if (HAL_CAN_AddTxMessage(s_hcan, &hdr, f.data, &mailbox) == HAL_OK) {
            s_stats.tx_frames++;
        } else {
            s_stats.hal_errors++;
        }
    }
}

bool can_drv_recv(can_frame_t *f)
{
    return can_queue_pop(&s_rxq, f);
}

const can_drv_stats_t *can_drv_stats(void)
{
    s_stats.rx_dropped = s_rxq.dropped;
    return &s_stats;
}

uint8_t can_drv_tec(void)
{
    return (uint8_t)((s_hcan->Instance->ESR & CAN_ESR_TEC) >> CAN_ESR_TEC_Pos);
}

uint8_t can_drv_rec(void)
{
    return (uint8_t)((s_hcan->Instance->ESR & CAN_ESR_REC) >> CAN_ESR_REC_Pos);
}

bool can_drv_bus_off(void)
{
    return (s_hcan->Instance->ESR & CAN_ESR_BOFF) != 0U;
}

/*
 * Callback ngắt: HAL gọi hàm này (đã khai báo __weak trong HAL) khi FIFO0 có frame.
 * Việc duy nhất ở đây: chép frame ra khỏi FIFO phần cứng vào rx queue rồi thoát.
 * Dùng while vì FIFO có thể chứa tới 3 frame khi ta vào ngắt.
 */
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *hcan)
{
    CAN_RxHeaderTypeDef hdr;
    can_frame_t f;

    if (hcan != s_hcan) {
        return;
    }
    while (HAL_CAN_GetRxFifoFillLevel(hcan, CAN_RX_FIFO0) > 0U) {
        if (HAL_CAN_GetRxMessage(hcan, CAN_RX_FIFO0, &hdr, f.data) != HAL_OK) {
            s_stats.hal_errors++;
            break;
        }
        if (hdr.RTR != CAN_RTR_DATA) {
            continue;                       /* J1939 không dùng remote frame */
        }
        f.ext = (hdr.IDE == CAN_ID_EXT);
        f.id  = f.ext ? hdr.ExtId : hdr.StdId;
        f.dlc = (hdr.DLC > 8U) ? 8U : (uint8_t)hdr.DLC;
        if (can_queue_push(&s_rxq, &f)) {
            s_stats.rx_frames++;
        }
    }
}
