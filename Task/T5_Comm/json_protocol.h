#ifndef JSON_PROTOCOL_H
#define JSON_PROTOCOL_H

#include <stdint.h>
#include <stddef.h>

#define JSON_PROTO_VER       "1.0.0"
#define JSON_LINE_MAX_LEN    512

#define JSON_TYPE_HEARTBEAT      "HEARTBEAT"
#define JSON_TYPE_START          "START"
#define JSON_TYPE_SET_TARGET     "SET_TARGET"
#define JSON_TYPE_SET_PATH       "SET_PATH"
#define JSON_TYPE_SET_OBSTACLES  "SET_OBSTACLES"
#define JSON_TYPE_EMERGENCY_STOP "EMERGENCY_STOP"
#define JSON_TYPE_REQ_STATUS     "REQ_STATUS"
#define JSON_TYPE_RESET          "RESET"

#define JSON_TYPE_STATUS        "STATUS"
#define JSON_TYPE_ACK           "ACK"
#define JSON_TYPE_ARRIVED       "ARRIVED"
#define JSON_TYPE_ERROR         "ERROR"
#define JSON_TYPE_GRABBED       "GRABBED"
#define JSON_TYPE_PLACED        "PLACED"
#define JSON_TYPE_HEARTBEAT_ACK "HEARTBEAT_ACK"

#define JSON_STATUS_OK      0
#define JSON_STATUS_ERROR   1

void JSON_Proto_Init(void);
int  JSON_Proto_FeedByte(uint8_t byte);
const char *JSON_Proto_GetLine(void);
void JSON_Proto_ResetLine(void);

int JSON_Proto_Parse(const char *line, char *type_out, size_t type_max,
                     uint32_t *seq_out, uint32_t *ts_out, const char **data_start);
int JSON_Proto_Build(char *buf, size_t buf_size, const char *type,
                     uint32_t seq, uint32_t ts, const char *data_json);

void JSON_Proto_Send(const char *type, uint32_t seq, uint32_t ts, const char *data_json);
void JSON_Proto_SendAck(uint32_t seq, uint32_t ts, uint8_t status, const char *msg);
void JSON_Proto_SendStatus(uint32_t seq, uint32_t ts);
void JSON_Proto_SendError(uint32_t seq, uint32_t ts, const char *msg);

#endif
