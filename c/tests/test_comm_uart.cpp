/**
 * @file test_comm_uart.cpp
 * @brief The UART adapter from C++, with a fake driver written in C: it links only when the headers say extern "C".
 */
#include "comm_uart.h"
#include "fake_uart.h"
#include "test.h"
#include "tick.h"

namespace {

uart_t g_uart;
comm_t g_comm;
comm_uart_t g_link;
bool g_up;

uint8_t echo(void *, const comm_request_t *request, comm_reply_t *reply)
{
    memcpy(reply->data, request->data, request->len);
    reply->len = request->len;
    return COMM_OK;
}

const comm_route_t kRoutes[] = { { 0x12, echo, nullptr } };
const comm_config_t kConfig = { "uart-test", 0, 1, 0, 100, [](void *, bool up) { g_up = up; }, nullptr };

void setup()
{
    g_wire = fake_wire_t{};
    g_up = false;
    comm_uart_bind(&g_link, &g_uart, &g_comm, tick_millis);
    CHECK(comm_init(&g_comm, &g_link.io, &kConfig, kRoutes, 1));
}

void arrive(uint8_t seq, const uint8_t *payload, uint8_t len)
{
    g_wire.in_len += frame_encode(seq, 0x12, payload, len, &g_wire.in[g_wire.in_len], sizeof g_wire.in - g_wire.in_len);
}

void a_request_longer_than_one_read_is_answered()
{
    setup();
    uint8_t payload[50];
    for (uint8_t i = 0; i < sizeof payload; i++) payload[i] = i;
    arrive(7, payload, sizeof payload);
    comm_uart_poll(&g_link);
    CHECK_EQ(g_wire.in_read, g_wire.in_len);
    CHECK_EQ(g_wire.out_len, sizeof payload + 8u);   /* frame around the echoed code and the data */
    CHECK_EQ(g_wire.out[3], 7u);
    CHECK_EQ(g_wire.out[4], 0x80u);
    CHECK_MEM(&g_wire.out[6], payload, sizeof payload);
}

void a_full_send_buffer_loses_the_reply_but_not_the_link()
{
    setup();
    const uint8_t payload[] = { 1 };
    g_wire.full = true;
    arrive(1, payload, 1);
    comm_uart_poll(&g_link);
    CHECK_EQ(g_wire.out_len, 0u);
    CHECK_EQ(g_comm.stats.tx_dropped, 1u);

    g_wire.full = false;
    arrive(1, payload, 1);                           /* the host asks again */
    comm_uart_poll(&g_link);
    CHECK_EQ(g_wire.out_len, 9u);
    CHECK_EQ(g_comm.stats.duplicates, 1u);
}

void polling_notices_a_silent_host()
{
    setup();
    arrive(1, nullptr, 0);
    comm_uart_poll(&g_link);
    CHECK(g_up);
    g_wire.now_ms += 101;
    comm_uart_poll(&g_link);
    CHECK(!g_up);
}

void the_driver_can_be_used_directly()
{
    setup();
    const uint8_t hello[] = { 'h', 'i' };
    CHECK(uart_write(&g_uart, hello, sizeof hello));
    CHECK_MEM(g_wire.out, hello, sizeof hello);
}

}  // namespace

int main()
{
    RUN(a_request_longer_than_one_read_is_answered);
    RUN(a_full_send_buffer_loses_the_reply_but_not_the_link);
    RUN(polling_notices_a_silent_host);
    RUN(the_driver_can_be_used_directly);
    return TEST_SUMMARY();
}
