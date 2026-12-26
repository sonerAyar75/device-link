/**
 * @file comm_config.h
 * @brief Compile-time sizes and timings of the comm library.
 *
 * Every value can be overridden with -D on the command line, or by defining COMM_USER_CONFIG and providing a
 * "comm_user_config.h" on the include path. Both ends of a link must agree on COMM_MAX_PAYLOAD only as an upper
 * bound: a device announces its own value in the PING reply.
 *
 * Every C and C++ file that includes comm.h must be compiled with the same values, because they set the size of
 * comm_t. A wrong size overwrites memory without any message from the linker.
 */
#ifndef COMM_CONFIG_H
#define COMM_CONFIG_H

#ifdef COMM_USER_CONFIG
#include "comm_user_config.h"
#endif

/** @addtogroup comm_wire
 *  @{
 */

/** Largest payload of one frame (bytes, 16 … 250). Sets the RAM use: comm_t is 288 bytes at 64 and grows by about
 *  3 bytes per payload byte.
 *
 *  A frame also has to fit into the send buffer of the driver, or its reply is dropped every time: at most 121 with
 *  the AVR driver (128-byte buffer) and at most 249 with the USB adapter (256-byte buffer). */
#ifndef COMM_MAX_PAYLOAD
#define COMM_MAX_PAYLOAD 64
#endif

/** A frame whose bytes stop arriving for this long is abandoned (ms; 0 = never). Checked by comm_poll(). */
#ifndef COMM_INTERBYTE_TIMEOUT_MS
#define COMM_INTERBYTE_TIMEOUT_MS 50u
#endif

#if COMM_MAX_PAYLOAD < 16 || COMM_MAX_PAYLOAD > 250
#error "COMM_MAX_PAYLOAD must be between 16 and 250"
#endif

/** @} */

#endif /* COMM_CONFIG_H */
