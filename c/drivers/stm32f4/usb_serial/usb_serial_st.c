/** @file usb_serial_st.c @brief Connects ST's USB device library with its driver of the USB controller. */
#include "usbd_cdc.h"
#include "usbd_core.h"

/* The names and parameters are ST's. */
/** @cond */

static PCD_HandleTypeDef pcd;

static USBD_StatusTypeDef result(HAL_StatusTypeDef status)
{
    return status == HAL_OK ? USBD_OK : status == HAL_BUSY ? USBD_BUSY : USBD_FAIL;
}
static USBD_HandleTypeDef *device(PCD_HandleTypeDef *p) { return (USBD_HandleTypeDef *)p->pData; }

void SysTick_Handler(void);
void OTG_FS_IRQHandler(void);

void SysTick_Handler(void) { HAL_IncTick(); }
void OTG_FS_IRQHandler(void) { HAL_PCD_IRQHandler(&pcd); }

void HAL_PCD_MspInit(PCD_HandleTypeDef *p)
{
    (void)p;
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef pins = { 0 };
    pins.Pin = GPIO_PIN_11 | GPIO_PIN_12;
    pins.Mode = GPIO_MODE_AF_PP;
    pins.Pull = GPIO_NOPULL;
    pins.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    pins.Alternate = GPIO_AF10_OTG_FS;
    HAL_GPIO_Init(GPIOA, &pins);
    __HAL_RCC_USB_OTG_FS_CLK_ENABLE();
    HAL_NVIC_SetPriority(OTG_FS_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(OTG_FS_IRQn);
}

void HAL_PCD_SetupStageCallback(PCD_HandleTypeDef *p) { USBD_LL_SetupStage(device(p), (uint8_t *)p->Setup); }
void HAL_PCD_DataOutStageCallback(PCD_HandleTypeDef *p, uint8_t ep) { USBD_LL_DataOutStage(device(p), ep, p->OUT_ep[ep].xfer_buff); }
void HAL_PCD_DataInStageCallback(PCD_HandleTypeDef *p, uint8_t ep) { USBD_LL_DataInStage(device(p), ep, p->IN_ep[ep].xfer_buff); }
void HAL_PCD_SOFCallback(PCD_HandleTypeDef *p) { USBD_LL_SOF(device(p)); }
void HAL_PCD_ResetCallback(PCD_HandleTypeDef *p)
{
    USBD_LL_SetSpeed(device(p), USBD_SPEED_FULL);
    USBD_LL_Reset(device(p));
}
void HAL_PCD_SuspendCallback(PCD_HandleTypeDef *p) { USBD_LL_Suspend(device(p)); }
void HAL_PCD_ResumeCallback(PCD_HandleTypeDef *p) { USBD_LL_Resume(device(p)); }
void HAL_PCD_ConnectCallback(PCD_HandleTypeDef *p) { USBD_LL_DevConnected(device(p)); }
void HAL_PCD_DisconnectCallback(PCD_HandleTypeDef *p) { USBD_LL_DevDisconnected(device(p)); }

USBD_StatusTypeDef USBD_LL_Init(USBD_HandleTypeDef *usb)
{
    pcd.Instance = USB_OTG_FS;
    pcd.Init.dev_endpoints = 4;
    pcd.Init.speed = PCD_SPEED_FULL;
    pcd.Init.phy_itface = PCD_PHY_EMBEDDED;
    pcd.Init.vbus_sensing_enable = DISABLE;
    pcd.pData = usb;
    usb->pData = &pcd;
    if (HAL_PCD_Init(&pcd) != HAL_OK) return USBD_FAIL;
    /* 320 words of memory in the controller: receiving, control, data, notifications. */
    HAL_PCDEx_SetRxFiFo(&pcd, 0x80);
    HAL_PCDEx_SetTxFiFo(&pcd, 0, 0x40);
    HAL_PCDEx_SetTxFiFo(&pcd, 1, 0x70);
    HAL_PCDEx_SetTxFiFo(&pcd, 2, 0x10);
    return USBD_OK;
}
USBD_StatusTypeDef USBD_LL_DeInit(USBD_HandleTypeDef *usb)
{
    (void)usb;
    return result(HAL_PCD_DeInit(&pcd));
}
USBD_StatusTypeDef USBD_LL_Start(USBD_HandleTypeDef *usb)
{
    (void)usb;
    return result(HAL_PCD_Start(&pcd));
}
USBD_StatusTypeDef USBD_LL_Stop(USBD_HandleTypeDef *usb)
{
    (void)usb;
    return result(HAL_PCD_Stop(&pcd));
}
USBD_StatusTypeDef USBD_LL_OpenEP(USBD_HandleTypeDef *usb, uint8_t ep, uint8_t type, uint16_t size)
{
    (void)usb;
    return result(HAL_PCD_EP_Open(&pcd, ep, size, type));
}
USBD_StatusTypeDef USBD_LL_CloseEP(USBD_HandleTypeDef *usb, uint8_t ep)
{
    (void)usb;
    return result(HAL_PCD_EP_Close(&pcd, ep));
}
USBD_StatusTypeDef USBD_LL_FlushEP(USBD_HandleTypeDef *usb, uint8_t ep)
{
    (void)usb;
    return result(HAL_PCD_EP_Flush(&pcd, ep));
}
USBD_StatusTypeDef USBD_LL_StallEP(USBD_HandleTypeDef *usb, uint8_t ep)
{
    (void)usb;
    return result(HAL_PCD_EP_SetStall(&pcd, ep));
}
USBD_StatusTypeDef USBD_LL_ClearStallEP(USBD_HandleTypeDef *usb, uint8_t ep)
{
    (void)usb;
    return result(HAL_PCD_EP_ClrStall(&pcd, ep));
}
uint8_t USBD_LL_IsStallEP(USBD_HandleTypeDef *usb, uint8_t ep)
{
    (void)usb;
    return (ep & 0x80u) != 0u ? pcd.IN_ep[ep & 0x7Fu].is_stall : pcd.OUT_ep[ep & 0x7Fu].is_stall;
}
USBD_StatusTypeDef USBD_LL_SetUSBAddress(USBD_HandleTypeDef *usb, uint8_t address)
{
    (void)usb;
    return result(HAL_PCD_SetAddress(&pcd, address));
}
USBD_StatusTypeDef USBD_LL_Transmit(USBD_HandleTypeDef *usb, uint8_t ep, uint8_t *bytes, uint32_t size)
{
    (void)usb;
    return result(HAL_PCD_EP_Transmit(&pcd, ep, bytes, size));
}
USBD_StatusTypeDef USBD_LL_PrepareReceive(USBD_HandleTypeDef *usb, uint8_t ep, uint8_t *bytes, uint32_t size)
{
    (void)usb;
    return result(HAL_PCD_EP_Receive(&pcd, ep, bytes, size));
}
uint32_t USBD_LL_GetRxDataSize(USBD_HandleTypeDef *usb, uint8_t ep)
{
    (void)usb;
    return HAL_PCD_EP_GetRxCount(&pcd, ep);
}
void USBD_LL_Delay(uint32_t ms) { HAL_Delay(ms); }

/* The library asks for one block, the state of the serial port. */
void *USBD_static_malloc(uint32_t size)
{
    static uint32_t block[sizeof(USBD_CDC_HandleTypeDef) / 4 + 1];
    return size <= sizeof(block) ? block : NULL;
}
void USBD_static_free(void *p) { (void)p; }

/** @endcond */
