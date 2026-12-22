/**
 * @file comm_cdc.c
 * @brief USB CDC ↔ comm adapter (see comm_cdc.h).
 */
#include "comm_cdc.h"

#include <stddef.h>

/**
 * comm_io_t::write: queues one frame, or drops it while no host is connected.
 * @param ctx   The adapter.
 * @param data  The frame.
 * @param len   Its length.
 * @return Whether it was queued.
 */
static bool io_write(void *ctx, const uint8_t *data, size_t len)
{
    comm_cdc_t *a = ctx;
    /* Nobody listens before enumeration (e.g. the BOOT event at power-up): drop instead of queueing stale frames. */
    if (!a->port.connected(a->port.ctx)) return false;
    if (ringbuf_free(&a->tx) < len) return false;            /* a frame is sent whole or not at all */
    return ringbuf_write(&a->tx, data, len) == len;
}

/**
 * comm_io_t::millis: the time base given to comm_cdc_bind().
 * @param ctx  The adapter.
 * @return Milliseconds; wraps.
 */
static uint32_t io_millis(void *ctx) { return ((comm_cdc_t *)ctx)->millis(); }

bool comm_cdc_bind(comm_cdc_t *a, const cdc_port_t *port, comm_t *comm, uint32_t (*millis)(void))
{
    if (!port || !port->connected || !port->busy || !port->send || !comm || !millis) return false;
    a->comm = NULL;                                          /* not ready: comm_cdc_on_receive ignores data */
    a->port = *port;
    a->millis = millis;
    a->pending = 0u;
    a->rx_dropped = 0u;
    if (!ringbuf_init(&a->rx, a->rx_mem, sizeof a->rx_mem)) return false;
    if (!ringbuf_init(&a->tx, a->tx_mem, sizeof a->tx_mem)) return false;
    a->io.ctx = a;
    a->io.write = io_write;
    a->io.millis = io_millis;
    a->comm = comm;                                          /* last: from here on the interrupt may queue bytes */
    return true;
}

void comm_cdc_on_receive(comm_cdc_t *a, const uint8_t *data, uint32_t len)
{
    if (a->comm == NULL) return;                             /* data before comm_cdc_bind finished */
    const size_t n = ringbuf_write(&a->rx, data, len);
    if (n < len) a->rx_dropped += (uint32_t)(len - n);
}

/**
 * Hands the next packet to the USB stack when the previous one has gone.
 * @param a  The adapter.
 */
static void transmit(comm_cdc_t *a)
{
    if (!a->port.connected(a->port.ctx)) {
        ringbuf_clear(&a->tx);                               /* the host went away: nothing to deliver to */
        a->pending = 0u;
        return;
    }
    if (a->port.busy(a->port.ctx)) return;                   /* packet[] may still be in flight */
    if (a->pending == 0u) a->pending = (uint16_t)ringbuf_read(&a->tx, a->packet, sizeof a->packet);
    if (a->pending != 0u && a->port.send(a->port.ctx, a->packet, a->pending)) a->pending = 0u;
}

void comm_cdc_poll(comm_cdc_t *a)
{
    uint8_t buf[32];
    size_t n;
    while ((n = ringbuf_read(&a->rx, buf, sizeof buf)) > 0u) comm_feed(a->comm, buf, n);
    comm_poll(a->comm);
    transmit(a);
}
