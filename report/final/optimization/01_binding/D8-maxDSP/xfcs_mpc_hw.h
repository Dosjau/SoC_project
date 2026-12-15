// ==============================================================
// Vitis HLS - High-Level Synthesis from C, C++ and OpenCL v2022.1.2 (64-bit)
// Tool Version Limit: 2022.04
// Copyright 1986-2022 Xilinx, Inc. All Rights Reserved.
// ==============================================================
// CTRL
// 0x000 : Control signals
//         bit 0  - ap_start (Read/Write/COH)
//         bit 1  - ap_done (Read/COR)
//         bit 2  - ap_idle (Read)
//         bit 3  - ap_ready (Read/COR)
//         bit 7  - auto_restart (Read/Write)
//         bit 9  - interrupt (Read)
//         others - reserved
// 0x004 : Global Interrupt Enable Register
//         bit 0  - Global Interrupt Enable (Read/Write)
//         others - reserved
// 0x008 : IP Interrupt Enable Register (Read/Write)
//         bit 0 - enable ap_done interrupt (Read/Write)
//         bit 1 - enable ap_ready interrupt (Read/Write)
//         others - reserved
// 0x00c : IP Interrupt Status Register (Read/COR)
//         bit 0 - ap_done (Read/COR)
//         bit 1 - ap_ready (Read/COR)
//         others - reserved
// 0x060 : Data signal of n_joints
//         bit 31~0 - n_joints[31:0] (Read/Write)
// 0x064 : reserved
// 0x068 : Data signal of reset
//         bit 31~0 - reset[31:0] (Read/Write)
// 0x06c : reserved
// 0x010 ~
// 0x017 : Memory 'prev_init' (8 * 8b)
//         Word n : bit [ 7: 0] - prev_init[4n]
//                  bit [15: 8] - prev_init[4n+1]
//                  bit [23:16] - prev_init[4n+2]
//                  bit [31:24] - prev_init[4n+3]
// 0x018 ~
// 0x01f : Memory 'idx_out' (8 * 8b)
//         Word n : bit [ 7: 0] - idx_out[4n]
//                  bit [15: 8] - idx_out[4n+1]
//                  bit [23:16] - idx_out[4n+2]
//                  bit [31:24] - idx_out[4n+3]
// 0x020 ~
// 0x03f : Memory 'w' (5 * 32b)
//         Word n : bit [31:0] - w[n]
// 0x040 ~
// 0x05f : Memory 'cost_out' (8 * 32b)
//         Word n : bit [31:0] - cost_out[n]
// 0x100 ~
// 0x1ff : Memory 'x' (48 * 32b)
//         Word n : bit [31:0] - x[n]
// 0x200 ~
// 0x2ff : Memory 'par' (64 * 32b)
//         Word n : bit [31:0] - par[n]
// (SC = Self Clear, COR = Clear on Read, TOW = Toggle on Write, COH = Clear on Handshake)

#define XFCS_MPC_CTRL_ADDR_AP_CTRL        0x000
#define XFCS_MPC_CTRL_ADDR_GIE            0x004
#define XFCS_MPC_CTRL_ADDR_IER            0x008
#define XFCS_MPC_CTRL_ADDR_ISR            0x00c
#define XFCS_MPC_CTRL_ADDR_N_JOINTS_DATA  0x060
#define XFCS_MPC_CTRL_BITS_N_JOINTS_DATA  32
#define XFCS_MPC_CTRL_ADDR_RESET_DATA     0x068
#define XFCS_MPC_CTRL_BITS_RESET_DATA     32
#define XFCS_MPC_CTRL_ADDR_PREV_INIT_BASE 0x010
#define XFCS_MPC_CTRL_ADDR_PREV_INIT_HIGH 0x017
#define XFCS_MPC_CTRL_WIDTH_PREV_INIT     8
#define XFCS_MPC_CTRL_DEPTH_PREV_INIT     8
#define XFCS_MPC_CTRL_ADDR_IDX_OUT_BASE   0x018
#define XFCS_MPC_CTRL_ADDR_IDX_OUT_HIGH   0x01f
#define XFCS_MPC_CTRL_WIDTH_IDX_OUT       8
#define XFCS_MPC_CTRL_DEPTH_IDX_OUT       8
#define XFCS_MPC_CTRL_ADDR_W_BASE         0x020
#define XFCS_MPC_CTRL_ADDR_W_HIGH         0x03f
#define XFCS_MPC_CTRL_WIDTH_W             32
#define XFCS_MPC_CTRL_DEPTH_W             5
#define XFCS_MPC_CTRL_ADDR_COST_OUT_BASE  0x040
#define XFCS_MPC_CTRL_ADDR_COST_OUT_HIGH  0x05f
#define XFCS_MPC_CTRL_WIDTH_COST_OUT      32
#define XFCS_MPC_CTRL_DEPTH_COST_OUT      8
#define XFCS_MPC_CTRL_ADDR_X_BASE         0x100
#define XFCS_MPC_CTRL_ADDR_X_HIGH         0x1ff
#define XFCS_MPC_CTRL_WIDTH_X             32
#define XFCS_MPC_CTRL_DEPTH_X             48
#define XFCS_MPC_CTRL_ADDR_PAR_BASE       0x200
#define XFCS_MPC_CTRL_ADDR_PAR_HIGH       0x2ff
#define XFCS_MPC_CTRL_WIDTH_PAR           32
#define XFCS_MPC_CTRL_DEPTH_PAR           64

