/* SPDX-License-Identifier: Apache-2.0 */
#ifndef M5STICKS3_IR_H
#define M5STICKS3_IR_H

#include <stdbool.h>
#include <stdint.h>

/*
 * IR (NEC) transmit + receive, gated behind CONFIG_APP_IR. When the option is
 * off these functions are not declared and the source is not compiled, so the
 * default build is unchanged. The legacy transport uses LEDC/GPIO; the
 * optional APP_IR_RMT profile uses pulse_io on G46/G42.
 */
#ifdef CONFIG_APP_IR

/* Bring up the selected IR transport. 0 on success. */
int ir_init(void);

/* True once ir_init() has succeeded and IR is usable. */
bool ir_ready(void);

/* Transmit one NEC frame using the selected transport (blocking). */
void ir_tx_nec(uint8_t addr, uint8_t cmd);

/* Transmit the fixed demo NEC frame used by the IR page. */
void ir_tx_test(void);

/* Number of NEC frames transmitted so far (for the UI). */
uint32_t ir_tx_count(void);

/* Last NEC frame decoded by RX; returns false if nothing has been decoded. */
bool ir_rx_last(uint8_t *addr, uint8_t *cmd);

/* Number of NEC frames decoded by RX so far (for the UI). */
uint32_t ir_rx_count(void);

/*
 * RX activity: GPIO edges or transitions in captured RMT symbols, including
 * protocols the NEC decoder does not recognise. Idle-only captures add zero.
 */
uint32_t ir_rx_edges(void);

#endif /* CONFIG_APP_IR */

#endif /* M5STICKS3_IR_H */
