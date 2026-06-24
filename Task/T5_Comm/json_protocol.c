#include "json_protocol.h"
#include "usb_cdc_interface.h"
#include "odom_state.h"
#include "rtt_channel.h"

#include "cJSON.h"
#include <string.h>
#include <stdio.h>

static char s_line_buf[JSON_LINE_MAX_LEN];
static size_t s_line_len;

void JSON_Proto_Init(void)
{
    s_line_len = 0;
    s_line_buf[0] = '\0';
}

int JSON_Proto_FeedByte(uint8_t byte)
{
    if (byte == '\n') {
        s_line_buf[s_line_len] = '\0';
        int complete = (s_line_len > 0) ? 1 : 0;
        s_line_len = 0;
        return complete;
    }
    if (byte == '\r') {
        return 0;
    }
    if (s_line_len < JSON_LINE_MAX_LEN - 1) {
        s_line_buf[s_line_len++] = (char)byte;
    }
    return 0;
}

const char *JSON_Proto_GetLine(void)
{
    return s_line_buf;
}

void JSON_Proto_ResetLine(void)
{
    s_line_len = 0;
    s_line_buf[0] = '\0';
}

int JSON_Proto_Parse(const char *line, char *type_out, size_t type_max,
                     uint32_t *seq_out, uint32_t *ts_out, const char **data_start)
{
    cJSON *root = cJSON_Parse(line);
    if (root == NULL) {
        return 0;
    }

    cJSON *type_item = cJSON_GetObjectItemCaseSensitive(root, "type");
    cJSON *seq_item  = cJSON_GetObjectItemCaseSensitive(root, "seq");
    cJSON *ts_item   = cJSON_GetObjectItemCaseSensitive(root, "ts");
    cJSON *data_item = cJSON_GetObjectItemCaseSensitive(root, "data");

    if (!cJSON_IsString(type_item) || !cJSON_IsNumber(seq_item)) {
        cJSON_Delete(root);
        return 0;
    }

    strncpy(type_out, type_item->valuestring, type_max - 1);
    type_out[type_max - 1] = '\0';

    if (seq_out)  *seq_out = (uint32_t)seq_item->valueint;
    if (ts_out)   *ts_out  = (ts_item && cJSON_IsNumber(ts_item)) ? (uint32_t)ts_item->valueint : 0;
    if (data_start) *data_start = (data_item != NULL) ? cJSON_PrintUnformatted(data_item) : NULL;

    cJSON_Delete(root);
    return 1;
}

int JSON_Proto_Build(char *buf, size_t buf_size, const char *type,
                     uint32_t seq, uint32_t ts, const char *data_json)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) return 0;

    cJSON_AddStringToObject(root, "ver", JSON_PROTO_VER);
    cJSON_AddStringToObject(root, "type", type);
    cJSON_AddNumberToObject(root, "seq", (double)seq);
    cJSON_AddNumberToObject(root, "ts", (double)ts);

    if (data_json != NULL) {
        cJSON *data = cJSON_Parse(data_json);
        if (data != NULL) {
            cJSON_AddItemToObject(root, "data", data);
        } else {
            cJSON_AddStringToObject(root, "data", data_json);
        }
    }

    char *printed = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    if (printed == NULL) return 0;

    int len = snprintf(buf, buf_size, "%s\n", printed);
    int ok = (len > 0 && (size_t)len < buf_size);
    cJSON_free(printed);
    return ok;
}

void JSON_Proto_Send(const char *type, uint32_t seq, uint32_t ts, const char *data_json)
{
    char buf[JSON_LINE_MAX_LEN];
    if (JSON_Proto_Build(buf, sizeof(buf), type, seq, ts, data_json)) {
        USB_CDC_Send((uint8_t *)buf, strlen(buf), 100);
    }
}

void JSON_Proto_SendAck(uint32_t seq, uint32_t ts, uint8_t status, const char *msg)
{
    char data_buf[128];
    snprintf(data_buf, sizeof(data_buf), "{\"status\":%u,\"msg\":\"%s\"}", (unsigned)status, msg ? msg : "");
    JSON_Proto_Send(JSON_TYPE_ACK, seq, ts, data_buf);
}

void JSON_Proto_SendStatus(uint32_t seq, uint32_t ts)
{
    OdomState_t pose;
    char data_buf[256];

    if (OdomState_Get(&pose)) {
        snprintf(data_buf, sizeof(data_buf),
                 "{\"x\":%.3f,\"y\":%.3f,\"theta\":%.3f,\"yaw\":%.1f}",
                 (double)pose.x_m, (double)pose.y_m,
                 (double)pose.theta_rad, (double)pose.yaw_deg);
    } else {
        snprintf(data_buf, sizeof(data_buf), "{}");
    }
    JSON_Proto_Send(JSON_TYPE_STATUS, seq, ts, data_buf);
}

void JSON_Proto_SendError(uint32_t seq, uint32_t ts, const char *msg)
{
    char data_buf[128];
    snprintf(data_buf, sizeof(data_buf), "{\"msg\":\"%s\"}", msg ? msg : "unknown");
    JSON_Proto_Send(JSON_TYPE_ERROR, seq, ts, data_buf);
}
