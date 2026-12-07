/*
 * j1939_pgn.h - Hằng số PGN, địa chỉ, độ ưu tiên của project.
 *
 * Mọi con số ở đây phải khớp với docs/J1939_Diag_FW_Demo.dbc.
 * Khi cần sửa: sửa DBC trước, rồi sửa file này.
 */
#ifndef J1939_PGN_H
#define J1939_PGN_H

/* ---- Địa chỉ đặc biệt ---- */
#define J1939_ADDR_GLOBAL   0xFFu   /* broadcast  */
#define J1939_ADDR_NULL     0xFEu   /* chưa có địa chỉ */

/* ---- Địa chỉ (Source Address) của 4 node trong demo ---- */
#define J1939_SA_ENG        0x00u   /* F407 #1  - ECU động cơ giả lập */
#define J1939_SA_HYD        0x80u   /* F407 #2  - ECU thủy lực + bootloader */
#define J1939_SA_CLUSTER    0x17u   /* F103     - đồng hồ */
#define J1939_SA_TOOL       0xF9u   /* PC       - tool chẩn đoán */

/* ---- Độ ưu tiên (số nhỏ = ưu tiên cao) ---- */
#define J1939_PRIO_EEC1     3u
#define J1939_PRIO_DEFAULT  6u
#define J1939_PRIO_TP       7u      /* TP.CM, TP.DT, DM14, DM16 */

/* ---- PGN (PDU1 thì byte thấp = 0, DA được điền khi tạo ID) ---- */
#define J1939_PGN_ADDRESS_CLAIMED  0x00EE00u
#define J1939_PGN_REQUEST          0x00EA00u
#define J1939_PGN_ACK              0x00E800u
#define J1939_PGN_TP_CM            0x00EC00u
#define J1939_PGN_TP_DT            0x00EB00u
#define J1939_PGN_DM14             0x00D900u
#define J1939_PGN_DM15             0x00D800u
#define J1939_PGN_DM16             0x00D700u

#define J1939_PGN_EEC1             0x00F004u   /* PDU2 */
#define J1939_PGN_ET1              0x00FEEEu
#define J1939_PGN_DM1              0x00FECAu
#define J1939_PGN_DM2              0x00FECBu
#define J1939_PGN_DM3              0x00FECCu
#define J1939_PGN_DM11             0x00FED3u
#define J1939_PGN_SOFTWARE_ID      0x00FEDAu
#define J1939_PGN_COMPONENT_ID     0x00FEEBu

/* PGN riêng của demo (Proprietary B) */
#define J1939_PGN_DEMO_FAULT_CMD   0x00FF01u
#define J1939_PGN_HYD_DATA         0x00FF30u
#define J1939_PGN_HYD_FW_STATUS    0x00FF31u
#define J1939_PGN_FW_IMG_INFO      0x00FF50u

#endif /* J1939_PGN_H */
