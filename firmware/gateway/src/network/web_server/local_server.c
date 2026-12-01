#include "local_server.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"
#include "esp_http_server.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include "gateway_api_url.h"
#include "gateway_network_settings.h"

#define TECLA_RSSI_STALE_AFTER_US UINT64_C(60000000)
#define TECLA_MANAGEMENT_ACK_TIMEOUT_US UINT64_C(5000000)
#define TECLA_NETWORK_CONFIG_BODY_MAX 768U
#define TECLA_LOCAL_ADMIN_PASSWORD_CAPACITY 64U
#define TECLA_LOCAL_MANAGEMENT_REASON_RAW_BUFFER_FULL UINT8_C(0x80)

static const char *TAG = "gateway_local";

static tecla_rssi_monitor_t *s_monitor;
static SemaphoreHandle_t s_monitor_mutex;
static tecla_gateway_reading_average_cache_t *s_average_cache;
static SemaphoreHandle_t s_average_mutex;
static tecla_gateway_reading_average_t s_average_snapshot[TECLA_GATEWAY_AVERAGE_MAX_SERIES];
static tecla_gateway_telemetry_cache_t *s_local_telemetry_cache;
static tecla_gateway_cached_maintenance_reading_t s_local_telemetry_snapshot[
    TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY];
static tecla_gateway_local_node_binding_t s_nodes[TECLA_LOCAL_SERVER_MAX_NODES];
static tecla_gateway_local_node_report_t s_node_reports[TECLA_LOCAL_SERVER_MAX_NODES];
static tecla_gateway_local_capability_t s_node_capabilities[TECLA_LOCAL_SERVER_MAX_NODES]
    [TECLA_LOCAL_SERVER_MAX_CAPABILITIES];
static tecla_gateway_local_manifest_node_t s_manifest_nodes[TECLA_LOCAL_SERVER_MAX_NODES];
static bool s_manifest_node_valid[TECLA_LOCAL_SERVER_MAX_NODES];
static uint8_t s_node_capability_counts[TECLA_LOCAL_SERVER_MAX_NODES];
static uint8_t s_node_capability_boot_ids[TECLA_LOCAL_SERVER_MAX_NODES][16];
static uint32_t s_node_capability_sequences[TECLA_LOCAL_SERVER_MAX_NODES];
static uint64_t s_node_capability_received_us[TECLA_LOCAL_SERVER_MAX_NODES];
static bool s_node_capability_valid[TECLA_LOCAL_SERVER_MAX_NODES];
static tecla_gateway_local_management_t s_node_management[TECLA_LOCAL_SERVER_MAX_NODES];
static tecla_gateway_local_registry_source_t s_registry_source =
    TECLA_LOCAL_REGISTRY_COMPILED_FALLBACK;
static uint8_t s_node_count;
static httpd_handle_t s_server;
static SemaphoreHandle_t s_network_mutex;
static tecla_gateway_network_settings_t s_network_settings;
static char s_local_admin_password[TECLA_LOCAL_ADMIN_PASSWORD_CAPACITY];
static bool s_sta_connected;

static int local_node_index(uint32_t firmware_node_id);

static esp_err_t page_handler(httpd_req_t *request)
{
    static const char page[] = "<!doctype html><html lang=\"es\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>Gateway local · TECLA</title><style>\n:root{color-scheme:dark;--bg:#101a16;--panel:#192820;--panel2:#20372b;--line:#385442;--text:#edf5ef;--muted:#b8c9bd;--green:#63d494;--amber:#ffd27a;--red:#ff8e87}*{box-sizing:border-box}body{margin:0;background:linear-gradient(180deg,#13241b 0,#101a16 340px);color:var(--text);font:15px/1.5 system-ui,-apple-system,\"Segoe UI\",sans-serif}header,main{width:min(1160px,calc(100% - 32px));margin:auto}header{padding:32px 0 18px}.eyebrow{color:var(--green);font-weight:700;letter-spacing:.12em;text-transform:uppercase;font-size:.78rem}h1{font-size:clamp(1.8rem,4vw,2.6rem);margin:.2rem 0}.intro{color:var(--muted);max-width:850px}.summary{display:flex;gap:10px;flex-wrap:wrap;margin-top:16px}.pill,.badge{display:inline-flex;align-items:center;border:1px solid var(--line);background:var(--panel2);border-radius:999px;padding:5px 11px;color:var(--text);font-size:.88rem}.pill strong{margin-right:5px}.box{background:var(--panel);border:1px solid var(--line);border-radius:16px;padding:20px;margin:14px 0}.section-head{display:flex;justify-content:space-between;gap:12px;align-items:flex-start}.section-head h2{margin:0;font-size:1.35rem}.muted{color:var(--muted)}.notice{border-left:4px solid var(--amber);background:#302b1c;color:#ffdfa2;padding:11px 13px;border-radius:8px;margin:14px 0}.cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,340px),1fr));gap:14px}.node{border:1px solid var(--line);border-radius:13px;background:#1c3025;padding:16px}.node-head{display:flex;justify-content:space-between;gap:12px;align-items:flex-start}.node h3{margin:0;font-size:1.2rem}.node-id{color:var(--green);font-size:.86rem}.mac{font-family:ui-monospace,Consolas,monospace;overflow-wrap:anywhere;color:var(--muted);font-size:.9rem}.node-status{font-weight:650}.grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:11px;margin:14px 0}.field{border-top:1px solid #31483a;padding-top:9px}.field label{display:block;color:var(--muted);font-size:.8rem}.field strong{display:block;font-weight:650}.readings{list-style:none;padding:0;margin:10px 0}.readings li{display:flex;justify-content:space-between;gap:10px;border-top:1px solid #31483a;padding:8px 0}.health{color:var(--green)}.bad{color:var(--amber)}.rssi{background:#14221a;border-radius:9px;padding:10px;margin-top:10px}.rssi strong{color:#b9e7c9}.table-wrap{overflow:auto}table{width:100%;border-collapse:collapse;min-width:660px}th,td{text-align:left;padding:11px;border-bottom:1px solid var(--line)}th{color:var(--muted);font-size:.82rem}.ready{color:var(--green)}.waiting{color:var(--amber)}form{display:grid;gap:12px;max-width:720px}label{display:grid;gap:5px;color:var(--muted)}input{font:inherit;color:var(--text);background:#0e1913;border:1px solid #587363;border-radius:8px;padding:10px}button{border:0;border-radius:8px;background:var(--green);color:#102017;font:inherit;font-weight:700;padding:10px 14px;cursor:pointer}button.secondary{background:#324a3b;color:var(--text)}.actions{display:flex;flex-wrap:wrap;gap:8px}.footer{color:var(--muted);font-size:.88rem;padding:14px 0 34px}@media(max-width:620px){header,main{width:calc(100% - 20px)}.box{padding:15px}.grid{grid-template-columns:1fr}.section-head{display:block}.summary{gap:6px}}\n</style></head><body><header><div class=\"eyebrow\">TECLA · Invernadero</div><h1>Panel local del gateway</h1><p class=\"intro\">Consulta qué nodos están vinculados, qué reportaron la última vez y cómo se recibió su señal. La página se sirve desde el gateway y funciona aunque la API central no esté disponible.</p><div class=\"summary\"><span class=\"pill\" id=\"registrySummary\">Cargando registro…</span><span class=\"pill\" id=\"networkSummary\">Leyendo conexión…</span><span class=\"pill\">Actualización local cada 5 s</span></div></header><main>\n<section class=\"box\"><div class=\"section-head\"><div><h2>Nodos vinculados y último reporte</h2><p class=\"muted\">“Vinculado” viene del manifiesto válido o de la configuración de respaldo. El último reporte aparece cuando el gateway recibe una trama del nodo.</p></div></div><div class=\"notice\">La edad del reporte y del RSSI indica cuánto tiempo pasó desde el último paquete recibido. No confirma que el nodo siga conectado ahora. El gateway obtiene de la API los nodos vinculados y conserva el ultimo registro valido para trabajar localmente si la API no responde. Cuando un nodo despierta y avisa que esta escuchando, el gateway le contesta si debe medir o esperar. La pagina separa la instruccion enviada, el ACK recibido y la lectura recibida; el envio por radio por si solo no confirma que el nodo recibio la instruccion.</div><div id=\"nodes\" class=\"cards\"><div class=\"node muted\">Cargando nodos…</div></div></section>\n<section class=\"box\"><h2>Promedios ambientales del gateway</h2><p class=\"muted\">El gateway promedia por nodo, ranura y medición. Muestra el promedio después de recibir 5 muestras válidas distintas; promedia exactamente las 5 más recientes dentro de 5 horas. Una ventana incompleta muestra el conteo, sin inventar un promedio. RSSI y estados quedan fuera. Es temporal: se pierde al reiniciar y no se envía a la API.</p><div class=\"table-wrap\"><table><thead><tr><th>Nodo / ranura</th><th>Medición</th><th>Estado</th><th>Promedio derivado</th><th>Ventana observada</th></tr></thead><tbody id=\"averages\"><tr><td colspan=\"5\" class=\"muted\">Esperando muestras válidas…</td></tr></tbody></table></div><p class=\"muted\" id=\"averageStats\"></p></section>\n<section class=\"box\"><h2>Lecturas en mantenimiento: solo en este gateway</h2><p class=\"muted\">Estas lecturas se guardan temporalmente en memoria cuando el sensor está marcado “En mantenimiento” y el nodo sigue operativo. No se envían a la plataforma ni se promedian. Se conservan hasta 5 horas, con un máximo de 16 lecturas; al reiniciar el gateway se pierden.</p><div class=\"table-wrap\"><table><thead><tr><th>Nodo / sensor / ranura</th><th>Medición</th><th>Estado informado</th><th>Valor recibido</th><th>Antigüedad</th></tr></thead><tbody id=\"localReadings\"><tr><td colspan=\"5\" class=\"muted\">Aún no hay lecturas de sensores en mantenimiento.</td></tr></tbody></table></div><p class=\"muted\" id=\"localReadingStats\"></p></section>\n<section class=\"box\"><h2>Conexión del gateway</h2><p class=\"muted\">Configura la red Wi-Fi y la URL base de la API. Guardar reinicia el gateway. Deja vacía la contraseña Wi-Fi para conservar la actual. La contraseña del punto de acceso local autoriza el cambio.</p><form id=\"networkForm\"><label>Nombre de red Wi-Fi del router<input id=\"wifiSsid\" maxlength=\"32\" autocomplete=\"off\" required></label><label>Contraseña Wi-Fi del router<input id=\"wifiPassword\" type=\"password\" maxlength=\"63\" autocomplete=\"new-password\" placeholder=\"Vacío = conservar la actual\"></label><label>Dirección base de la API<input id=\"apiBaseUrl\" maxlength=\"255\" placeholder=\"Vacío = envío central desactivado\"></label><label>Contraseña del punto de acceso local<input id=\"adminPassword\" type=\"password\" autocomplete=\"current-password\" required></label><div class=\"actions\"><button type=\"submit\">Guardar y reiniciar</button><button id=\"clearWifi\" class=\"secondary\" type=\"button\">Usar solo modo local</button></div></form><p id=\"networkStatus\" class=\"muted\">Leyendo configuración…</p><p class=\"muted\">La contraseña Wi-Fi guardada nunca se muestra. Para que funcionen juntos, el router y ESP-NOW deben usar el mismo canal.</p></section>\n<p class=\"footer\">Las lecturas ambientales son las que llegaron en paquetes recibidos. “Sin reporte” significa que aún no llegó uno desde este arranque del gateway; no confirma falla del nodo.</p></main>\n<script>\nconst measurement={1:['Temperatura','°C'],2:['Humedad relativa','%'],3:['VPD','kPa'],4:['Humedad del sustrato',''],5:['Dióxido de carbono','ppm'],6:['PAR',''],7:['Iluminancia','lux']};const sensorHealth={1:'Funcionando',2:'Sin lectura',3:'Lectura inválida',4:'Desconectado',5:'Error'};const nodeHealth={1:'Sin falla reportada',2:'El nodo reporta fallas',3:'El nodo reporta batería baja',4:'Configuración pendiente',5:'Sin lecturas validas'};const modes={1:'Operativo',2:'Inactivo',3:'En mantenimiento'};function elapsed(ms){if(ms<60000)return `hace ${Math.floor(ms/1000)} s`;if(ms<3600000)return `hace ${Math.floor(ms/60000)} min`;return `hace ${(ms/3600000).toFixed(1)} h`}function esc(s){const e=document.createElement('span');e.textContent=String(s?\?'');return e.innerHTML}function metricName(r){const x=measurement[r.measurement_code]||[`Medición ${r.measurement_code}`,''];return `${x[0]}${x[1]?' ('+x[1]+')':''}`}function measurementLabel(code){return ({1:'Temperatura',2:'Humedad relativa',3:'VPD',4:'Humedad del sustrato',5:'Dioxido de carbono',6:'PAR',7:'Iluminancia'})[code]||`medicion ${code}`}function slotLabel(code){return ({1:'DHT22',2:'VEML7700',16:'SEN0193 canal A0',17:'SEN0193 canal A1',18:'SEN0193 canal A2',19:'SEN0193 canal A3'})[code]||`ranura ${code}`}function managementView(m){if(!m)return '<div class=\"rssi\">Aun no hay intercambio de instrucciones en este arranque.</div>';const action=m.action==='SOLICITAR_LECTURA'?'El gateway solicito una lectura':'El gateway indico que no se mida';return `<div class=\"rssi\"><strong>${action}</strong><br>Resultado: ${m.stage.replaceAll('_',' ').toLowerCase()} · motivo: ${m.reason}<br>Despertar ${m.wake_seq} · hace ${elapsed(m.age_ms)}</div>`}function capabilityView(c){if(!c)return '<div class=\"rssi\">El nodo aun no ha anunciado sus sensores en este arranque.</div>';if(!c.slots.length)return '<div class=\"rssi\">El firmware anuncio cero sensores activos.</div>';return `<div class=\"rssi\">${c.slots.map(s=>`<div><strong>${slotLabel(s.slot_code)}</strong>: ${s.measurement_codes.map(measurementLabel).join(', ')}</div>`).join('')}<small class=\"muted\">Declarado por el firmware; no confirma que el sensor este conectado fisicamente. Reportado hace ${elapsed(c.age_ms)}.</small></div>`}function manifestInventoryView(m){if(!m)return '<div class=\"rssi\">No hay una copia válida del inventario de sensores para esta lista. Los vínculos de nodo y MAC disponibles se muestran por separado.</div>';const sensors=m.sensors.length?m.sensors.map(s=>`<div><strong>${esc(s.sensor_firmware_id)}</strong> · canal ${esc(s.channel)} · estado ${esc(s.administrative_state)} · sensor SQL ${s.sensor_id}${s.wire_slot_code?` · ranura de firmware ${s.wire_slot_code}`:' · sin ranura v3 activa reconocida'}</div>`).join(''):'<div>No hay sensores asignados en el manifiesto.</div>';return `<div class=\"rssi\"><div>Estado administrativo del manifiesto: <strong>${esc(m.administrative_state)}</strong></div><div>Lectura prevista: ${m.sample_interval_seconds} s · consulta de gestión: ${m.management_poll_interval_seconds} s</div>${sensors}<small class=\"muted\">Asignación de la copia validada de la API; puede quedar desactualizada sin conexión. La traducción de lecturas usa el sensor SQL y la ranura guardados.</small></div>`}function renderNode(n){const report=n.last_report;const readings=report&&report.readings.length?`<ul class=\"readings\">${report.readings.map(r=>`<li><span>Ranura ${r.slot_code} · ${metricName(r)}<br><small class=\"${r.sensor_health===1?'health':'bad'}\">${sensorHealth[r.sensor_health]||'Estado no reconocido'}</small></span><strong>${Number(r.value).toFixed(2)}${(measurement[r.measurement_code]||[])[1]?' '+measurement[r.measurement_code][1]:''}</strong></li>`).join('')}</ul>`:'<p class=\"muted\">El último paquete no incluyó lecturas ambientales.</p>';const mode=report?(report.protocol_version===2?'No informado por protocolo v2':(modes[report.effective_mode]||'No informado')):'';const health=report?(nodeHealth[report.node_health]||'Estado no informado'):'Sin reporte desde el arranque del gateway';const battery=report&&report.battery_percent!==null?`${report.battery_percent}%`:'No reportado';const interval=report&&report.sample_interval_s!==null?`${report.sample_interval_s} s`:'No reportado';const reportAge=report?elapsed(report.age_ms):'No recibido';let rssi='Sin señal recibida';if(n.rssi){rssi=`${n.rssi.last_dbm} dBm · ${elapsed(n.rssi.age_ms)}${n.rssi.stale?' · dato antiguo':''}${n.rssi.count?` · ventana ${n.rssi.min_dbm}/${n.rssi.average_dbm.toFixed(1)}/${n.rssi.max_dbm} dBm (${n.rssi.count} paquetes)`:''}`}return `<article class=\"node\"><div class=\"node-head\"><div><h3>Nodo ${n.firmware_node_id}</h3><div class=\"node-id\">${report&&report.protocol_version===2?'Identidad de protocolo v2':'ID técnico vinculado'}</div></div><span class=\"badge\">Vinculado</span></div><p class=\"mac\">MAC registrada: ${n.mac_address||'No disponible en la lista de respaldo'}</p><div class=\"grid\"><div class=\"field\"><label>Último paquete recibido</label><strong>${reportAge}</strong></div><div class=\"field\"><label>Modo informado</label><strong>${mode||'Sin reporte'}</strong></div><div class=\"field\"><label>Estado que reportó</label><strong class=\"${report&&report.node_health>1?'bad':'health'}\">${health}</strong></div><div class=\"field\"><label>Batería reportada</label><strong>${battery}</strong></div><div class=\"field\"><label>Intervalo de lectura reportado</label><strong>${interval}</strong></div><div class=\"field\"><label>Protocolo / secuencia</label><strong>${report?`v${report.protocol_version} · ${report.sequence}`:'Sin reporte'}</strong></div></div><h4>Capacidades declaradas por el firmware</h4>${capabilityView(n.firmware_capabilities)}<h4>Sensores asignados en el manifiesto API</h4>${manifestInventoryView(n.server_manifest)}<h4>Última instrucción del gateway</h4>${managementView(n.management)}<h4>Lecturas del último paquete</h4>${readings}<div class=\"rssi\"><strong>Señal recibida por el gateway:</strong> ${rssi}<br><small class=\"muted\">RSSI es una medición del paquete, no un promedio ambiental ni una confirmación de conexión.</small></div></article>`}async function refresh(){try{const r=await fetch('/api/nodes',{cache:'no-store'});if(!r.ok)throw new Error('respuesta');const d=await r.json();document.querySelector('#registrySummary').textContent=`${d.registered_count} nodo(s) · ${d.registry_source}`;document.querySelector('#nodes').innerHTML=d.nodes.length?d.nodes.map(renderNode).join(''):'<div class=\"node muted\">No hay nodos en el manifiesto/configuración disponible.</div>'}catch(e){document.querySelector('#nodes').innerHTML='<div class=\"node bad\">No se pudo leer el registro local.</div>'}try{const r=await fetch('/api/averages',{cache:'no-store'});if(!r.ok)throw new Error('respuesta');const d=await r.json();const names={1:'Temperatura (°C)',2:'Humedad relativa (%)',3:'VPD (kPa)',4:'Humedad del sustrato',5:'Dióxido de carbono (ppm)',6:'PAR',7:'Iluminancia (lux)'};document.querySelector('#averages').innerHTML=d.averages.length?d.averages.map(a=>`<tr><td>${a.firmware_node_id} / ranura ${a.slot_code}</td><td>${names[a.measurement_code]||'Medición '+a.measurement_code}</td><td class=\"${a.ready?'ready':'waiting'}\">${a.ready?'Listo':'Reuniendo muestras'}</td><td>${a.ready?a.mean.toFixed(2):'—'} ${a.ready?(names[a.measurement_code]||'').match(/\\(([^)]+)\\)/)?.[1]||'':''}</td><td>${a.sample_count} de ${d.minimum_sample_count} mínimo · promedio de ${d.max_samples_per_series} recientes · primera ${elapsed(a.window_start_age_seconds*1000)} · última ${elapsed(a.window_end_age_seconds*1000)}</td></tr>`).join(''):'<tr><td colspan=\"5\" class=\"muted\">No hay muestras válidas en la ventana.</td></tr>';document.querySelector('#averageStats').textContent=`Ventana ${d.window_seconds/3600} h · duplicados ignorados ${d.cache_stats.duplicate_frames} · conflictos ${d.cache_stats.conflicting_frames} · valores desalojados ${d.cache_stats.evicted_samples}.`}catch(e){document.querySelector('#averages').innerHTML='<tr><td colspan=\"5\">Promedio local temporalmente no disponible.</td></tr>'}try{const r=await fetch('/api/config/network',{cache:'no-store'});const d=await r.json();document.querySelector('#networkSummary').textContent=`Router: ${d.sta_connected?'conectado':'sin conexión'} · API: ${d.api_configured?'URL configurada':'desactivada'}`;document.querySelector('#wifiSsid').value=d.wifi_ssid;document.querySelector('#apiBaseUrl').value=d.api_base_url;document.querySelector('#wifiPassword').placeholder=d.password_configured?'Vacío = conservar la actual':'Escribe la contraseña Wi-Fi';document.querySelector('#networkStatus').textContent=`Router ${d.sta_connected?'conectado':'sin conexión'}; URL de API ${d.api_configured?'configurada (no significa que responda)':'desactivada'}.`}catch(e){document.querySelector('#networkStatus').textContent='No se pudo leer la configuración de red.'}}async function refreshLocalReadings(){try{const r=await fetch('/api/local-readings',{cache:'no-store'});if(!r.ok)throw new Error('respuesta');const d=await r.json();const body=document.querySelector('#localReadings');body.innerHTML=!d.active?'<tr><td colspan=\"5\" class=\"muted\">El diagnóstico local está desactivado.</td></tr>':d.readings.length?d.readings.map(x=>`<tr><td>Nodo ${x.firmware_node_id} · sensor ${x.sensor_id} · ranura ${slotLabel(x.slot_code)}</td><td>${measurementLabel(x.measurement_code)}</td><td>${sensorHealth[x.sensor_health]||'Estado no reconocido'}</td><td>${Number(x.value).toFixed(2)}</td><td>hace ${x.age_seconds} s · seq ${x.seq}</td></tr>`).join(''):'<tr><td colspan=\"5\" class=\"muted\">Aún no hay lecturas de sensores en mantenimiento.</td></tr>';document.querySelector('#localReadingStats').textContent=`${d.cache_stats.count}/${d.capacity} lecturas en RAM · vencen a las ${d.retention_seconds/3600} h · duplicadas ${d.cache_stats.duplicate_count} · conflictos ${d.cache_stats.conflicting_count} · desbordamientos ${d.cache_stats.overflow_count}.`}catch(e){document.querySelector('#localReadings').innerHTML='<tr><td colspan=\"5\">No se pudo leer el diagnóstico local.</td></tr>'}}refresh();refreshLocalReadings();setInterval(refresh,5000);setInterval(refreshLocalReadings,5000);async function saveNetwork(ssid){const status=document.querySelector('#networkStatus');status.textContent='Guardando…';const payload={wifi_ssid:ssid,wifi_password:document.querySelector('#wifiPassword').value,api_base_url:document.querySelector('#apiBaseUrl').value,admin_password:document.querySelector('#adminPassword').value};try{const r=await fetch('/api/config/network',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(payload)});const d=await r.json();if(!r.ok)throw new Error(d.error||'No se pudo guardar');status.textContent='Guardado. El gateway reiniciará; vuelve a conectarte a su punto de acceso.'}catch(e){status.textContent=e.message}}document.querySelector('#networkForm').addEventListener('submit',e=>{e.preventDefault();saveNetwork(document.querySelector('#wifiSsid').value.trim())});document.querySelector('#clearWifi').addEventListener('click',()=>saveNetwork('')); \n</script></body></html>";
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, page, HTTPD_RESP_USE_STRLEN);
}

static bool json_string_copy(cJSON *object, const char *name, char *out, size_t capacity,
                             bool required)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    if (item == NULL) return !required;
    if (!cJSON_IsString(item) || item->valuestring == NULL) return false;
    const size_t length = strlen(item->valuestring);
    if (length >= capacity) return false;
    memcpy(out, item->valuestring, length + 1U);
    return true;
}

static bool local_password_matches(const char *candidate)
{
    if (candidate == NULL || s_local_admin_password[0] == '\0') return false;
    const size_t candidate_length = strlen(candidate);
    const size_t expected_length = strlen(s_local_admin_password);
    if (candidate_length != expected_length) return false;
    unsigned char difference = 0U;
    for (size_t i = 0U; i < expected_length; ++i)
        difference |= (unsigned char)candidate[i] ^ (unsigned char)s_local_admin_password[i];
    return difference == 0U;
}

static esp_err_t network_config_get_handler(httpd_req_t *request)
{
    if (s_network_mutex == NULL ||
        xSemaphoreTake(s_network_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        httpd_resp_set_status(request, "503 Service Unavailable");
        return httpd_resp_sendstr(request, "configuration busy");
    }
    const tecla_gateway_network_settings_t settings = s_network_settings;
    const bool connected = s_sta_connected;
    xSemaphoreGive(s_network_mutex);

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) return ESP_ERR_NO_MEM;
    cJSON_AddStringToObject(root, "wifi_ssid", settings.wifi_ssid);
    cJSON_AddBoolToObject(root, "password_configured", settings.wifi_password[0] != '\0');
    cJSON_AddStringToObject(root, "api_base_url", settings.api_base_url);
    cJSON_AddBoolToObject(root, "sta_connected", connected);
    cJSON_AddBoolToObject(root, "api_configured", settings.api_base_url[0] != '\0');
    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (body == NULL) return ESP_ERR_NO_MEM;
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    const esp_err_t err = httpd_resp_send(request, body, HTTPD_RESP_USE_STRLEN);
    cJSON_free(body);
    return err;
}

static void restart_gateway_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(1200U));
    esp_restart();
    vTaskDelete(NULL);
}

static esp_err_t network_config_post_handler(httpd_req_t *request)
{
    if (request->content_len <= 0 ||
        (size_t)request->content_len > TECLA_NETWORK_CONFIG_BODY_MAX) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid request size");
        return ESP_ERR_INVALID_SIZE;
    }
    const size_t body_size = (size_t)request->content_len;
    char *body = calloc(body_size + 1U, 1U);
    if (body == NULL) return ESP_ERR_NO_MEM;
    size_t received = 0U;
    while (received < body_size) {
        const int count = httpd_req_recv(request, body + received, body_size - received);
        if (count <= 0) {
            free(body);
            httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "incomplete request body");
            return ESP_FAIL;
        }
        received += (size_t)count;
    }

    cJSON *root = cJSON_Parse(body);
    free(body);
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid JSON");
        return ESP_ERR_INVALID_ARG;
    }

    char new_ssid[TECLA_GATEWAY_WIFI_SSID_CAPACITY] = {0};
    char new_password[TECLA_GATEWAY_WIFI_PASSWORD_CAPACITY] = {0};
    char new_api_url[TECLA_GATEWAY_API_BASE_URL_CAPACITY] = {0};
    char admin_password[TECLA_LOCAL_ADMIN_PASSWORD_CAPACITY] = {0};
    const bool fields_valid =
        json_string_copy(root, "wifi_ssid", new_ssid, sizeof(new_ssid), true) &&
        json_string_copy(root, "wifi_password", new_password, sizeof(new_password), true) &&
        json_string_copy(root, "api_base_url", new_api_url, sizeof(new_api_url), true) &&
        json_string_copy(root, "admin_password", admin_password, sizeof(admin_password), true);
    cJSON_Delete(root);
    if (!fields_valid) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "missing or oversized fields");
        return ESP_ERR_INVALID_ARG;
    }
    if (!local_password_matches(admin_password)) {
        httpd_resp_send_err(request, HTTPD_401_UNAUTHORIZED, "local AP password is incorrect");
        return ESP_ERR_INVALID_STATE;
    }

    char api_test_url[TECLA_GATEWAY_API_BASE_URL_CAPACITY];
    if (new_api_url[0] != '\0' &&
        tecla_gateway_api_url_build(new_api_url, "/lecturas", api_test_url,
                                    sizeof(api_test_url)) != TECLA_GATEWAY_URL_OK) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid API base URL");
        return ESP_ERR_INVALID_ARG;
    }

    if (s_network_mutex == NULL ||
        xSemaphoreTake(s_network_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        httpd_resp_set_status(request, "503 Service Unavailable");
        httpd_resp_sendstr(request, "configuration busy");
        return ESP_ERR_TIMEOUT;
    }
    tecla_gateway_network_settings_t candidate = s_network_settings;
    (void)snprintf(candidate.wifi_ssid, sizeof(candidate.wifi_ssid), "%s", new_ssid);
    (void)snprintf(candidate.api_base_url, sizeof(candidate.api_base_url), "%s", new_api_url);
    if (new_ssid[0] == '\0') {
        candidate.wifi_password[0] = '\0';
    } else if (new_password[0] != '\0') {
        (void)snprintf(candidate.wifi_password, sizeof(candidate.wifi_password), "%s",
                       new_password);
    } else if (strcmp(new_ssid, s_network_settings.wifi_ssid) != 0 ||
               s_network_settings.wifi_password[0] == '\0') {
        xSemaphoreGive(s_network_mutex);
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST,
                            "enter an 8-63 character WPA2 password for this network");
        return ESP_ERR_INVALID_ARG;
    }
    if (!tecla_gateway_network_settings_valid(&candidate)) {
        xSemaphoreGive(s_network_mutex);
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "invalid network settings");
        return ESP_ERR_INVALID_ARG;
    }
    const esp_err_t save_err = tecla_gateway_network_settings_save(&candidate);
    if (save_err == ESP_OK) s_network_settings = candidate;
    xSemaphoreGive(s_network_mutex);
    if (save_err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo persistir configuración de red (%s)", esp_err_to_name(save_err));
        httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "could not save settings");
        return save_err;
    }

    httpd_resp_set_status(request, "202 Accepted");
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    const esp_err_t response_err = httpd_resp_sendstr(request,
        "{\"saved\":true,\"restart_required\":true}");
    if (xTaskCreate(restart_gateway_task, "gateway_net_restart", 2048U,
                    NULL, 5U, NULL) != pdPASS) {
        ESP_LOGE(TAG, "Configuración persistida; reinicie el gateway manualmente para aplicarla");
    }
    return response_err;
}

void tecla_gateway_local_server_set_network_status(bool sta_connected)
{
    if (s_network_mutex == NULL ||
        xSemaphoreTake(s_network_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return;
    s_sta_connected = sta_connected;
    xSemaphoreGive(s_network_mutex);
}

static const char *registry_source_name(tecla_gateway_local_registry_source_t source)
{
    switch (source) {
    case TECLA_LOCAL_REGISTRY_API_CURRENT: return "manifiesto de API recién consultado";
    case TECLA_LOCAL_REGISTRY_LAST_KNOWN_GOOD:
        return "última lista válida de nodos y MAC guardada";
    case TECLA_LOCAL_REGISTRY_INVALID_SNAPSHOT: return "registro local inválido; revisión necesaria";
    case TECLA_LOCAL_REGISTRY_COMPILED_FALLBACK:
    default: return "configuración compilada de respaldo";
    }
}

static void add_rssi_to_json(cJSON *node_json, uint32_t firmware_node_id,
                             uint64_t now_us)
{
    tecla_rssi_snapshot_t snapshot = {0};
    const bool found = tecla_rssi_monitor_snapshot(s_monitor, firmware_node_id,
        now_us, TECLA_RSSI_STALE_AFTER_US, &snapshot);
    if (!found) {
        cJSON_AddNullToObject(node_json, "rssi");
        return;
    }
    cJSON *rssi = cJSON_CreateObject();
    if (rssi == NULL) return;
    cJSON_AddNumberToObject(rssi, "last_dbm", snapshot.last_dbm);
    cJSON_AddNumberToObject(rssi, "age_ms", (double)(snapshot.age_us / 1000U));
    cJSON_AddBoolToObject(rssi, "stale", snapshot.stale);
    cJSON_AddNumberToObject(rssi, "count", snapshot.sample_count);
    cJSON_AddNumberToObject(rssi, "min_dbm", snapshot.min_dbm);
    cJSON_AddNumberToObject(rssi, "average_dbm", snapshot.average_dbm);
    cJSON_AddNumberToObject(rssi, "max_dbm", snapshot.max_dbm);
    cJSON_AddItemToObject(node_json, "rssi", rssi);
}

static void add_report_to_json(cJSON *node_json,
                               const tecla_gateway_local_node_report_t *report,
                               uint64_t now_us)
{
    if (report == NULL || !report->valid) {
        cJSON_AddNullToObject(node_json, "last_report");
        return;
    }
    cJSON *last = cJSON_CreateObject();
    cJSON *readings = cJSON_CreateArray();
    if (last == NULL || readings == NULL) {
        cJSON_Delete(last);
        cJSON_Delete(readings);
        return;
    }
    const uint64_t age_us = now_us >= report->received_monotonic_us
        ? now_us - report->received_monotonic_us : 0U;
    cJSON_AddNumberToObject(last, "protocol_version", report->protocol_version);
    cJSON_AddNumberToObject(last, "sequence", report->sequence);
    cJSON_AddNumberToObject(last, "age_ms", (double)(age_us / 1000U));
    if (report->effective_mode == 0U)
        cJSON_AddNullToObject(last, "effective_mode");
    else
        cJSON_AddNumberToObject(last, "effective_mode", report->effective_mode);
    if (report->node_health == 0U)
        cJSON_AddNullToObject(last, "node_health");
    else
        cJSON_AddNumberToObject(last, "node_health", report->node_health);
    if (report->battery_percent > 100U)
        cJSON_AddNullToObject(last, "battery_percent");
    else
        cJSON_AddNumberToObject(last, "battery_percent", report->battery_percent);
    if (report->sample_interval_s == 0U)
        cJSON_AddNullToObject(last, "sample_interval_s");
    else
        cJSON_AddNumberToObject(last, "sample_interval_s", report->sample_interval_s);
    for (uint8_t i = 0U; i < report->reading_count; ++i) {
        const tecla_gateway_local_reading_t *reading = &report->readings[i];
        cJSON *item = cJSON_CreateObject();
        if (item == NULL) continue;
        cJSON_AddNumberToObject(item, "slot_code", reading->slot_code);
        cJSON_AddNumberToObject(item, "measurement_code", reading->measurement_code);
        cJSON_AddNumberToObject(item, "sensor_health", reading->sensor_health);
        cJSON_AddNumberToObject(item, "value", reading->value);
        cJSON_AddItemToArray(readings, item);
    }
    cJSON_AddItemToObject(last, "readings", readings);
    cJSON_AddItemToObject(node_json, "last_report", last);
}

static const char *management_stage_name(uint8_t stage, uint64_t age_us)
{
    if (stage == TECLA_LOCAL_MANAGEMENT_WAITING_NODE_ACK &&
        age_us >= TECLA_MANAGEMENT_ACK_TIMEOUT_US) return "SIN_RESPUESTA";
    switch (stage) {
    case TECLA_LOCAL_MANAGEMENT_WAITING_NODE_ACK: return "ESPERANDO_ACK_DEL_NODO";
    case TECLA_LOCAL_MANAGEMENT_NODE_ACKNOWLEDGED: return "NODO_CONFIRMÓ_INSTRUCCION";
    case TECLA_LOCAL_MANAGEMENT_NODE_REJECTED: return "NODO_RECHAZÓ_INSTRUCCION";
    case TECLA_LOCAL_MANAGEMENT_SAMPLE_RECEIVED: return "LECTURA_RECIBIDA";
    case TECLA_LOCAL_MANAGEMENT_TX_FAILED: return "NO_SE_PUDO_ENVIAR";
    case TECLA_LOCAL_MANAGEMENT_SAMPLE_BUFFER_FULL:
        return "LECTURA_RECIBIDA_PERO_COLA_LLENA";
    default: return "SIN_ESTADO";
    }
}

static const char *management_reason_name(uint8_t reason)
{
    switch (reason) {
    case TECLA_WIRE_V3_REASON_NONE: return "Sin motivo adicional";
    case TECLA_WIRE_V3_REASON_SAMPLE_NOT_DUE: return "Todavía no corresponde medir";
    case TECLA_WIRE_V3_REASON_NODE_INACTIVE: return "Nodo inactivo";
    case TECLA_WIRE_V3_REASON_NODE_MAINTENANCE: return "Nodo en mantenimiento";
    case TECLA_WIRE_V3_REASON_UNSUPPORTED_ACTION: return "Instrucción no compatible";
    case TECLA_WIRE_V3_REASON_INVALID_NODE_MODE: return "Modo del nodo no compatible";
    case TECLA_WIRE_V3_REASON_NO_ENABLED_SENSORS:
        return "No hay sensores activos para medir";
    case TECLA_LOCAL_MANAGEMENT_REASON_RAW_BUFFER_FULL:
        return "La cola temporal está llena; la lectura no quedó guardada para envío central";
    default: return "Motivo no reconocido";
    }
}

static void add_management_to_json(cJSON *node_json,
                                   const tecla_gateway_local_management_t *status,
                                   uint64_t now_us)
{
    if (status == NULL || !status->valid) {
        cJSON_AddNullToObject(node_json, "management");
        return;
    }
    cJSON *management = cJSON_CreateObject();
    if (management == NULL) return;
    const uint64_t age_us = now_us >= status->updated_monotonic_us
        ? now_us - status->updated_monotonic_us : 0U;
    cJSON_AddNumberToObject(management, "wake_seq", status->wake_seq);
    cJSON_AddStringToObject(management, "action",
        status->action == TECLA_WIRE_V3_SAMPLE_REQUEST ? "SOLICITAR_LECTURA" : "NO_MEDIR");
    cJSON_AddStringToObject(management, "stage",
        management_stage_name(status->stage, age_us));
    cJSON_AddNumberToObject(management, "reason_code", status->reason);
    cJSON_AddStringToObject(management, "reason", management_reason_name(status->reason));
    cJSON_AddNumberToObject(management, "age_ms", (double)(age_us / 1000U));
    cJSON_AddItemToObject(node_json, "management", management);
}

static void add_capabilities_to_json(cJSON *node_json, uint8_t node_index,
                                     uint64_t now_us)
{
    if (node_index >= TECLA_LOCAL_SERVER_MAX_NODES || !s_node_capability_valid[node_index]) {
        cJSON_AddNullToObject(node_json, "firmware_capabilities");
        return;
    }
    cJSON *root = cJSON_CreateObject();
    cJSON *slots = cJSON_CreateArray();
    if (root == NULL || slots == NULL) {
        cJSON_Delete(root);
        cJSON_Delete(slots);
        return;
    }
    const uint64_t captured = s_node_capability_received_us[node_index];
    cJSON_AddNumberToObject(root, "sequence", s_node_capability_sequences[node_index]);
    cJSON_AddNumberToObject(root, "age_ms",
        (double)((now_us >= captured ? now_us - captured : 0U) / 1000U));
    cJSON_AddStringToObject(root, "meaning",
        "Capacidades declaradas por el firmware; no comprueban que el sensor esté conectado físicamente.");
    for (uint8_t i = 0U; i < s_node_capability_counts[node_index]; ++i) {
        const tecla_gateway_local_capability_t *source =
            &s_node_capabilities[node_index][i];
        cJSON *slot = cJSON_CreateObject();
        cJSON *measurements = cJSON_CreateArray();
        if (slot == NULL || measurements == NULL) {
            cJSON_Delete(slot);
            cJSON_Delete(measurements);
            continue;
        }
        cJSON_AddNumberToObject(slot, "slot_code", source->slot_code);
        for (uint8_t j = 0U; j < source->measurement_count; ++j)
            cJSON_AddItemToArray(measurements,
                cJSON_CreateNumber(source->measurement_codes[j]));
        cJSON_AddItemToObject(slot, "measurement_codes", measurements);
        cJSON_AddItemToArray(slots, slot);
    }
    cJSON_AddItemToObject(root, "slots", slots);
    cJSON_AddItemToObject(node_json, "firmware_capabilities", root);
}

static void add_manifest_inventory_to_json(cJSON *node_json, uint8_t node_index)
{
    if (node_index >= TECLA_LOCAL_SERVER_MAX_NODES || !s_manifest_node_valid[node_index]) {
        cJSON_AddNullToObject(node_json, "server_manifest");
        return;
    }
    const tecla_gateway_local_manifest_node_t *source = &s_manifest_nodes[node_index];
    cJSON *root = cJSON_CreateObject();
    cJSON *sensors = cJSON_CreateArray();
    if (root == NULL || sensors == NULL) {
        cJSON_Delete(root);
        cJSON_Delete(sensors);
        return;
    }
    cJSON_AddStringToObject(root, "administrative_state", source->administrative_state);
    cJSON_AddNumberToObject(root, "sample_interval_seconds", source->sample_interval_seconds);
    cJSON_AddNumberToObject(root, "management_poll_interval_seconds",
                            source->management_poll_interval_seconds);
    for (uint8_t i = 0U; i < source->sensor_count; ++i) {
        const tecla_gateway_local_manifest_sensor_t *entry = &source->sensors[i];
        cJSON *sensor = cJSON_CreateObject();
        if (sensor == NULL) continue;
        cJSON_AddNumberToObject(sensor, "sensor_id", entry->sensor_id);
        if (entry->wire_slot_code == 0U)
            cJSON_AddNullToObject(sensor, "wire_slot_code");
        else
            cJSON_AddNumberToObject(sensor, "wire_slot_code", entry->wire_slot_code);
        cJSON_AddStringToObject(sensor, "sensor_firmware_id", entry->sensor_firmware_id);
        cJSON_AddStringToObject(sensor, "channel", entry->channel);
        cJSON_AddStringToObject(sensor, "administrative_state", entry->administrative_state);
        cJSON_AddItemToArray(sensors, sensor);
    }
    cJSON_AddItemToObject(root, "sensors", sensors);
    cJSON_AddItemToObject(node_json, "server_manifest", root);
}

static esp_err_t nodes_handler(httpd_req_t *request)
{
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        httpd_resp_set_status(request, "503 Service Unavailable");
        return httpd_resp_sendstr(request, "diagnostics busy");
    }
    const uint64_t now_us = (uint64_t)esp_timer_get_time();
    cJSON *root = cJSON_CreateObject();
    cJSON *nodes = cJSON_CreateArray();
    if (root == NULL || nodes == NULL) {
        cJSON_Delete(root);
        cJSON_Delete(nodes);
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NO_MEM;
    }
    cJSON_AddStringToObject(root, "registry_source", registry_source_name(s_registry_source));
    cJSON_AddNumberToObject(root, "registered_count", s_node_count);
    cJSON_AddStringToObject(root, "report_semantics",
        "La edad indica cuándo recibió el gateway el último paquete; no confirma conexión continua.");
    for (uint8_t i = 0U; i < s_node_count; ++i) {
        const tecla_gateway_local_node_binding_t *binding = &s_nodes[i];
        cJSON *node = cJSON_CreateObject();
        if (node == NULL) continue;
        cJSON_AddNumberToObject(node, "firmware_node_id", binding->firmware_node_id);
        cJSON_AddBoolToObject(node, "registered", true);
        if (binding->has_mac) {
            char mac_text[18];
            (void)snprintf(mac_text, sizeof(mac_text), "%02X:%02X:%02X:%02X:%02X:%02X",
                binding->mac[0], binding->mac[1], binding->mac[2],
                binding->mac[3], binding->mac[4], binding->mac[5]);
            cJSON_AddStringToObject(node, "mac_address", mac_text);
        } else {
            cJSON_AddNullToObject(node, "mac_address");
        }
        add_rssi_to_json(node, binding->firmware_node_id, now_us);
        add_report_to_json(node, &s_node_reports[i], now_us);
        add_capabilities_to_json(node, i, now_us);
        add_manifest_inventory_to_json(node, i);
        add_management_to_json(node, &s_node_management[i], now_us);
        cJSON_AddItemToArray(nodes, node);
    }
    cJSON_AddItemToObject(root, "nodes", nodes);
    xSemaphoreGive(s_monitor_mutex);

    char *body = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (body == NULL) return ESP_ERR_NO_MEM;
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    const esp_err_t err = httpd_resp_send(request, body, HTTPD_RESP_USE_STRLEN);
    cJSON_free(body);
    return err;
}

static void hash_prefix_hex(const uint8_t hash[32], char out[9])
{
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0U; i < 4U; ++i) {
        out[i * 2U] = hex[hash[i] >> 4];
        out[i * 2U + 1U] = hex[hash[i] & 0x0fU];
    }
    out[8] = '\0';
}

static esp_err_t local_readings_handler(httpd_req_t *request)
{
    uint8_t reading_count = 0U;
    uint32_t duplicate_count = 0U;
    uint32_t conflicting_count = 0U;
    uint32_t overflow_count = 0U;
    uint32_t filtered_count = 0U;
    uint64_t retention_seconds = 0U;
    const uint64_t now_us = (uint64_t)esp_timer_get_time();
    const bool active = s_local_telemetry_cache != NULL;
    if (active) {
        if (s_monitor_mutex == NULL ||
            xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
            httpd_resp_set_status(request, "503 Service Unavailable");
            return httpd_resp_sendstr(request, "diagnostics busy");
        }
        const tecla_gateway_cache_status_t status =
            tecla_gateway_telemetry_cache_snapshot(s_local_telemetry_cache,
                now_us, s_local_telemetry_snapshot,
                TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY, &reading_count);
        duplicate_count = s_local_telemetry_cache->duplicate_count;
        conflicting_count = s_local_telemetry_cache->conflicting_count;
        overflow_count = s_local_telemetry_cache->overflow_count;
        filtered_count = s_local_telemetry_cache->filtered_count;
        retention_seconds = s_local_telemetry_cache->retention_us / UINT64_C(1000000);
        xSemaphoreGive(s_monitor_mutex);
        if (status != TECLA_CACHE_OK) return ESP_FAIL;
    }

    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    char prefix[512];
    const int prefix_len = snprintf(prefix, sizeof(prefix),
        "{\"kind\":\"gateway_local_maintenance_samples\",\"active\":%s,"
        "\"capacity\":%u,\"retention_seconds\":%llu,"
        "\"durability\":\"volatile_ram_lost_on_gateway_restart\","
        "\"cache_stats\":{\"count\":%u,\"duplicate_count\":%lu,"
        "\"conflicting_count\":%lu,\"overflow_count\":%lu,"
        "\"filtered_count\":%lu},\"readings\":[",
        active ? "true" : "false", TECLA_GATEWAY_TELEMETRY_CACHE_CAPACITY,
        (unsigned long long)retention_seconds, (unsigned)reading_count,
        (unsigned long)duplicate_count,
        (unsigned long)conflicting_count, (unsigned long)overflow_count,
        (unsigned long)filtered_count);
    if (prefix_len < 0 || (size_t)prefix_len >= sizeof(prefix) ||
        httpd_resp_send_chunk(request, prefix, prefix_len) != ESP_OK) return ESP_FAIL;
    char row[384];
    for (uint8_t i = 0U; i < reading_count; ++i) {
        const tecla_gateway_cached_maintenance_reading_t *reading = &s_local_telemetry_snapshot[i];
        char manifest_prefix[9];
        char assignment_prefix[9];
        hash_prefix_hex(reading->manifest_revision, manifest_prefix);
        hash_prefix_hex(reading->assignment_revision, assignment_prefix);
        const uint64_t age_s = now_us >= reading->captured_monotonic_us
            ? (now_us - reading->captured_monotonic_us) / UINT64_C(1000000) : 0U;
        const int written = snprintf(row, sizeof(row),
            "%s{\"firmware_node_id\":%lu,\"sensor_id\":%lu,\"seq\":%lu,"
            "\"slot_code\":%u,\"measurement_code\":%u,\"sensor_health\":%u,"
            "\"value\":%.7g,\"age_seconds\":%llu,"
            "\"manifest_revision_prefix\":\"%s\","
            "\"assignment_revision_prefix\":\"%s\"}",
            i == 0U ? "" : ",", (unsigned long)reading->firmware_node_id,
            (unsigned long)reading->sensor_id, (unsigned long)reading->seq,
            (unsigned)reading->slot_code, (unsigned)reading->measurement_code,
            (unsigned)reading->sensor_health, (double)reading->value,
            (unsigned long long)age_s, manifest_prefix, assignment_prefix);
        if (written < 0 || (size_t)written >= sizeof(row) ||
            httpd_resp_send_chunk(request, row, written) != ESP_OK) return ESP_FAIL;
    }
    if (httpd_resp_sendstr_chunk(request, "]}") != ESP_OK) return ESP_FAIL;
    return httpd_resp_sendstr_chunk(request, NULL);
}

static esp_err_t averages_handler(httpd_req_t *request)
{
    uint16_t average_count = 0U;
    uint64_t now_us = (uint64_t)esp_timer_get_time();
    uint32_t duplicate_frames = 0U;
    uint32_t conflicting_frames = 0U;
    uint32_t evicted_samples = 0U;
    uint32_t dedupe_evictions = 0U;
    uint32_t dropped_series = 0U;
    if (s_average_cache != NULL && s_average_mutex != NULL) {
        if (xSemaphoreTake(s_average_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
            httpd_resp_set_status(request, "503 Service Unavailable");
            return httpd_resp_sendstr(request, "diagnostics busy");
        }
        const tecla_gateway_average_status_t status =
            tecla_gateway_reading_average_snapshot(s_average_cache, now_us,
                s_average_snapshot, TECLA_GATEWAY_AVERAGE_MAX_SERIES,
                &average_count);
        duplicate_frames = s_average_cache->duplicate_frames;
        conflicting_frames = s_average_cache->conflicting_frames;
        evicted_samples = s_average_cache->evicted_samples;
        dedupe_evictions = s_average_cache->dedupe_evictions;
        dropped_series = s_average_cache->dropped_series;
        xSemaphoreGive(s_average_mutex);
        if (status != TECLA_AVERAGE_OK) return ESP_FAIL;
    }

    httpd_resp_set_type(request, "application/json; charset=utf-8");
    const bool active = s_average_cache != NULL;
    char prefix[384];
    const int prefix_len = snprintf(prefix, sizeof(prefix),
        "{\"kind\":\"gateway_ram_arithmetic_mean\",\"window_seconds\":18000,"
        "\"minimum_sample_count\":5,\"max_samples_per_series\":5,\"durability\":\"volatile_ram_lost_on_gateway_restart\","
        "\"active\":%s,\"cache_stats\":{\"duplicate_frames\":%lu,"
        "\"conflicting_frames\":%lu,\"evicted_samples\":%lu,\"dedupe_evictions\":%lu,"
        "\"dropped_series\":%lu},"
        "\"averages\":[", active ? "true" : "false",
        (unsigned long)duplicate_frames, (unsigned long)conflicting_frames,
        (unsigned long)evicted_samples, (unsigned long)dedupe_evictions,
        (unsigned long)dropped_series);
    if (prefix_len < 0 || (size_t)prefix_len >= sizeof(prefix) ||
        httpd_resp_send_chunk(request, prefix, prefix_len) != ESP_OK) return ESP_FAIL;
    if (!active) {
        if (httpd_resp_sendstr_chunk(request, "]}") != ESP_OK) return ESP_FAIL;
        return httpd_resp_sendstr_chunk(request, NULL);
    }

    char row[512];
    for (uint16_t i = 0U; i < average_count; ++i) {
        const tecla_gateway_reading_average_t *average = &s_average_snapshot[i];
        char manifest_prefix[9];
        char assignment_prefix[9];
        hash_prefix_hex(average->manifest_revision, manifest_prefix);
        hash_prefix_hex(average->assignment_revision, assignment_prefix);
        const uint32_t start_age_s = now_us >= average->window_start_monotonic_us
            ? (uint32_t)((now_us - average->window_start_monotonic_us) / UINT64_C(1000000)) : 0U;
        const uint32_t end_age_s = now_us >= average->window_end_monotonic_us
            ? (uint32_t)((now_us - average->window_end_monotonic_us) / UINT64_C(1000000)) : 0U;
        char mean[32];
        if (average->ready) {
            const int mean_len = snprintf(mean, sizeof(mean), "%.6f", (double)average->average);
            if (mean_len < 0 || (size_t)mean_len >= sizeof(mean)) return ESP_FAIL;
        } else {
            memcpy(mean, "null", sizeof("null"));
        }
        const int written = snprintf(row, sizeof(row),
            "%s{\"firmware_node_id\":%lu,\"slot_code\":%u,\"measurement_code\":%u,"
            "\"mean\":%s,\"sample_count\":%u,\"ready\":%s,"
            "\"window_start_age_seconds\":%lu,\"window_end_age_seconds\":%lu,"
            "\"manifest_revision_prefix\":\"%s\",\"assignment_revision_prefix\":\"%s\"}",
            i == 0U ? "" : ",", (unsigned long)average->firmware_node_id,
            (unsigned)average->slot_code, (unsigned)average->measurement_code,
            mean, (unsigned)average->sample_count,
            average->ready ? "true" : "false",
            (unsigned long)start_age_s, (unsigned long)end_age_s,
            manifest_prefix, assignment_prefix);
        if (written < 0 || (size_t)written >= sizeof(row)) return ESP_FAIL;
        if (httpd_resp_sendstr_chunk(request, row) != ESP_OK) return ESP_FAIL;
    }
    if (httpd_resp_sendstr_chunk(request, "]}") != ESP_OK) return ESP_FAIL;
    return httpd_resp_sendstr_chunk(request, NULL);
}

esp_err_t tecla_gateway_local_server_start(tecla_rssi_monitor_t *monitor,
                                           SemaphoreHandle_t monitor_mutex,
                                           tecla_gateway_reading_average_cache_t *average_cache,
                                           tecla_gateway_telemetry_cache_t *local_telemetry_cache,
                                           const uint32_t *firmware_node_ids,
                                           uint8_t node_count,
                                           const tecla_gateway_network_settings_t *network_settings,
                                           const char *local_admin_password)
{
    if (monitor == NULL || monitor_mutex == NULL ||
        (node_count != 0U && firmware_node_ids == NULL) ||
        node_count > TECLA_LOCAL_SERVER_MAX_NODES || network_settings == NULL ||
        !tecla_gateway_network_settings_valid(network_settings) ||
        local_admin_password == NULL || strlen(local_admin_password) < 8U ||
        strlen(local_admin_password) >= TECLA_LOCAL_ADMIN_PASSWORD_CAPACITY) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_server != NULL) return ESP_OK;
    s_monitor = monitor;
    s_monitor_mutex = monitor_mutex;
    s_average_cache = average_cache;
    s_average_mutex = monitor_mutex;
    s_local_telemetry_cache = local_telemetry_cache;
    s_network_settings = *network_settings;
    (void)snprintf(s_local_admin_password, sizeof(s_local_admin_password), "%s",
                   local_admin_password);
    s_network_mutex = xSemaphoreCreateMutex();
    if (s_network_mutex == NULL) return ESP_ERR_NO_MEM;
    memset(s_nodes, 0, sizeof(s_nodes));
    memset(s_node_reports, 0, sizeof(s_node_reports));
    memset(s_node_capabilities, 0, sizeof(s_node_capabilities));
    memset(s_node_capability_counts, 0, sizeof(s_node_capability_counts));
    memset(s_node_capability_boot_ids, 0, sizeof(s_node_capability_boot_ids));
    memset(s_node_capability_sequences, 0, sizeof(s_node_capability_sequences));
    memset(s_node_capability_received_us, 0, sizeof(s_node_capability_received_us));
    memset(s_node_capability_valid, 0, sizeof(s_node_capability_valid));
    memset(s_node_management, 0, sizeof(s_node_management));
    for (uint8_t i = 0U; i < node_count; ++i)
        s_nodes[i].firmware_node_id = firmware_node_ids[i];
    s_registry_source = TECLA_LOCAL_REGISTRY_COMPILED_FALLBACK;
    s_node_count = node_count;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 7U;
    esp_err_t err = httpd_start(&s_server, &config);
    if (err != ESP_OK) return err;
    const httpd_uri_t page = {.uri = "/", .method = HTTP_GET, .handler = page_handler};
    const httpd_uri_t nodes = {.uri = "/api/nodes", .method = HTTP_GET, .handler = nodes_handler};
    const httpd_uri_t averages = {.uri = "/api/averages", .method = HTTP_GET, .handler = averages_handler};
    const httpd_uri_t local_readings = {.uri = "/api/local-readings", .method = HTTP_GET,
                                        .handler = local_readings_handler};
    const httpd_uri_t network_get = {.uri = "/api/config/network", .method = HTTP_GET,
                                     .handler = network_config_get_handler};
    const httpd_uri_t network_post = {.uri = "/api/config/network", .method = HTTP_POST,
                                      .handler = network_config_post_handler};
    err = httpd_register_uri_handler(s_server, &page);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &nodes);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &averages);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &local_readings);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &network_get);
    if (err == ESP_OK) err = httpd_register_uri_handler(s_server, &network_post);
    if (err != ESP_OK) {
        httpd_stop(s_server);
        s_server = NULL;
    }
    return err;
}

static bool local_mac_is_unicast(const uint8_t mac[TECLA_LOCAL_SERVER_MAC_BYTES])
{
    uint8_t any = 0U;
    for (size_t i = 0U; i < TECLA_LOCAL_SERVER_MAC_BYTES; ++i) any |= mac[i];
    return any != 0U && (mac[0] & 1U) == 0U;
}

esp_err_t tecla_gateway_local_server_update_node_registry(
    const tecla_gateway_local_node_binding_t *nodes, uint8_t node_count,
    tecla_gateway_local_registry_source_t source)
{
    if ((node_count != 0U && nodes == NULL) ||
        node_count > TECLA_LOCAL_SERVER_MAX_NODES ||
        source > TECLA_LOCAL_REGISTRY_INVALID_SNAPSHOT ||
        s_monitor_mutex == NULL) return ESP_ERR_INVALID_ARG;
    for (uint8_t i = 0U; i < node_count; ++i) {
        if (nodes[i].firmware_node_id == 0U ||
            (nodes[i].has_mac && !local_mac_is_unicast(nodes[i].mac)))
            return ESP_ERR_INVALID_ARG;
        for (uint8_t j = 0U; j < i; ++j) {
            if (nodes[i].firmware_node_id == nodes[j].firmware_node_id ||
                (nodes[i].has_mac && nodes[j].has_mac &&
                 memcmp(nodes[i].mac, nodes[j].mac, TECLA_LOCAL_SERVER_MAC_BYTES) == 0))
                return ESP_ERR_INVALID_ARG;
        }
    }
    if (xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;

    tecla_gateway_local_node_report_t previous_reports[TECLA_LOCAL_SERVER_MAX_NODES];
    tecla_gateway_local_node_binding_t previous_nodes[TECLA_LOCAL_SERVER_MAX_NODES];
    tecla_gateway_local_capability_t previous_capabilities[TECLA_LOCAL_SERVER_MAX_NODES]
        [TECLA_LOCAL_SERVER_MAX_CAPABILITIES];
    uint8_t previous_capability_counts[TECLA_LOCAL_SERVER_MAX_NODES];
    uint8_t previous_capability_boot_ids[TECLA_LOCAL_SERVER_MAX_NODES][16];
    uint32_t previous_capability_sequences[TECLA_LOCAL_SERVER_MAX_NODES];
    uint64_t previous_capability_received_us[TECLA_LOCAL_SERVER_MAX_NODES];
    bool previous_capability_valid[TECLA_LOCAL_SERVER_MAX_NODES];
    tecla_gateway_local_management_t previous_management[TECLA_LOCAL_SERVER_MAX_NODES];
    tecla_gateway_local_manifest_node_t previous_manifest_nodes[TECLA_LOCAL_SERVER_MAX_NODES];
    bool previous_manifest_valid[TECLA_LOCAL_SERVER_MAX_NODES];
    const uint8_t previous_count = s_node_count;
    memcpy(previous_reports, s_node_reports, sizeof(previous_reports));
    memcpy(previous_nodes, s_nodes, sizeof(previous_nodes));
    memcpy(previous_capabilities, s_node_capabilities, sizeof(previous_capabilities));
    memcpy(previous_capability_counts, s_node_capability_counts, sizeof(previous_capability_counts));
    memcpy(previous_capability_boot_ids, s_node_capability_boot_ids, sizeof(previous_capability_boot_ids));
    memcpy(previous_capability_sequences, s_node_capability_sequences, sizeof(previous_capability_sequences));
    memcpy(previous_capability_received_us, s_node_capability_received_us, sizeof(previous_capability_received_us));
    memcpy(previous_capability_valid, s_node_capability_valid, sizeof(previous_capability_valid));
    memcpy(previous_management, s_node_management, sizeof(previous_management));
    memcpy(previous_manifest_nodes, s_manifest_nodes, sizeof(previous_manifest_nodes));
    memcpy(previous_manifest_valid, s_manifest_node_valid, sizeof(previous_manifest_valid));
    memset(s_nodes, 0, sizeof(s_nodes));
    memset(s_node_reports, 0, sizeof(s_node_reports));
    memset(s_node_capabilities, 0, sizeof(s_node_capabilities));
    memset(s_node_capability_counts, 0, sizeof(s_node_capability_counts));
    memset(s_node_capability_boot_ids, 0, sizeof(s_node_capability_boot_ids));
    memset(s_node_capability_sequences, 0, sizeof(s_node_capability_sequences));
    memset(s_node_capability_received_us, 0, sizeof(s_node_capability_received_us));
    memset(s_node_capability_valid, 0, sizeof(s_node_capability_valid));
    memset(s_manifest_nodes, 0, sizeof(s_manifest_nodes));
    memset(s_manifest_node_valid, 0, sizeof(s_manifest_node_valid));
    memset(s_node_management, 0, sizeof(s_node_management));
    for (uint8_t i = 0U; i < node_count; ++i) {
        s_nodes[i] = nodes[i];
        for (uint8_t j = 0U; j < previous_count; ++j) {
            if (previous_nodes[j].firmware_node_id == nodes[i].firmware_node_id &&
                previous_nodes[j].has_mac == nodes[i].has_mac &&
                (!nodes[i].has_mac || memcmp(previous_nodes[j].mac, nodes[i].mac,
                    TECLA_LOCAL_SERVER_MAC_BYTES) == 0)) {
                s_node_reports[i] = previous_reports[j];
                memcpy(s_node_capabilities[i], previous_capabilities[j],
                       sizeof(s_node_capabilities[i]));
                s_node_capability_counts[i] = previous_capability_counts[j];
                memcpy(s_node_capability_boot_ids[i], previous_capability_boot_ids[j], 16U);
                s_node_capability_sequences[i] = previous_capability_sequences[j];
                s_node_capability_received_us[i] = previous_capability_received_us[j];
                s_node_capability_valid[i] = previous_capability_valid[j];
                s_node_management[i] = previous_management[j];
                if (source == TECLA_LOCAL_REGISTRY_API_CURRENT &&
                    previous_manifest_valid[j]) {
                    s_manifest_nodes[i] = previous_manifest_nodes[j];
                    s_manifest_node_valid[i] = true;
                }
                break;
            }
        }
    }
    s_node_count = node_count;
    s_registry_source = source;
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

static bool manifest_text_valid(const char *text, size_t capacity)
{
    if (text == NULL || text[0] == '\0') return false;
    return memchr(text, '\0', capacity) != NULL;
}

esp_err_t tecla_gateway_local_server_record_manifest_node(
    const tecla_gateway_local_manifest_node_t *manifest_node)
{
    if (manifest_node == NULL || manifest_node->firmware_node_id == 0U ||
        manifest_node->sample_interval_seconds == 0U ||
        manifest_node->sample_interval_seconds > 86400U ||
        manifest_node->management_poll_interval_seconds < 60U ||
        manifest_node->management_poll_interval_seconds > 86400U ||
        manifest_node->sensor_count > TECLA_LOCAL_SERVER_MAX_ASSIGNED_SENSORS ||
        !manifest_text_valid(manifest_node->administrative_state,
                             sizeof(manifest_node->administrative_state)))
        return ESP_ERR_INVALID_ARG;
    for (uint8_t i = 0U; i < manifest_node->sensor_count; ++i) {
        const tecla_gateway_local_manifest_sensor_t *sensor = &manifest_node->sensors[i];
        if (sensor->sensor_id == 0U ||
            !manifest_text_valid(sensor->sensor_firmware_id,
                                 sizeof(sensor->sensor_firmware_id)) ||
            !manifest_text_valid(sensor->channel, sizeof(sensor->channel)) ||
            !manifest_text_valid(sensor->administrative_state,
                                 sizeof(sensor->administrative_state)) ||
            (sensor->wire_slot_code != 0U && sensor->wire_slot_code == UINT8_MAX))
            return ESP_ERR_INVALID_ARG;
        for (uint8_t j = 0U; j < i; ++j) {
            const tecla_gateway_local_manifest_sensor_t *prior =
                &manifest_node->sensors[j];
            if (prior->sensor_id == sensor->sensor_id ||
                (sensor->wire_slot_code != 0U &&
                 prior->wire_slot_code == sensor->wire_slot_code))
                return ESP_ERR_INVALID_ARG;
        }
    }
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(manifest_node->firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    s_manifest_nodes[index] = *manifest_node;
    s_manifest_node_valid[index] = true;
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

static int local_node_index(uint32_t firmware_node_id)
{
    for (uint8_t i = 0U; i < s_node_count; ++i)
        if (s_nodes[i].firmware_node_id == firmware_node_id) return (int)i;
    return -1;
}

esp_err_t tecla_gateway_local_server_record_capabilities(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t seq,
    const tecla_wire_v3_capabilities_t *capabilities,
    uint64_t received_monotonic_us)
{
    if (firmware_node_id == 0U || boot_id == NULL || seq == 0U ||
        seq == UINT32_MAX || capabilities == NULL ||
        capabilities->slot_count > TECLA_LOCAL_SERVER_MAX_CAPABILITIES)
        return ESP_ERR_INVALID_ARG;
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    if (s_node_capability_valid[index] &&
        memcmp(s_node_capability_boot_ids[index], boot_id, 16U) == 0 &&
        seq <= s_node_capability_sequences[index]) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    memset(s_node_capabilities[index], 0, sizeof(s_node_capabilities[index]));
    for (uint8_t i = 0U; i < capabilities->slot_count; ++i) {
        const tecla_wire_v3_capability_t *source = &capabilities->slots[i];
        if (source->slot_code == 0U || source->measurement_count == 0U ||
            source->measurement_count > TECLA_WIRE_V3_MAX_MEASUREMENTS) {
            xSemaphoreGive(s_monitor_mutex);
            return ESP_ERR_INVALID_ARG;
        }
        tecla_gateway_local_capability_t *target = &s_node_capabilities[index][i];
        target->slot_code = source->slot_code;
        target->measurement_count = source->measurement_count;
        memcpy(target->measurement_codes, source->measurement_codes,
               source->measurement_count);
    }
    s_node_capability_counts[index] = capabilities->slot_count;
    memcpy(s_node_capability_boot_ids[index], boot_id, 16U);
    s_node_capability_sequences[index] = seq;
    s_node_capability_received_us[index] = received_monotonic_us;
    s_node_capability_valid[index] = true;
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

esp_err_t tecla_gateway_local_server_record_management_instruction(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t wake_seq,
    uint8_t action, uint8_t reason, bool sent, uint64_t sent_monotonic_us)
{
    if (firmware_node_id == 0U || boot_id == NULL || wake_seq == 0U ||
        wake_seq == UINT32_MAX ||
        (action != TECLA_WIRE_V3_SAMPLE_REQUEST && action != TECLA_WIRE_V3_SAMPLE_SKIP) ||
        (action == TECLA_WIRE_V3_SAMPLE_REQUEST && reason != 0U) ||
        (action == TECLA_WIRE_V3_SAMPLE_SKIP && reason == 0U))
        return ESP_ERR_INVALID_ARG;
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    tecla_gateway_local_management_t *status = &s_node_management[index];
    const bool same_wake = status->valid &&
        status->firmware_node_id == firmware_node_id &&
        status->wake_seq == wake_seq && status->action == action &&
        status->reason == reason && memcmp(status->boot_id, boot_id, 16U) == 0;
    if (same_wake && (status->stage == TECLA_LOCAL_MANAGEMENT_NODE_ACKNOWLEDGED ||
                      status->stage == TECLA_LOCAL_MANAGEMENT_NODE_REJECTED ||
                      status->stage == TECLA_LOCAL_MANAGEMENT_SAMPLE_RECEIVED)) {
        /* A duplicate heartbeat may retransmit the same response, but it must
         * not erase an application ACK or a received measurement in the UI. */
        xSemaphoreGive(s_monitor_mutex);
        return ESP_OK;
    }
    if (same_wake && !sent && status->stage == TECLA_LOCAL_MANAGEMENT_WAITING_NODE_ACK) {
        /* One failed resend does not negate an earlier successful radio send. */
        xSemaphoreGive(s_monitor_mutex);
        return ESP_OK;
    }
    *status = (tecla_gateway_local_management_t){
        .valid = true,
        .firmware_node_id = firmware_node_id,
        .wake_seq = wake_seq,
        .action = action,
        .stage = sent ? TECLA_LOCAL_MANAGEMENT_WAITING_NODE_ACK
                      : TECLA_LOCAL_MANAGEMENT_TX_FAILED,
        .reason = reason,
        .updated_monotonic_us = sent_monotonic_us,
    };
    memcpy(status->boot_id, boot_id, sizeof(status->boot_id));
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

esp_err_t tecla_gateway_local_server_record_management_ack(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t wake_seq,
    uint8_t action, uint8_t stage, uint8_t reason,
    uint64_t received_monotonic_us)
{
    if (firmware_node_id == 0U || boot_id == NULL || wake_seq == 0U ||
        (action != TECLA_WIRE_V3_SAMPLE_REQUEST && action != TECLA_WIRE_V3_SAMPLE_SKIP) ||
        (stage != TECLA_WIRE_V3_MANAGEMENT_ACK_RECEIVED &&
         stage != TECLA_WIRE_V3_MANAGEMENT_ACK_REJECTED)) return ESP_ERR_INVALID_ARG;
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    tecla_gateway_local_management_t *status = &s_node_management[index];
    if (!status->valid || status->wake_seq != wake_seq || status->action != action ||
        memcmp(status->boot_id, boot_id, sizeof(status->boot_id)) != 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    if (status->stage == TECLA_LOCAL_MANAGEMENT_SAMPLE_RECEIVED) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_OK;
    }
    status->stage = stage == TECLA_WIRE_V3_MANAGEMENT_ACK_RECEIVED
        ? TECLA_LOCAL_MANAGEMENT_NODE_ACKNOWLEDGED
        : TECLA_LOCAL_MANAGEMENT_NODE_REJECTED;
    status->reason = reason;
    status->updated_monotonic_us = received_monotonic_us;
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

esp_err_t tecla_gateway_local_server_record_management_buffer_full(
    uint32_t firmware_node_id, const uint8_t boot_id[16], uint32_t wake_seq,
    uint64_t received_monotonic_us)
{
    if (firmware_node_id == 0U || boot_id == NULL || wake_seq == 0U ||
        wake_seq == UINT32_MAX) return ESP_ERR_INVALID_ARG;
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    tecla_gateway_local_management_t *status = &s_node_management[index];
    if (!status->valid || status->action != TECLA_WIRE_V3_SAMPLE_REQUEST ||
        status->wake_seq != wake_seq ||
        memcmp(status->boot_id, boot_id, sizeof(status->boot_id)) != 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    status->stage = TECLA_LOCAL_MANAGEMENT_SAMPLE_BUFFER_FULL;
    status->reason = TECLA_LOCAL_MANAGEMENT_REASON_RAW_BUFFER_FULL;
    status->updated_monotonic_us = received_monotonic_us;
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

uint8_t tecla_gateway_local_server_sample_decision_reason(
    uint32_t firmware_node_id, uint8_t effective_mode,
    uint64_t now_monotonic_us)
{
    if (firmware_node_id == 0U || s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return TECLA_WIRE_V3_REASON_INVALID_NODE_MODE;
    if (effective_mode == 2U) {
        xSemaphoreGive(s_monitor_mutex);
        return TECLA_WIRE_V3_REASON_NODE_INACTIVE;
    }
    if (effective_mode == 3U) {
        xSemaphoreGive(s_monitor_mutex);
        return TECLA_WIRE_V3_REASON_NODE_MAINTENANCE;
    }
    if (effective_mode != 1U) {
        xSemaphoreGive(s_monitor_mutex);
        return TECLA_WIRE_V3_REASON_INVALID_NODE_MODE;
    }
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return TECLA_WIRE_V3_REASON_INVALID_NODE_MODE;
    }
    if (s_manifest_node_valid[index]) {
        const char *state = s_manifest_nodes[index].administrative_state;
        if (strcmp(state, "INACTIVO") == 0 || strcmp(state, "RETIRADO") == 0) {
            xSemaphoreGive(s_monitor_mutex);
            return TECLA_WIRE_V3_REASON_NODE_INACTIVE;
        }
        if (strcmp(state, "EN MANTENIMIENTO") == 0) {
            xSemaphoreGive(s_monitor_mutex);
            return TECLA_WIRE_V3_REASON_NODE_MAINTENANCE;
        }
        /* FALLANDO is a communication projection: permit the awake node to
         * report and recover its visible communication status. */
        if (strcmp(state, "OPERATIVO") != 0 && strcmp(state, "ACTIVO") != 0 &&
            strcmp(state, "FALLANDO") != 0) {
            xSemaphoreGive(s_monitor_mutex);
            return TECLA_WIRE_V3_REASON_INVALID_NODE_MODE;
        }
    }
    const tecla_gateway_local_node_report_t *report = &s_node_reports[index];
    const uint32_t interval_seconds = s_manifest_node_valid[index]
        ? s_manifest_nodes[index].sample_interval_seconds
        : (report->valid ? report->sample_interval_s : 0U);
    const bool due = !report->valid || interval_seconds == 0U ||
        now_monotonic_us < report->received_monotonic_us ||
        now_monotonic_us - report->received_monotonic_us >=
            (uint64_t)interval_seconds * UINT64_C(1000000);
    xSemaphoreGive(s_monitor_mutex);
    return due ? TECLA_WIRE_V3_REASON_NONE : TECLA_WIRE_V3_REASON_SAMPLE_NOT_DUE;
}

static bool known_slot_measurement_pair(uint8_t slot_code, uint8_t measurement_code)
{
    return (slot_code == 0x01U &&
            (measurement_code == 1U || measurement_code == 2U)) ||
           (slot_code == 0x02U && measurement_code == 7U);
}

static void average_filter_add(tecla_gateway_local_average_filter_t *filter,
                               uint8_t slot_code, uint8_t measurement_code)
{
    if (!known_slot_measurement_pair(slot_code, measurement_code) ||
        filter->pair_count >= TECLA_LOCAL_AVERAGE_MAX_PAIRS) return;
    for (uint8_t i = 0U; i < filter->pair_count; ++i)
        if (filter->slot_codes[i] == slot_code &&
            filter->measurement_codes[i] == measurement_code) return;
    filter->slot_codes[filter->pair_count] = slot_code;
    filter->measurement_codes[filter->pair_count] = measurement_code;
    filter->pair_count++;
}

esp_err_t tecla_gateway_local_server_prepare_average_filter(
    uint32_t firmware_node_id, tecla_gateway_local_average_filter_t *filter)
{
    if (firmware_node_id == 0U || filter == NULL) return ESP_ERR_INVALID_ARG;
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    const int index = local_node_index(firmware_node_id);
    if (index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    memset(filter, 0, sizeof(*filter));
    filter->firmware_node_id = firmware_node_id;
    if (s_manifest_node_valid[index]) {
        const tecla_gateway_local_manifest_node_t *manifest = &s_manifest_nodes[index];
        for (uint8_t i = 0U; i < manifest->sensor_count; ++i) {
            const tecla_gateway_local_manifest_sensor_t *sensor = &manifest->sensors[i];
            if (sensor->wire_slot_code != 0U &&
                (strcmp(sensor->administrative_state, "OPERATIVO") == 0 ||
                 strcmp(sensor->administrative_state, "ACTIVO") == 0)) {
                if (sensor->wire_slot_code == 0x01U) {
                    average_filter_add(filter, 0x01U, 1U);
                    average_filter_add(filter, 0x01U, 2U);
                } else if (sensor->wire_slot_code == 0x02U) {
                    average_filter_add(filter, 0x02U, 7U);
                }
            }
        }
    } else if (s_node_capability_valid[index]) {
        /* Without a server sensor assignment, use the current node's reported
         * build capabilities only; this is not proof of physical wiring. */
        for (uint8_t i = 0U; i < s_node_capability_counts[index]; ++i) {
            const tecla_gateway_local_capability_t *capability =
                &s_node_capabilities[index][i];
            for (uint8_t j = 0U; j < capability->measurement_count; ++j) {
                average_filter_add(filter, capability->slot_code,
                                   capability->measurement_codes[j]);
            }
        }
    }
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

esp_err_t tecla_gateway_local_server_update_node_ids(const uint32_t *firmware_node_ids,
                                                     uint8_t node_count)
{
    if ((node_count != 0U && firmware_node_ids == NULL) ||
        node_count > TECLA_LOCAL_SERVER_MAX_NODES) return ESP_ERR_INVALID_ARG;
    tecla_gateway_local_node_binding_t nodes[TECLA_LOCAL_SERVER_MAX_NODES] = {0};
    for (uint8_t i = 0U; i < node_count; ++i)
        nodes[i].firmware_node_id = firmware_node_ids[i];
    return tecla_gateway_local_server_update_node_registry(nodes, node_count,
        TECLA_LOCAL_REGISTRY_COMPILED_FALLBACK);
}

esp_err_t tecla_gateway_local_server_record_node_report(
    const tecla_gateway_local_node_report_t *report)
{
    if (report == NULL || report->firmware_node_id == 0U || report->sequence == 0U ||
        (report->protocol_version != 2U && report->protocol_version != TECLA_WIRE_V3_VERSION) ||
        report->reading_count > TECLA_LOCAL_SERVER_MAX_READINGS ||
        (report->battery_percent > 100U && report->battery_percent != UINT8_MAX) ||
        (report->protocol_version == TECLA_WIRE_V3_VERSION &&
         (report->effective_mode < 1U || report->effective_mode > 3U)))
        return ESP_ERR_INVALID_ARG;
    for (uint8_t i = 0U; i < report->reading_count; ++i) {
        const tecla_gateway_local_reading_t *reading = &report->readings[i];
        if (reading->slot_code == 0U || reading->slot_code > TECLA_WIRE_V3_MAX_SLOTS ||
            reading->measurement_code == 0U ||
            reading->measurement_code > TECLA_WIRE_V3_MAX_MEASUREMENTS ||
            reading->sensor_health == 0U || reading->sensor_health > 5U ||
            !isfinite(reading->value)) return ESP_ERR_INVALID_ARG;
    }
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
        return ESP_ERR_TIMEOUT;
    int node_index = -1;
    for (uint8_t i = 0U; i < s_node_count; ++i) {
        if (s_nodes[i].firmware_node_id == report->firmware_node_id) {
            node_index = (int)i;
            break;
        }
    }
    if (node_index < 0) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_NOT_FOUND;
    }
    const tecla_gateway_local_node_report_t *current = &s_node_reports[node_index];
    if (current->valid && current->protocol_version == report->protocol_version &&
        ((report->protocol_version == TECLA_WIRE_V3_VERSION &&
          memcmp(current->boot_id, report->boot_id, sizeof(report->boot_id)) == 0 &&
          report->sequence <= current->sequence) ||
         (report->protocol_version == 2U &&
          report->sequence == current->sequence))) {
        xSemaphoreGive(s_monitor_mutex);
        return ESP_ERR_INVALID_STATE;
    }
    s_node_reports[node_index] = *report;
    s_node_reports[node_index].valid = true;
    tecla_gateway_local_management_t *management = &s_node_management[node_index];
    if (report->protocol_version == TECLA_WIRE_V3_VERSION && management->valid &&
        management->action == TECLA_WIRE_V3_SAMPLE_REQUEST &&
        management->wake_seq == report->sequence &&
        memcmp(management->boot_id, report->boot_id, sizeof(management->boot_id)) == 0) {
        management->stage = TECLA_LOCAL_MANAGEMENT_SAMPLE_RECEIVED;
        management->reason = TECLA_WIRE_V3_REASON_NONE;
        management->updated_monotonic_us = report->received_monotonic_us;
    }
    xSemaphoreGive(s_monitor_mutex);
    return ESP_OK;
}

void tecla_gateway_local_server_clear_node_reports(void)
{
    if (s_monitor_mutex == NULL ||
        xSemaphoreTake(s_monitor_mutex, pdMS_TO_TICKS(100)) != pdTRUE) return;
    memset(s_node_reports, 0, sizeof(s_node_reports));
    memset(s_node_capabilities, 0, sizeof(s_node_capabilities));
    memset(s_node_capability_counts, 0, sizeof(s_node_capability_counts));
    memset(s_node_capability_boot_ids, 0, sizeof(s_node_capability_boot_ids));
    memset(s_node_capability_sequences, 0, sizeof(s_node_capability_sequences));
    memset(s_node_capability_received_us, 0, sizeof(s_node_capability_received_us));
    memset(s_manifest_nodes, 0, sizeof(s_manifest_nodes));
    memset(s_manifest_node_valid, 0, sizeof(s_manifest_node_valid));
    memset(s_node_capability_valid, 0, sizeof(s_node_capability_valid));
    memset(s_node_management, 0, sizeof(s_node_management));
    xSemaphoreGive(s_monitor_mutex);
}
