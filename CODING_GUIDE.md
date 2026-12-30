# CODING GUIDE - Từng bước dựng dự án J1939 Diag + Firmware Update trên STM32F407 Discovery

Tài liệu này đi cùng thư mục code `j1939-diag-fw-demo/`. Nó trả lời 3 câu hỏi cho mỗi bước:
**làm gì, làm thế nào, và tại sao làm như vậy**. Mỗi bước kết thúc bằng mục **"Xong khi"**: chưa đạt thì chưa sang bước sau.

Trong guide này có phần đã được kiểm tra và phần chưa. Xem mục 7 để biết chính xác.

---

## 0. Quy tắc làm việc (đọc 1 lần)

1. **Mỗi bước một commit git.** Bước sau hỏng thì quay lại bước trước được. `git init` ở thư mục `j1939-diag-fw-demo/`, file `.gitignore` đã có sẵn.
2. **Đừng sang bước sau khi bước trước chưa "Xong khi".** Lỗi CAN rất khó truy ngược nếu nền móng lung lay.
3. **Chỉ viết code của bạn trong các khối `USER CODE BEGIN ... END`** của file Cube sinh ra (`main.c`...). Phần ngoài khối sẽ bị Cube xóa khi bạn bấm Generate Code lại. Đây là lỗi mất code phổ biến nhất của người mới.
4. **Đặt mã hóa file là UTF-8**: Window > Preferences > General > Workspace > Text file encoding > UTF-8. Nếu không, chú thích tiếng Việt sẽ hiện thành ký tự lạ (code vẫn biên dịch bình thường).
5. **Đường dẫn project không có dấu cách hoặc tiếng Việt có dấu** (ví dụ `C:\dev\j1939-diag-fw-demo`).

---

## 1. Cấu trúc repo và lý do

```
j1939-diag-fw-demo/
  common/    CODE THUẦN, KHÔNG include HAL. Test được trên PC bằng gcc.
    can_types.h      kiểu can_frame_t
    can_queue.[ch]   hàng đợi vòng cho frame
    j1939_pgn.h      hằng số PGN, địa chỉ, priority (khớp DBC)
    j1939_core.[ch]  ghép/tách CAN ID 29 bit
  port/      NƠI DUY NHẤT dùng HAL (ngoài code Cube sinh ra)
    can_drv.[ch]     driver CAN (dùng chung F407 và F103)
    bsp_log.[ch]     printf qua ITM/SWO
  apps/      Lớp ứng dụng. Bây giờ: mỗi step một file. Sau này: mỗi node một file.
    app_step1.[ch]   kiểm tra driver CAN
    app_step2.[ch]   phát EEC1 và giải mã ID
  tests/     Unit test trên PC: cd tests && make test
  docs/      Architecture_v0.2.md, J1939_Diag_FW_Demo.dbc, CODING_GUIDE.md
  cubeide/   Các project CubeIDE do bạn tạo (mục 3). Cube sinh ra Core/, Drivers/ ở đây.
```

### Quy tắc phụ thuộc (quan trọng nhất của cả kiến trúc)

```
   apps/  ──►  common/  ◄──  (tests/ trên PC)
     │
     ▼
   port/  ──►  HAL (ST)
```

- `common/` **không bao giờ** include HAL, chỉ biết `can_frame_t`.
- `port/` là lớp "phiên dịch" giữa HAL và `can_frame_t`.
- `apps/` được phép gọi cả hai.

**Tại sao chặt chẽ như vậy?**

| Lợi ích | Giải thích |
|---|---|
| Test không cần board | Toàn bộ logic J1939 (ghép ID, sau này là TP, DTC, DM14) chạy được trên PC. Lỗi logic tìm ra trong 1 giây thay vì ngồi debug phần cứng. Kết quả thật: `tests/` hiện chạy 20 236 phép kiểm, 0 lỗi. |
| F103 dùng lại code | Cluster (F103) dùng nguyên `common/` và `port/can_drv.c`. Mình đã biên dịch thử `port/can_drv.c` với HAL F1 thật, sạch lỗi. |
| Lỗi dễ khoanh vùng | Frame sai ID: nhìn `common/`. Frame không ra bus: nhìn `port/`. |

### Tại sao project CubeIDE tách riêng, `common/` `port/` `apps/` được *link* vào thay vì chép?

- Chép file vào mỗi project sẽ sinh ra 2-3 bản khác nhau sau vài tuần (sửa bản này quên bản kia).
- CubeIDE cho phép **Linked Folder**: thư mục nằm ngoài, project chỉ trỏ tới. Sửa một chỗ, mọi project cùng thấy.
- Mỗi board một project (`node_eng_f407`, `node_hyd_f407`, về sau `node_hyd_bootloader_f407`, `node_cluster_f103`) vì mỗi project có `.ioc`, linker script và ST-LINK riêng. Gom thành 1 project với nhiều cấu hình build thì khó hiểu hơn nhiều với người mới.

> Nếu Linked Folder làm bạn rối, tạm thời **chép** 3 thư mục vào project cho Step 1-2. Nhớ chuyển sang link trước khi tạo project thứ hai.

---

## 2. Đưa code vào CubeIDE (làm sau Step 0)

1. Chuột phải project > **New > Folder** > bấm **Advanced >>** > chọn **Link to alternate location (Linked Folder)** > **Browse** tới `j1939-diag-fw-demo/common`. Lặp lại cho `port` và `apps`.
2. Chuột phải project > **Properties > C/C++ General > Paths and Symbols > Includes > GNU C > Add...** > bấm **Workspace...** và thêm `common`, `port`, `apps`. Tích **Add to all configurations**.
3. Không cần khai báo macro `STM32F407xx`: Cube đã đặt sẵn. `port/can_drv.h` dùng chính macro này để chọn đúng file HAL.

**Dấu hiệu làm sai:** lỗi `fatal error: can_drv.h: No such file or directory` nghĩa là bước 2 chưa đúng.

---

## 3. STEP 0 - Tạo project và cấu hình `.ioc`

### 3.1 Tạo project
**File > New > STM32 Project** > chọn **Board Selector** > `STM32F407G-DISC1` (hoặc MCU Selector `STM32F407VGTx`, tương đương). Nếu hỏi *Initialize all peripherals with their default mode?* chọn **No**: tránh bật những thứ bạn không dùng (audio, USB...). Đặt tên `node_eng_f407` và để project nằm trong `cubeide/`.

### 3.2 Cấu hình từng mục (và lý do)

| Mục | Giá trị | Tại sao |
|---|---|---|
| **RCC > HSE** | Crystal/Ceramic Resonator | Discovery có thạch anh 8 MHz. CAN cần clock chính xác: sai 1 % là mất giao tiếp. HSI nội 16 MHz không đủ chuẩn. |
| **Clock Configuration** | HSE 8 MHz, PLL /M=8, xN=336, /P=2 > SYSCLK 168 MHz. APB1 prescaler /4 > **42 MHz**. APB2 /2 > 84 MHz | bxCAN nằm trên APB1. 42 MHz là con số mà bảng tính bit timing bên dưới dựa vào. |
| **SYS > Debug** | **Trace Asynchronous Sw** | Bật chân SWO (PB3) để `printf` ra ITM. Chọn "Serial Wire" thường thì không có log. |
| **SYS > Timebase Source** | SysTick | `HAL_GetTick()` cho tick 1 ms, dùng làm đồng hồ cho mọi timer sau này. |
| **CAN1 > Activated** | tích | |
| **CAN1 pin** | **PD0 = CAN1_RX, PD1 = CAN1_TX** (AF9) | Xem hộp "Lưu ý chân" bên dưới. |
| **CAN1 > Prescaler** | 12 | 42 MHz / 12 = 3.5 MHz, 1 time quantum (tq) = 285.7 ns. |
| **Time Quanta in Bit Segment 1** | 11 | |
| **Time Quanta in Bit Segment 2** | 2 | 1 (sync) + 11 + 2 = **14 tq** = 4 µs = **250 kbps**. Điểm lấy mẫu = 12/14 = 85.7 %, đúng khuyến nghị 80-87.5 %. |
| **ReSynchronization Jump Width** | 1 | |
| Time Triggered Mode | Disable | Không dùng. |
| **Automatic Bus-Off Management** | **Enable** | Gặp lỗi nặng, node tự hồi phục thay vì chết đứng. |
| Automatic Wake-Up Mode | Disable | |
| **Automatic Retransmission** | **Enable** | Mất phân xử hoặc lỗi thì phần cứng tự gửi lại. TP cần điều này. |
| Receive FIFO Locked Mode | Disable | Khi FIFO đầy, frame mới đè frame cũ nhất (ưu tiên dữ liệu mới). |
| **Transmit FIFO Priority** | **Enable** | **Rất quan trọng.** Xem Step 1: mặc định phần cứng gửi theo ID, không theo thứ tự yêu cầu. Gói TP DT phải đi đúng thứ tự. |
| Operating Mode | Normal | `can_drv_init()` sẽ đổi sang Loopback lúc chạy nếu `APP_CAN_MODE` yêu cầu. |
| **NVIC > CAN1 RX0 interrupts** | **tích Enabled** | Quên bước này: gửi được nhưng không bao giờ nhận được. Lỗi số 1 của người mới. |
| **GPIO PD12, PD13, PD14, PD15** | GPIO_Output, User Label lần lượt `LED_GREEN`, `LED_ORANGE`, `LED_RED`, `LED_BLUE` | Cube sinh macro `LED_GREEN_Pin`, `LED_GREEN_GPIO_Port`... mà `apps/` dùng. Gõ sai nhãn sẽ báo lỗi biên dịch `LED_GREEN_Pin undeclared`. |
| **Project Manager > Code Generator** | tích *Generate peripheral initialization as a pair of .c/.h files*; tích *Keep User Code when re-generating* | Cho ra `can.c/can.h` chứa `hcan1` và `MX_CAN1_Init()`. |

> **Lưu ý chân (sửa so với Architecture_v0.2):** tài liệu cũ ghi CAN1 ở PB8/PB9. Trên **STM32F4-Discovery**, **PB9 nối với chân SDA I2C của codec âm thanh CS43L22**, nên tránh. PA11/PA12 là chân USB OTG. **PD0/PD1** không bị board dùng, nên chọn cặp này. Hãy kiểm tra lại sơ đồ nguyên lý (UM1472) của bản board bạn đang có.

### 3.3 Cấu hình xem log ITM
Run > Debug Configurations > chọn cấu hình debug của project > tab **Debugger** > tích **Serial Wire Viewer (SWV) > Enable**, **Core Clock = 168 MHz**. Khi debug: Window > Show View > **SWV ITM Data Console** > bấm biểu tượng cấu hình, bật **Port 0** > bấm nút **Start Trace** (tròn đỏ) > rồi Resume. Core Clock sai sẽ ra ký tự rác.

### Xong khi (Step 0)
- Project biên dịch sạch (chưa có code của mình).
- Trong CAN1 hiển thị `Baud Rate: 250000 Bits/s`.
- Chạy debug được, LED chưa cần nháy.

---

## 4. STEP 1 - Driver CAN: gửi và nhận được frame

**Mục tiêu:** chứng minh bxCAN gửi và nhận được frame, qua đường code mà các step sau sẽ dựa vào.

### 4.1 Đọc từng file theo thứ tự này

**① `common/can_types.h`** - struct `can_frame_t` (id, dlc, ext, data[8]).
*Tại sao:* mọi tầng trên driver chỉ biết struct này. Đây là "hợp đồng" giữa HAL và phần còn lại.

**② `common/can_queue.[ch]`** - hàng đợi vòng 64 frame.
*Tại sao cần hàng đợi giữa ngắt và main:*
- FIFO phần cứng của bxCAN chỉ sâu **3 frame**. Ở 250 kbps, 1 frame ~0.6 ms, nên 3 frame đầy sau ~1.8 ms. Nếu main bận 5 ms (in log, ghi flash...), bạn mất frame.
- Ngắt chỉ chép frame ra hàng đợi rồi thoát (vài µs). Main xử lý khi rảnh.

*Tại sao không cần tắt ngắt (không khóa):* quy ước **một người ghi, một người đọc**. Ngắt chỉ ghi `head`, main chỉ ghi `tail`, không ai ghi biến của người kia. Hai chi tiết dễ sai:
- luôn **chừa 1 ô trống** (sức chứa thật 63) để phân biệt "đầy" và "rỗng";
- `COMPILER_BARRIER()` buộc trình biên dịch ghi **dữ liệu frame trước, cập nhật `head` sau**. Thiếu rào chắn này, bản build `-O2` có thể đảo thứ tự và main đọc phải frame chưa ghi xong. Lỗi này chỉ hiện ngẫu nhiên, khó tìm.

*Khi đầy thì sao:* bỏ frame **mới**, giữ frame cũ, tăng `dropped`. Biến này sẽ hiện trong thống kê để bạn biết có mất frame.

**③ `port/can_drv.[ch]`** - ghép HAL với hàng đợi.

```
NHẬN: bus -> FIFO0 (3) -> ngắt -> HAL_CAN_RxFifo0MsgPendingCallback -> rx queue -> can_drv_recv()
GỬI : can_drv_send() -> tx queue -> can_drv_poll() -> 3 mailbox -> bus
```

Các quyết định thiết kế:

| Quyết định | Lý do |
|---|---|
| `can_drv_send()` chỉ đưa vào **tx queue**, không gọi HAL ngay | Chỉ có **3 mailbox**. Một phiên TP sẽ đẩy ra 31 frame DT liên tiếp. Không có hàng đợi thì bạn phải chặn chờ hoặc mất frame. |
| `can_drv_poll()` chỉ lấy frame ra khi `GetTxMailboxesFreeLevel() > 0` | Không bao giờ pop rồi mới phát hiện hết chỗ (mất frame). |
| Bật `TransmitFifoPriority` trong `.ioc` | Mặc định bxCAN chọn mailbox có **ID nhỏ nhất** gửi trước. Hai frame cùng ID (các DT của TP có cùng ID) có thể bị **đảo thứ tự**, người nhận sẽ báo sai sequence. Bật tùy chọn này để gửi đúng thứ tự yêu cầu. |
| Callback ngắt dùng `while (FillLevel > 0)` | FIFO có thể đang chứa 2-3 frame khi ta vào ngắt. Chỉ lấy 1 frame thì các frame còn lại chờ đến lần ngắt sau (trễ). |
| Bộ lọc nhận mask = 0 (nhận hết) | Giai đoạn học cần thấy mọi frame. Siết lọc để giảm tải CPU làm sau, khi hệ đã chạy. |
| `can_drv_tec()`, `can_drv_rec()`, `can_drv_bus_off()` | Chẩn đoán bus mà không cần máy hiện sóng. Xem mục 4.3. |
| `can_drv_init()` nhận tham số `mode` | Cùng một firmware thử Loopback rồi Normal bằng cách đổi 1 dòng, không cần Generate Code lại. |

**④ `port/bsp_log.[ch]`** - `printf` qua ITM. Discovery không có cổng COM ảo, nhưng có SWO nối ST-LINK nên không cần thêm phần cứng. `syscalls.c` của CubeIDE gọi `__io_putchar()` cho từng ký tự, ta định nghĩa nó để đẩy ra `ITM_SendChar()`.

**⑤ `apps/app_step1.[ch]`** - chương trình thử. Chú ý 3 mẫu code sẽ lặp lại mãi về sau:

```c
if ((now - t_tx) >= TX_PERIOD_MS) { t_tx = now; ... }    // (a) timer không chặn
while (can_drv_recv(&rx)) { ... }                         // (b) xả hết hàng đợi mỗi vòng
can_drv_poll();                                           // (c) luôn gọi đều đặn
```
- (a) `now - t_tx` dùng số **không dấu**: vẫn đúng khi `HAL_GetTick()` tràn 32 bit sau ~49 ngày. Viết `now >= t_tx + period` thì sai khi tràn.
- (b) Không dùng `HAL_Delay()` ở bất cứ đâu: nó chặn main, và TP sẽ hỏng timer.

### 4.2 Gắn vào `main.c` (chỉ sửa trong khối USER CODE)

```c
/* USER CODE BEGIN Includes */
#include "app_step1.h"
/* USER CODE END Includes */
...
  /* USER CODE BEGIN 2 */
  app_step1_init(&hcan1);        // sau MX_CAN1_Init()
  /* USER CODE END 2 */
...
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    app_step1_loop();
  }
  /* USER CODE END 3 */
```

### 4.3 Step 1a - Loopback (không cần transceiver, không cần bus)

`APP_CAN_MODE = CAN_MODE_LOOPBACK` (mặc định trong `app_step1.h`). Build, Debug, mở SWV ITM Data Console.

Kết quả mong đợi:
```
=== Step 1: CAN driver test ===
can_drv_init OK, mode=LOOPBACK
RX id=0x18FF0100 EXT dlc=8 data=00 00 00 00 DE AD BE EF
stat rx=2 tx=2 rxdrop=0 txfull=0 herr=0 TEC=0 REC=0 busoff=0
RX id=0x18FF0100 EXT dlc=8 data=01 00 00 00 DE AD BE EF
...
```
Đèn xanh sáng, đèn xanh dương đảo mỗi 500 ms. Bộ đếm 4 byte đầu tăng dần.

**Ý nghĩa:** frame đi từ `can_drv_send` > tx queue > mailbox > (vòng lặp nội bộ của bxCAN) > FIFO0 > ngắt > rx queue > `can_drv_recv`. Toàn bộ đường đi trong chip hoạt động. Chưa kiểm tra chân và transceiver.

### 4.4 Step 1b - Chạy thật trên bus

**Đấu dây** (module transceiver 3.3 V, ví dụ SN65HVD230 hoặc TJA1051T/3; nếu dùng module 5 V thì chân RX ra 5 V, hãy kiểm tra datasheet xem PD0 có chịu 5 V không, an toàn nhất là dùng 3.3 V):

| Discovery | Transceiver |
|---|---|
| 3V | VCC |
| GND | GND |
| PD1 (CAN1_TX) | TXD (D) |
| PD0 (CAN1_RX) | RXD (R) |

Chân Rs/S của transceiver nối GND để chạy chế độ tốc độ cao (kiểm tra module của bạn). CANH và CANL nối sang USB-CAN. **Điện trở 120 ohm ở hai đầu bus** (nhiều USB-CAN đã có sẵn một điện trở, hãy kiểm tra; đo CANH-CANL khi tắt nguồn phải ~60 ohm).

Đổi `APP_CAN_MODE` thành `CAN_MODE_NORMAL`, build, chạy.

**Trên PC (SavvyCAN hoặc tool đi kèm USB-CAN):** đặt tốc độ **250000**, mở kết nối.
- Phải thấy frame `18FF0100` (Extended) mỗi 500 ms, 4 byte đầu tăng dần.
- Gửi từ PC: ID `18FF0200`, tích Extended, 1 byte dữ liệu `01` > **đèn cam sáng**; gửi `00` > tắt. Nhận đường vào bus > ECU thành công.
- Trong console: `TEC=0 REC=0`.

### 4.5 Khi hỏng: bảng tra

| Hiện tượng | Nguyên nhân thường gặp | Cách kiểm |
|---|---|---|
| `can_drv_init FAILED` | `MX_CAN1_Init()` chưa chạy trước, hoặc CAN1 chưa bật trong `.ioc`, hoặc clock sai | Đặt breakpoint trong `can_drv_init`, xem lệnh HAL nào trả lỗi |
| Loopback: `tx` tăng nhưng `rx = 0` | **Chưa bật NVIC CAN1 RX0** | `.ioc` > NVIC. Hoặc trùng định nghĩa callback ở file khác (linker sẽ báo `multiple definition`) |
| Normal: `TEC` tăng dần tới ~128 rồi dừng | **Không ai ACK**: USB-CAN sai tốc độ, transceiver mất nguồn, TX/RX đấu ngược, thiếu điện trở | Đo 60 ohm, kiểm tra tốc độ 250000 hai phía, thử đổi chéo TX/RX |
| `busoff=1` | Lỗi nặng kéo dài (thường lệch tốc độ). `AutoBusOff` sẽ tự hồi phục, nhưng nguyên nhân vẫn còn | Như dòng trên |
| TEC = 0, SavvyCAN thấy frame, nhưng LED cam không đổi | PC gửi sai: quên tích **Extended**, hoặc sai ID | Tìm frame mình gửi trong cửa sổ Frame của SavvyCAN |
| Ký tự rác trong console | Core Clock của SWV khác 168 MHz | Debug Configurations > SWV |
| Không có log gì | Chưa Start Trace, hoặc chưa bật Port 0 | Mục 3.3 |
| Lỗi biên dịch `LED_GREEN_Pin undeclared` | Nhãn GPIO trong `.ioc` đặt khác | Mục 3.2 |

### Xong khi (Step 1)
- Loopback: `rx` tăng bằng `tx`, không `rxdrop`, không `herr`.
- Normal: SavvyCAN thấy `18FF0100` định kỳ; gửi `18FF0200` điều khiển được LED cam; `TEC=0`.
- **Commit git** `step1-can-driver`.

---

## 5. STEP 2 - Mã hóa CAN ID theo J1939

**Mục tiêu:** hiểu và tin tưởng hai hàm `j1939_make_id()` và `j1939_parse_id()`, vì mọi message sau này (TP, DM1, DM14...) đều đi qua đây.

### 5.1 Cấu trúc ID 29 bit

```
 bit: 28 27 26 | 25 | 24 | 23..16 | 15..8 | 7..0
      Priority | R  | DP |   PF   |  PS   |  SA
                 \_____ PGN (18 bit) _____/
```

- **PF < 240 (PDU1):** `PS` = **địa chỉ đích (DA)**. Frame gửi cho một node. Quy ước PGN của PDU1 có byte PS = 0 (ví dụ Request = `0xEA00`, TP.CM = `0xEC00`).
- **PF >= 240 (PDU2):** `PS` là một phần của PGN (group extension). Frame luôn là broadcast. Ví dụ DM1 = `0xFECA`.

Ví dụ hai message cùng "họ" nhưng khác loại:

| | PGN | Priority | DA | SA | CAN ID | Loại |
|---|---|---|---|---|---|---|
| TP.CM từ TOOL gửi HYD | 0xEC00 | 7 | 0x80 | 0xF9 | `0x1CEC80F9` | PDU1: byte `80` là địa chỉ đích |
| DM1 của ENG | 0xFECA | 6 | (broadcast) | 0x00 | `0x18FECA00` | PDU2: byte `CA` là một phần PGN, không có DA |

**Hệ quả quan trọng:** với PDU2 đừng bao giờ coi `PS` là địa chỉ đích. `j1939_parse_id()` tự trả `da = 0xFF` cho PDU2.

### 5.2 Hai hàm (đọc `common/j1939_core.c`, 30 dòng)

- `j1939_make_id()`: ghép priority, PGN, DA, SA. Với PDU1 thì ghi DA vào byte PS. Với PDU2 bỏ qua `da`.
- `j1939_parse_id()`: làm ngược lại.
- `j1939_accepts()`: "frame này dành cho mình không?" = đích là mình, hoặc broadcast. Dùng ở Step 3 trở đi.

### 5.3 Chạy test trên PC trước, rồi mới đến board

```
cd tests
make test
```
Kết quả đã thấy khi mình chạy: `20236 checks, 0 failed`. Các ID trong test (`0x1CEC80F9`, `0x18FECA00`, `0x0CF00400`...) được **lấy từ bảng CAN matrix và DBC**, nên test đồng thời kiểm tra code khớp với tài liệu.

**Tại sao test trên PC trước?** Nếu sai bit shift, bạn thấy lỗi ngay ở dòng `FAIL` trên terminal. Còn trên board, bạn chỉ thấy "tool không giải mã được" và không biết lỗi nằm ở code, dây hay DBC.

### 5.4 Chạy trên board

Trong `main.c` thay `app_step1` bằng `app_step2` (cùng cách gọi: `app_step2_init(&hcan1)` và `app_step2_loop()`). Node sẽ đóng vai ECU động cơ (SA 0x00) và phát **EEC1 mỗi 20 ms** (tốc độ máy quét 800 > 2400 rpm).

Console:
```
=== Step 2: J1939 ID codec ===
my SA=0x00, EEC1 id=0x0CF00400 (ky vong 0x0CF00400)
```

Trên SavvyCAN:
1. Thấy frame ID `0CF00400` (Extended), ~50 frame/giây.
2. Frame đầu tiên: `FF FF AF 00 19 FF FF FF`. Giải thích: byte 2 = `AF` = 175 = 50 % + 125; byte 3-4 = `00 19` (little-endian) = `0x1900` = 6400 = 800 rpm x 8.
3. **Nạp DBC** `docs/J1939_Diag_FW_Demo.dbc` (menu DBC của SavvyCAN; tên mục có thể khác theo phiên bản). Message `EEC1_ENG` giải mã ra `Eng_Speed` tăng dần từ 800 và `Eng_ActualTorque = 50`.

Bước 3 là điểm quan trọng: **số rpm đọc ra trong SavvyCAN khớp số firmware đóng gói** nghĩa là code, DBC và bảng matrix đang thống nhất.

### Xong khi (Step 2)
- `make test` xanh.
- SavvyCAN nạp DBC và hiển thị đúng `Eng_Speed` biến thiên 800-2400.
- **Commit git** `step2-j1939-id`.

---

## 6. Lộ trình các bước tiếp theo

Mỗi bước mình sẽ gửi: file code + giải thích tại sao + test PC + "Xong khi" như trên. Bạn xác nhận chạy thật rồi mình mới gửi bước kế.

| Bước | Nội dung | File mới | Lý do thứ tự này |
|---|---|---|---|
| 3 | Address Claimed + Request/ACK | `common/j1939_nm.[ch]` | Mọi chẩn đoán đều là "hỏi và đáp". Có Request/ACK trước thì DM11, SW ID mới làm được. |
| 4 | Bộ lập lịch định kỳ + ECU động cơ giả lập (EEC1, ET1) | `common/sched.[ch]`, `apps/app_eng.c` | Có dữ liệu sống để quan sát, và có khuôn "task chạy theo chu kỳ" cho mọi phần sau. |
| 5 | DTC manager + DM1 một frame | `common/j1939_diag.[ch]` | Chẩn đoán ở dạng đơn giản nhất, chưa cần TP. |
| 6 | **TP: BAM** gửi và nhận (khi DM1 có 2+ lỗi) | `common/j1939_tp.[ch]`, `tests/fake_bus.c` | Test hai node nói chuyện với nhau ngay trên PC bằng "bus giả", rồi mới thử phần cứng. |
| 7 | **TP: RTS/CTS** | mở rộng `j1939_tp.c` | Có BAM làm nền, thêm handshake và cửa sổ CTS. |
| 8 | Trả lời Request bằng TP (SW ID, DM2), DM11/DM3 | mở rộng `j1939_diag.c` | Ghép Step 3 + 5 + 7. |
| 9 | DM14/DM15/DM16: đọc log RAM của ENG | `common/j1939_dm14.[ch]` | Dữ liệu lớn chiều ECU > tool, an toàn (chỉ đọc). |
| 10 | Bootloader + nạp firmware cho HYD | `port/flash_if.[ch]`, `common/crc32.[ch]`, project mới | Phần rủi ro nhất, đặt cuối khi mọi thứ bên dưới đã đáng tin. |
| 11 | Tool PC (Python): monitor, DTC, đọc log, wizard nạp | `tool/` | Có thể bắt đầu song song từ Step 6. |
| 12 | Cluster trên F103 | project `node_cluster_f103` | `common/` và `port/can_drv.c` dùng lại nguyên xi. |

---

## 7. Điều đã được kiểm tra và điều chưa

**Đã kiểm tra (làm thật, không phải suy luận):**
- `make test`: 20 236 phép kiểm, 0 lỗi (gcc, `-Wall -Wextra -Werror`).
- Biên dịch với `arm-none-eabi-gcc 13.2` và **HAL/CMSIS chính thức của ST** (kho `stm32f4xx_hal_driver`, `cmsis_device_f4`, `stm32f1xx_hal_driver`, `cmsis_device_f1`): `can_queue.c`, `j1939_core.c`, `can_drv.c`, `bsp_log.c`, `app_step1.c`, `app_step2.c` cho F407 và 4 file đầu cho F103, **không lỗi, không cảnh báo** với `-Wall -Wextra`.
- Mọi hàm HAL mà `can_drv.c` gọi đều có trong header thật của cả hai dòng chip; `HAL_CAN_RxFifo0MsgPendingCallback` đúng là hàm `__weak` mà ta ghi đè.
- Kích thước: `can_drv` ~0.5 KB code + ~2 KB RAM (hai hàng đợi 64 frame), thoải mái cho F103 (20 KB RAM).

**Chưa kiểm tra (cần bạn xác nhận khi chạy):**
- **Chạy trên phần cứng**: mình không có board. Đây chính là việc của "Xong khi" ở Step 1 và 2.
- Tên menu, nhãn của CubeIDE/CubeMX (mục 3) viết theo bản hiện hành; phiên bản của bạn có thể lệch chữ nhưng cấu trúc giống nhau.
- Việc PD0/PD1 rảnh trên bản Discovery của bạn: mình dựa trên kiến thức về board, hãy đối chiếu sơ đồ nguyên lý.
- Các transceiver cụ thể bạn đang có (chưa biết loại).

## 8. Điều mình cần bạn cho biết

1. Loại transceiver (ghi trên chip hoặc module) và USB-CAN (gs_usb/candleLight, PCAN, CANable...).
2. Kết quả Step 1a (loopback): dán lại vài dòng console.
3. Kết quả Step 1b: dán lại dòng `stat ...` có `TEC/REC`.
