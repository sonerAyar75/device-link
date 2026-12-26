/**
 * @file comm.h
 * @brief Request/reply protocol engine: framing, ACK/NACK, duplicate suppression, system commands, events and a
 *        link watchdog. Application commands are routed to handlers through a table; comm never knows what they mean.
 *
 * Threading: call comm_feed(), comm_poll() and comm_send_event() from ONE context (normally the main loop).
 * Interrupts should only move bytes into a ring buffer; the adapter drains it into comm_feed().
 *
 * What happens to a valid frame:
 * 1. The link counts as up, and the watchdog starts again.
 *    An urgent message goes to comm_config_t::on_urgent and is confirmed with an event; the steps below do not apply.
 * 2. The same SEQ and CRC as the request before: its reply was lost, so it is sent once more. No handler runs.
 * 3. A system command (PING, GET_NAME) is answered here.
 * 4. An application command goes to its handler. The result becomes an ACK with the reply data or a NACK.
 *
 * Nothing is allocated and nothing blocks. The time inside comm_feed() is that of the handlers; while one runs, the
 * receive buffer of the driver has to hold what arrives. A handler that needs longer than the host waits (200 ms by
 * default) should start the work, answer at once, and report the end with an event or on request.
 *
 * Typical wiring (see the adapters in c/adapters/):
 * @code
 * static comm_t link;
 * static const comm_route_t routes[] = { { 0x10, on_move, &motor }, { 0x11, on_stop, &motor } };
 * static const comm_config_t cfg = { .name = "motor", .app_version_major = 0, .app_version_minor = 1,
 *                                    .link_timeout_ms = 500, .on_link_change = on_link, .link_ctx = &motor };
 * comm_init(&link, &io, &cfg, routes, sizeof routes / sizeof routes[0]);
 * @endcode
 */
#ifndef COMM_H
#define COMM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "comm/bytes.h"
#include "comm/comm_config.h"
#include "comm/comm_io.h"
#include "comm/comm_protocol.h"
#include "comm/frame.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @addtogroup comm_engine
 *  @{
 */

/** A request as a handler sees it. Copy what is needed later: the memory is used again for the next frame. */
typedef struct {
    uint8_t cmd;           /**< command code */
    uint8_t seq;           /**< sequence number, 1 … 255 */
    const uint8_t *data;   /**< payload (valid only during the handler call) */
    uint8_t len;           /**< payload length */
} comm_request_t;

/** Where a handler writes its reply data (sent after the echoed command byte in the ACK). */
typedef struct {
    uint8_t *data;         /**< buffer for the reply data */
    uint8_t len;           /**< set by the handler; starts at 0 */
    uint8_t cap;           /**< COMM_MAX_PAYLOAD − 1 */
} comm_reply_t;

/**
 * Handles one application command. Runs inside comm_feed() and must not block.
 * @param ctx    Context from the routing table (the service).
 * @param req    The request.
 * @param reply  Reply data; used only when the result is COMM_OK.
 * @return COMM_OK to send ACK with @p reply, or an error code (COMM_ERR_* or ≥ COMM_ERR_APP_FIRST) to send NACK.
 */
typedef uint8_t (*comm_handler_fn)(void *ctx, const comm_request_t *req, comm_reply_t *reply);

/** One routing-table entry. Commands must be in 0x10 … 0x7F. */
typedef struct {
    uint8_t cmd;               /**< command code */
    comm_handler_fn handler;   /**< called for each new request with this code */
    void *ctx;                 /**< passed to the handler */
} comm_route_t;

/**
 * Handles an urgent message, such as an emergency stop. Runs inside comm_feed(), also while the host waits for the
 * reply to a request, and must not block. The host repeats the message until it sees the confirmation, so the handler
 * may run several times for one message: the action has to allow that.
 * @param ctx   comm_config_t::urgent_ctx.
 * @param code  Urgent code, COMM_URGENT_APP_FIRST or above.
 * @param data  Data (valid only during the call).
 * @param len   Length of the data.
 * @return COMM_OK, or an error code; the host receives it with the confirmation.
 */
typedef uint8_t (*comm_urgent_fn)(void *ctx, uint8_t code, const uint8_t *data, uint8_t len);

/** Identity and behaviour of this device; the struct must stay alive (usually a static const). */
typedef struct {
    const char *name;                    /**< returned by GET_NAME (≤ COMM_MAX_PAYLOAD − 1 bytes) */
    uint8_t app_version_major;           /**< returned by PING */
    uint8_t app_version_minor;           /**< returned by PING */
    uint32_t capabilities;               /**< application-defined bit mask, returned by PING */
    uint32_t link_timeout_ms;            /**< no valid frame for this long → link down (0 = watchdog off) */
    void (*on_link_change)(void *ctx, bool up);   /**< optional; for example stop the motor when the link drops */
    void *link_ctx;                      /**< passed to on_link_change */
    comm_urgent_fn on_urgent;            /**< optional; without it every urgent message is confirmed as unknown */
    void *urgent_ctx;                    /**< passed to on_urgent */
} comm_config_t;

/** Counters for diagnostics. */
typedef struct {
    uint32_t rx_frames;          /**< valid frames received */
    uint32_t crc_errors;         /**< frames with a wrong CRC */
    uint32_t too_long;           /**< frames whose LEN exceeds COMM_MAX_PAYLOAD */
    uint32_t interbyte_timeouts; /**< partial frames abandoned */
    uint32_t ignored;            /**< valid frames that are not requests (SEQ 0, response codes) */
    uint32_t unknown_cmd;        /**< requests without a handler */
    uint32_t duplicates;         /**< retransmissions answered from the reply cache */
    uint32_t tx_dropped;         /**< frames the port could not accept */
    uint32_t urgent;             /**< urgent messages, repeats included */
} comm_stats_t;

/** Link state. Allocate statically; fields are private. */
typedef struct {
    const comm_io_t *io;                 /**< the transport */
    const comm_config_t *cfg;            /**< identity and behaviour */
    const comm_route_t *routes;          /**< routing table */
    size_t n_routes;                     /**< entries in routes */
    frame_parser_t parser;               /**< receive state */
    uint32_t last_byte_ms;               /**< when bytes were last processed (inter-byte timeout) */
    uint32_t last_frame_ms;              /**< when a valid frame last arrived (watchdog) */
    bool link_up;                        /**< see comm_link_up() */
    bool have_last;                      /**< the reply cache is valid */
    uint8_t last_seq;                    /**< SEQ of the cached reply's request */
    uint16_t last_crc;                   /**< CRC of the cached reply's request */
    uint8_t last_reply[FRAME_MAX_SIZE];  /**< reply cache: the last reply as sent */
    size_t last_reply_len;               /**< its length */
    uint8_t tx[FRAME_MAX_SIZE];          /**< buffer for events, so they do not overwrite the cache */
    comm_stats_t stats;                  /**< see comm_stats() */
} comm_t;

/**
 * Initialises a link. Nothing is sent; follow it with comm_announce_boot().
 * @param c         The link.
 * @param io        The transport; must outlive the link.
 * @param cfg       Identity and behaviour; must outlive the link.
 * @param routes    Routing table; must outlive the link. May be NULL when @p n_routes is 0.
 * @param n_routes  Number of entries.
 * @return false if an argument is invalid (NULL io/cfg/write/millis, a route outside 0x10 … 0x7F or without a
 *         handler, or a duplicate route).
 */
bool comm_init(comm_t *c, const comm_io_t *io, const comm_config_t *cfg, const comm_route_t *routes, size_t n_routes);

/**
 * Takes received bytes, in order, as many as are available. Requests are handled and answered inside this call.
 * @param c     The link.
 * @param data  Received bytes.
 * @param len   Number of bytes.
 */
void comm_feed(comm_t *c, const uint8_t *data, size_t len);

/**
 * Periodic work: the link watchdog, and giving up a frame whose bytes stop arriving. Call in every loop iteration
 * (cheap), after comm_feed() has taken all bytes that wait; otherwise bytes that only wait count as missing.
 * @param c  The link.
 */
void comm_poll(comm_t *c);

/**
 * Sends an unsolicited EVENT (SEQ 0). Events are not acknowledged and not repeated: one can get lost. Use them to save
 * the host from asking, and let it ask for a state that must not be missed.
 * May be called from inside a handler; the event then goes out before the reply.
 * @param c     The link.
 * @param code  Event code; COMM_EVT_APP_FIRST and above belong to the application.
 * @param data  Event data; may be NULL when @p len is 0.
 * @param len   Length of the data, at most COMM_MAX_PAYLOAD − 1.
 * @return false if it is too long or the transport refused it.
 */
bool comm_send_event(comm_t *c, uint8_t code, const uint8_t *data, uint8_t len);

/**
 * Sends EVENT BOOT. Call once after start-up, so the host knows the device was reset.
 * @param c  The link.
 * @return false if the transport refused it.
 */
bool comm_announce_boot(comm_t *c);

/**
 * Whether the host is there.
 * @param c  The link.
 * @return true after a valid frame and until the watchdog expires.
 */
bool comm_link_up(const comm_t *c);

/**
 * Diagnostic counters.
 * @param c  The link.
 * @return The live counters; valid as long as the link.
 */
const comm_stats_t *comm_stats(const comm_t *c);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* COMM_H */
