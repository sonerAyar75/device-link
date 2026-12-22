/**
 * @file comm_cdc.h
 * @brief Adapter: connects a USB CDC (virtual COM port) device to a comm_t. The PC sees an ordinary COM port, so the
 *        protocol and every PC program stay the same; only the transport changes.
 *
 * Portable: it does not include any USB stack. The board implements a small port (connected / busy / send) on top of
 * its USB library (e.g. ST's USBD_CDC: CDC_Transmit_FS) and calls comm_cdc_on_receive() from the receive callback.
 *
 * @verbatim
   USB OUT packet (ISR) ─► comm_cdc_on_receive ─► rx ring ─► comm_cdc_poll ─► comm_feed
   comm reply ─► io.write ─► tx ring ─► comm_cdc_poll ─► port.send (≤ COMM_CDC_PACKET bytes at a time)
 @endverbatim
 *
 * Threading: comm_cdc_on_receive() runs in the USB interrupt (single producer of the rx ring); everything else runs in
 * the main loop.
 *
 * With ST's USB device library:
 * @code{.c}
 * extern USBD_HandleTypeDef hUsbDeviceFS;
 * static bool usb_connected(void *ctx) { (void)ctx; return hUsbDeviceFS.dev_state == USBD_STATE_CONFIGURED; }
 * static bool usb_busy(void *ctx)
 * {
 *     (void)ctx;
 *     const USBD_CDC_HandleTypeDef *cdc = hUsbDeviceFS.pClassData;
 *     return cdc != NULL && cdc->TxState != 0u;
 * }
 * static bool usb_send(void *ctx, const uint8_t *data, uint16_t len)
 * {
 *     (void)ctx;
 *     return CDC_Transmit_FS((uint8_t *)data, len) == USBD_OK;
 * }
 * static const cdc_port_t port = { NULL, usb_connected, usb_busy, usb_send };
 *
 * // in CDC_Receive_FS():  comm_cdc_on_receive(&adapter, Buf, *Len);
 * @endcode
 */
#ifndef COMM_CDC_H
#define COMM_CDC_H

#include <stdbool.h>
#include <stdint.h>

#include "comm/comm.h"
#include "ringbuf/ringbuf.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @addtogroup comm_cdc
 *  @{
 */

/** Bytes per IN transfer. One less than the full-speed packet size (64): a full packet would need a zero-length
 *  packet after it before some hosts hand the data to the application. */
#define COMM_CDC_PACKET 63u

/** Receive ring size in bytes (a power of two). */
#define COMM_CDC_RX_SIZE 256u
/** Transmit ring size in bytes (a power of two). It must hold a whole frame of 7 + COMM_MAX_PAYLOAD bytes, which is why
 *  this adapter allows a COMM_MAX_PAYLOAD of at most 249. */
#define COMM_CDC_TX_SIZE 256u

/** What the adapter needs from the USB stack (implemented by the board). */
typedef struct {
    /** Passed back to every callback. */
    void *ctx;
    /** The host has configured the device (enumeration finished). */
    bool (*connected)(void *ctx);
    /** The previous transfer has not finished yet; its buffer must not be touched. */
    bool (*busy)(void *ctx);
    /** Starts an IN transfer of len bytes from data. The buffer stays untouched until busy() returns false.
     *  Returns false when the stack refused; the adapter tries again at the next poll. */
    bool (*send)(void *ctx, const uint8_t *data, uint16_t len);
} cdc_port_t;

/** One USB CDC link. Allocate statically; only rx_dropped and io are meant for the outside. */
typedef struct {
    cdc_port_t port;                   /**< the USB stack */
    comm_t *comm;                      /**< the protocol engine; NULL until comm_cdc_bind() has finished */
    uint32_t (*millis)(void);          /**< time base, for example HAL_GetTick */
    ringbuf_t rx;                      /**< received bytes: USB interrupt → main loop */
    ringbuf_t tx;                      /**< replies waiting for the USB stack (main loop only) */
    uint8_t rx_mem[COMM_CDC_RX_SIZE];  /**< storage of rx */
    uint8_t tx_mem[COMM_CDC_TX_SIZE];  /**< storage of tx */
    uint8_t packet[COMM_CDC_PACKET];   /**< the transfer in progress; the USB stack reads from it */
    uint16_t pending;                  /**< bytes in packet[] not yet accepted by port.send */
    volatile uint32_t rx_dropped;      /**< received bytes lost because the rx ring was full */
    comm_io_t io;                      /**< pass &adapter.io to comm_init */
} comm_cdc_t;

/**
 * Prepares the adapter. Call BEFORE comm_init(&comm, &a->io, …) and before the USB stack starts.
 * @param a       The adapter.
 * @param port    The USB stack; copied. All three functions are required.
 * @param comm    The protocol engine this link feeds.
 * @param millis  Millisecond time base.
 * @return false when the port is incomplete or an argument is NULL.
 */
bool comm_cdc_bind(comm_cdc_t *a, const cdc_port_t *port, comm_t *comm, uint32_t (*millis)(void));

/**
 * Queues received bytes. Call from the USB receive callback (interrupt).
 * @param a     The adapter.
 * @param data  Received bytes; copied.
 * @param len   Number of bytes. What does not fit is counted in rx_dropped.
 */
void comm_cdc_on_receive(comm_cdc_t *a, const uint8_t *data, uint32_t len);

/**
 * Main loop work: received bytes → comm, comm's watchdog, then queued replies → USB. Never blocks.
 * @param a  The adapter.
 */
void comm_cdc_poll(comm_cdc_t *a);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* COMM_CDC_H */
