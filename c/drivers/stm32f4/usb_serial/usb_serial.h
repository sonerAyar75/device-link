/**
 * @file usb_serial.h
 * @brief The USB connector of an STM32F4 (OTG FS: PA11, PA12) as a serial port of the PC, on ST's USB device library.
 *
 * Knows nothing about any protocol; its functions fit the port of comm_cdc.h. For a firmware without CubeMX: CubeMX
 * generates code for the same job.
 *
 * The files need the USB device library and the HAL driver of the STM32CubeF4 package, the macro USE_HAL_DRIVER, and a
 * clock of exactly 48 MHz for USB. They bring OTG_FS_IRQHandler and SysTick_Handler. In a static library, link all of it
 * (`--whole-archive`): the handlers replace weak ones, which the linker would otherwise keep.
 *
 * The chip has just one such connector, and ST's library calls back into plain functions, hence no instance.
 */
#ifndef USB_SERIAL_H
#define USB_SERIAL_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @addtogroup usb_serial_stm32
 *  @{
 */

/** What the PC is told about the device. Windows needs no driver: vendor and product are those of ST's virtual port. */
typedef struct {
    const char *maker;     /**< at most 126 characters; must stay */
    const char *product;   /**< at most 126 characters; must stay */
    /** Gets the bytes from the PC. Runs in the interrupt, so it must return quickly. */
    void (*on_receive)(const uint8_t *data, uint32_t len);
} usb_serial_config_t;

/**
 * Starts USB, and SysTick with 1 ms, which ST's library needs.
 * @param config  Copied.
 * @param cpu_hz  Speed of the processor.
 */
void usb_serial_begin(const usb_serial_config_t *config, uint32_t cpu_hz);

/**
 * Whether a PC has set the port up.
 * @return false without cable or driver.
 */
bool usb_serial_connected(void);

/**
 * Whether the last transfer is still running; its bytes must stay as they are until then.
 * @return false when the next one can start.
 */
bool usb_serial_busy(void);

/**
 * Starts to send. From the main loop only.
 * @param data  Must stay as they are while usb_serial_busy().
 * @param len   Number of bytes.
 * @return false when it is not connected or busy.
 */
bool usb_serial_send(const uint8_t *data, uint16_t len);

/**
 * Time base, counted by SysTick.
 * @return ms since usb_serial_begin(); wraps around after 49 days.
 */
uint32_t usb_serial_millis(void);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* USB_SERIAL_H */
