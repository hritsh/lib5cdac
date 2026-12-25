#ifndef BT_UART_H
#define BT_UART_H
#include "btstack_uart.h"
const btstack_uart_t *bt_uart_instance(void);
void bt_uart_counters(uint64_t *in, uint64_t *out);
#endif
