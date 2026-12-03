#include "mqtt_publisher.h"
#include "config.h"
#include "logger.h"
#include "network_info.h"
#include "provisioning.h"
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <time.h>

static const unsigned long RECONNECT_INTERVAL_MS = 5000UL;
static const uint32_t MDNS_QUERY_TIMEOUT_MS = 2000;
static const unsigned long IPV6_WAIT_MS = 15000UL;
static const unsigned long PRIMARY_RETRY_MS = 60000UL;

static const DeviceConfig *deviceConfig = nullptr;
static char topic[64];
static char inverterTopic[64];
static char clientId[40];
static unsigned long lastAttemptAt = 0;
static unsigned long firstAttemptAt = 0;
static unsigned long lastPrimaryRetryAt = 0;
static bool onFallback = false;

static WiFiClient wifiClient;
static const uint16_t MQTT_BUFFER_BYTES = 1024;
static PubSubClient mqttClient(wifiClient);

static bool isMdnsName(const char *host) {
  const size_t len = strlen(host);
  return len > 6 && strcasecmp(host + len - 6, ".local") == 0;
}

static bool resolveBroker(const char *host, IPAddress &ip) {
  if (ip.fromString(host)) return true;
  if (isMdnsName(host)) {
    const String name = String(host).substring(0, strlen(host) - 6);
    ip = MDNS.queryHost(name, MDNS_QUERY_TIMEOUT_MS);
    return ip != IPAddress();
  }
  return WiFi.hostByName(host, ip) == 1;
}

static bool connectTo(const char *host) {
  if (host[0] == '\0') return false;
  if (networkIsIPv6Literal(host) && !networkHasGlobalIPv6()) {
    logPrintf("Servidor %s é IPv6, mas a placa ainda não tem IPv6 global.\n", host);
    return false;
  }

  IPAddress brokerIp;
  if (!resolveBroker(host, brokerIp)) {
    logPrintf("Não achei o servidor %s na rede.\n", host);
    return false;
  }
  mqttClient.setServer(brokerIp, deviceConfig->brokerPort);

  const String brokerAddress = brokerIp.toString();
  const char *family = networkIsIPv6Literal(brokerAddress.c_str()) ? "IPv6" : "IPv4";
  logPrintf("Conectando ao broker MQTT %s (%s) por %s, a partir de %s...\n", host, brokerAddress.c_str(), family,
            networkDeviceIp().c_str());
  if (mqttClient.connect(clientId, deviceConfig->brokerUser, deviceConfig->brokerPassword)) {
    logPrintf("Broker MQTT conectado por %s.\n", family);
    return true;
  }
  logPrintf("Conexão com o broker falhou, rc=%d\n", mqttClient.state());
  if (mqttClient.state() == MQTT_CONNECT_BAD_CREDENTIALS || mqttClient.state() == MQTT_CONNECT_UNAUTHORIZED) {
    logPrintf("Usuário ou senha MQTT recusados: segure BOOT para reabrir o portal e corrigir.\n");
  }
  return false;
}

void mqttSetup(const DeviceConfig &config) {
  deviceConfig = &config;
  snprintf(topic, sizeof(topic), "solarsense/%s/readings", deviceId());
  snprintf(inverterTopic, sizeof(inverterTopic), "solarsense/%s/inverter", deviceId());
  snprintf(clientId, sizeof(clientId), "solarsense-%s", deviceId());
  mqttClient.setBufferSize(MQTT_BUFFER_BYTES);
  MDNS.begin(clientId);
}

static bool primaryWaitingForIPv6() {
  return networkIsIPv6Literal(deviceConfig->brokerHost) && !networkHasGlobalIPv6();
}

static bool shouldRetryPrimary() {
  if (!onFallback || primaryWaitingForIPv6()) return false;
  if (millis() - lastPrimaryRetryAt < PRIMARY_RETRY_MS) return false;
  lastPrimaryRetryAt = millis();
  return true;
}

void mqttEnsureConnected() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqttClient.connected()) {
    if (!shouldRetryPrimary()) return;
    logPrintf("IPv6 disponível: trocando do servidor alternativo para o principal.\n");
    mqttClient.disconnect();
  } else if (lastAttemptAt != 0 && millis() - lastAttemptAt < RECONNECT_INTERVAL_MS) {
    return;
  }
  lastAttemptAt = millis();
  if (firstAttemptAt == 0) firstAttemptAt = millis();

  if (primaryWaitingForIPv6() && millis() - firstAttemptAt < IPV6_WAIT_MS) {
    logPrintf("Aguardando o IPv6 global para conectar em %s...\n", deviceConfig->brokerHost);
    return;
  }
  if (connectTo(deviceConfig->brokerHost)) {
    onFallback = false;
    return;
  }
  if (deviceConfig->brokerFallbackHost[0] != '\0') {
    logPrintf("Tentando o servidor alternativo %s.\n", deviceConfig->brokerFallbackHost);
    onFallback = connectTo(deviceConfig->brokerFallbackHost);
    lastPrimaryRetryAt = millis();
  }
}

void mqttLoop() {
  mqttClient.loop();
}

static bool isoTimestampUtc(char *buf, size_t len) {
  const time_t utcEpoch = time(nullptr);
  if (utcEpoch < 1700000000) return false;

  struct tm timeinfo;
  gmtime_r(&utcEpoch, &timeinfo);
  strftime(buf, len, "%Y-%m-%dT%H:%M:%SZ", &timeinfo);
  return true;
}

void mqttPublishReading(const SensorReadings &readings) {
  if (!mqttClient.connected()) return;

  JsonDocument doc;
  char timestampBuf[25];
  if (isoTimestampUtc(timestampBuf, sizeof(timestampBuf))) {
    doc["timestamp"] = timestampBuf;
  }
  if (!isnan(readings.powerW)) doc["power_w"] = readings.powerW;
  if (!isnan(readings.panelTempC)) doc["panel_temp_c"] = readings.panelTempC;
  if (!isnan(readings.ambientTempC)) doc["ambient_temp_c"] = readings.ambientTempC;
  if (!isnan(readings.ambientHumidityPct)) doc["ambient_humidity_pct"] = readings.ambientHumidityPct;
  doc["irradiance"] = readings.irradiancePct;
  if (!isnan(readings.pressureHpa)) doc["pressure_hpa"] = readings.pressureHpa;
  if (!isnan(readings.particulatePct)) doc["particulate_pct"] = readings.particulatePct;
  doc["device_ip"] = networkDeviceIp();
  if (provisioningInPairingWindow()) doc["pairing_mode"] = true;

  char payload[384];
  const size_t payloadLen = serializeJson(doc, payload, sizeof(payload));
  if (!mqttClient.publish(topic, (const uint8_t *)payload, payloadLen, false)) {
    logPrintf("Falha ao publicar em %s (%u bytes).\n", topic, (unsigned)payloadLen);
    return;
  }
  logPrintf("Publicado em %s: %s\n", topic, payload);
}

void mqttPublishInverter(const InverterReadings &readings) {
  if (!mqttClient.connected()) return;

  JsonDocument doc;
  char timestampBuf[25];
  if (isoTimestampUtc(timestampBuf, sizeof(timestampBuf))) {
    doc["timestamp"] = timestampBuf;
  }
  doc["power_w"] = readings.powerW;
  doc["dc_power_w"] = readings.dcPowerW;
  doc["daily_yield_wh"] = readings.dailyYieldWh;
  doc["total_yield_wh"] = readings.totalYieldWh;
  doc["internal_temp_c"] = readings.internalTempC;
  doc["grid_frequency_hz"] = readings.gridFrequencyHz;
  doc["status_code"] = readings.statusCode;
  for (uint8_t i = 0; i < 3; i++) {
    char key[20];
    snprintf(key, sizeof(key), "mppt%u_voltage_v", i + 1);
    doc[key] = readings.mpptVoltageV[i];
    snprintf(key, sizeof(key), "mppt%u_current_a", i + 1);
    doc[key] = readings.mpptCurrentA[i];
  }

  char payload[512];
  const size_t payloadLen = serializeJson(doc, payload, sizeof(payload));
  if (!mqttClient.publish(inverterTopic, (const uint8_t *)payload, payloadLen, false)) {
    logPrintf("Falha ao publicar em %s (%u bytes).\n", inverterTopic, (unsigned)payloadLen);
    return;
  }
  logPrintf("Publicado em %s: %s\n", inverterTopic, payload);
}
