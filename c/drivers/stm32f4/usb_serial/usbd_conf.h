/** @file usbd_conf.h @brief Settings that ST's USB device library asks for; included by the library. */
#ifndef USBD_CONF_H
#define USBD_CONF_H

/** @cond */
#include <stdlib.h>
#include <string.h>

#include "stm32f4xx_hal.h"

#define USBD_MAX_NUM_INTERFACES 1u
#define USBD_MAX_NUM_CONFIGURATION 1u
#define USBD_MAX_STR_DESC_SIZ 0x100u
#define USBD_SELF_POWERED 1u
#define USBD_DEBUG_LEVEL 0u

#define USBD_malloc (void *)USBD_static_malloc
#define USBD_free USBD_static_free
#define USBD_memset memset
#define USBD_memcpy memcpy
#define USBD_Delay HAL_Delay

#define USBD_UsrLog(...) do {} while (0)
#define USBD_ErrLog(...) do {} while (0)
#define USBD_DbgLog(...) do {} while (0)

#ifdef __cplusplus
extern "C" {
#endif
void *USBD_static_malloc(uint32_t size);
void USBD_static_free(void *p);
#ifdef __cplusplus
}
#endif

/** @endcond */

#endif /* USBD_CONF_H */
