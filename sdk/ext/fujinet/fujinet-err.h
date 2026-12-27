/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О65: the codes of fujinet-lib's calls and of a FujiNet's network device, by their numbers (fujinet-network.h). */
#ifndef FUJINET_ERR_H
#define FUJINET_ERR_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint8_t FN_ERR;
enum {                                  /* what the calls return (network_read: negative) */
	FN_ERR_OK = 0, FN_ERR_IO_ERROR = 1, FN_ERR_BAD_CMD = 2, FN_ERR_OFFLINE = 3, FN_ERR_WARNING = 4, FN_ERR_NO_DEVICE = 5, FN_ERR_UNKNOWN = 255
};
enum {                                  /* fn_network_error: the device's own; those this layer gives */
	NETWORK_SUCCESS = 1,
	NETWORK_ERROR_END_OF_FILE = 136,
	NETWORK_ERROR_GENERAL_TIMEOUT = 138,
	NETWORK_ERROR_GENERAL = 144,
	NETWORK_ERROR_NOT_IMPLEMENTED = 146,
	NETWORK_ERROR_INVALID_DEVICESPEC = 165,
	NETWORK_ERROR_ACCESS_DENIED = 167,
	NETWORK_ERROR_FILE_NOT_FOUND = 170,
	NETWORK_ERROR_CONNECTION_REFUSED = 200,
	NETWORK_ERROR_NETWORK_UNREACHABLE = 201,
	NETWORK_ERROR_NETWORK_DOWN = 203,
	NETWORK_ERROR_CONNECTION_RESET = 204,
	NETWORK_ERROR_NOT_CONNECTED = 207,
	NETWORK_ERROR_SERVICE_NOT_AVAILABLE = 210,
	NETWORK_ERROR_CONNECTION_ABORTED = 211,
	NETWORK_ERROR_CLIENT_GENERAL = 214,
	NETWORK_ERROR_SERVER_GENERAL = 215,
	NETWORK_ERROR_COULD_NOT_ALLOCATE_BUFFERS = 255
};
#endif
