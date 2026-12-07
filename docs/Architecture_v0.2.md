# Mini hệ chẩn đoán máy công trình + nạp firmware qua CAN (J1939) - System Architecture v0.2

Bus: 1 bus CAN 2.0B 29-bit, 250 kbps | Giao thức: SAE J1939 (-21 Transport Protocol, -73 Diagnostics, -81 Address Claim)
File máy đọc được kèm theo: `J1939_Diag_FW_Demo.dbc` (39 message, đã kiểm tra parse bằng cantools)

---

## 1. Mục tiêu và phạm vi

Mô phỏng thu nhỏ một chiếc máy công trình (máy đào) với 3 ECU và 1 tool chẩn đoán, để **nhìn thấy** BAM và RTS/CTS được dùng vào việc thật:

| Chức năng | Message | Transport |
|---|---|---|
| Báo lỗi 1 DTC | DM1 | 1 frame, không cần TP |
| Báo lỗi 2+ DTC | DM1 | **BAM** (broadcast) |
| Đọc lỗi cũ, SW ID, Component ID (hỏi đích danh) | DM2 / SW ID / Component ID | **RTS/CTS** ECU -> Tool |
| Hỏi toàn bus | Request global | Mỗi ECU trả lời bằng **BAM** |
| Đọc log RAM của ECU | DM14 (read) + DM16 | **RTS/CTS** ECU -> Tool |
| Nạp firmware | DM14 (erase/write) + DM15 + DM16 | **RTS/CTS** Tool -> ECU |

Ngoài phạm vi (ghi lại để sau này mở rộng): hai bus + gateway, ETP (> 1785 byte), address claim có tranh chấp địa chỉ, ký/mã hóa firmware, dual-bank.

---

## 2. Sơ đồ hệ thống

```
                 CAN bus 250 kbps (CAN_H / CAN_L)
 120R ---+------------+------------+------------+--- 120R
         |            |            |            |
      [XCVR]       [XCVR]       [XCVR]      [USB-CAN]
         |            |            |            |
 +-------+------+ +---+----------+ +-----+------+      USB
 | STM32F407 #1 | | STM32F407 #2 | | STM32F103  |       |
 |   ENG_ECU    | |   HYD_ECU    | |  CLUSTER   |  +----+-------+
 |  SA = 0x00   | |  SA = 0x80   | |  SA = 0x17 |  | PC DIAG_TOOL|
 | Động cơ giả  | | Thủy lực +   | | Đồng hồ    |  |  SA = 0xF9  |
 | lập + DTC    | | BOOTLOADER   | | báo lỗi    |  +-------------+
 +--+----+------+ +--+----+------+ +--+----+----+
   UART LEDs/nút    UART LEDs/nút    UART LEDs (OLED tùy chọn)
```

### Bảng địa chỉ (Source Address)

| Node | Board | SA | Lý do chọn |
|---|---|---|---|
| ENG_ECU | F407 #1 | 0x00 | Địa chỉ ưu tiên của Engine #1 |
| HYD_ECU | F407 #2 | 0x80 | Nằm trong dải địa chỉ dùng riêng của ngành/OEM |
| CLUSTER | F103 | 0x17 (23) | Địa chỉ ưu tiên của Instrument Cluster #1 |
| DIAG_TOOL | PC + USB-CAN | 0xF9 (249) | Off-board diagnostic tool #1 |

Các địa chỉ này cố định (không tranh chấp địa chỉ). Mỗi node vẫn phát Address Claimed khi khởi động để tool tự dò được ECU nào đang có trên bus.

### Quy tắc phần cứng

- Mỗi MCU một transceiver. Chỉ 2 điện trở 120 ohm ở **hai đầu bus** (đo CAN_H - CAN_L khi tắt nguồn phải ~60 ohm). Chung GND.
- F407 Discovery: CAN1 trên **PD0 (RX) / PD1 (TX)**, AF9. Không dùng PB9 vì nối với I2C của codec âm thanh trên board, và tránh PA11/PA12 vì là chân USB OTG. F103: PA11/PA12 mặc định hoặc remap PB8/PB9.
- Bit timing 250 kbps (xác nhận lại theo clock thực tế trong CubeMX):

| MCU | APB1 | Prescaler | BS1 | BS2 | Sample point |
|---|---|---|---|---|---|
| F407 | 42 MHz | 12 | 11 | 2 | 85.7 % |
| F103 | 36 MHz | 9 | 13 | 2 | 87.5 % |

---

## 3. Vai trò từng board

### 3.1 ENG_ECU - STM32F407 #1 - SA 0x00 - Động cơ giả lập

- Phát tín hiệu động cơ: **EEC1** (tốc độ, torque, 20 ms) và **ET1** (nhiệt nước làm mát, nhiệt dầu, 1 s). Giá trị chạy theo mô hình đơn giản (nút bấm hoặc biến trở/ADC tăng giảm ga).
- **DTC manager**: danh sách lỗi active và previously active, mỗi lỗi có SPN, FMI, bộ đếm xuất hiện OC.
  - Phát **DM1** mỗi 1 s và khi trạng thái thay đổi: 0/1 lỗi = 1 frame, 2+ lỗi = **BAM**.
  - Trả **DM2** khi bị Request; xử lý **DM11** (xóa active) và **DM3** (xóa previously active), trả Acknowledgment.
- Nhận `DEMO_FAULT_CMD` để tạo/xóa lỗi giả (SPN 110 quá nhiệt, SPN 100 áp suất dầu thấp...).
- Trả Request cho Address Claimed, Software ID, Component ID.
- **DM14/DM15/DM16 server (chỉ đọc)**: cho tool đọc một vùng RAM "event log" 1 KB (địa chỉ cố định trong linker script, ví dụ 0x20018000). ENG là bên **gửi** dữ liệu lớn qua RTS/CTS.
- LED: xanh = chạy, vàng = có lỗi active, đỏ = đang truyền TP lỗi.

### 3.2 HYD_ECU - STM32F407 #2 - SA 0x80 - Thủy lực + Bootloader (board được nạp firmware)

- **Application**: phát `HYD_DATA` (áp suất bơm, nhiệt dầu, mức dầu, tình trạng lọc, joystick, 50 ms); DTC manager riêng (SPN 1638 nhiệt dầu thủy lực, SPN 520192 áp suất bơm - SPN thuộc dải OEM tự định nghĩa); trả Request/DM2/SW ID. Nhận lệnh `BOOT_LOAD` để chuyển vào bootloader. Kiểu nháy LED và chuỗi version trong Software ID **khác nhau giữa v1.0.0 và v1.1.0** để người xem thấy rõ sau khi nạp.
- **Bootloader**: DM14/DM15/DM16 server đầy đủ (erase, write, operation completed), kiểm CRC-32 toàn ảnh, ghi bản ghi hợp lệ, nhảy vào app. Phát `HYD_FW_STATUS` mỗi 100 ms.
- Trong bootloader, HYD không phát DM1/HYD_DATA; chỉ Address Claimed, FW_STATUS và các DM15/TP.

### 3.3 CLUSTER - STM32F103 - SA 0x17 - Đồng hồ báo lỗi

- Nghe DM1 từ ENG và HYD (cả 1-frame và BAM), hiển thị: 4 đèn (Protect, Amber, Red, MIL) bằng LED, bảng DTC (SPN/FMI/OC/nguồn) qua UART hoặc OLED tùy chọn.
- Đồng hồ: hiện tốc độ, nhiệt nước, áp suất thủy lực từ EEC1/ET1/HYD_DATA.
- Trả Request: Address Claimed, Software ID, Component ID. Khi bị hỏi global thì trả **BAM** (đóng góp thêm 1 BAM trong cảnh "hỏi toàn bus").
- Nghe `HYD_FW_STATUS` để hiện thanh tiến độ nạp firmware (tùy chọn).
- RAM F103C8 20 KB: đủ cho buffer TP 1785 byte.

### 3.4 DIAG_TOOL - PC + USB-CAN - SA 0xF9 - Tool chẩn đoán và nạp firmware

Chức năng (một chương trình, nhiều tab):

| Tab | Việc làm |
|---|---|
| Bus monitor | Mọi frame giải mã bằng DBC, màu theo loại (TP.CM, TP.DT, DM1, DM14...), bus load |
| ECU list | Dò theo Address Claimed + Request global |
| Live data | EEC1, ET1, HYD_DATA |
| DTC | Đọc DM1 (kể cả BAM đã ghép), gửi Request DM2, DM11, DM3; hiển thị SPN/FMI/OC |
| Identification | Request Software ID / Component ID (đích danh = RTS/CTS, global = BAM) |
| Memory read | Đọc log RAM của ENG (DM14 read + DM16), lưu file |
| Firmware | Chọn file .bin, đặt block size, chạy wizard nạp, thanh tiến độ, nhật ký |
| Fault injection | Gửi `DEMO_FAULT_CMD`; tùy chọn cố ý bỏ/hỏng gói DT khi gửi firmware |

Tool phải tự có **TP (BAM nhận, RTS/CTS cả gửi lẫn nhận)**. Hai cách: dùng thư viện `python-can-j1939` (có sẵn TP và DM14), hoặc tự viết (hiểu sâu hơn, kiểm soát được để chèn lỗi). Khuyến nghị: tự viết lớp TP mỏng cho phần RTS/CTS để chèn lỗi được, dùng `python-can` + `cantools` cho phần còn lại.

---

## 4. Kiến trúc phần mềm firmware

```
+--------------------------------------------------------------+
| app_*        : eng_sim / hyd_app / cluster_ui                 |
+--------------------------------------------------------------+
| j1939_diag   : DTC manager, DM1/DM2/DM3/DM11, Request, ACK    |
| j1939_dm14   : memory access server (DM14/DM15/DM16)          |
+--------------------------------------------------------------+
| j1939_tp     : BAM + RTS/CTS, timers T1..T4, 1 phiên TX + 1 RX|
+--------------------------------------------------------------+
| j1939_core   : pack/unpack ID 29-bit, address claim, filter   |
+--------------------------------------------------------------+
| can_drv      : bxCAN init, filter, ISR -> ring buffer, TX queue|
+--------------------------------------------------------------+
| hal / bsp    : clock, SysTick 1 ms, UART log, GPIO             |
+--------------------------------------------------------------+
   Bootloader (HYD_ECU) = can_drv + j1939_core + j1939_tp + j1939_dm14 + flash_if + crc32
```

Nguyên tắc: không `HAL_Delay` trong TP; mọi thứ là state machine không chặn, gọi `task_1ms()`. ISR chỉ đẩy frame vào ring buffer. Code `j1939_*` dùng chung F407 và F103, chỉ `can_drv`/`hal` khác nhau.

---

## 5. Cấu trúc dữ liệu chẩn đoán (J1939-73)

### DM1 / DM2 (PGN 0xFECA / 0xFECB)

```
Byte 0: bit1..0 Protect lamp | bit3..2 Amber warning | bit5..4 Red stop | bit7..6 MIL
Byte 1: flash tương ứng (bit1..0 Protect ... bit7..6 MIL): 0=chậm 1=nhanh 3=không nháy
Byte 2..5 (mỗi DTC 4 byte): SPN[7:0] | SPN[15:8] | SPN[18:16]<<5 + FMI[4:0] | CM<<7 + OC[6:0]
(1 lỗi) Byte 6..7 = 0xFF
(2+ lỗi) payload = 2 + 4*n byte -> BAM (DM1) hoặc TP (DM2)
```

Ví dụ SPN 110, FMI 0, OC 1, đèn Amber bật: `04 FF 6E 00 00 01 FF FF`.

### Request (PGN 0xEA00) và Acknowledgment (PGN 0xE800)

- Request: 3 byte = PGN cần hỏi (little-endian). **DM11 = Request PGN 65235** (xóa lỗi active). **DM3 = Request PGN 65228** (xóa lỗi cũ).
- ACK (gửi tới DA 0xFF): byte 0 = 0 ACK / 1 NACK / 2 truy cập bị từ chối / 3 không thể trả lời; byte 4 = địa chỉ được ACK; byte 5..7 = PGN.
- Quy ước demo: nếu DM11 xóa một lỗi mà điều kiện lỗi vẫn còn, ECU sẽ báo lại sau ~3 s (OC tăng) - để người xem thấy lỗi "dai" khác lỗi "đã khắc phục".

### Software ID / Component ID (multi-frame)

- Software ID (PGN 0xFEDA): byte 0 = số trường, sau đó chuỗi ASCII mỗi trường kết thúc bằng `*`. Ví dụ `01 'H''Y''D''-''1''.''0''.''0''*'`.
- Component ID (PGN 0xFEEB): `Make*Model*Serial*Unit*`.
- **Quy ước demo**: Request đích danh -> trả lời bằng RTS/CTS tới tool; Request global -> mỗi ECU trả lời bằng BAM.

### Memory access (J1939-73 DM14 / DM15 / DM16)

Bố cục theo triển khai mã nguồn mở python-can-j1939 (xem mục 12 về mức độ chắc chắn):

```
DM14 (PGN 0xD900, Pri 7, 8 byte, Tool -> ECU)
  Byte 0      : Length - số "object" (demo: 1 object = 8 byte, tối đa 223)
  Byte 1      : bit0 dự trữ | bit3..1 Command | bit4 Pointer type | bit7..5 dự trữ
  Byte 2..5   : Pointer (địa chỉ 32 bit, little-endian)
  Byte 6..7   : Key / user level (0xFFFF nếu không dùng bảo mật)

  Command: 0 ERASE | 1 READ | 2 WRITE | 3 STATUS_REQUEST | 4 OPERATION_COMPLETED
           5 OPERATION_FAILED | 6 BOOT_LOAD | 7 EDCP_GENERATION

DM15 (PGN 0xD800, Pri 6, 8 byte, ECU -> Tool)
  Byte 0      : Length (nhắc lại)
  Byte 1      : bit3..1 Status: 0 PROCEED | 1 BUSY | 4 OPERATION_COMPLETED | 5 OPERATION_FAILED
  Byte 2..4   : Error code 24 bit (0xFFFFFF = không lỗi)
  Byte 5      : EDC parameter
  Byte 6..7   : Seed (0xFFFF nếu không dùng bảo mật)

DM16 (PGN 0xD700, Pri 7, truyền bằng TP)
  Byte 0      : số byte dữ liệu (0xFF nếu > 7, độ dài lấy từ tổng kích thước TP trừ 1)
  Byte 1..N   : dữ liệu thô
```

Mã lỗi DM15 (định nghĩa riêng cho demo): 1 địa chỉ sai, 2 độ dài sai, 3 lỗi xóa flash, 4 lỗi ghi flash, 5 sai CRC, 6 sai thứ tự lệnh, 7 chưa ở bootloader, 0x1003 từ chối key, 0xFFFFFF không lỗi.

### Chọn block size cho firmware

DM16 tối đa 1785 byte nên 1 block tối đa 1784 byte dữ liệu = 223 object.

| Block | Object | DM16 bytes | Gói TP |
|---|---|---|---|
| 216 B (mặc định) | 27 | 217 | **31 gói đúng**, không pad |
| 1784 B | 223 | 1785 | 255 gói |

Block nhỏ = nhiều handshake (dễ quan sát từng bước); block lớn = nhanh. Cho tool chọn để so sánh.

---

## 6. Bootloader và nạp firmware (HYD_ECU)

### Bản đồ flash STM32F407VG (1 MB)

| Sector | Địa chỉ | Kích thước | Dùng cho |
|---|---|---|---|
| 0 - 1 | 0x08000000 | 2 x 16 KB | Bootloader |
| 2 | 0x08008000 | 16 KB | Để trống / tham số sau này |
| 3 | 0x0800C000 | 16 KB | **Bản ghi metadata** (magic, version, size, CRC-32, cờ commit) |
| 4 | 0x08010000 | 64 KB | **Ảnh application** (vector table ở đầu) |

App link tại 0x08010000 và đặt `VTOR = 0x08010000`. Khi khởi động bootloader kiểm: metadata hợp lệ + cờ commit + CRC-32 vùng app khớp, nếu đúng thì nhảy vào app; nếu sai hoặc có cờ "yêu cầu nạp" thì ở lại bootloader.

Cờ "yêu cầu nạp" khi app nhận `BOOT_LOAD`: ghi magic vào RAM/backup register rồi reset.

### Lưu đồ nạp firmware

```
TOOL                                   HYD_ECU
 | Request SW ID ---------------------->|  (đọc version hiện tại)
 | DM14 BOOT_LOAD --------------------->|  app: DM15 PROCEED, reset
 |<---- Address Claimed + FW_STATUS(BOOTLOADER)
 | FW_IMG_INFO (size, CRC-32) --------->|
 | DM14 ERASE (0x08010000) ------------>|
 |<---- DM15 PROCEED / BUSY ------------|  xóa sector 3 và 4
 |<---- DM15 OPERATION_COMPLETED -------|
 | DM14 OPERATION_COMPLETED ----------->|
 | lặp cho từng block i:                |
 |   DM14 WRITE (ptr, len) ------------>|
 |<-- DM15 PROCEED ----------------------|
 |   TP.CM RTS (DM16) ----------------->|
 |<-- TP.CM CTS (window) ----------------|
 |   TP.DT 1..n ----------------------->|
 |<-- TP.CM EndOfMsgACK -----------------|  ghi flash
 |<-- DM15 OPERATION_COMPLETED ----------|
 |   DM14 OPERATION_COMPLETED --------->|
 |<---- FW_STATUS VERIFYING ------------|  CRC-32 toàn ảnh
 |<---- FW_STATUS DONE ------------------|  ghi metadata + cờ commit
 |<---- Address Claimed (app mới), Request SW ID -> version mới
```

### Quy tắc an toàn

- Sector metadata bị xóa **trước** khi ghi ảnh mới và chỉ được ghi lại **sau** khi CRC-32 đúng. Nạp dở dang (rút cáp, mất điện) => không có metadata hợp lệ => bootloader ở lại, nạp lại được. Không bao giờ nhảy vào ảnh chưa xác nhận.
- Mỗi block phải đúng thứ tự địa chỉ (con trỏ kế tiếp); sai thứ tự -> DM15 FAILED, lỗi 6.
- Lưu ý F407: **xóa flash làm CPU đứng** (chạy code từ flash). Sector 64 KB mất cỡ vài trăm ms, sector lớn có thể ~1-2 s (xem datasheet). Bootloader gửi DM15 PROCEED/BUSY **trước** khi xóa và COMPLETED sau khi xong; tool chờ tối đa ~5 s. Trong lúc xóa, bxCAN vẫn tự ACK frame nhưng FIFO có thể tràn, nên tool không được gửi gì khác lúc này.
- CRC-32: dùng bản chuẩn IEEE (giống `zlib.crc32` của Python), cài đặt bằng phần mềm. **Không dùng thẳng CRC phần cứng của STM32** vì khác thuật toán (không đảo bit).
- Phase sau: seed/key (DM15 trả seed, tool trả key trong DM14) để mô phỏng "mở khóa"; dual-slot để không bao giờ mất app.

### Ước lượng thời gian (để người xem thấy trực quan)

Một frame 29-bit 8 byte ~ 0.55..0.65 ms ở 250 kbps. Ảnh 32 KB, block 216 B => 152 block. Mỗi block khoảng 36 frame (~22 ms trên bus) cộng độ trễ USB-CAN và ghi flash => ước lượng 10 s. Block 1784 B => 19 block => vài giây. Ghi con số đo thực tế vào bảng so sánh khi demo.

---

## 7. CAN matrix (bản máy đọc được: `J1939_Diag_FW_Demo.dbc`)

Cấu trúc ID 29-bit: `Priority(3) | R(1) | DP(1) | PF(8) | PS(8) | SA(8)`. Với PDU1 (PF < 0xF0) PS = địa chỉ đích (DA); với PDU2 (PF >= 0xF0) PS là phần của PGN.

### 7.1 Quản lý mạng và yêu cầu

| Message | CAN ID | Pri | PGN | DA | SA | DLC | Chu kỳ | Tx -> Rx |
|---|---|---|---|---|---|---|---|---|
| ADDR_CLAIM_ENG | 0x18EEFF00 | 6 | 0xEE00 | 0xFF | 0x00 | 8 | boot | ENG -> all |
| ADDR_CLAIM_HYD | 0x18EEFF80 | 6 | 0xEE00 | 0xFF | 0x80 | 8 | boot/reset | HYD -> all |
| ADDR_CLAIM_CLU | 0x18EEFF17 | 6 | 0xEE00 | 0xFF | 0x17 | 8 | boot | CLUSTER -> all |
| ADDR_CLAIM_TOOL | 0x18EEFFF9 | 6 | 0xEE00 | 0xFF | 0xF9 | 8 | boot | TOOL -> all |
| REQ_TOOL_to_ENG | 0x18EA00F9 | 6 | 0xEA00 | 0x00 | 0xF9 | 3 | event | TOOL -> ENG |
| REQ_TOOL_to_HYD | 0x18EA80F9 | 6 | 0xEA00 | 0x80 | 0xF9 | 3 | event | TOOL -> HYD |
| REQ_TOOL_to_CLU | 0x18EA17F9 | 6 | 0xEA00 | 0x17 | 0xF9 | 3 | event | TOOL -> CLUSTER |
| REQ_TOOL_GLOBAL | 0x18EAFFF9 | 6 | 0xEA00 | 0xFF | 0xF9 | 3 | event | TOOL -> all |
| ACK_ENG | 0x18E8FF00 | 6 | 0xE800 | 0xFF | 0x00 | 8 | event | ENG -> TOOL |
| ACK_HYD | 0x18E8FF80 | 6 | 0xE800 | 0xFF | 0x80 | 8 | event | HYD -> TOOL |
| ACK_CLU | 0x18E8FF17 | 6 | 0xE800 | 0xFF | 0x17 | 8 | event | CLUSTER -> TOOL |

### 7.2 Chẩn đoán và dữ liệu vận hành

| Message | CAN ID | Pri | PGN | SA | DLC | Chu kỳ | Tx -> Rx |
|---|---|---|---|---|---|---|---|
| DM1_ENG | 0x18FECA00 | 6 | 0xFECA | 0x00 | 8 (1 DTC) / BAM | 1 s + event | ENG -> CLUSTER, TOOL |
| DM1_HYD | 0x18FECA80 | 6 | 0xFECA | 0x80 | 8 (1 DTC) / BAM | 1 s + event | HYD -> CLUSTER, TOOL |
| DM2_ENG | 0x18FECB00 | 6 | 0xFECB | 0x00 | 8 / TP | request | ENG -> TOOL |
| DM2_HYD | 0x18FECB80 | 6 | 0xFECB | 0x80 | 8 / TP | request | HYD -> TOOL |
| EEC1_ENG | 0x0CF00400 | 3 | 0xF004 | 0x00 | 8 | 20 ms | ENG -> HYD, CLUSTER, TOOL |
| ET1_ENG | 0x18FEEE00 | 6 | 0xFEEE | 0x00 | 8 | 1 s | ENG -> CLUSTER, TOOL |
| HYD_DATA | 0x18FF3080 | 6 | 0xFF30 | 0x80 | 8 | 50 ms | HYD -> CLUSTER, TOOL |
| HYD_FW_STATUS | 0x18FF3180 | 6 | 0xFF31 | 0x80 | 8 | 100 ms | HYD -> TOOL, CLUSTER |
| DEMO_FAULT_CMD | 0x18FF01F9 | 6 | 0xFF01 | 0xF9 | 8 | event | TOOL -> ENG, HYD |
| FW_IMG_INFO | 0x18FF50F9 | 6 | 0xFF50 | 0xF9 | 8 | event | TOOL -> HYD |

`DEMO_FAULT_CMD` và `FW_IMG_INFO` là message riêng của demo (Proprietary B), tool thật không có.

### 7.3 Truy cập bộ nhớ (DM14 / DM15)

| Message | CAN ID | Pri | PGN | DA | SA | DLC | Tx -> Rx |
|---|---|---|---|---|---|---|---|
| DM14_TOOL_to_ENG | 0x1CD900F9 | 7 | 0xD900 | 0x00 | 0xF9 | 8 | TOOL -> ENG |
| DM14_TOOL_to_HYD | 0x1CD980F9 | 7 | 0xD900 | 0x80 | 0xF9 | 8 | TOOL -> HYD |
| DM15_ENG_to_TOOL | 0x18D8F900 | 6 | 0xD800 | 0xF9 | 0x00 | 8 | ENG -> TOOL |
| DM15_HYD_to_TOOL | 0x18D8F980 | 6 | 0xD800 | 0xF9 | 0x80 | 8 | HYD -> TOOL |

DM16 không có ID riêng: nó là dữ liệu bên trong phiên TP bên dưới (PGN = 0xD700, trong TP.CM byte 5..7 = `00 D7 00`).

### 7.4 Transport Protocol (Pri 7)

| Message | CAN ID | Vai trò |
|---|---|---|
| TP_CM_TOOL_to_ENG | 0x1CEC00F9 | RTS/Abort khi TOOL gửi; CTS/EOM/Abort khi TOOL nhận |
| TP_CM_ENG_to_TOOL | 0x1CECF900 | RTS (ENG gửi DM16/DM2/SW ID); CTS/EOM khi ENG nhận |
| TP_CM_TOOL_to_HYD | 0x1CEC80F9 | RTS firmware block (DM16) |
| TP_CM_HYD_to_TOOL | 0x1CECF980 | CTS/EOM firmware; RTS khi đọc lại |
| TP_DT_TOOL_to_ENG | 0x1CEB00F9 | Dữ liệu |
| TP_DT_ENG_to_TOOL | 0x1CEBF900 | Dữ liệu log, DM2 |
| TP_DT_TOOL_to_HYD | 0x1CEB80F9 | **Dữ liệu firmware** |
| TP_DT_HYD_to_TOOL | 0x1CEBF980 | Dữ liệu đọc lại |
| TP_CM_BAM_ENG / HYD / CLU | 0x1CECFF00 / 0x1CECFF80 / 0x1CECFF17 | BAM (DA 0xFF) |
| TP_DT_BAM_ENG / HYD / CLU | 0x1CEBFF00 / 0x1CEBFF80 / 0x1CEBFF17 | Gói dữ liệu BAM, cách 50..200 ms |

TP.CM byte 0: 16 RTS, 17 CTS, 19 EndOfMsgACK, 32 BAM, 255 Abort. RTS/BAM: byte 1..2 = tổng byte, byte 3 = tổng gói, byte 4 = (RTS) max gói mỗi CTS, byte 5..7 = PGN. CTS: byte 1 = số gói được gửi, byte 2 = gói kế tiếp. TP.DT: byte 0 = số thứ tự, byte 1..7 = dữ liệu (pad 0xFF).

Timer: T1 = 750 ms (receiver, giữa 2 DT), T2 = 1250 ms (receiver, sau CTS chờ DT), T3 = 1250 ms (sender, chờ CTS/ACK), T4 = 1050 ms (sender, sau CTS(0)).
Abort reason: 1 đang có phiên khác, 2 thiếu tài nguyên, 3 timeout, 4 CTS khi đang truyền DT, 5 quá số lần gửi lại, 6 DT ngoài dự kiến, 7 sai thứ tự, 8 trùng thứ tự, 9 vượt 1785 byte, 250 lỗi khác.

---

## 8. Kịch bản demo

| # | Kịch bản | Thao tác | Quan sát được |
|---|---|---|---|
| D1 | Khởi động | Bật nguồn | 3 Address Claimed, tool liệt kê ECU; EEC1/ET1/HYD_DATA chạy, cluster hiện số liệu |
| D2 | 1 lỗi | Inject SPN 110 / FMI 0 vào ENG | DM1 1 frame, đèn Amber, cluster hiện DTC |
| D3 | 2 lỗi -> BAM | Inject thêm SPN 100 / FMI 1 | DM1 chuyển thành **BAM** (10 byte, 2 gói), cluster vẫn đọc được đủ 2 lỗi |
| D4 | Hỏi đích danh / global | Request SW ID tới HYD, rồi Request global | Đích danh: **RTS/CTS**. Global: **3 BAM** từ ENG, HYD, CLUSTER |
| D5 | Xóa lỗi | Request DM11 tới ENG | ACK dương, DM1 trống, DM2 hiện lỗi cũ với OC; lỗi dai quay lại sau ~3 s |
| D6 | Đọc log | DM14 READ 128 object (1 KB) từ ENG | **RTS/CTS** ECU -> Tool, 147 gói; đổi cửa sổ CTS 4 / 16 / không giới hạn để so thời gian |
| D7 | Nạp firmware | Nạp HYD từ v1.0.0 lên v1.1.0 | Thanh tiến độ, LED đổi kiểu nháy, Software ID đổi version |
| D8 | Mất gói khi nạp | Tool cố ý bỏ DT số 12 | Receiver xin lại bằng CTS, gói được gửi lại, nạp vẫn thành công |
| D9 | CRC sai | Tool gửi ảnh hỏng 1 byte | VERIFYING -> FAILED, **không** ghi metadata, bootloader ở lại, nạp lại bình thường |
| D10 | Rút cáp giữa chừng | Ngắt nguồn HYD lúc đang ghi | Khởi động lại vào bootloader (không có app hợp lệ), nạp lại được |
| D11 | Timeout | Tool ngừng gửi giữa chừng | HYD hết T1 (750 ms) và Abort reason 3 |
| D12 | Tải bus | Bật thêm tool đọc log song song với nạp | Dữ liệu ưu tiên cao (EEC1) vẫn qua, TP chậm hơn nhưng hoàn thành |

---

## 9. Cấu trúc repo đề xuất

```
j1939-diag-fw-demo/
  docs/             Architecture_v0.2.md, J1939_Diag_FW_Demo.dbc
  common/           can_drv, j1939_core, j1939_tp, j1939_diag, j1939_dm14, crc32
  node_eng_f407/    CubeIDE project (eng_sim)
  node_hyd_bootloader_f407/  CubeIDE project (bootloader, 0x08000000)
  node_hyd_app_f407/         CubeIDE project (app, 0x08010000, VTOR offset)
  node_cluster_f103/ CubeIDE project (cluster_ui)
  tool/             python: tp.py, dm14.py, dashboard, firmware wizard
  images/           hyd_v1.0.0.bin, hyd_v1.1.0.bin
```

---

## 10. Lộ trình triển khai

1. **CAN bring-up** 250k: loopback, rồi 1 frame, thấy trên PC với DBC.
2. `j1939_core`: Address Claimed + Request/ACK. Kiểm tra bằng tab ECU list.
3. Dữ liệu vận hành: EEC1, ET1, HYD_DATA, DM1 1 frame; cluster hiển thị.
4. `j1939_tp`: BAM (DM1 2+ lỗi, SW ID global) rồi RTS/CTS (SW ID đích danh, DM2).
5. DTC manager đầy đủ (DM2, DM3, DM11, OC, lỗi dai).
6. DM14/DM15/DM16 đọc log RAM của ENG (RTS/CTS chiều ECU -> Tool).
7. Bootloader HYD: nạp RAM giả lập trước (chưa ghi flash), rồi ghi flash thật + metadata + nhảy app.
8. Chèn lỗi (D8..D12), dashboard hoàn thiện, đo thời gian.
9. Mở rộng: seed/key, dual-slot, ETP, hai bus + gateway.

---

## 11. Giả định cần bạn xác nhận

- Board F407 là Discovery hay board tự chế; IDE là CubeIDE hay Keil; USB-CAN loại nào (chọn interface python-can); transceiver 3.3 V hay 5 V.
- Flash F407 của bạn là 1 MB (F407VG) hay 512 KB (F407VE)? Bản đồ flash mục 6 giả định 1 MB; với 512 KB vẫn dùng được nhưng cần kiểm lại sector 4.
- Một phiên TP TX và một phiên RX tại một thời điểm cho mỗi node (đơn giản hóa).

## 12. Mức độ chắc chắn và rủi ro

- **DM14/DM15/DM16**: bố cục byte lấy từ mã nguồn của python-can-j1939 (đã đọc). Giá trị số của Command (0..7) và Status (0, 1, 4, 5) mình ghi theo trí nhớ về J1939-73, mã nguồn đã mở không liệt kê. Việc "1 object = 8 byte" và mã lỗi DM15 là **định nghĩa riêng của demo**. Vì cả 4 node đều do bạn viết nên chỉ cần nhất quán; nếu sau này muốn tương thích với tool/ECU thật, cần đối chiếu bản J1939-73 chính thức (có phí).
- Mã Abort 4..9 và 250, các SPN/FMI thông dụng đã chọn theo kiến thức J1939 chung; nên đối chiếu khi cần độ chính xác tuyệt đối.
- SPN 520192 (áp suất bơm thủy lực) nằm trong dải OEM tự định nghĩa; không phải SPN chuẩn.
- Quy ước "đích danh = RTS/CTS, global = BAM" là cách chọn của demo, phù hợp tinh thần J1939-21 nhưng bản chuẩn có thể cho phép linh hoạt hơn.
- Rủi ro kỹ thuật lớn nhất: xóa flash làm đứng CPU (mục 6) và độ trễ của USB-CAN phía PC khi làm TP; nên đo sớm ở bước 6.

## 13. Tài liệu tham khảo

- python-can-j1939 (DM14 server, memory access): https://python-can-j1939.readthedocs.io/en/latest/_modules/j1939/Dm14Server.html
- CSS Electronics, J1939-73 DM1 explained: https://www.csselectronics.com/pages/j1939-73-dm1-diagnostic-message-dtc
