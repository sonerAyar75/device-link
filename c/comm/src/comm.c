/** @file comm.c @brief Protocol engine (see comm.h and docs/protocol.md). */
#include "comm/comm.h"

#include <string.h>

/* ------------------------------------------------------------------ helpers */

/**
 * Current time from the port.
 * @param c  The link.
 * @return Milliseconds; wraps.
 */
static uint32_t now(const comm_t *c) { return c->io->millis(c->io->ctx); }

/**
 * Hands an encoded frame to the port; counts it when the port refuses.
 * @param c      The link.
 * @param frame  The encoded frame.
 * @param n      Its length; 0 when it could not be encoded.
 * @return Whether the port took it.
 */
static bool transmit(comm_t *c, const uint8_t *frame, size_t n)
{
    if (n == 0u) return false;
    if (!c->io->write(c->io->ctx, frame, n)) {
        c->stats.tx_dropped++;
        return false;
    }
    return true;
}

/**
 * Encodes a reply, remembers it for retransmissions, and sends it.
 * @param c        The link.
 * @param seq      SEQ of the request.
 * @param req_crc  CRC of the request: together with SEQ it recognises a retransmission.
 * @param rsp      COMM_RSP_ACK or COMM_RSP_NACK.
 * @param payload  Payload of the reply, starting with the request's code.
 * @param len      Its length.
 */
static void reply(comm_t *c, uint8_t seq, uint16_t req_crc, uint8_t rsp, const uint8_t *payload, uint8_t len)
{
    const size_t n = frame_encode(seq, rsp, payload, len, c->last_reply, sizeof c->last_reply);
    c->last_reply_len = n;
    c->last_seq = seq;
    c->last_crc = req_crc;
    c->have_last = n > 0u;
    transmit(c, c->last_reply, n);
}

/**
 * Answers a request with an error code.
 * @param c    The link.
 * @param f    The request.
 * @param err  COMM_ERR_* or an error of the application.
 */
static void nack(comm_t *c, const frame_t *f, uint8_t err)
{
    const uint8_t p[2] = { f->cmd, err };
    reply(c, f->seq, f->crc, COMM_RSP_NACK, p, 2u);
}

/**
 * Looks a command up in the routing table.
 * @param c    The link.
 * @param cmd  Command code.
 * @return Its entry, or NULL.
 */
static const comm_route_t *find_route(const comm_t *c, uint8_t cmd)
{
    for (size_t i = 0; i < c->n_routes; i++)
        if (c->routes[i].cmd == cmd) return &c->routes[i];
    return NULL;
}

/**
 * Changes the link state and tells the application, only when it really changes.
 * @param c   The link.
 * @param up  The new state.
 */
static void set_link(comm_t *c, bool up)
{
    if (c->link_up == up) return;
    c->link_up = up;
    if (c->cfg->on_link_change) c->cfg->on_link_change(c->cfg->link_ctx, up);
}

/* ------------------------------------------------------------------ request handling */

/**
 * Answers PING and GET_NAME; every other system command is unknown.
 * @param c  The link.
 * @param f  The request.
 */
static void handle_system(comm_t *c, const frame_t *f)
{
    uint8_t p[COMM_MAX_PAYLOAD];
    p[0] = f->cmd;
    if (f->len != 0u) { nack(c, f, COMM_ERR_BAD_LENGTH); return; }

    if (f->cmd == COMM_CMD_PING) {
        p[1] = COMM_PROTO_VERSION_MAJOR;
        p[2] = COMM_PROTO_VERSION_MINOR;
        p[3] = COMM_MAX_PAYLOAD;
        p[4] = c->cfg->app_version_major;
        p[5] = c->cfg->app_version_minor;
        comm_put_u32(&p[6], c->cfg->capabilities);
        reply(c, f->seq, f->crc, COMM_RSP_ACK, p, 10u);
    } else if (f->cmd == COMM_CMD_GET_NAME) {
        size_t n = c->cfg->name ? strlen(c->cfg->name) : 0u;
        if (n > COMM_MAX_PAYLOAD - 1u) n = COMM_MAX_PAYLOAD - 1u;
        if (n > 0u) memcpy(&p[1], c->cfg->name, n);
        reply(c, f->seq, f->crc, COMM_RSP_ACK, p, (uint8_t)(1u + n));
    } else {
        c->stats.unknown_cmd++;
        nack(c, f, COMM_ERR_UNKNOWN_CMD);
    }
}

/**
 * Runs the handler of an application command and sends its ACK or NACK.
 * @param c  The link.
 * @param f  The request.
 */
static void handle_app(comm_t *c, const frame_t *f)
{
    const comm_route_t *r = find_route(c, f->cmd);
    if (r == NULL) {
        c->stats.unknown_cmd++;
        nack(c, f, COMM_ERR_UNKNOWN_CMD);
        return;
    }
    uint8_t p[COMM_MAX_PAYLOAD];
    p[0] = f->cmd;
    const comm_request_t req = { f->cmd, f->seq, f->payload, f->len };
    comm_reply_t rep = { &p[1], 0u, (uint8_t)(COMM_MAX_PAYLOAD - 1u) };
    uint8_t err = r->handler(r->ctx, &req, &rep);
    if (err == COMM_OK && rep.len > rep.cap) err = COMM_ERR_INTERNAL;   /* handler overran its buffer */
    if (err != COMM_OK) {
        nack(c, f, err);
        return;
    }
    reply(c, f->seq, f->crc, COMM_RSP_ACK, p, (uint8_t)(1u + rep.len));
}

/**
 * Runs the handler of an urgent message and confirms it. The reply cache stays as it is: a request may be open.
 * @param c  The link.
 * @param f  The message.
 */
static void handle_urgent(comm_t *c, const frame_t *f)
{
    if (f->len < 2u) {
        c->stats.ignored++;                /* no id to confirm */
        return;
    }
    c->stats.urgent++;
    const uint8_t code = f->payload[0];
    uint8_t done[3] = { code, f->payload[1], COMM_ERR_UNKNOWN_CMD };
    if (code >= COMM_URGENT_APP_FIRST && c->cfg->on_urgent)
        done[2] = c->cfg->on_urgent(c->cfg->urgent_ctx, code, &f->payload[2], (uint8_t)(f->len - 2u));
    comm_send_event(c, COMM_EVT_URGENT_DONE, done, sizeof done);
}

/**
 * Decides what a valid frame is: urgent, not a request, a repeated request, a system or an application command.
 * @param c  The link.
 * @param f  The frame.
 */
static void on_frame(comm_t *c, const frame_t *f)
{
    c->stats.rx_frames++;
    c->last_frame_ms = now(c);
    set_link(c, true);                     /* any valid frame proves the link */

    if (f->seq == 0u && f->cmd == COMM_CMD_URGENT) {
        handle_urgent(c, f);
        return;
    }
    if (f->seq == 0u || f->cmd == 0u || f->cmd >= COMM_RSP_ACK) {
        c->stats.ignored++;                /* not a request */
        return;
    }
    if (c->have_last && f->seq == c->last_seq && f->crc == c->last_crc) {
        c->stats.duplicates++;             /* our reply was lost: repeat it, do NOT execute again */
        transmit(c, c->last_reply, c->last_reply_len);
        return;
    }
    if (f->cmd <= COMM_CMD_SYSTEM_LAST) handle_system(c, f);
    else if (f->cmd <= COMM_CMD_APP_LAST) handle_app(c, f);
    else c->stats.ignored++;
}

/* ------------------------------------------------------------------ public API */

bool comm_init(comm_t *c, const comm_io_t *io, const comm_config_t *cfg, const comm_route_t *routes, size_t n_routes)
{
    memset(c, 0, sizeof *c);
    if (io == NULL || io->write == NULL || io->millis == NULL || cfg == NULL) return false;
    if (n_routes > 0u && routes == NULL) return false;
    for (size_t i = 0; i < n_routes; i++) {
        if (routes[i].cmd < COMM_CMD_APP_FIRST || routes[i].cmd > COMM_CMD_APP_LAST || routes[i].handler == NULL) return false;
        for (size_t j = 0; j < i; j++)
            if (routes[j].cmd == routes[i].cmd) return false;
    }
    c->io = io;
    c->cfg = cfg;
    c->routes = routes;
    c->n_routes = n_routes;
    frame_parser_reset(&c->parser);
    c->last_byte_ms = now(c);
    c->last_frame_ms = c->last_byte_ms;
    return true;
}

void comm_feed(comm_t *c, const uint8_t *data, size_t len)
{
    if (c->io == NULL || len == 0u) return;
    for (size_t i = 0; i < len; i++) {
        frame_t f;
        switch (frame_parser_feed(&c->parser, data[i], &f)) {
        case FRAME_OK: on_frame(c, &f); break;
        case FRAME_BAD_CRC: c->stats.crc_errors++; break;      /* silent: the host retransmits */
        case FRAME_TOO_LONG: c->stats.too_long++; break;
        default: break;
        }
    }
    c->last_byte_ms = now(c);              /* read here: a handler may have taken long */
}

void comm_poll(comm_t *c)
{
    if (c->io == NULL) return;
#if COMM_INTERBYTE_TIMEOUT_MS > 0
    /* Not in comm_feed(): after a long computation the rest of a frame has been waiting there, not missing. */
    if (frame_parser_busy(&c->parser) && (uint32_t)(now(c) - c->last_byte_ms) > COMM_INTERBYTE_TIMEOUT_MS) {
        frame_parser_reset(&c->parser);    /* the rest of that frame is never coming */
        c->stats.interbyte_timeouts++;
    }
#endif
    if (!c->link_up || c->cfg->link_timeout_ms == 0u) return;
    if ((uint32_t)(now(c) - c->last_frame_ms) > c->cfg->link_timeout_ms) set_link(c, false);
}

bool comm_send_event(comm_t *c, uint8_t code, const uint8_t *data, uint8_t len)
{
    if (c->io == NULL || len > COMM_MAX_PAYLOAD - 1u || (len > 0u && data == NULL)) return false;
    uint8_t p[COMM_MAX_PAYLOAD];
    p[0] = code;
    if (len > 0u) memcpy(&p[1], data, len);
    return transmit(c, c->tx, frame_encode(0u, COMM_RSP_EVENT, p, (uint8_t)(1u + len), c->tx, sizeof c->tx));
}

bool comm_announce_boot(comm_t *c)
{
    const uint8_t v[2] = { COMM_PROTO_VERSION_MAJOR, COMM_PROTO_VERSION_MINOR };
    return comm_send_event(c, COMM_EVT_BOOT, v, 2u);
}

bool comm_link_up(const comm_t *c) { return c->link_up; }

const comm_stats_t *comm_stats(const comm_t *c) { return &c->stats; }
