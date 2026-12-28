#pragma once

#define ZIFI_STR_HELPER(x) #x
#define ZIFI_STR(x) ZIFI_STR_HELPER(x)

#define PROD_VER0 0
#define PROD_VER1 6
#define PROD_VER2 4
#define PROD_VER_STRING ZIFI_STR(PROD_VER0) "." ZIFI_STR(PROD_VER1) "." ZIFI_STR(PROD_VER2)
#define CP_STRING "ESP32 SPI WiFi Module, ver." PROD_VER_STRING ", (c) TS-Labs"

#define API_VER 1
#define FEAT_VER 10
#define API_VER_STRING ZIFI_STR(API_VER)
#define FEAT_VER_STRING ZIFI_STR(FEAT_VER)
#define API_STRING "API version: " API_VER_STRING ", feature version: " FEAT_VER_STRING

// Registers
enum
{
  ESP_REG_COMMAND     = 0x00,  // 1 byte
  ESP_REG_STATUS      = 0x01,  // 1 byte

  // String commands
  ESP_REG_STRING_TYPE = 0x02,  // 1 byte
  ESP_REG_STRING_SIZE = 0x02,  // 1 byte
  ESP_REG_STRING_DATA = 0x03,  // byte array

  // Version commands
  ESP_REG_API         = 0x02,  // 1 byte
  ESP_REG_FEAT        = 0x03,  // 2 bytes
  ESP_REG_VER0        = 0x05,  // 1 byte
  ESP_REG_VER1        = 0x06,  // 1 byte
  ESP_REG_VER2        = 0x07,  // 1 byte

  // Object commands and data transmission commands
  ESP_REG_OBJ_TYPE    = 0x02,  // 1 byte
  ESP_REG_DATA_SIZE   = 0x03,  // 4 bytes
  ESP_REG_DATA_OFFSET = 0x07,  // 4 bytes
  ESP_REG_OBJ_HANDLE  = 0x0B,  // 1 byte

  // Lib commands
  ESP_REG_FUNC        = 0x02,  // 1 byte
  ESP_REG_OPT         = 0x03,  // 1 byte
  ESP_REG_ARG         = 0x03,  // 4 bytes
  ESP_REG_RETVAL      = 0x07,  // 4 bytes
  ESP_REG_ARR1_HANDLE = 0x0C,  // 1 byte
  ESP_REG_ARR2_HANDLE = 0x0D,  // 1 byte
  ESP_REG_ARR3_HANDLE = 0x0E,  // 1 byte
  ESP_REG_LIB_HANDLE  = 0x0F,  // 1 byte

  // Network commands
  ESP_REG_NETSTATE    = 0x02,
  ESP_REG_IP          = 0x2C, // 4 bytes
  ESP_REG_OWN_IP      = 0x30, // 4 bytes
  ESP_REG_MASK        = 0x34, // 4 bytes
  ESP_REG_GATE        = 0x38, // 4 bytes

  // Stats commands
  ESP_EXEC_TIME       = 0x3C, // 4 bytes

  // SFX commands
  ESP_REG_SFX_CHANNEL        = 0x02, // 1 byte
  ESP_REG_SFX_GROUP          = 0x03, // 1 byte
  ESP_REG_SFX_VOLUME         = 0x04, // 1 byte
  ESP_REG_SFX_PAN            = 0x05, // 1 byte
  ESP_REG_SFX_PITCH          = 0x06, // 2 bytes, Q4.8 little-endian

  ESP_REG_SFX_STATE_ACTIVE   = 0x10, // 1 byte
  ESP_REG_SFX_STATE_HANDLE   = 0x11, // 1 byte
  ESP_REG_SFX_STATE_GROUP    = 0x12, // 1 byte
  ESP_REG_SFX_STATE_ORDER    = 0x13, // 1 byte
  ESP_REG_SFX_STATE_VOLUME   = 0x14, // 1 byte
  ESP_REG_SFX_STATE_PAN      = 0x15, // 1 byte
  ESP_REG_SFX_STATE_PITCH    = 0x16, // 2 bytes, Q4.8 little-endian
  ESP_REG_SFX_STATE_RATE     = 0x18, // 4 bytes
  ESP_REG_SFX_STATE_FRAMES   = 0x1C, // 4 bytes
  ESP_REG_SFX_STATE_POSITION = 0x20, // 4 bytes
  ESP_REG_SFX_STATE_BITS     = 0x24, // 2 bytes
  ESP_REG_SFX_STATE_CHANNELS = 0x26, // 1 byte
  ESP_REG_SFX_STATE_SIGNED   = 0x27, // 1 byte

  // Track (XM/MOD/S3M) get-state/get-info commands
  ESP_REG_TRACK_STATUS        = 0x28, // 1 byte: TRACK_OBJ_ST_STOPPED / TRACK_OBJ_ST_PLAYING
  ESP_REG_TRACK_IS_CURRENT    = 0x29, // 1 byte: 1 if this handle is the one currently loaded in the player
  ESP_REG_TRACK_PATTERN_INDEX = 0x2A, // 1 byte: position in the order/pattern-table list
  ESP_REG_TRACK_PATTERN       = 0x2B, // 1 byte: pattern number
  ESP_REG_TRACK_ROW           = 0x2C, // 1 byte: current row within the pattern
  ESP_REG_TRACK_SAMPLES       = 0x2D, // 4 bytes: samples elapsed since track start
  ESP_REG_TRACK_BPM           = 0x31, // 2 bytes
  ESP_REG_TRACK_TEMPO         = 0x33, // 2 bytes
  ESP_REG_TRACK_LOOP_COUNT    = 0x35, // 1 byte
  ESP_REG_TRACK_TOTAL_SAMPLES = 0x36, // 4 bytes: length of one full pass through the song, computed once at load time
  ESP_REG_TRACK_MAX_LOOP_COUNT = 0x3A, // 1 byte: see ESP_CMD_TRACK_SET_PARAMS

  // VFS bridge commands (SMB2 network share <-> Wild Commander local storage)
  ESP_REG_VFS_PENDING  = 0x02, // 1 byte: 1 if a request is waiting, else 0
  // NOTE: ESP_CMD_VFS_POLL's output also includes ESP_REG_DATA_SIZE (0x03,
  // 4 bytes) - VFS_OP must not overlap that range, unlike most register
  // reuse in this header, since both are read back from the SAME command.
  ESP_REG_VFS_OP       = 0x36, // 1 byte: VFS_OP_* (see below) - meaning of the payload from ESP_CMD_VFS_GET_REQUEST_DATA
  ESP_REG_VFS_STATUS   = 0x02, // 1 byte: i: 0=success, nonzero=error (ESP_CMD_VFS_SUBMIT_RESULT)
  ESP_REG_VFS_MAX_BLOCKS = 0x38, // u8: SERVER_STATE output, request capacity in 512-byte blocks; caller clears for legacy hosts

  // Audio stream commands
  ESP_REG_AUDIO_FORMAT       = 0x02, // 1 byte, AUDIO_START: AUDIO_FMT_*
  ESP_REG_AUDIO_PARAM        = 0x02, // 1 byte, AUDIO_PAUSE: 1 pause / 0 go on; AUDIO_VOLUME: attenuation, 0.5 dB steps (0 full, #FE silence)
  // State, after AUDIO_GET_STATE and AUDIO_PUSH (not over ESP_REG_DATA_SIZE of PUSH)
  ESP_REG_AUDIO_STATE        = 0x10, // 1 byte, AUDIO_ST_*
  ESP_REG_AUDIO_FMT          = 0x11, // 1 byte, AUDIO_FMT_* found (0 before the decoder opened)
  ESP_REG_AUDIO_CHANNELS     = 0x12, // 1 byte, of the source
  ESP_REG_AUDIO_FLAGS        = 0x13, // 1 byte, AUDIO_FLAG_*
  ESP_REG_AUDIO_FREE         = 0x14, // 4 bytes, bytes the next PUSHes may take
  ESP_REG_AUDIO_RATE         = 0x18, // 4 bytes, sample rate of the source, Hz
  ESP_REG_AUDIO_PLAYED       = 0x1C, // 4 bytes, source frames played since START / FLUSH
  ESP_REG_AUDIO_TOTAL        = 0x20, // 4 bytes, frames of the stream from its header, 0: not known
  ESP_REG_AUDIO_BUFFERED     = 0x24, // 4 bytes, host bytes not decoded yet
  ESP_REG_AUDIO_UNDERRUNS    = 0x28, // 2 bytes, times the sound ran out while playing
  ESP_REG_AUDIO_ERROR        = 0x2A, // 1 byte, status of the failure in AUDIO_ST_ERROR
  ESP_REG_AUDIO_BITS         = 0x2B, // 1 byte, bits per sample of the source (0: compressed)
  ESP_REG_AUDIO_BITRATE      = 0x2C, // 4 bytes, bits per second of the stream, 0: not known (AAC, M4A, radio)
  ESP_REG_AUDIO_META_SEQ     = 0x30, // 1 byte, + 1 at every new station name / title (AUDIO_GET_META)
  ESP_REG_AUDIO_LENGTH       = 0x31, // 4 bytes, AUDIO_URL_FILE: bytes of the file, 0: not known
  ESP_REG_AUDIO_POS          = 0x35, // 4 bytes, file offset of the next byte the decoder takes

  // AUDIO_GET_VIS (levels: 0.5 dB steps, 0 = -60 dB or less, 120 = 0 dB, up to 127)
  ESP_REG_VIS_BANDS          = 0x10, // 16 bytes, band levels, 40 Hz .. 16 kHz, low first
  ESP_REG_VIS_PEAK_L         = 0x20, // 1 byte, peak level of the left channel
  ESP_REG_VIS_PEAK_R         = 0x21, // 1 byte, of the right
  ESP_REG_VIS_FLAGS          = 0x22, // 1 byte, AUDIO_VIS_FLAG_*
  ESP_REG_VIS_SEQ            = 0x23, // 1 byte, + 1 at every analysis (50 a second)
};

// Commands
enum
{
  ESP_CMD_NOP                   = 0x00, // (no parameters)
  ESP_CMD_GET_INFO_STR          = 0x01, // i: ESP_REG_STRING_TYPE
                                        // o: ESP_REG_STRING_SIZE, ESP_REG_STRING_DATA
  ESP_CMD_GET_VER               = 0x02, // o: ESP_REG_API, ESP_REG_FEAT, ESP_REG_VER0..2
  ESP_CMD_GET_CHIP_INFO         = 0x03, // +++

  ESP_CMD_GET_NETSTATE          = 0x11, // o: ESP_REG_NETSTATE
  ESP_CMD_WSCAN                 = 0x12, // (no parameters)
  ESP_CMD_SET_AP_NAME           = 0x13, // i: ESP_REG_STRING_SIZE, ESP_REG_STRING_DATA
  ESP_CMD_SET_AP_PWD            = 0x14, // i: ESP_REG_STRING_SIZE, ESP_REG_STRING_DATA
  ESP_CMD_AP_CONNECT            = 0x16, // (no parameters)
  ESP_CMD_AP_DISCONNECT         = 0x17, // (no parameters)
  ESP_CMD_SET_URL               = 0x18, // (no parameters)
  ESP_CMD_GET_IP                = 0x19, // o: ESP_REG_IP
  ESP_CMD_HTTP_GET              = 0x20, // +++
  ESP_CMD_HTTPS_GET             = 0x21, // (no parameters)
                                        // o: ESP_REG_OBJ_HANDLE, ESP_REG_DATA_SIZE
  ESP_CMD_GOPHER_GET            = 0x22, // (no parameters)
                                        // o: ESP_REG_OBJ_HANDLE, ESP_REG_DATA_SIZE
  ESP_CMD_HTTP_STREAM_START     = 0x23, // (no parameters)
                                        // o: ESP_REG_DATA_SIZE (total size)
  ESP_CMD_HTTPS_STREAM_START    = 0x24, // (no parameters)
                                        // o: ESP_REG_DATA_SIZE (total size)
  ESP_CMD_GOPHER_STREAM_START   = 0x25, // (no parameters)
                                        // o: ESP_REG_DATA_SIZE (total size)
  ESP_CMD_STREAM_READ           = 0x26, // (no parameters)
                                        // o: ESP_REG_DATA_SIZE (chunk size)
                                        // (DMA read like ESP_CMD_READ_OBJECT)
  ESP_CMD_STREAM_CLOSE          = 0x27, // (no parameters)

  // VFS bridge: a small generic pipe, not one opcode per filesystem
  // operation - the actual op (VFS_OP_STAT/READDIR/OPEN/READ/WRITE/CLOSE/
  // DELETE/MKDIR/RMDIR) travels inside the request payload, mirroring how
  // the fake filesystem's own Vfs_Dispatch works. The Z80 side polls
  // ESP_CMD_VFS_POLL on every idle tick; when a request is pending it
  // fetches the payload, does the real filesystem op locally through WC,
  // and posts the result back.
  ESP_CMD_VFS_SERVER_START      = 0x28, // i: ESP_REG_STRING_SIZE, ESP_REG_STRING_DATA (share name)
  ESP_CMD_VFS_SERVER_STOP       = 0x29, // (no parameters)
  ESP_CMD_VFS_SERVER_STATE      = 0x2E, // o: DATA_SIZE bits: 1=ELF attached, 2=busy
  ESP_CMD_VFS_POLL              = 0x2A, // o: ESP_REG_VFS_PENDING, ESP_REG_VFS_OP, ESP_REG_DATA_SIZE (request payload length, if pending)
  ESP_CMD_VFS_GET_REQUEST_DATA  = 0x2B, // o: ESP_REG_DATA_SIZE (DMA read like ESP_CMD_READ_OBJECT)
  ESP_CMD_VFS_SUBMIT_RESULT     = 0x2C, // i: ESP_REG_VFS_STATUS, ESP_REG_DATA_SIZE (DMA write like ESP_CMD_WRITE_OBJECT)

  ESP_CMD_WEATHER_GET           = 0x2D, // i: OBJ_HANDLE -> country\0zip\0 (DATA/DATAF)
                                        // o: new OBJ_HANDLE, DATA_OFFSET=0, DATA_SIZE=90

  ESP_CMD_TRACK_INIT            = 0xA0, // i: ESP_REG_OBJ_HANDLE
  ESP_CMD_TRACK_PLAY            = 0xA1, // i: ESP_REG_OBJ_HANDLE
  ESP_CMD_TRACK_STOP            = 0xA2, // (no parameters)
  ESP_CMD_TRACK_RESET           = 0xA3, // i: ESP_REG_OBJ_HANDLE, stop playback and reset XMC context to start
  ESP_CMD_TRACK_SET_VOLUME      = 0xA4, // +++
  ESP_CMD_TRACK_SET_S_RATE      = 0xA5, // +++
  ESP_CMD_TRACK_SET_PARAMS      = 0xA6, // i: ESP_REG_OBJ_HANDLE, ESP_REG_TRACK_MAX_LOOP_COUNT
                                        // (0 = loop forever, the default; N = stop playback after N loops)
  ESP_CMD_TRACK_SET_POS         = 0xA7, // +++
  ESP_CMD_TRACK_GET_INFO        = 0xA8, // i: ESP_REG_OBJ_HANDLE
                                        // o: ESP_REG_TRACK_STATUS, ESP_REG_TRACK_IS_CURRENT,
                                        //    ESP_REG_TRACK_PATTERN_INDEX, ESP_REG_TRACK_PATTERN, ESP_REG_TRACK_ROW,
                                        //    ESP_REG_TRACK_SAMPLES, ESP_REG_TRACK_BPM, ESP_REG_TRACK_TEMPO,
                                        //    ESP_REG_TRACK_LOOP_COUNT, ESP_REG_TRACK_TOTAL_SAMPLES
                                        // (position/speed reflect the object's own context - live if
                                        // ESP_REG_TRACK_IS_CURRENT is set, otherwise a frozen snapshot from
                                        // when it last played or was reset)
  ESP_CMD_TRACK_GET_STATE       = 0xA9, // i: ESP_REG_OBJ_HANDLE
                                        // o: ESP_REG_TRACK_STATUS, ESP_REG_TRACK_IS_CURRENT
  ESP_CMD_TRACK_GET_STATS       = 0xAA, // +++

  ESP_CMD_XM_STREAM_LOAD        = 0xAB, // i: ESP_REG_DATA_SIZE (tx chunk, aligned), ESP_REG_DATA_OFFSET (total on first chunk, 0 on next chunks)
                                        // o: ESP_REG_DATA_OFFSET (chunk offset), ESP_REG_DATA_SIZE (chunk size), ESP_REG_OBJ_HANDLE
  ESP_CMD_MOD_STREAM_LOAD       = 0xAC, // i: ESP_REG_DATA_SIZE (tx chunk, aligned), ESP_REG_DATA_OFFSET (total on first chunk, 0 on next chunks)
                                        // o: ESP_REG_DATA_OFFSET (chunk offset), ESP_REG_DATA_SIZE (chunk size), ESP_REG_OBJ_HANDLE
  ESP_CMD_S3M_STREAM_LOAD       = 0xAD, // i: ESP_REG_DATA_SIZE (tx chunk, aligned), ESP_REG_DATA_OFFSET (total on first chunk, 0 on next chunks)
                                        // o: ESP_REG_DATA_OFFSET (chunk offset), ESP_REG_DATA_SIZE (chunk size), ESP_REG_OBJ_HANDLE

  ESP_CMD_SFX_PLAY              = 0xB0, // i: ESP_REG_OBJ_HANDLE, ESP_REG_SFX_GROUP; o: ESP_REG_SFX_CHANNEL
  ESP_CMD_SFX_PLAY_EX           = 0xB1, // i: ESP_REG_OBJ_HANDLE, ESP_REG_SFX_GROUP, ESP_REG_SFX_VOLUME, ESP_REG_SFX_PAN, ESP_REG_SFX_PITCH; o: ESP_REG_SFX_CHANNEL
  ESP_CMD_SFX_STOP              = 0xB2, // i: ESP_REG_SFX_CHANNEL
  ESP_CMD_SFX_SET_PARAMS        = 0xB3, // i: ESP_REG_SFX_CHANNEL, ESP_REG_SFX_VOLUME, ESP_REG_SFX_PAN, ESP_REG_SFX_PITCH
  ESP_CMD_SFX_SET_VOLUME        = 0xB4, // i: ESP_REG_SFX_VOLUME
  ESP_CMD_SFX_GET_STATE         = 0xB5, // i: ESP_REG_SFX_CHANNEL; o: ESP_REG_SFX_STATE_*
  ESP_CMD_SFX_STOP_GROUP        = 0xB6, // i: ESP_REG_SFX_GROUP

  // Audio stream: WAV / MP3 / FLAC / Ogg Vorbis, pushed by the host while it plays
  ESP_CMD_AUDIO_START           = 0x90, // i: ESP_REG_AUDIO_FORMAT; a new stream (stops the one before)
  ESP_CMD_AUDIO_PUSH            = 0x91, // i: ESP_REG_DATA_SIZE (1..16384, <= ESP_REG_AUDIO_FREE), DMA M2S of the data; o: the state
  ESP_CMD_AUDIO_END             = 0x92, // no more data: plays out, then AUDIO_ST_ENDED
  ESP_CMD_AUDIO_FLUSH           = 0x93, // i: ESP_REG_DATA_OFFSET (file offset of the next PUSH); drops what is buffered (seek)
  ESP_CMD_AUDIO_PAUSE           = 0x94, // i: ESP_REG_AUDIO_PARAM
  ESP_CMD_AUDIO_VOLUME          = 0x95, // i: ESP_REG_AUDIO_PARAM
  ESP_CMD_AUDIO_STOP            = 0x96, // stops, AUDIO_ST_IDLE
  ESP_CMD_AUDIO_GET_STATE       = 0x97, // o: ESP_REG_AUDIO_STATE..ESP_REG_AUDIO_META_SEQ
  ESP_CMD_AUDIO_URL             = 0x98, // i: ESP_REG_AUDIO_FORMAT (0: from Content-Type); internet radio from the URL of ESP_CMD_SET_URL
  ESP_CMD_AUDIO_GET_META        = 0x99, // i: ESP_REG_AUDIO_PARAM (0 station, 1 title); o: ESP_REG_STRING_SIZE, ESP_REG_STRING_DATA (UTF-8 as sent, <= 56 bytes)
  ESP_CMD_AUDIO_URL_FILE        = 0x9A, // i: ESP_REG_AUDIO_FORMAT (0: from Content-Type / the data), ESP_REG_DATA_OFFSET (first byte, 0); a file from the URL of ESP_CMD_SET_URL: HTTP ranges, ends with the file, AUDIO_FLUSH seeks
  ESP_CMD_AUDIO_GET_VIS         = 0x9B, // o: ESP_REG_VIS_BANDS..ESP_REG_VIS_SEQ, maxima since the last request; while HTTP_GET owns BUSY, a command-byte-only write is an allowed sideband snapshot and does not change STATUS
  ESP_CMD_OPL_MUSIC_PLAY        = 0xB7, // i: DATA object handle, DOPL v1 copied before READY
  ESP_CMD_OPL_MUSIC_STOP        = 0xB8, // stop independently clocked MUS/OPL player

  ESP_CMD_CONFIG_SPI            = 0xC0, // +++

  ESP_CMD_LOAD_ELF              = 0xD0, // i: ESP_REG_OBJ_HANDLE
                                        // o: ESP_REG_LIB_HANDLE
  ESP_CMD_LOAD_ELF_OPT          = 0xD1, // i: ESP_REG_OBJ_HANDLE, ESP_REG_OPT
                                        // o: ESP_REG_LIB_HANDLE
  ESP_CMD_RUN_FUNC0             = 0xD2, // i: ESP_REG_LIB_HANDLE, ESP_REG_FUNC, ESP_REG_ARG,
                                        // o: ESP_REG_RETVAL
  ESP_CMD_RUN_FUNC1             = 0xD3, // i: ESP_REG_LIB_HANDLE, ESP_REG_FUNC, ESP_REG_ARG, ESP_REG_ARR1_HANDLE
                                        // o: ESP_REG_RETVAL
  ESP_CMD_RUN_FUNC2             = 0xD4, // i: ESP_REG_LIB_HANDLE, ESP_REG_FUNC, ESP_REG_ARG, ESP_REG_ARR1_HANDLE, ESP_REG_ARR2_HANDLE
                                        // o: ESP_REG_RETVAL
  ESP_CMD_RUN_FUNC3             = 0xD5, // i: ESP_REG_LIB_HANDLE, ESP_REG_FUNC, ESP_REG_ARG, ESP_REG_ARR1_HANDLE, ESP_REG_ARR2_HANDLE, ESP_REG_ARR3_HANDLE
                                        // o: ESP_REG_RETVAL

  ESP_CMD_RUN_FUNC3_API         = 0xD6, // D5 arguments + firmware ElfServices* as sixth C argument

  ESP_CMD_MAKE_OBJECT           = 0xE0, // i: ESP_REG_DATA_SIZE, ESP_REG_OBJ_TYPE
                                        // o: ESP_REG_OBJ_HANDLE, ESP_REG_DATA_OFFSET, ESP_REG_DATA_SIZE
  ESP_CMD_WRITE_OBJECT          = 0xE1, // i: ESP_REG_OBJ_HANDLE, ESP_REG_DATA_OFFSET, ESP_REG_DATA_SIZE
                                        // o: ESP_REG_DATA_OFFSET, ESP_REG_DATA_SIZE
  ESP_CMD_READ_OBJECT           = 0xE2, // i: ESP_REG_OBJ_HANDLE, ESP_REG_DATA_OFFSET, ESP_REG_DATA_SIZE
                                        // o: ESP_REG_DATA_OFFSET, ESP_REG_DATA_SIZE
  ESP_CMD_DELETE_OBJECT         = 0xE3, // i: ESP_REG_OBJ_HANDLE
  ESP_CMD_KILL_OBJECTS          = 0xE4, // (no parameters)
  ESP_CMD_FILL_OBJECT           = 0xE5, // +++
  ESP_CMD_COPY_OBJECT           = 0xE6, // +++
  ESP_CMD_GET_OBJECT_INFO       = 0xE7, // +++
  ESP_CMD_REBOOT                = 0xED, // (no parameters)
  ESP_CMD_RESET                 = 0xEE, // (no parameters)
  ESP_CMD_BREAK                 = 0xEF, // abort active host tracker stream state, READY if idle

  ESP_CMD_GET_RND               = 0xF0, // i: ESP_REG_DATA_SIZE
  ESP_CMD_DEHST                 = 0xF1, // i: ESP_REG_OBJ_HANDLE, ESP_REG_DATA_SIZE, ESP_REG_OBJ_TYPE
                                        // o: ESP_REG_DATA_OFFSET, ESP_REG_DATA_SIZE
  ESP_CMD_UNZIP                 = 0xF2, // i: ESP_REG_OBJ_HANDLE, ESP_REG_DATA_SIZE, ESP_REG_OBJ_TYPE
                                        // o: ESP_REG_DATA_OFFSET, ESP_REG_DATA_SIZE
  ESP_CMD_STREAM_UNZIP          = 0xF3, // i: ESP_REG_OBJ_TYPE
                                        // o: ESP_REG_OBJ_HANDLE
};

enum
{
  ESP_OPT_DATA_SRAM     = 0x01,
  ESP_OPT_RODATA_SRAM   = 0x02,
  ESP_OPT_BSS_SRAM      = 0x04,
  ESP_OPT_ELF_EXCLUSIVE = 0x08, // D1 only: park services and release WiFi before ELF allocation

  ESP_OPT_SPI_1BIT      = 0x00,
  ESP_OPT_SPI_2BIT      = 0x40,
  ESP_OPT_SPI_4BIT      = 0x80,
};

enum
{
  // Status codes
  ESP_ST_IDLE     = 0x00, // Idle
  ESP_ST_READY    = 0x01, // Command completed
  ESP_ST_BUSY     = 0x02, // Busy executing command or initializing
  ESP_ST_DATA_M2S = 0x03, // Ready to receive data from Master to Slave
  ESP_ST_DATA_S2M = 0x04, // Ready to send data from Slave to Master

  ESP_ST_RESET    = 0x7E, // Reset performed, ready

  // Error codes
  ESP_ERR_INV_COMMAND      = 0x80,
  ESP_ERR_INV_PARAM        ,
  ESP_ERR_INV_STATE        ,
  ESP_ERR_INV_STR_LEN      ,
  ESP_ERR_INV_SIZE         , // 84
  ESP_ERR_INV_OBJ_TYPE     ,
  ESP_ERR_INV_ARR_NUM      ,
  ESP_ERR_INV_HANDLE       ,
  ESP_ERR_INV_XM_HANDLE    , // 88
  ESP_ERR_INV_LIB_HANDLE   ,
  ESP_ERR_INV_ELF_HANDLE   ,
  ESP_ERR_INV_HST_HANDLE   ,
  ESP_ERR_INV_BSS_HANDLE   , // 8C
  ESP_ERR_INV_ARG_HANDLE   ,
  ESP_ERR_INV_SRC_HANDLE   ,
  ESP_ERR_INV_DST_HANDLE   ,
  ESP_ERR_INV_XM           , // 90,
  ESP_ERR_INV_LIB          ,
  ESP_ERR_INV_ELF          ,
  ESP_ERR_INV_HST          ,
  ESP_ERR_INV_ZIP          , // 94
  ESP_ERR_INV_MOD          ,
  ESP_ERR_INV_MOD_HANDLE   ,
  ESP_ERR_INV_S3M          ,
  ESP_ERR_INV_S3M_HANDLE   , // 98
  ESP_ERR_OUT_OF_MEMORY    ,
  ESP_ERR_OUT_OF_HANDLES   ,
  ESP_ERR_OBJ_NOT_DELETED  ,

  ESP_ERR_AP_NOT_CONNECTED = 0xB0,
  ESP_ERR_NET_BUSY         ,
  ESP_ERR_WEATHER          = 0xB5, // weather HTTP/JSON failure; details in log

  ESP_ERR_VFS_NO_REQUEST   = 0x9C, // ESP_CMD_VFS_GET_REQUEST_DATA/SUBMIT_RESULT with nothing pending
  ESP_ERR_VFS_TIMEOUT      = 0x9D, // no VFS client waiting for a result (e.g. it gave up)

  ESP_ERR_AUDIO_FORMAT     = 0xC0, // the stream is no format the player knows
  ESP_ERR_AUDIO_DECODE     = 0xC1, // the decoder refused the headers of the stream
  ESP_ERR_AUDIO_NET        = 0xC2, // radio: no Wi-Fi, or the URL gave no stream
};

// Audio stream formats (ESP_REG_AUDIO_FORMAT, ESP_REG_AUDIO_FMT)
enum
{
  AUDIO_FMT_AUTO = 0,   // from the first bytes
  AUDIO_FMT_WAV  = 1,
  AUDIO_FMT_MP3  = 2,
  AUDIO_FMT_OGG  = 3,
  AUDIO_FMT_FLAC = 4,
  AUDIO_FMT_AAC  = 5,   // ADTS frames: AAC-LC, HE-AAC, HE-AACv2
  AUDIO_FMT_M4A  = 6,   // AAC in MP4, its moov before mdat
};

// Audio stream states (ESP_REG_AUDIO_STATE)
enum
{
  AUDIO_ST_IDLE  = 0,   // no stream
  AUDIO_ST_WAIT  = 1,   // started: waiting for the headers
  AUDIO_ST_PLAY  = 2,   // playing (or paused, AUDIO_FLAG_PAUSED)
  AUDIO_ST_DRAIN = 3,   // decoded to the end, the last samples are playing
  AUDIO_ST_ENDED = 4,   // played to the end
  AUDIO_ST_ERROR = 5,   // ESP_REG_AUDIO_ERROR tells why
};

// Audio stream flags (ESP_REG_AUDIO_FLAGS)
enum
{
  AUDIO_FLAG_SEEKABLE = 0x01,   // AUDIO_FLUSH + data from another offset continues the stream
  AUDIO_FLAG_PAUSED   = 0x02,
  AUDIO_FLAG_END      = 0x04,   // AUDIO_END received
  AUDIO_FLAG_RADIO      = 0x08,   // the stream comes from a URL (AUDIO_URL)
  AUDIO_FLAG_CONNECTING = 0x10,   // radio: (re)connecting
  AUDIO_FLAG_FILE       = 0x20,   // with RADIO: a file (AUDIO_URL_FILE), ESP_REG_AUDIO_LENGTH
};

// Spectrum flags (ESP_REG_VIS_FLAGS)
enum
{
  AUDIO_VIS_FLAG_VALID = 0x01,    // the levels come from an analysis (0: just switched on)
};

// VFS bridge request opcodes - travel inside the ESP_CMD_VFS_GET_REQUEST_DATA
// payload, not as separate ESP_CMD_* values (see ESP_CMD_VFS_POLL comment).
enum
{
  VFS_OP_STAT    = 0x40,
  VFS_OP_READDIR = 0x41,
  VFS_OP_OPEN    = 0x42,
  VFS_OP_READ    = 0x43,
  VFS_OP_WRITE   = 0x44,
  VFS_OP_CLOSE   = 0x45,
  VFS_OP_DELETE  = 0x46,
  VFS_OP_MKDIR   = 0x47,
  VFS_OP_RMDIR   = 0x48,
  // 2026-09-08: real filesystem-size/free-space query, via Wild Commander
  // Improved's FILEX_OP_GET_FS_INFO (needs FILEX.WMF installed) - see
  // do_statfs() in smbvfs/src/main.c. No request payload. Result: u32
  // total_clusters, u32 free_clusters, u8 sectors_per_cluster, u16
  // bytes_per_sector (11 bytes) - status=0 on success. Was previously
  // faked as a hardcoded 512MB/32MB in vfs_bridge.cpp, see
  // project_smbvfs_plugin.md.
  VFS_OP_STATFS  = 0x49,
  VFS_OP_RENAME  = 0x4A,
  VFS_OP_TRUNCATE = 0x4B,
  VFS_OP_SETMETA = 0x4C,
  VFS_OP_CAPACITY = 0x4D, // u32: sector-aligned resident capacity plus VFS_CAP_* flags
  VFS_OP_WRITE_ALIGNED = 0x4E, // WRITE header + reserved byte at 17; data starts at 18
  VFS_OP_TRUNCATE_PROGRESS = 0x4F, // path + u32 batch EOF + u32 final EOF
};
#define VFS_CAP_ALIGNED_WRITE 0x80000000UL
#define VFS_CAP_RESIZE_PROGRESS 0x40000000UL
#define VFS_CAP_RESERVED_UPLOAD 0x20000000UL
#define VFS_CAP_BANKED_WRITE 0x10000000UL // reserved writes accept 4096 bytes in a private page
#define VFS_CAP_LARGE_WRITE 0x08000000UL // reserved writes accept 15360 bytes; requires host capacity probe
// Buffer capacities are sector multiples. Bit 0 preserves the old ELF's
// floor((capacity-header)/512) calculation; a new high bit would inflate it.
#define VFS_CAP_BANKED_APPEND 0x00000001UL // 0x50/0x85: banked writes with on-demand allocation

// Info type (ESP_CMD_GET_INFO_STR)
enum
{
  GET_INFO_COPYRIGHT = 0x00,
  GET_INFO_API       = 0x01,
  GET_INFO_BUILD     = 0x02,
  GET_INFO_IDF       = 0x03,
};

// Memory object types (add new types to mem_obj.cpp)
enum
{
  OBJ_TYPE_NONE  = 0,
  OBJ_TYPE_DATA  = 1,  // SPIRAM
  OBJ_TYPE_DATAF = 2,  // SRAM
  OBJ_TYPE_ELF   = 3,  // SPIRAM
  OBJ_TYPE_LIB   = 4,  // Virtual
  OBJ_TYPE_XM    = 5,  // SPIRAM
  OBJ_TYPE_WAV   = 6,  // SPIRAM
  OBJ_TYPE_HST   = 7,  // SPIRAM
  OBJ_TYPE_ZIP   = 8,  // SPIRAM
  OBJ_TYPE_XMC   = 9,  // SPIRAM
  OBJ_TYPE_MOD   = 10, // SPIRAM
  OBJ_TYPE_MDC   = 11, // SPIRAM
  OBJ_TYPE_S3M   = 12, // SPIRAM
  OBJ_TYPE_S3C   = 13, // SPIRAM
  OBJ_TYPE_MBC   = 14, // SPIRAM
};

// Network state
enum
{
  NETWORK_CLOSED  = 0x00,
  NETWORK_OPENING = 0x01,
  NETWORK_OPEN    = 0x02,
  NETWORK_CLOSING = 0x03,
  NETWORK_UNKNOWN = 0xFF
};

// SPI Slave Commands (ESP32)
enum
{
  ESP_SPI_CMD_WR_REGS = 0x01,
  ESP_SPI_CMD_RD_REGS = 0x02,
  ESP_SPI_CMD_WR_DATA = 0x03,
  ESP_SPI_CMD_RD_DATA = 0x04,
  ESP_SPI_CMD_W_END   = 0x07,
  ESP_SPI_CMD_R_END   = 0x08,
};

enum
{
  OBJ_ST_NONE       = 0,

  LIB_OBJ_ST_READY  = 0x10,   // Library loaded

  TRACK_OBJ_ST_STOPPED = 0x20,   // Tracker object context created, idling
  TRACK_OBJ_ST_PLAYING = 0x21,   // Tracker object playing

  WAV_OBJ_ST_PLAYING = 0x30,  // WAV object is used by SFX renderer

  OBJ_ST_DELETING   = 0xFE,   // Object is being deleted, new users must not attach
  OBJ_ST_ERROR      = 0xFF    // Reserved
};
