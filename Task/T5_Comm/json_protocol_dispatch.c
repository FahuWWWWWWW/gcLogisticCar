#include "json_protocol_dispatch.h"
#include "json_protocol.h"
#include "comm_led.h"
#include "chassis_drive.h"
#include "T7_Path_Exec.h"
#include "odom_state.h"
#include "rtt_channel.h"

#include "cJSON.h"
#include <string.h>
#include <math.h>

static uint8_t s_chassis_enabled = 0U;

static uint32_t s_last_seq;
static uint32_t s_last_ts;

static void handle_heartbeat(uint32_t seq, uint32_t ts, const char *data_json)
{
    (void)data_json;
    JSON_Proto_SendAck(seq, ts, JSON_STATUS_OK, "pong");
    CommLed_OnPingOk();
}

static void handle_start(uint32_t seq, uint32_t ts, const char *data_json)
{
    (void)data_json;
    RTT_LogPrintf(RTT_TERM_T5, "[JSON] START\r\n");
    JSON_Proto_SendAck(seq, ts, JSON_STATUS_OK, "started");
}

static float get_current_theta(void)
{
    OdomState_t odom;
    if (OdomState_Get(&odom)) {
        return odom.theta_rad;
    }
    return 0.0f;
}

static void handle_set_target(uint32_t seq, uint32_t ts, const char *data_json)
{
    if (data_json == NULL) {
        JSON_Proto_SendAck(seq, ts, JSON_STATUS_ERROR, "no data");
        return;
    }

    cJSON *data = cJSON_Parse(data_json);
    if (data == NULL) {
        JSON_Proto_SendAck(seq, ts, JSON_STATUS_ERROR, "bad data");
        return;
    }

    cJSON *x_item = cJSON_GetObjectItemCaseSensitive(data, "x");
    cJSON *y_item = cJSON_GetObjectItemCaseSensitive(data, "y");
    cJSON *theta_item = cJSON_GetObjectItemCaseSensitive(data, "theta");

    if (cJSON_IsNumber(x_item) && cJSON_IsNumber(y_item)) {
        float x = (float)x_item->valuedouble;
        float y = (float)y_item->valuedouble;
        float theta = cJSON_IsNumber(theta_item)
                      ? (float)theta_item->valuedouble
                      : get_current_theta();

        bool ok = T7_SetTargetPose(x, y, theta, (uint8_t)(seq & 0xFFU));
        JSON_Proto_SendAck(seq, ts, ok ? JSON_STATUS_OK : JSON_STATUS_ERROR,
                           ok ? "target set" : "out of bounds");
    } else {
        JSON_Proto_SendAck(seq, ts, JSON_STATUS_ERROR, "missing x/y");
    }

    cJSON_Delete(data);
}

static void handle_set_path(uint32_t seq, uint32_t ts, const char *data_json)
{
    if (data_json == NULL) {
        JSON_Proto_SendAck(seq, ts, JSON_STATUS_ERROR, "no data");
        return;
    }

    cJSON *data = cJSON_Parse(data_json);
    if (data == NULL) {
        JSON_Proto_SendAck(seq, ts, JSON_STATUS_ERROR, "bad data");
        return;
    }

    cJSON *waypoints = cJSON_GetObjectItemCaseSensitive(data, "waypoints");
    if (!cJSON_IsArray(waypoints) || cJSON_GetArraySize(waypoints) == 0) {
        JSON_Proto_SendAck(seq, ts, JSON_STATUS_ERROR, "no waypoints");
        cJSON_Delete(data);
        return;
    }

    cJSON *first = cJSON_GetArrayItem(waypoints, 0);
    if (first == NULL) {
        JSON_Proto_SendAck(seq, ts, JSON_STATUS_ERROR, "empty waypoint");
        cJSON_Delete(data);
        return;
    }

    cJSON *x_item = cJSON_GetObjectItemCaseSensitive(first, "x");
    cJSON *y_item = cJSON_GetObjectItemCaseSensitive(first, "y");
    cJSON *theta_item = cJSON_GetObjectItemCaseSensitive(first, "theta");

    if (cJSON_IsNumber(x_item) && cJSON_IsNumber(y_item)) {
        float x = (float)x_item->valuedouble;
        float y = (float)y_item->valuedouble;
        float theta = cJSON_IsNumber(theta_item)
                      ? (float)theta_item->valuedouble
                      : get_current_theta();
        bool ok = T7_SetTargetPose(x, y, theta, (uint8_t)(seq & 0xFFU));
        JSON_Proto_SendAck(seq, ts, ok ? JSON_STATUS_OK : JSON_STATUS_ERROR,
                           ok ? "path set" : "first wp out of bounds");
    } else {
        JSON_Proto_SendAck(seq, ts, JSON_STATUS_ERROR, "bad first wp");
    }

    cJSON_Delete(data);
}

static void handle_set_obstacles(uint32_t seq, uint32_t ts, const char *data_json)
{
    (void)data_json;
    RTT_LogPrintf(RTT_TERM_T5, "[JSON] SET_OBSTACLES\r\n");
    JSON_Proto_SendAck(seq, ts, JSON_STATUS_OK, "obstacles set");
}

static void handle_emergency_stop(uint32_t seq, uint32_t ts, const char *data_json)
{
    (void)data_json;
    Chassis_EStop();
    s_chassis_enabled = 0U;
    RTT_LogPrintf(RTT_TERM_T5, "[JSON] EMERGENCY_STOP\r\n");
    JSON_Proto_SendAck(seq, ts, JSON_STATUS_OK, "emergency stop");
}

static void handle_req_status(uint32_t seq, uint32_t ts, const char *data_json)
{
    (void)data_json;
    JSON_Proto_SendStatus(seq, ts);
}

static void handle_reset(uint32_t seq, uint32_t ts, const char *data_json)
{
    (void)data_json;
    RTT_LogPrintf(RTT_TERM_T5, "[JSON] RESET\r\n");
    JSON_Proto_SendAck(seq, ts, JSON_STATUS_OK, "reset");
}

void JSON_Proto_DispatchFrame(void)
{
    const char *line = JSON_Proto_GetLine();
    if (line == NULL || line[0] == '\0') return;

    char type[32];
    uint32_t seq = 0, ts = 0;
    const char *data_json = NULL;

    if (!JSON_Proto_Parse(line, type, sizeof(type), &seq, &ts, &data_json)) {
        JSON_Proto_SendError(seq, ts, "parse failed");
        RTT_LogPrintf(RTT_TERM_T5, "[JSON] Parse fail: %s\r\n", line);
        return;
    }

    s_last_seq = seq;
    s_last_ts  = ts;

    CommLed_OnFrameReceived();

    if (strcmp(type, JSON_TYPE_HEARTBEAT) == 0) {
        handle_heartbeat(seq, ts, data_json);
    } else if (strcmp(type, JSON_TYPE_START) == 0) {
        handle_start(seq, ts, data_json);
    } else if (strcmp(type, JSON_TYPE_SET_TARGET) == 0) {
        handle_set_target(seq, ts, data_json);
    } else if (strcmp(type, JSON_TYPE_SET_PATH) == 0) {
        handle_set_path(seq, ts, data_json);
    } else if (strcmp(type, JSON_TYPE_SET_OBSTACLES) == 0) {
        handle_set_obstacles(seq, ts, data_json);
    } else if (strcmp(type, JSON_TYPE_EMERGENCY_STOP) == 0) {
        handle_emergency_stop(seq, ts, data_json);
    } else if (strcmp(type, JSON_TYPE_REQ_STATUS) == 0) {
        handle_req_status(seq, ts, data_json);
    } else if (strcmp(type, JSON_TYPE_RESET) == 0) {
        handle_reset(seq, ts, data_json);
    } else {
        JSON_Proto_SendError(seq, ts, "unknown type");
        RTT_LogPrintf(RTT_TERM_T5, "[JSON] Unknown type: %s\r\n", type);
    }

    if (data_json != NULL) {
        cJSON_free((void *)data_json);
    }
}

