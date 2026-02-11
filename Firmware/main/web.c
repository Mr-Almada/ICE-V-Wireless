/*
 * web.c - simple HTTP server for RGB control
 */
#include <string.h>
#include <stdlib.h>
#include "main.h"
#include "freertos/semphr.h"
#include "ice.h"
#include "esp_http_server.h"
#include "cJSON.h"

#define REG_R 0x00
#define REG_G 0x01
#define REG_B 0x02

static const char *TAG = "web";

static httpd_handle_t s_server = NULL;
static uint8_t s_r = 0;
static uint8_t s_g = 0;
static uint8_t s_b = 0;

static const char kIndexHtml[] =
"<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width, initial-scale=1'>"
"<title>ESP32-C3 RGB LED Control</title><style>body { font-family: Arial; text-align: center; padding: 20px; background: #f0f0f0; }"
"h1 { color: #333; }.container { max-width: 400px; margin: 0 auto; background: white; padding: 20px; border-radius: 10px; box-shadow: 0 0 10px rgba(0,0,0,0.1); }"
".color-picker { width: 100%; height: 200px; margin: 20px 0; }.slider { width: 100%; margin: 6px 0 12px; }"
".row { display: flex; align-items: center; gap: 8px; }"
".row label { width: 60px; text-align: left; }"
".row span { width: 36px; text-align: right; }"
".button-group { margin-top: 20px; }"
"button { padding: 10px 20px; margin: 5px; border: none; border-radius: 5px; cursor: pointer; font-size: 14px; }"
".set-btn { background: #4CAF50; color: white; }.set-btn:hover { background: #45a049; }"
".preset-btn { background: #2196F3; color: white; margin: 2px; padding: 8px 15px; }"
".preset-btn:hover { background: #0b7dda; }#status { margin-top: 15px; padding: 10px; background: #e8f5e9; border-radius: 5px; display: none; }"
"#cmd { margin-top: 10px; padding: 10px; background: #f7f7f7; border-radius: 5px; font-family: Consolas, monospace; font-size: 12px; white-space: pre; display: none; }"
"</style></head><body><div class='container'><h1>RGB LED Controller</h1><p>ESP32-C3 ICE-V Wireless</p><div><label>Red:</label>"
"<div class='row'><label>Red:</label><span id='red-val'>0</span></div>"
"<input type='range' id='red' class='slider' min='0' max='255' value='0'><div class='row'><label>Green:</label><span id='green-val'>0</span></div>"
"<input type='range' id='green' class='slider' min='0' max='255' value='0'><div class='row'><label>Blue:</label><span id='blue-val'>0</span></div>"
"<input type='range' id='blue' class='slider' min='0' max='255' value='0'></div><div class='button-group'>"
"<button class='set-btn' onclick='setColor()'>Set Color</button></div><div class='button-group'><h3>Presets:</h3>"
"<button class='preset-btn' onclick='setPreset(255,0,0)'>Red</button>"
"<button class='preset-btn' onclick='setPreset(0,255,0)'>Green</button>"
"<button class='preset-btn' onclick='setPreset(0,0,255)'>Blue</button>"
"<button class='preset-btn' onclick='setPreset(255,255,0)'>Yellow</button>"
"<button class='preset-btn' onclick='setPreset(255,0,255)'>Magenta</button>"
"<button class='preset-btn' onclick='setPreset(0,255,255)'>Cyan</button>"
"<button class='preset-btn' onclick='setPreset(255,255,255)'>White</button>"
"<button class='preset-btn' onclick='setPreset(0,0,0)'>Off</button></div><div id='status'></div><div id='cmd'></div></div><script>"
"document.getElementById('red').oninput=function(){document.getElementById('red-val').textContent=this.value;};"
"document.getElementById('green').oninput=function(){document.getElementById('green-val').textContent=this.value;};"
"document.getElementById('blue').oninput=function(){document.getElementById('blue-val').textContent=this.value;};"
"function setColor(){var r=document.getElementById('red').value;var g=document.getElementById('green').value;var b=document.getElementById('blue').value;sendLED(r,g,b);}"
"function setPreset(r,g,b){document.getElementById('red').value=r;document.getElementById('green').value=g;document.getElementById('blue').value=b;"
"document.getElementById('red-val').textContent=r;document.getElementById('green-val').textContent=g;document.getElementById('blue-val').textContent=b;sendLED(r,g,b);}"
"function sendLED(r,g,b){var data=JSON.stringify({r:parseInt(r),g:parseInt(g),b:parseInt(b)});fetch('/api/led',{method:'POST',headers:{'Content-Type':'application/json'},body:data})"
".then(response=>response.json()).then(data=>{var status=document.getElementById('status');var cmd=document.getElementById('cmd');var host=location.hostname||'ICE-V.local';"
"var c='python .\\\\python\\\\send_c3sock.py -a '+host+' -p 3333 --write=0 '+r+'\\n'+"
"'python .\\\\python\\\\send_c3sock.py -a '+host+' -p 3333 --write=1 '+g+'\\n'+"
"'python .\\\\python\\\\send_c3sock.py -a '+host+' -p 3333 --write=2 '+b;"
"status.textContent='Set to RGB('+r+', '+g+', '+b+')';status.style.display='block';cmd.textContent=c;cmd.style.display='block';})"
".catch(error=>{console.error('Error:',error);document.getElementById('status').textContent='Error: '+error;document.getElementById('status').style.display='block';});}"
"window.onload=function(){fetch('/api/led').then(response=>response.json()).then(data=>{document.getElementById('red').value=data.r;document.getElementById('green').value=data.g;document.getElementById('blue').value=data.b;"
"document.getElementById('red-val').textContent=data.r;document.getElementById('green-val').textContent=data.g;document.getElementById('blue-val').textContent=data.b;});};"
"</script></body></html>";

static void apply_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    if (ice_mutex) {
        xSemaphoreTake(ice_mutex, portMAX_DELAY);
    }
    ICE_FPGA_Serial_Write(REG_R, r);
    ICE_FPGA_Serial_Write(REG_G, g);
    ICE_FPGA_Serial_Write(REG_B, b);
    if (ice_mutex) {
        xSemaphoreGive(ice_mutex);
    }
}

static esp_err_t root_get_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, kIndexHtml, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t api_led_get_handler(httpd_req_t *req)
{
    char resp[64];
    int len = snprintf(resp, sizeof(resp), "{\"r\":%u,\"g\":%u,\"b\":%u}", s_r, s_g, s_b);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, resp, len);
}

static esp_err_t api_led_post_handler(httpd_req_t *req)
{
    if (req->content_len <= 0 || req->content_len > 256) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid content length");
        return ESP_FAIL;
    }

    char *buf = malloc(req->content_len + 1);
    if (!buf) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "No memory");
        return ESP_FAIL;
    }

    int received = 0;
    while (received < req->content_len) {
        int r = httpd_req_recv(req, buf + received, req->content_len - received);
        if (r <= 0) {
            free(buf);
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Recv failed");
            return ESP_FAIL;
        }
        received += r;
    }
    buf[received] = '\0';

    cJSON *root = cJSON_ParseWithLength(buf, received);
    free(buf);
    if (!root) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON");
        return ESP_FAIL;
    }

    cJSON *jr = cJSON_GetObjectItemCaseSensitive(root, "r");
    cJSON *jg = cJSON_GetObjectItemCaseSensitive(root, "g");
    cJSON *jb = cJSON_GetObjectItemCaseSensitive(root, "b");

    if (!cJSON_IsNumber(jr) || !cJSON_IsNumber(jg) || !cJSON_IsNumber(jb)) {
        cJSON_Delete(root);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Missing r/g/b");
        return ESP_FAIL;
    }

    int r = jr->valueint;
    int g = jg->valueint;
    int b = jb->valueint;

    if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255) {
        cJSON_Delete(root);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "r/g/b out of range");
        return ESP_FAIL;
    }

    s_r = (uint8_t)r;
    s_g = (uint8_t)g;
    s_b = (uint8_t)b;
    cJSON_Delete(root);

    apply_rgb(s_r, s_g, s_b);
    return api_led_get_handler(req);
}

esp_err_t web_init(void)
{
    if (s_server) {
        return ESP_OK;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 4096;

    esp_err_t err = httpd_start(&s_server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd start failed: %s", esp_err_to_name(err));
        return err;
    }

    httpd_uri_t root = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = root_get_handler,
        .user_ctx = NULL
    };

    httpd_uri_t api_led_get = {
        .uri = "/api/led",
        .method = HTTP_GET,
        .handler = api_led_get_handler,
        .user_ctx = NULL
    };

    httpd_uri_t api_led_post = {
        .uri = "/api/led",
        .method = HTTP_POST,
        .handler = api_led_post_handler,
        .user_ctx = NULL
    };

    httpd_register_uri_handler(s_server, &root);
    httpd_register_uri_handler(s_server, &api_led_get);
    httpd_register_uri_handler(s_server, &api_led_post);

    apply_rgb(s_r, s_g, s_b);
    ESP_LOGI(TAG, "Web server started");
    return ESP_OK;
}
