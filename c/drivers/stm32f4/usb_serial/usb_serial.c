/** @file usb_serial.c @brief The device that the PC sees: descriptors and the CDC class (see usb_serial.h). */
#include "usb_serial.h"

#include "usbd_cdc.h"
#include "usbd_core.h"

/** @cond private */

#define VENDOR 0x0483u
#define PRODUCT 0x5740u   /* ST's virtual serial port */

static USBD_HandleTypeDef usb;
static usb_serial_config_t device;
__ALIGN_BEGIN static uint8_t packet[CDC_DATA_FS_MAX_PACKET_SIZE] __ALIGN_END;

static int8_t on_init(void)
{
    USBD_CDC_SetTxBuffer(&usb, packet, 0u);
    USBD_CDC_SetRxBuffer(&usb, packet);
    return (int8_t)USBD_OK;
}

static int8_t on_deinit(void) { return (int8_t)USBD_OK; }

static int8_t on_control(uint8_t command, uint8_t *data, uint16_t len)
{
    /* 115200 8N1. Means nothing here, but the PC reads back what it has set. */
    static uint8_t line_coding[7] = { 0x00, 0xC2, 0x01, 0x00, 0, 0, 8 };
    if (command == CDC_SET_LINE_CODING && len == sizeof line_coding) memcpy(line_coding, data, sizeof line_coding);
    if (command == CDC_GET_LINE_CODING) memcpy(data, line_coding, sizeof line_coding);
    return (int8_t)USBD_OK;
}

static int8_t on_packet(uint8_t *data, uint32_t *len)
{
    device.on_receive(data, *len);
    USBD_CDC_SetRxBuffer(&usb, packet);
    USBD_CDC_ReceivePacket(&usb);
    return (int8_t)USBD_OK;
}

static int8_t on_sent(uint8_t *data, uint32_t *len, uint8_t endpoint)
{
    (void)data;
    (void)len;
    (void)endpoint;
    return (int8_t)USBD_OK;
}

static USBD_CDC_ItfTypeDef serial_port = { on_init, on_deinit, on_control, on_packet, on_sent };

__ALIGN_BEGIN static uint8_t device_descriptor[USB_LEN_DEV_DESC] __ALIGN_END = {
    USB_LEN_DEV_DESC, USB_DESC_TYPE_DEVICE, 0x00, 0x02, 0x02, 0x02, 0x00, USB_MAX_EP0_SIZE,
    LOBYTE(VENDOR), HIBYTE(VENDOR), LOBYTE(PRODUCT), HIBYTE(PRODUCT), 0x00, 0x02,
    USBD_IDX_MFC_STR, USBD_IDX_PRODUCT_STR, USBD_IDX_SERIAL_STR, USBD_MAX_NUM_CONFIGURATION
};
__ALIGN_BEGIN static uint8_t language[USB_LEN_LANGID_STR_DESC] __ALIGN_END = {
    USB_LEN_LANGID_STR_DESC, USB_DESC_TYPE_STRING, 0x09, 0x04
};
__ALIGN_BEGIN static uint8_t text[USBD_MAX_STR_DESC_SIZ] __ALIGN_END;

static uint8_t *string(const char *value, uint16_t *len)
{
    USBD_GetString((uint8_t *)(uintptr_t)value, text, len);
    return text;
}

static uint8_t *describe_device(USBD_SpeedTypeDef speed, uint16_t *len)
{
    (void)speed;
    *len = sizeof device_descriptor;
    return device_descriptor;
}

static uint8_t *describe_language(USBD_SpeedTypeDef speed, uint16_t *len)
{
    (void)speed;
    *len = sizeof language;
    return language;
}

static uint8_t *describe_maker(USBD_SpeedTypeDef speed, uint16_t *len)
{
    (void)speed;
    return string(device.maker, len);
}

static uint8_t *describe_product(USBD_SpeedTypeDef speed, uint16_t *len)
{
    (void)speed;
    return string(device.product, len);
}

static uint8_t *describe_serial(USBD_SpeedTypeDef speed, uint16_t *len)   /* the chip's own number: 96 bits */
{
    char digits[25];
    (void)speed;
    for (int i = 0; i < 24; ++i) {
        const uint32_t word = ((const volatile uint32_t *)UID_BASE)[i / 8];
        digits[i] = "0123456789ABCDEF"[(word >> (28 - 4 * (i % 8))) & 15u];
    }
    digits[24] = '\0';
    return string(digits, len);
}

static uint8_t *describe_configuration(USBD_SpeedTypeDef speed, uint16_t *len)
{
    (void)speed;
    return string("Serial", len);
}

static USBD_DescriptorsTypeDef descriptors = {
    describe_device, describe_language, describe_maker, describe_product, describe_serial, describe_configuration, describe_configuration
};

/** @endcond */

void usb_serial_begin(const usb_serial_config_t *config, uint32_t cpu_hz)
{
    device = *config;
    SysTick_Config(cpu_hz / 1000u);
    USBD_Init(&usb, &descriptors, 0u);
    USBD_RegisterClass(&usb, USBD_CDC_CLASS);
    USBD_CDC_RegisterInterface(&usb, &serial_port);
    USBD_Start(&usb);
}

bool usb_serial_connected(void) { return usb.dev_state == USBD_STATE_CONFIGURED; }

bool usb_serial_busy(void)
{
    const USBD_CDC_HandleTypeDef *state = (const USBD_CDC_HandleTypeDef *)usb.pClassDataCmsit[usb.classId];
    return state != NULL && state->TxState != 0u;
}

bool usb_serial_send(const uint8_t *data, uint16_t len)
{
    HAL_NVIC_DisableIRQ(OTG_FS_IRQn);   /* the interrupt works on the same state */
    USBD_CDC_SetTxBuffer(&usb, (uint8_t *)(uintptr_t)data, len);
    const bool taken = USBD_CDC_TransmitPacket(&usb) == (uint8_t)USBD_OK;
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
    return taken;
}

uint32_t usb_serial_millis(void) { return HAL_GetTick(); }
