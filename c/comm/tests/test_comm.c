/**
 * @file test_comm.c
 * @brief Host tests for crc16, frame and comm. A fake comm_io_t records what comm sends and a hand-driven clock
 *        replaces the hardware timer — no MCU involved.
 */
#include <stdint.h>
#include <string.h>

#include "comm/comm.h"
#include "comm/crc16.h"
#include "comm/frame.h"
#include "test.h"

/* ------------------------------------------------------------------ fake port */

typedef struct {
    uint8_t out[4096];
    size_t n;
    uint32_t ms;
    bool refuse;                  /* simulate a full TX buffer */
    int link_events, link_up;
} fake_t;

static bool fake_write(void *ctx, const uint8_t *d, size_t len)
{
    fake_t *f = ctx;
    if (f->refuse || f->n + len > sizeof f->out) return false;
    memcpy(&f->out[f->n], d, len);
    f->n += len;
    return true;
}

static uint32_t fake_millis(void *ctx) { return ((fake_t *)ctx)->ms; }

static void on_link(void *ctx, bool up)
{
    fake_t *f = ctx;
    f->link_events++;
    f->link_up = up;
}

static fake_t F;
static comm_t C;
static const comm_io_t IO = { &F, fake_write, fake_millis };

/* ------------------------------------------------------------------ an example application */

typedef struct {
    int32_t position;
    int calls;
} motor_t;

static motor_t M;

static uint8_t on_move(void *ctx, const comm_request_t *req, comm_reply_t *rep)
{
    motor_t *m = ctx;
    m->calls++;
    if (req->len != 4u) return COMM_ERR_BAD_LENGTH;
    const int32_t target = comm_get_i32(req->data);
    if (target < -100000 || target > 100000) return COMM_ERR_BAD_VALUE;
    m->position = target;
    comm_put_i32(rep->data, m->position);              /* reply: the accepted target */
    rep->len = 4u;
    return COMM_OK;
}

static uint8_t on_busy(void *ctx, const comm_request_t *req, comm_reply_t *rep)
{
    (void)ctx; (void)req; (void)rep;
    return COMM_ERR_APP_FIRST + 2u;                    /* an application-specific error */
}

static uint8_t on_overrun(void *ctx, const comm_request_t *req, comm_reply_t *rep)
{
    (void)ctx; (void)req;
    rep->len = (uint8_t)(rep->cap + 1u);               /* a buggy handler */
    return COMM_OK;
}

#define CMD_SLOW 0x14u

static uint8_t on_slow(void *ctx, const comm_request_t *req, comm_reply_t *rep)
{
    (void)req; (void)rep;
    ((fake_t *)ctx)->ms += COMM_INTERBYTE_TIMEOUT_MS * 2u;   /* a long computation */
    return COMM_OK;
}

static const comm_route_t ROUTES[] = {
    { 0x10, on_move, &M },
    { 0x11, on_busy, NULL },
    { 0x12, on_overrun, NULL },
    { CMD_SLOW, on_slow, &F },
};

typedef struct {
    int calls;
    uint8_t code, len, first;
} urgent_t;

static urgent_t U;

static uint8_t on_urgent(void *ctx, uint8_t code, const uint8_t *data, uint8_t len)
{
    urgent_t *u = ctx;
    u->calls++;
    u->code = code;
    u->len = len;
    u->first = len > 0u ? data[0] : 0u;
    return code == 0x10u ? COMM_OK : COMM_ERR_NOT_SUPPORTED;
}

static const comm_config_t CFG = {
    .name = "board-lab",
    .app_version_major = 0,
    .app_version_minor = 3,
    .capabilities = 0x00000005u,
    .link_timeout_ms = 500,
    .on_link_change = on_link,
    .link_ctx = &F,
    .on_urgent = on_urgent,
    .urgent_ctx = &U,
};

static void setup(void)
{
    memset(&F, 0, sizeof F);
    memset(&M, 0, sizeof M);
    memset(&U, 0, sizeof U);
    F.ms = 1000;
    CHECK(comm_init(&C, &IO, &CFG, ROUTES, sizeof ROUTES / sizeof ROUTES[0]));
}

/** Sends a request into comm. */
static void send(uint8_t seq, uint8_t cmd, const uint8_t *p, uint8_t len)
{
    uint8_t buf[FRAME_MAX_SIZE];
    const size_t n = frame_encode(seq, cmd, p, len, buf, sizeof buf);
    comm_feed(&C, buf, n);
}

/** Parses everything comm sent since the last call; returns the number of frames (up to max). */
static int take(frame_t *out, uint8_t store[][FRAME_MAX_SIZE], int max)
{
    static frame_parser_t p;
    frame_parser_reset(&p);
    int k = 0;
    for (size_t i = 0; i < F.n && k < max; i++) {
        frame_t f;
        if (frame_parser_feed(&p, F.out[i], &f) == FRAME_OK) {
            memcpy(store[k], f.payload, f.len);
            out[k] = f;
            out[k].payload = store[k];
            k++;
        }
    }
    F.n = 0;
    return k;
}

/** Expects exactly one reply and returns it. */
static frame_t one(void)
{
    static uint8_t store[4][FRAME_MAX_SIZE];
    frame_t f[4];
    memset(f, 0, sizeof f);
    const int k = take(f, store, 4);
    CHECK_EQ(k, 1);
    return f[0];
}

/* ------------------------------------------------------------------ crc + frame */

static void crc_check_value(void)
{
    CHECK_EQ(crc16((const uint8_t *)"123456789", 9), 0x29B1);
}

static void ping_frame_reference_bytes(void)
{
    uint8_t buf[16];
    const uint8_t expect[] = { 0xAA, 0x55, 0x00, 0x01, 0x01, 0x8C, 0xEF };
    CHECK_EQ(frame_encode(1, COMM_CMD_PING, NULL, 0, buf, sizeof buf), sizeof expect);
    CHECK_MEM(buf, expect, sizeof expect);
}

/** The test vectors of docs/protocol.md §7; every implementation (C#, …) must produce the same bytes. */
static void protocol_document_vectors(void)
{
    static const struct { uint8_t seq, cmd, len; uint8_t payload[16]; uint8_t frame[24]; } v[] = {
        { 1, 0x01, 0, { 0 }, { 0xAA, 0x55, 0x00, 0x01, 0x01, 0x8C, 0xEF } },
        { 1, 0x80, 10, { 0x01, 1, 0, 64, 0, 3, 5, 0, 0, 0 },
          { 0xAA, 0x55, 0x0A, 0x01, 0x80, 0x01, 0x01, 0x00, 0x40, 0x00, 0x03, 0x05, 0x00, 0x00, 0x00, 0x52, 0x28 } },
        { 2, 0x02, 0, { 0 }, { 0xAA, 0x55, 0x00, 0x02, 0x02, 0xBC, 0x8A } },
        { 2, 0x80, 10, { 0x02, 'b', 'o', 'a', 'r', 'd', '-', 'l', 'a', 'b' },
          { 0xAA, 0x55, 0x0A, 0x02, 0x80, 0x02, 0x62, 0x6F, 0x61, 0x72, 0x64, 0x2D, 0x6C, 0x61, 0x62, 0x22, 0x53 } },
        { 3, 0x10, 4, { 0x2E, 0xFB, 0xFF, 0xFF }, { 0xAA, 0x55, 0x04, 0x03, 0x10, 0x2E, 0xFB, 0xFF, 0xFF, 0x0A, 0x61 } },
        { 3, 0x80, 5, { 0x10, 0x2E, 0xFB, 0xFF, 0xFF },
          { 0xAA, 0x55, 0x05, 0x03, 0x80, 0x10, 0x2E, 0xFB, 0xFF, 0xFF, 0xC0, 0xEA } },
        { 4, 0x81, 2, { 0x55, 0x01 }, { 0xAA, 0x55, 0x02, 0x04, 0x81, 0x55, 0x01, 0x7F, 0x72 } },
        { 0, 0x82, 3, { 0x01, 0x01, 0x00 }, { 0xAA, 0x55, 0x03, 0x00, 0x82, 0x01, 0x01, 0x00, 0xA1, 0xF4 } },
        { 0, 0x83, 2, { 0x10, 0x01 }, { 0xAA, 0x55, 0x02, 0x00, 0x83, 0x10, 0x01, 0xD7, 0x24 } },
        { 0, 0x82, 4, { 0x02, 0x10, 0x01, 0x00 }, { 0xAA, 0x55, 0x04, 0x00, 0x82, 0x02, 0x10, 0x01, 0x00, 0x61, 0xCB } },
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) {
        uint8_t buf[FRAME_MAX_SIZE];
        const size_t n = frame_encode(v[i].seq, v[i].cmd, v[i].payload, v[i].len, buf, sizeof buf);
        CHECK_EQ(n, COMM_FRAME_OVERHEAD + v[i].len);
        CHECK_MEM(buf, v[i].frame, n);
    }
}

static void encode_refuses_what_does_not_fit(void)
{
    uint8_t big[COMM_MAX_PAYLOAD + 1] = { 0 };
    uint8_t buf[FRAME_MAX_SIZE + 8];
    CHECK_EQ(frame_encode(1, 0x10, big, COMM_MAX_PAYLOAD + 1, buf, sizeof buf), 0u);
    CHECK_EQ(frame_encode(1, 0x10, big, 4, buf, 10), 0u);         /* needs 11 bytes */
}

static void parser_resynchronises_after_noise(void)
{
    frame_parser_t p;
    frame_parser_reset(&p);
    uint8_t stream[64];
    size_t n = 0;
    const uint8_t noise[] = { 0x00, 0xAA, 0x13, 0x55, 0xAA, 0xAA };   /* ends in "AA AA": the real frame follows */
    memcpy(stream, noise, sizeof noise);
    n = sizeof noise - 1;                                              /* keep one AA as a fake start */
    const uint8_t pl[3] = { 7, 8, 9 };
    n += frame_encode(42, 0x10, pl, 3, &stream[n], sizeof stream - n);
    int ok = 0;
    for (size_t i = 0; i < n; i++) {
        frame_t f;
        if (frame_parser_feed(&p, stream[i], &f) == FRAME_OK) {
            ok++;
            CHECK_EQ(f.seq, 42);
            CHECK_EQ(f.len, 3);
            CHECK_MEM(f.payload, pl, 3);
        }
    }
    CHECK_EQ(ok, 1);
}

static void parser_reports_bad_crc_and_long_frames(void)
{
    frame_parser_t p;
    frame_parser_reset(&p);
    uint8_t buf[16];
    const size_t n = frame_encode(3, 0x10, (const uint8_t *)"\x01", 1, buf, sizeof buf);
    buf[5] ^= 0x01;
    frame_t f;
    frame_result_t last = FRAME_NONE;
    for (size_t i = 0; i < n; i++) last = frame_parser_feed(&p, buf[i], &f);
    CHECK_EQ(last, FRAME_BAD_CRC);

    const uint8_t hdr[] = { 0xAA, 0x55, (uint8_t)(COMM_MAX_PAYLOAD + 1) };
    for (size_t i = 0; i < sizeof hdr; i++) last = frame_parser_feed(&p, hdr[i], &f);
    CHECK_EQ(last, FRAME_TOO_LONG);
    CHECK(!frame_parser_busy(&p));
}

/* ------------------------------------------------------------------ comm */

static void init_validates_routes(void)
{
    comm_t c;
    const comm_route_t system_cmd[] = { { 0x01, on_move, NULL } };
    const comm_route_t twice[] = { { 0x10, on_move, NULL }, { 0x10, on_busy, NULL } };
    const comm_route_t no_handler[] = { { 0x20, NULL, NULL } };
    CHECK(!comm_init(&c, &IO, &CFG, system_cmd, 1));
    CHECK(!comm_init(&c, &IO, &CFG, twice, 2));
    CHECK(!comm_init(&c, &IO, &CFG, no_handler, 1));
    CHECK(!comm_init(&c, NULL, &CFG, NULL, 0));
    CHECK(comm_init(&c, &IO, &CFG, NULL, 0));          /* a device with only system commands */
}

static void ping_reports_versions_and_capabilities(void)
{
    setup();
    send(1, COMM_CMD_PING, NULL, 0);
    const frame_t r = one();
    CHECK_EQ(r.cmd, COMM_RSP_ACK);
    CHECK_EQ(r.seq, 1);
    CHECK_EQ(r.len, 10);
    const uint8_t expect[10] = { COMM_CMD_PING, COMM_PROTO_VERSION_MAJOR, COMM_PROTO_VERSION_MINOR, COMM_MAX_PAYLOAD,
                                 0, 3, 0x05, 0, 0, 0 };
    CHECK_MEM(r.payload, expect, 10);
}

static void get_name(void)
{
    setup();
    send(2, COMM_CMD_GET_NAME, NULL, 0);
    const frame_t r = one();
    CHECK_EQ(r.len, 1 + strlen("board-lab"));
    CHECK_MEM(r.payload + 1, "board-lab", strlen("board-lab"));
}

static void system_command_with_payload_is_refused(void)
{
    setup();
    send(3, COMM_CMD_PING, (const uint8_t *)"x", 1);
    const frame_t r = one();
    CHECK_EQ(r.cmd, COMM_RSP_NACK);
    CHECK_EQ(r.payload[0], COMM_CMD_PING);
    CHECK_EQ(r.payload[1], COMM_ERR_BAD_LENGTH);
}

static void handler_reply_goes_into_the_ack(void)
{
    setup();
    uint8_t p[4];
    comm_put_i32(p, -1234);
    send(4, 0x10, p, 4);
    const frame_t r = one();
    CHECK_EQ(r.cmd, COMM_RSP_ACK);
    CHECK_EQ(r.len, 5);
    CHECK_EQ(r.payload[0], 0x10);
    CHECK_EQ(comm_get_i32(r.payload + 1), -1234);
    CHECK_EQ(M.position, -1234);
}

static void handler_errors_become_nacks(void)
{
    setup();
    uint8_t p[4];
    comm_put_i32(p, 5000000);                          /* out of range */
    send(5, 0x10, p, 4);
    frame_t r = one();
    CHECK(r.cmd == COMM_RSP_NACK && r.payload[1] == COMM_ERR_BAD_VALUE);
    send(6, 0x10, p, 3);                               /* wrong length */
    r = one();
    CHECK(r.cmd == COMM_RSP_NACK && r.payload[1] == COMM_ERR_BAD_LENGTH);
    send(7, 0x11, NULL, 0);                            /* application error code passes through */
    r = one();
    CHECK(r.cmd == COMM_RSP_NACK && r.payload[1] == COMM_ERR_APP_FIRST + 2);
    send(8, 0x12, NULL, 0);                            /* handler overran its reply buffer */
    r = one();
    CHECK(r.cmd == COMM_RSP_NACK && r.payload[1] == COMM_ERR_INTERNAL);
}

static void unknown_command(void)
{
    setup();
    send(9, 0x55, NULL, 0);                            /* app range, no route */
    frame_t r = one();
    CHECK(r.cmd == COMM_RSP_NACK && r.payload[0] == 0x55 && r.payload[1] == COMM_ERR_UNKNOWN_CMD);
    send(10, 0x0E, NULL, 0);                           /* reserved system code */
    r = one();
    CHECK(r.cmd == COMM_RSP_NACK && r.payload[1] == COMM_ERR_UNKNOWN_CMD);
    CHECK_EQ(comm_stats(&C)->unknown_cmd, 2u);
}

static void retransmission_is_answered_but_not_executed_again(void)
{
    setup();
    uint8_t p[4];
    comm_put_i32(p, 777);
    send(11, 0x10, p, 4);
    const frame_t first = one();
    send(11, 0x10, p, 4);                              /* the host did not see our ACK and resends */
    const frame_t again = one();
    CHECK_EQ(M.calls, 1);                              /* executed once */
    CHECK_EQ(again.seq, first.seq);
    CHECK_EQ(again.crc, first.crc);                    /* byte-identical reply */
    CHECK_EQ(comm_stats(&C)->duplicates, 1u);

    send(12, 0x10, p, 4);                              /* a new SEQ is a new request */
    one();
    CHECK_EQ(M.calls, 2);
    send(12, 0x10, (const uint8_t *)"\x01\x00\x00\x00", 4);   /* same SEQ, different content: not a duplicate */
    one();
    CHECK_EQ(M.calls, 3);
    CHECK_EQ(M.position, 1);
}

static void seq_zero_and_responses_are_ignored(void)
{
    setup();
    send(0, 0x10, (const uint8_t *)"\0\0\0\0", 4);     /* SEQ 0 is reserved for events */
    send(5, COMM_RSP_ACK, NULL, 0);                    /* a response sent to the device */
    static uint8_t store[2][FRAME_MAX_SIZE];
    frame_t f[2];
    CHECK_EQ(take(f, store, 2), 0);
    CHECK_EQ(M.calls, 0);
    CHECK_EQ(comm_stats(&C)->ignored, 2u);
}

static void bad_frames_are_dropped_silently(void)
{
    setup();
    uint8_t buf[FRAME_MAX_SIZE];
    const size_t n = frame_encode(13, COMM_CMD_PING, NULL, 0, buf, sizeof buf);
    buf[n - 1] ^= 0xFF;
    comm_feed(&C, buf, n);
    CHECK_EQ(F.n, 0u);                                 /* no reply to a corrupt frame */
    CHECK_EQ(comm_stats(&C)->crc_errors, 1u);
}

static void stalled_partial_frame_is_abandoned(void)
{
    setup();
    uint8_t buf[FRAME_MAX_SIZE];
    const size_t n = frame_encode(14, COMM_CMD_PING, NULL, 0, buf, sizeof buf);
    comm_feed(&C, buf, 4);                             /* half a frame … */
    F.ms += COMM_INTERBYTE_TIMEOUT_MS + 1;             /* … then silence */
    comm_poll(&C);
    comm_feed(&C, buf, n);                             /* a complete frame afterwards */
    one();
    CHECK_EQ(comm_stats(&C)->interbyte_timeouts, 1u);
}

static void busy_main_loop_does_not_break_a_frame(void)
{
    setup();
    uint8_t buf[FRAME_MAX_SIZE];
    const size_t n = frame_encode(15, COMM_CMD_PING, NULL, 0, buf, sizeof buf);
    comm_feed(&C, buf, 4);                             /* the loop reads half a frame … */
    comm_poll(&C);
    F.ms += COMM_INTERBYTE_TIMEOUT_MS * 4u;            /* … and computes; the rest waits in the buffer */
    comm_feed(&C, &buf[4], n - 4u);
    comm_poll(&C);
    one();
    CHECK_EQ(comm_stats(&C)->interbyte_timeouts, 0u);
}

static void slow_handler_does_not_break_the_next_frame(void)
{
    setup();
    uint8_t buf[2u * FRAME_MAX_SIZE];
    const size_t first = frame_encode(16, CMD_SLOW, NULL, 0, buf, sizeof buf);
    const size_t n = first + frame_encode(17, COMM_CMD_PING, NULL, 0, &buf[first], sizeof buf - first);
    comm_feed(&C, buf, first + 4u);                    /* a slow command and half of the next frame */
    comm_poll(&C);
    comm_feed(&C, &buf[first + 4u], n - first - 4u);
    CHECK_EQ(comm_stats(&C)->rx_frames, 2u);
    CHECK_EQ(comm_stats(&C)->interbyte_timeouts, 0u);
}

static void frames_split_across_many_feeds(void)
{
    setup();
    uint8_t buf[2 * FRAME_MAX_SIZE];
    size_t n = frame_encode(15, COMM_CMD_PING, NULL, 0, buf, sizeof buf);
    n += frame_encode(16, COMM_CMD_GET_NAME, NULL, 0, buf + n, sizeof buf - n);
    for (size_t i = 0; i < n; i++) comm_feed(&C, &buf[i], 1);   /* one byte at a time, like a UART */
    static uint8_t store[4][FRAME_MAX_SIZE];
    frame_t f[4];
    CHECK_EQ(take(f, store, 4), 2);
    CHECK(f[0].seq == 15 && f[1].seq == 16);
}

static void link_watchdog(void)
{
    setup();
    CHECK(!comm_link_up(&C));
    send(17, COMM_CMD_PING, NULL, 0);
    one();
    CHECK(comm_link_up(&C));
    CHECK(F.link_events == 1 && F.link_up);
    F.ms += 400;
    comm_poll(&C);
    CHECK(comm_link_up(&C));                           /* within the timeout */
    F.ms += 200;
    comm_poll(&C);
    CHECK(!comm_link_up(&C));                          /* 600 ms of silence */
    CHECK(F.link_events == 2 && !F.link_up);
    comm_poll(&C);
    CHECK_EQ(F.link_events, 2);                        /* reported once */
    send(18, COMM_CMD_PING, NULL, 0);
    one();
    CHECK(F.link_events == 3 && F.link_up);
}

static void clock_wraparound_is_harmless(void)
{
    setup();
    F.ms = 0xFFFFFF00u;
    send(19, COMM_CMD_PING, NULL, 0);
    one();
    F.ms += 0x200u;                                    /* wraps past zero: 512 ms later */
    comm_poll(&C);
    CHECK(!comm_link_up(&C));
}

static void events_use_seq_zero(void)
{
    setup();
    CHECK(comm_announce_boot(&C));
    frame_t r = one();
    CHECK(r.seq == 0 && r.cmd == COMM_RSP_EVENT && r.len == 3 && r.payload[0] == COMM_EVT_BOOT);
    const uint8_t data[2] = { 0x12, 0x34 };
    CHECK(comm_send_event(&C, COMM_EVT_APP_FIRST, data, 2));
    r = one();
    CHECK(r.payload[0] == COMM_EVT_APP_FIRST && r.payload[1] == 0x12 && r.payload[2] == 0x34);
    uint8_t big[COMM_MAX_PAYLOAD] = { 0 };
    CHECK(!comm_send_event(&C, 0x20, big, COMM_MAX_PAYLOAD));   /* + code byte would not fit */
}

static void full_tx_buffer_is_counted(void)
{
    setup();
    F.refuse = true;
    send(20, COMM_CMD_PING, NULL, 0);
    CHECK_EQ(comm_stats(&C)->tx_dropped, 1u);
    F.refuse = false;
    send(20, COMM_CMD_PING, NULL, 0);                  /* host retries: the cached reply goes out now */
    const frame_t r = one();
    CHECK_EQ(r.cmd, COMM_RSP_ACK);
}

static void an_urgent_message_is_handled_and_confirmed(void)
{
    setup();
    send(0, COMM_CMD_URGENT, (const uint8_t *)"\x10\x07\x2A", 3);
    const frame_t r = one();
    CHECK(r.seq == 0 && r.cmd == COMM_RSP_EVENT && r.len == 4);
    const uint8_t expect[4] = { COMM_EVT_URGENT_DONE, 0x10, 7, COMM_OK };
    CHECK_MEM(r.payload, expect, 4);
    CHECK(U.calls == 1 && U.code == 0x10 && U.len == 1 && U.first == 0x2A);
    CHECK(comm_link_up(&C));
}

static void an_urgent_message_leaves_the_open_request_alone(void)
{
    setup();
    uint8_t p[4];
    comm_put_i32(p, 777);
    send(11, 0x10, p, 4);
    const frame_t first = one();                       /* suppose this reply is lost … */
    send(0, COMM_CMD_URGENT, (const uint8_t *)"\x10\x01", 2);
    one();
    send(11, 0x10, p, 4);                              /* … the host resends after the urgent message */
    const frame_t again = one();
    CHECK_EQ(M.calls, 1);                              /* still recognised: not executed twice */
    CHECK_EQ(again.crc, first.crc);
}

static void a_repeated_urgent_message_is_confirmed_again(void)
{
    setup();
    F.refuse = true;
    send(0, COMM_CMD_URGENT, (const uint8_t *)"\x10\x01", 2);   /* handled, but the confirmation is lost */
    F.refuse = false;
    send(0, COMM_CMD_URGENT, (const uint8_t *)"\x10\x01", 2);
    one();
    CHECK_EQ(U.calls, 2);
    CHECK_EQ(comm_stats(&C)->urgent, 2u);
}

static void urgent_messages_that_cannot_be_handled(void)
{
    setup();
    send(0, COMM_CMD_URGENT, (const uint8_t *)"\x11\x01", 2);   /* the handler refuses */
    CHECK_EQ(one().payload[3], COMM_ERR_NOT_SUPPORTED);
    send(0, COMM_CMD_URGENT, (const uint8_t *)"\x0F\x02", 2);   /* a reserved code never reaches the handler */
    CHECK_EQ(one().payload[3], COMM_ERR_UNKNOWN_CMD);
    CHECK_EQ(U.calls, 1);
    send(0, COMM_CMD_URGENT, (const uint8_t *)"\x10", 1);       /* no id */
    send(5, COMM_CMD_URGENT, (const uint8_t *)"\x10\x01", 2);   /* a SEQ makes it no urgent message */
    CHECK_EQ(F.n, 0u);
    CHECK_EQ(U.calls, 1);

    static const comm_config_t plain = { .name = "plain" };
    CHECK(comm_init(&C, &IO, &plain, NULL, 0));
    send(0, COMM_CMD_URGENT, (const uint8_t *)"\x10\x03", 2);   /* a device without a handler */
    CHECK_EQ(one().payload[3], COMM_ERR_UNKNOWN_CMD);
}

int main(void)
{
    RUN(crc_check_value);
    RUN(ping_frame_reference_bytes);
    RUN(protocol_document_vectors);
    RUN(encode_refuses_what_does_not_fit);
    RUN(parser_resynchronises_after_noise);
    RUN(parser_reports_bad_crc_and_long_frames);
    RUN(init_validates_routes);
    RUN(ping_reports_versions_and_capabilities);
    RUN(get_name);
    RUN(system_command_with_payload_is_refused);
    RUN(handler_reply_goes_into_the_ack);
    RUN(handler_errors_become_nacks);
    RUN(unknown_command);
    RUN(retransmission_is_answered_but_not_executed_again);
    RUN(seq_zero_and_responses_are_ignored);
    RUN(bad_frames_are_dropped_silently);
    RUN(stalled_partial_frame_is_abandoned);
    RUN(busy_main_loop_does_not_break_a_frame);
    RUN(slow_handler_does_not_break_the_next_frame);
    RUN(frames_split_across_many_feeds);
    RUN(link_watchdog);
    RUN(clock_wraparound_is_harmless);
    RUN(events_use_seq_zero);
    RUN(full_tx_buffer_is_counted);
    RUN(an_urgent_message_is_handled_and_confirmed);
    RUN(an_urgent_message_leaves_the_open_request_alone);
    RUN(a_repeated_urgent_message_is_confirmed_again);
    RUN(urgent_messages_that_cannot_be_handled);
    return TEST_SUMMARY();
}
