/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */
/* О65: fujinet-lib's application keys (small values a program keeps) as files
 * fn<creator><app><key>.key in the settings' folder, hexadecimal, as on a
 * FujiNet's card. The creators' numbers: fujinet.online/wiki, "SIO Command $DC Open App Key". */
#ifndef FUJINET_FUJI_H
#define FUJINET_FUJI_H
#include "fujinet-err.h"

enum AppKeySize { DEFAULT = 0, SIZE_256 = 2 };         /* 64 bytes at most, 256 */
extern uint16_t ak_creator_id;
extern uint8_t ak_app_id;
extern enum AppKeySize ak_appkey_size;
#define fuji_set_appkey_details(creator, app, size) (ak_creator_id = (creator), ak_app_id = (app), ak_appkey_size = (size))
bool fuji_read_appkey(uint8_t key_id, uint16_t *count, uint8_t *data);         /* data: the size's bytes + 2 */
bool fuji_write_appkey(uint8_t key_id, uint16_t count, uint8_t *data);
#endif
