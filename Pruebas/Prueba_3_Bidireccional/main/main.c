#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "esp_event.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "test_config.h"

#define TAG "espnow_phy_test"
#define MAGIC 0x45534E31u
#define TYPE_PING 1u
#define TYPE_PONG 2u
#define BROADCAST_MAC {0xff,0xff,0xff,0xff,0xff,0xff}
typedef struct __attribute__((packed)) { uint32_t magic; uint32_t seq; uint8_t type; uint8_t reserved[3]; } frame_t;
typedef struct { uint8_t mac[ESP_NOW_ETH_ALEN]; frame_t frame; } rx_item_t;
static QueueHandle_t rxq;
static uint8_t peer_mac[ESP_NOW_ETH_ALEN];
static bool peer_known;
static uint32_t tx_count, rx_count, lost_count, duplicate_count, retry_count;
static uint32_t last_rx_seq;
static bool have_last_rx;
static uint32_t seq_next=1;
static int64_t deadline_us;
static bool first_discovery=true;

static esp_err_t ensure_peer(const uint8_t *mac) {
    if (esp_now_is_peer_exist(mac)) return ESP_OK;
    esp_now_peer_info_t p={0}; memcpy(p.peer_addr,mac,ESP_NOW_ETH_ALEN); p.channel=TEST_CHANNEL; p.ifidx=WIFI_IF_STA; p.encrypt=false;
    return esp_now_add_peer(&p);
}
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5,5,0)
static void rx_cb(const esp_now_recv_info_t *info,const uint8_t *data,int len) {
    if (!info || !data || len!=(int)sizeof(frame_t)) return;
    rx_item_t item; memcpy(item.mac,info->src_addr,ESP_NOW_ETH_ALEN); memcpy(&item.frame,data,sizeof(frame_t));
    if(item.frame.magic==MAGIC) (void)xQueueSend(rxq,&item,0);
}
static void tx_cb(const esp_now_send_info_t *info,esp_now_send_status_t status) {(void)info;(void)status;}
#else
static void rx_cb(const uint8_t *mac,const uint8_t *data,int len) {
    if (!mac || !data || len!=(int)sizeof(frame_t)) return;
    rx_item_t item; memcpy(item.mac,mac,ESP_NOW_ETH_ALEN); memcpy(&item.frame,data,sizeof(frame_t));
    if(item.frame.magic==MAGIC) (void)xQueueSend(rxq,&item,0);
}
static void tx_cb(const uint8_t *mac,esp_now_send_status_t status) {(void)mac;(void)status;}
#endif
static bool send_frame(const uint8_t *to,uint8_t type,uint32_t seq) {
    frame_t f={.magic=MAGIC,.seq=seq,.type=type,.reserved={0}};
    esp_err_t e=esp_now_send(to,(const uint8_t*)&f,sizeof(f));
    if(e==ESP_OK) { tx_count++; vTaskDelay(pdMS_TO_TICKS(25)); return true; } return false;
}
static void print_stats(void) {
    ESP_LOGI(TAG,"RESUMEN role=%s sent=%lu received=%lu lost=%lu retries=%lu duplicates=%lu",
#if TEST_ROLE_COORDINATOR
        "coordinator",
#else
        "peer",
#endif
        (unsigned long)tx_count,(unsigned long)rx_count,(unsigned long)lost_count,(unsigned long)retry_count,(unsigned long)duplicate_count);
}
static void app_task(void *arg) {
    (void)arg;
#if TEST_ROLE_COORDINATOR
    bool my_turn=true;
#else
    bool my_turn=false;
#endif
    uint32_t pending=0; unsigned retries=0; bool waiting=false;
    deadline_us=esp_timer_get_time()+(int64_t)TEST_DURATION_MS*1000;
    ESP_LOGI(TAG,"READY role=%s channel=%d duration_ms=%d",
#if TEST_ROLE_COORDINATOR
        "coordinator",
#else
        "peer",
#endif
        TEST_CHANNEL,TEST_DURATION_MS);
    while(esp_timer_get_time()<deadline_us) {
        if(my_turn && !waiting) {
            if(esp_timer_get_time()>=deadline_us) break;

            pending=seq_next++; retries=0; waiting=true;
            first_discovery=!peer_known;
            const uint8_t bcast[ESP_NOW_ETH_ALEN]=BROADCAST_MAC;
            const uint8_t *to=peer_known?peer_mac:bcast;
            if(!first_discovery) (void)ensure_peer(to);
            (void)send_frame(to,TYPE_PING,pending);
            ESP_LOGI(TAG,"PING seq=%lu",(unsigned long)pending);
        }
        rx_item_t item;
        TickType_t wait_ticks=waiting?pdMS_TO_TICKS(TEST_ACK_TIMEOUT_MS):pdMS_TO_TICKS(100);
        if(wait_ticks==0) wait_ticks=1;
        if(xQueueReceive(rxq,&item,wait_ticks)==pdTRUE) {
            rx_count++;
            if(!peer_known) { memcpy(peer_mac,item.mac,ESP_NOW_ETH_ALEN); peer_known=true; (void)ensure_peer(peer_mac); ESP_LOGI(TAG,"peer discovered %02X:%02X:%02X:%02X:%02X:%02X",peer_mac[0],peer_mac[1],peer_mac[2],peer_mac[3],peer_mac[4],peer_mac[5]); }
            if(memcmp(item.mac,peer_mac,ESP_NOW_ETH_ALEN)!=0) continue;
            if(item.frame.type==TYPE_PING) {
                if(have_last_rx && item.frame.seq==last_rx_seq) { duplicate_count++; ESP_LOGW(TAG,"duplicate PING seq=%lu",(unsigned long)item.frame.seq); }
                else { last_rx_seq=item.frame.seq; have_last_rx=true; }
                (void)send_frame(peer_mac,TYPE_PONG,item.frame.seq);
                ESP_LOGI(TAG,"PONG seq=%lu",(unsigned long)item.frame.seq);
                if(!waiting) my_turn=true; /* responder initiates the next ping */
            } else if(item.frame.type==TYPE_PONG && waiting && item.frame.seq==pending) {
                ESP_LOGI(TAG,"APP_ACK seq=%lu retries=%u",(unsigned long)pending,retries);
                waiting=false; my_turn=false; /* now responder's turn */
            }
        } else if(waiting) {
            if(retries<TEST_MAX_RETRIES && esp_timer_get_time()<deadline_us) {
                retries++; retry_count++;
                const uint8_t bcast[ESP_NOW_ETH_ALEN]=BROADCAST_MAC;
                const uint8_t *to=(first_discovery && !peer_known)?bcast:peer_mac;
                (void)send_frame(to,TYPE_PING,pending);
                ESP_LOGW(TAG,"RETRY seq=%lu attempt=%u",(unsigned long)pending,retries);
            } else {
                lost_count++; ESP_LOGW(TAG,"LOST seq=%lu after %u retries",(unsigned long)pending,retries); waiting=false; my_turn=true;
            }
        }
    }
    print_stats(); ESP_LOGI(TAG,"END"); vTaskDelete(NULL);
}
static void start_radio(void) {
    ESP_ERROR_CHECK(esp_netif_init()); ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT(); ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM)); ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA)); ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_channel(TEST_CHANNEL,WIFI_SECOND_CHAN_NONE)); ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(rx_cb)); ESP_ERROR_CHECK(esp_now_register_send_cb(tx_cb));
    uint8_t mac[ESP_NOW_ETH_ALEN]; ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA,mac));
    ESP_LOGI(TAG,"STA_MAC=%02X:%02X:%02X:%02X:%02X:%02X",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
    const uint8_t bcast[ESP_NOW_ETH_ALEN]=BROADCAST_MAC; ESP_ERROR_CHECK(ensure_peer(bcast));

}
void app_main(void) {
    /* NVS se inicializa sin borrarlo: esta prueba no escribe identidad/configuración. */
    ESP_ERROR_CHECK(nvs_flash_init());
    rxq=xQueueCreate(TEST_QUEUE_DEPTH,sizeof(rx_item_t)); if(!rxq) ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
    start_radio(); xTaskCreate(app_task,"espnow_test",4096,NULL,5,NULL);
}
