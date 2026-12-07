# J1939 Diag + Firmware Update over CAN

Mini hệ chẩn đoán máy công trình và nạp firmware qua CAN bus (SAE J1939), chạy trên STM32F407 Discovery. Mô phỏng thu nhỏ một chiếc máy đào gồm 3 ECU và 1 tool chẩn đoán trên PC, để **nhìn thấy** BAM và RTS/CTS được dùng vào việc thật.

![platform](https://img.shields.io/badge/MCU-STM32F407%20%7C%20STM32F103-blue)
![bus](https://img.shields.io/badge/CAN-2.0B%2029--bit%20%40%20250%20kbps-green)
![protocol](https://img.shields.io/badge/protocol-SAE%20J1939-orange)
![status](https://img.shields.io/badge/status-in%20progress-yellow)

## Mục lục

- [Tính năng](#tính-năng)
- [Kiến trúc hệ thống](#kiến-trúc-hệ-thống)
- [Phần cứng cần có](#phần-cứng-cần-có)
- [Cấu trúc thư mục](#cấu-trúc-thư-mục)
- [Bắt đầu nhanh](#bắt-đầu-nhanh)
- [Tiến độ](#tiến-độ)
- [Tài liệu](#tài-liệu)
- [Quy ước làm việc với Git](#quy-ước-làm-việc-với-git)
- [Giới hạn đã biết](#giới-hạn-đã-biết)
- [Giấy phép](#giấy-phép)
- [Tác giả](#tác-giả)

## Tính năng

| Chức năng | Message | Transport |
|---|---|---|
| Báo 1 lỗi (DTC) | DM1 | 1 frame |
| Báo 2+ lỗi | DM1 | BAM (broadcast) |
| Đọc lỗi cũ, SW ID, Component ID (hỏi đích danh) | DM2 / SW ID / Component ID | RTS/CTS, ECU → Tool |
| Hỏi toàn bus | Request global | Mỗi ECU trả lời bằng BAM |
| Đọc log RAM của ECU | DM14 (read) + DM16 | RTS/CTS, ECU → Tool |
| Nạp firmware | DM14 (erase/write) + DM15 + DM16 | RTS/CTS, Tool → ECU |

Ngoài phạm vi (để mở rộng sau): hai bus + gateway, ETP (> 1785 byte), tranh chấp địa chỉ, ký/mã hóa firmware, dual-bank.

## Kiến trúc hệ thống

```
                 CAN bus 250 kbps (CAN_H / CAN_L)
 120R ---+------------+------------+------------+--- 120R
         |            |            |            |
      [XCVR]       [XCVR]       [XCVR]      [USB-CAN]
         |            |            |            |
   STM32F407 #1   STM32F407 #2   STM32F103     PC tool
     ENG_ECU        HYD_ECU       CLUSTER     DIAG_TOOL
    SA = 0x00      SA = 0x80     SA = 0x17    SA = 0xF9
```

| Node | Board | SA | Vai trò |
|---|---|---|---|
| ENG_ECU | F407 #1 | 0x00 | Động cơ giả lập: EEC1, ET1, DTC manager, DM1/DM2/DM11/DM3, đọc RAM qua DM14 |
| HYD_ECU | F407 #2 | 0x80 | Thủy lực + bootloader, là board được nạp firmware |
| CLUSTER | F103 | 0x17 | Đồng hồ: nghe DM1 (1 frame và BAM), hiển thị đèn và DTC |
| DIAG_TOOL | PC + USB-CAN | 0xF9 | Monitor, đọc DTC, đọc log, wizard nạp firmware |

Phần mềm firmware xếp lớp, mỗi lớp chỉ gọi xuống lớp dưới:

```
app_*  ->  j1939_diag / j1939_dm14  ->  j1939_tp  ->  j1939_core  ->  can_drv  ->  HAL
```

Chi tiết: [`docs/Architecture_v0.2.md`](docs/Architecture_v0.2.md).

## Phần cứng cần có

- 1 đến 2 board STM32F407 Discovery (STM32F407G-DISC1), thêm 1 board STM32F103 cho Cluster (giai đoạn sau)
- Transceiver CAN 3.3 V (ví dụ SN65HVD230, TJA1051T/3), mỗi MCU một cái
- USB-CAN cho PC (gs_usb/candleLight, PCAN, CANable...)
- 2 điện trở 120 Ω ở hai đầu bus (đo CAN_H – CAN_L khi tắt nguồn phải ~60 Ω), chung GND

Chân CAN1 trên F407 Discovery: **PD0 = RX, PD1 = TX** (AF9). Không dùng PB9 (nối I2C codec âm thanh) và PA11/PA12 (USB OTG). Hãy đối chiếu sơ đồ nguyên lý (UM1472) của bản board bạn có.

## Cấu trúc thư mục

```
j1939-diag-fw-demo/
  common/    Code thuần, KHÔNG include HAL. Test được trên PC bằng gcc.
  port/      Nơi duy nhất dùng HAL (driver CAN, log ITM/SWO)
  apps/      Lớp ứng dụng (hiện mỗi step một file, sau này mỗi node một file)
  tests/     Unit test trên PC
  docs/      Architecture, DBC, Coding guide
  cubeide/   Các project STM32CubeIDE (Cube sinh ra Core/, Drivers/ ở đây)
  tool/      Tool PC bằng Python (kế hoạch)
```

Quy tắc phụ thuộc (quan trọng nhất của kiến trúc):

```
apps/ ──► common/ ◄── tests/ (PC)
  │
  ▼
port/ ──► HAL (ST)
```

`common/` không bao giờ include HAL, `port/` là lớp phiên dịch giữa HAL và `can_frame_t`, `apps/` được gọi cả hai.

## Bắt đầu nhanh

### 1. Clone

```bash
git clone <URL-repo-cua-ban> j1939-diag-fw-demo
cd j1939-diag-fw-demo
```

Đặt repo ở đường dẫn không có dấu cách hoặc tiếng Việt có dấu (ví dụ `C:\dev\j1939-diag-fw-demo`).

### 2. Chạy unit test trên PC (không cần board)

Yêu cầu: `gcc` và `make`.

```bash
cd tests
make test
```

### 3. Build và chạy trên board

1. Tạo project CubeIDE `node_eng_f407` trong `cubeide/` và cấu hình `.ioc` theo mục 3 của [`docs/CODING_GUIDE.md`](docs/CODING_GUIDE.md).
2. Link các thư mục `common/`, `port/`, `apps/` vào project (mục 2 của guide).
3. Gắn `app_step1` hoặc `app_step2` vào các khối `USER CODE` của `main.c` (mục 4.2 của guide).
4. Build, Debug, mở **SWV ITM Data Console** (Core Clock = 168 MHz) để xem log.

### 4. Xem frame trên PC

Dùng SavvyCAN hoặc tool đi kèm USB-CAN, đặt tốc độ **250000**, nạp `docs/J1939_Diag_FW_Demo.dbc` để giải mã tín hiệu.

## Tiến độ

| Bước | Nội dung | Trạng thái |
|---|---|---|
| 0 | Tạo project, cấu hình `.ioc` | Có tài liệu |
| 1 | Driver CAN: gửi và nhận frame | Code xong, **chờ xác nhận trên phần cứng** |
| 2 | Mã hóa/giải mã CAN ID J1939 | Code và test PC xong, **chờ xác nhận trên phần cứng** |
| 3 | Address Claimed + Request/ACK | Kế hoạch |
| 4 | Bộ lập lịch + ECU động cơ giả lập (EEC1, ET1) | Kế hoạch |
| 5 | DTC manager + DM1 một frame | Kế hoạch |
| 6 | TP: BAM | Kế hoạch |
| 7 | TP: RTS/CTS | Kế hoạch |
| 8 | Trả Request bằng TP (SW ID, DM2), DM11/DM3 | Kế hoạch |
| 9 | DM14/DM15/DM16: đọc log RAM của ENG | Kế hoạch |
| 10 | Bootloader + nạp firmware cho HYD | Kế hoạch |
| 11 | Tool PC (Python) | Kế hoạch |
| 12 | Cluster trên F103 | Kế hoạch |

Mỗi bước kết thúc bằng mục **"Xong khi"** trong guide. Chưa đạt thì chưa sang bước sau.

## Tài liệu

| File | Nội dung |
|---|---|
| [`docs/Architecture_v0.2.md`](docs/Architecture_v0.2.md) | Kiến trúc hệ thống, CAN matrix, bootloader, kịch bản demo |
| [`docs/CODING_GUIDE.md`](docs/CODING_GUIDE.md) | Hướng dẫn từng bước: làm gì, làm thế nào, tại sao |
| [`docs/J1939_Diag_FW_Demo.dbc`](docs/J1939_Diag_FW_Demo.dbc) | DBC 39 message, nạp vào SavvyCAN hoặc cantools |

## Quy ước làm việc với Git

- **Mỗi bước một commit**, ví dụ `step1-can-driver`, `step2-j1939-id`. Bước sau hỏng thì quay lại được.
- Chỉ viết code của bạn trong các khối `USER CODE BEGIN ... END` của file do Cube sinh ra, nếu không sẽ mất code khi Generate Code lại.
- Commit file `.ioc`, `.project`, `.cproject`. Không commit thư mục build (`Debug/`, `Release/`).
- Đặt mã hóa file là UTF-8 (Window > Preferences > General > Workspace > Text file encoding).

## Giới hạn đã biết

- Chưa kiểm tra trên phần cứng thật: các bước 1 và 2 đang chờ kết quả chạy board.
- DM14/DM15/DM16: bố cục byte lấy từ mã nguồn python-can-j1939. Giá trị Command, Status và mã lỗi DM15 là định nghĩa riêng của demo, chưa đối chiếu với bản J1939-73 chính thức.
- SPN 520192 (áp suất bơm thủy lực) thuộc dải OEM tự định nghĩa, không phải SPN chuẩn.
- `DEMO_FAULT_CMD` và `FW_IMG_INFO` là message riêng của demo (Proprietary B).
- Rủi ro kỹ thuật lớn nhất: xóa flash làm đứng CPU trên F407 và độ trễ USB-CAN phía PC khi làm TP.

## Giấy phép

Chưa chọn giấy phép. Thêm file `LICENSE` (ví dụ MIT) trước khi công khai repo.

## Tác giả

Dang Quang Trung
