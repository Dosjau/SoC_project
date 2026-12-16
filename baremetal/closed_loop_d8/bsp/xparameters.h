/* xparameters.h - the PS settings Vitis would generate from fcs_arty_d8.hwh.
 * Shared by the PYNQ-Z1 and the Arty Z7-20 (same clocks, DDR, UART0 and SD0 pins).
 * AI-assisted (Claude). */
#ifndef XPARAMETERS_H
#define XPARAMETERS_H

#define XPAR_CPU_ID 0U
#define XPAR_CPU_CORTEXA9_0_CPU_CLK_FREQ_HZ  650000000U
#define XPAR_PS7_CORTEXA9_0_CPU_CLK_FREQ_HZ  650000000U

#include "xparameters_ps.h"

#define STDIN_BASEADDRESS  0xE0000000U
#define STDOUT_BASEADDRESS 0xE0000000U

#define XPAR_PS7_DDR_0_S_AXI_BASEADDR 0x00100000U
#define XPAR_PS7_DDR_0_S_AXI_HIGHADDR 0x1FFFFFFFU

#define XPAR_XUARTPS_NUM_INSTANCES        1U
#define XPAR_XUARTPS_0_DEVICE_ID          0U
#undef  XPAR_XUARTPS_0_BASEADDR
#define XPAR_XUARTPS_0_BASEADDR           0xE0000000U
#define XPAR_XUARTPS_0_UART_CLK_FREQ_HZ   100000000U

#define XPAR_XDCFG_NUM_INSTANCES 1U
#define XPAR_XDCFG_0_DEVICE_ID   0U
#undef  XPAR_XDCFG_0_BASEADDR
#define XPAR_XDCFG_0_BASEADDR    0xF8007000U

#define XPAR_PS7_SD_0_S_AXI_BASEADDR    0xE0100000U
#define XPAR_XSDPS_NUM_INSTANCES        1U
#define XPAR_XSDPS_0_DEVICE_ID          0U
#undef  XPAR_XSDPS_0_BASEADDR
#define XPAR_XSDPS_0_BASEADDR           0xE0100000U
#define XPAR_XSDPS_0_SDIO_CLK_FREQ_HZ   50000000U
#define XPAR_XSDPS_0_HAS_CD             0U   /* do not depend on the card-detect pin */
#define XPAR_XSDPS_0_HAS_WP             0U
#define XPAR_XSDPS_0_BUS_WIDTH          0U
#define XPAR_XSDPS_0_MIO_BANK           0U
#define XPAR_XSDPS_0_HAS_EMIO           0U
#define XPAR_XSDPS_0_SLOT_TYPE          0U
#define XPAR_XSDPS_0_IS_CACHE_COHERENT  0U

/* xilffs: plain FAT16/FAT32 with 8.3 file names on the SD card */
#define FILE_SYSTEM_INTERFACE_SD
#define FILE_SYSTEM_USE_STRFUNC 0
#define FILE_SYSTEM_SET_FS_RPATH 0
#define FILE_SYSTEM_NUM_LOGIC_VOL 2
#endif
