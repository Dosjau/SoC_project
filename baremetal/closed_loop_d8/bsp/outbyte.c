#include "xparameters.h"
#include "xuartps_hw.h"
void outbyte(char c);
void outbyte(char c) { XUartPs_SendByte(STDOUT_BASEADDRESS, (u8)c); }
char inbyte(void);
char inbyte(void) { return (char)XUartPs_RecvByte(STDIN_BASEADDRESS); }
