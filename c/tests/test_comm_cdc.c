/**
 * @file test_comm_cdc.c
 * @brief The USB CDC adapter with a fake USB stack: requests in, replies out in packets, busy and unplugged hosts.
 */
#include <string.h>

#include "comm/frame.h"
#include "comm_cdc.h"
#include "test.h"

/* ---- fake USB stack --------------------------------------------------------------------------------- */
static bool g_connected = true, g_busy;
static uint8_t g_sent[1024];
static size_t g_sent_len;
static unsigned g_transfers;
static uint16_t g_last_len;
static const uint8_t *g_last_buf;

static bool fake_connected(void *ctx) { (void)ctx; return g_connected; }
static bool fake_busy(void *ctx) { (void)ctx; return g_busy; }
static bool fake_send(void *ctx, const uint8_t *data, uint16_t len)
{
    (void)ctx;
    memcpy(&g_sent[g_sent_len], data, len);
    g_sent_len += len;
    g_last_len = len;
    g_last_buf = data;
    g_transfers++;
    g_busy = true;                      /* like CDC_Transmit_FS: busy until the host has read it */
    return true;
}

static uint32_t g_now;
static uint32_t millis(void) { return g_now; }

/* ---- device: echo only ------------------------------------------------------------------------------- */
static comm_t g_comm;
static comm_cdc_t g_cdc;
static uint8_t echo(void *ctx, const comm_request_t *req, comm_reply_t *reply)
{
    (void)ctx;
    memcpy(reply->data, req->data, req->len);
    reply->len = req->len;
    return COMM_OK;
}
static const comm_route_t ROUTES[] = { { 0x12, echo, NULL } };
static const comm_config_t CONFIG = { "cdc-test", 0, 1, 0, 0, NULL, NULL };

static void setup(bool connected)
{
    g_connected = connected;
    g_busy = false;
    g_sent_len = 0;
    g_transfers = 0;
    const cdc_port_t port = { NULL, fake_connected, fake_busy, fake_send };
    CHECK(comm_cdc_bind(&g_cdc, &port, &g_comm, millis));
    CHECK(comm_init(&g_comm, &g_cdc.io, &CONFIG, ROUTES, 1));
}

static void receive(uint8_t seq, uint8_t cmd, const uint8_t *payload, uint8_t len)
{
    uint8_t f[FRAME_MAX_SIZE];
    const size_t n = frame_encode(seq, cmd, payload, len, f, sizeof f);
    /* the host may split a frame over several OUT packets */
    comm_cdc_on_receive(&g_cdc, f, 3);
    comm_cdc_on_receive(&g_cdc, f + 3, (uint32_t)(n - 3));
}

/* ---- tests ------------------------------------------------------------------------------------------- */
static void a_ping_is_answered_in_one_packet(void)
{
    setup(true);
    receive(7, 0x01, NULL, 0);
    comm_cdc_poll(&g_cdc);
    CHECK_EQ(g_transfers, 1u);
    CHECK(g_sent_len > 5u);
    CHECK(g_sent[0] == 0xAA && g_sent[1] == 0x55);
    CHECK_EQ(g_sent[3], 7u);                                  /* SEQ echoed */
    CHECK_EQ(g_sent[4], 0x80u);                               /* ACK */
}

static void a_long_reply_goes_in_packets_and_waits_for_each(void)
{
    setup(true);
    uint8_t data[60];
    for (unsigned i = 0; i < sizeof data; i++) data[i] = (uint8_t)i;
    receive(9, 0x12, data, sizeof data);                      /* reply: 7 + 1 + 60 = 68 bytes */
    comm_cdc_poll(&g_cdc);
    CHECK_EQ(g_transfers, 1u);
    CHECK_EQ(g_last_len, COMM_CDC_PACKET);                    /* never a full 64-byte packet */
    const uint8_t first = g_last_buf[0];
    comm_cdc_poll(&g_cdc);                                    /* still busy: nothing new, buffer untouched */
    CHECK_EQ(g_transfers, 1u);
    CHECK_EQ(g_last_buf[0], first);
    g_busy = false;                                           /* the host read the packet */
    comm_cdc_poll(&g_cdc);
    CHECK_EQ(g_transfers, 2u);
    CHECK_EQ(g_sent_len, 68u);
    CHECK_MEM(&g_sent[6], data, sizeof data);                 /* AA 55 LEN SEQ 80 12 | data */
}

static void nothing_is_queued_before_the_host_connects(void)
{
    setup(false);
    CHECK(!comm_announce_boot(&g_comm));                      /* BOOT at power-up: dropped, not kept for later */
    CHECK_EQ(comm_stats(&g_comm)->tx_dropped, 1u);
    g_connected = true;
    comm_cdc_poll(&g_cdc);
    CHECK_EQ(g_transfers, 0u);
}

static void unplugging_discards_what_was_waiting(void)
{
    setup(true);
    uint8_t data[60] = { 0 };
    receive(3, 0x12, data, sizeof data);
    comm_cdc_poll(&g_cdc);                                    /* first packet out, the rest waits */
    g_connected = false;
    g_busy = false;
    comm_cdc_poll(&g_cdc);
    g_connected = true;
    comm_cdc_poll(&g_cdc);
    CHECK_EQ(g_transfers, 1u);
}

static void a_full_receive_ring_counts_lost_bytes(void)
{
    setup(true);
    static uint8_t junk[COMM_CDC_RX_SIZE + 10];
    memset(junk, 0x11, sizeof junk);
    comm_cdc_on_receive(&g_cdc, junk, sizeof junk);
    CHECK(g_cdc.rx_dropped > 0u);
}

static void bytes_before_bind_are_ignored(void)
{
    static comm_cdc_t fresh;                                  /* zeroed, as at reset */
    comm_cdc_on_receive(&fresh, (const uint8_t *)"x", 1);
    CHECK_EQ(fresh.rx_dropped, 0u);
}

static void an_incomplete_port_is_refused(void)
{
    const cdc_port_t port = { NULL, fake_connected, NULL, fake_send };
    CHECK(!comm_cdc_bind(&g_cdc, &port, &g_comm, millis));
}

int main(void)
{
    RUN(a_ping_is_answered_in_one_packet);
    RUN(a_long_reply_goes_in_packets_and_waits_for_each);
    RUN(nothing_is_queued_before_the_host_connects);
    RUN(unplugging_discards_what_was_waiting);
    RUN(a_full_receive_ring_counts_lost_bytes);
    RUN(bytes_before_bind_are_ignored);
    RUN(an_incomplete_port_is_refused);
    return TEST_SUMMARY();
}
