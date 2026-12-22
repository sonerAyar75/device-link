/**
 * @file comm_io.h
 * @brief The port through which the comm library reaches the outside world.
 *
 * The library owns this interface (dependency inversion): a UART driver, a USB-CDC stack or a test fake
 * implements it in an adapter. comm never includes a driver header.
 *
 * Incoming bytes are not read through this interface; the adapter pushes them with comm_feed().
 *
 * A transport for a driver of your own:
 * @code{.c}
 * static bool radio_send(void *ctx, const uint8_t *data, size_t len) { return radio_queue(ctx, data, len); }
 * static uint32_t radio_millis(void *ctx) { (void)ctx; return HAL_GetTick(); }
 * static const comm_io_t io = { &radio, radio_send, radio_millis };
 *
 * // main loop
 * uint8_t buf[32];
 * size_t n;
 * while ((n = radio_receive(&radio, buf, sizeof buf)) > 0u) comm_feed(&link, buf, n);
 * comm_poll(&link);
 * @endcode
 */
#ifndef COMM_IO_H
#define COMM_IO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** @addtogroup comm_port
 *  @{
 */

/** What comm needs from a transport. All fields are required except ctx. */
typedef struct {
    /** Passed back to every callback (for example the UART driver instance). */
    void *ctx;

    /**
     * Queues one whole frame for transmission. Must not block for long: copy into a TX buffer and return, all bytes or
     * none. The data is not valid after the call.
     * @return false if they did not fit (the whole write counts as dropped)
     */
    bool (*write)(void *ctx, const uint8_t *data, size_t len);

    /** Free-running millisecond counter (wraps at 2³²; only differences are used). */
    uint32_t (*millis)(void *ctx);
} comm_io_t;

/** @} */

#endif /* COMM_IO_H */
