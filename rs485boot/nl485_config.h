#ifndef NL_CONFIG_H
#include <avr/wdt.h>
#include <avr/pgmspace.h>
#include <avr/interrupt.h>


// XXX notes
/*
 *
 * BOOTSZ, word sizes etc. on page 293
 * SPM_PAGESIZE is 128 Byte on m328p
 */

/* time in seconds to wait */
#define BL485_WAIT_TIME 5

/* Maximum size of packets transmitted and received by this
 * bootloader.
 */
#define NL_PACKETSIZE SPM_PAGESIZE+5

/* the position in the eeprom where the device's network address is stored at */
#define NL_ADDRESSPOS 0

/* define how many bytes to use for the address field. this will also add approx. 50 bytes
 * to the binary (!)
 **/

/* the maximum counter value before the nakkaloader starts booting the application.
 */
#define NL_MAXCOUNT 0x3fffff

/* set verbosity for bootloader (0 to 2)
 *
 * setting this to values greater than 0 will add a few bytes to the binary.
 *
 * Verbosity Levels:
 *
 * 0 - STFU-Level - don't even complain on errors.
 * 1 - Complain on errors
 * 2 - Send additional debug information
 *
 * */

#endif
