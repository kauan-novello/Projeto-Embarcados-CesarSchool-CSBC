#include "serial_console.h"
#include "logger.h"
#include "network_info.h"
#include <Arduino.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static const uint32_t CONSOLE_STACK_BYTES = 4096;
static const UBaseType_t CONSOLE_PRIORITY = 1;
static const uint32_t CONSOLE_POLL_MS = 20;
static const size_t CONSOLE_LINE_MAX = 128;

static DeviceConfig *consoleConfig = nullptr;
static char pendingSsid[33] = "";
static char pendingPass[65] = "";
static bool hasPendingWifi = false;

static void printHelp() {
  logPrintf("Comandos: wifi <rede> | senha <senha> | mqtt <host>[:porta] ou [ipv6]:porta | "
            "mqtt-fallback <host> | mqtt-user <usuario> | mqtt-pass <senha> | status | salvar\n");
}

static void printStatus() {
  const String ip = WiFi.status() == WL_CONNECTED ? networkDeviceIp() : String("desconectado");
  logPrintf("Dispositivo %s | Wi-Fi: %s (%s) | MQTT: %s porta %u, alternativo '%s', usuario '%s', senha %s\n",
            deviceId(), WiFi.SSID().c_str(), ip.c_str(), consoleConfig->brokerHost, consoleConfig->brokerPort,
            consoleConfig->brokerFallbackHost, consoleConfig->brokerUser,
            consoleConfig->brokerPassword[0] ? "definida" : "vazia");
  if (hasPendingWifi) logPrintf("Wi-Fi pendente: '%s' (use salvar)\n", pendingSsid);
}

static bool parseHostPort(String arg, String &host, long &port) {
  arg.trim();
  port = -1;
  if (arg.startsWith("[")) {
    const int close = arg.indexOf(']');
    if (close < 0) return false;
    host = arg.substring(1, close);
    const String rest = arg.substring(close + 1);
    if (rest.startsWith(":")) port = rest.substring(1).toInt();
  } else if (arg.indexOf(':') != arg.lastIndexOf(':')) {
    host = arg;
  } else {
    const int colon = arg.indexOf(':');
    host = colon > 0 ? arg.substring(0, colon) : arg;
    if (colon > 0) port = arg.substring(colon + 1).toInt();
  }
  host.trim();
  return !host.isEmpty() && port != 0 && port <= 65535;
}

static void setBroker(const String &arg) {
  String host;
  long port;
  if (!parseHostPort(arg, host, port)) {
    logPrintf("Servidor inválido. Exemplos: mqtt 192.168.15.11:1883 | mqtt [2804:7f2::1]:1883\n");
    return;
  }
  host.toCharArray(consoleConfig->brokerHost, sizeof(consoleConfig->brokerHost));
  if (port > 0) consoleConfig->brokerPort = (uint16_t)port;
  deviceConfigSave(*consoleConfig);
  logPrintf("Servidor MQTT salvo: %s porta %u (vale no próximo boot; use salvar)\n", consoleConfig->brokerHost,
            consoleConfig->brokerPort);
}

static void setFallbackBroker(String arg) {
  arg.trim();
  arg.toCharArray(consoleConfig->brokerFallbackHost, sizeof(consoleConfig->brokerFallbackHost));
  deviceConfigSave(*consoleConfig);
  logPrintf("Servidor alternativo salvo: '%s' (mesma porta; vazio desativa)\n", consoleConfig->brokerFallbackHost);
}

static void saveAndRestart() {
  if (hasPendingWifi) {
    logPrintf("Gravando Wi-Fi '%s' e reiniciando...\n", pendingSsid);
    WiFi.persistent(true);
    if (!(WiFi.getMode() & WIFI_STA)) WiFi.mode(WIFI_AP_STA);
    WiFi.begin(pendingSsid, pendingPass);
    vTaskDelay(pdMS_TO_TICKS(1000));
  } else {
    logPrintf("Reiniciando...\n");
  }
  vTaskDelay(pdMS_TO_TICKS(200));
  ESP.restart();
}

static void handleLine(String line) {
  line.trim();
  if (line.isEmpty()) return;
  const int space = line.indexOf(' ');
  String cmd = space > 0 ? line.substring(0, space) : line;
  String arg = space > 0 ? line.substring(space + 1) : String();
  cmd.toLowerCase();

  if (cmd == "wifi" && !arg.isEmpty()) {
    arg.toCharArray(pendingSsid, sizeof(pendingSsid));
    hasPendingWifi = true;
    logPrintf("Rede Wi-Fi: '%s'. Agora: senha <senha> e salvar\n", pendingSsid);
  } else if (cmd == "senha") {
    arg.toCharArray(pendingPass, sizeof(pendingPass));
    logPrintf("Senha do Wi-Fi registrada.\n");
  } else if (cmd == "mqtt" && !arg.isEmpty()) {
    setBroker(arg);
  } else if (cmd == "mqtt-fallback") {
    setFallbackBroker(arg);
  } else if (cmd == "mqtt-user" && !arg.isEmpty()) {
    arg.toCharArray(consoleConfig->brokerUser, sizeof(consoleConfig->brokerUser));
    deviceConfigSave(*consoleConfig);
    logPrintf("Usuário MQTT salvo.\n");
  } else if (cmd == "mqtt-pass" && !arg.isEmpty()) {
    arg.toCharArray(consoleConfig->brokerPassword, sizeof(consoleConfig->brokerPassword));
    deviceConfigSave(*consoleConfig);
    logPrintf("Senha MQTT salva.\n");
  } else if (cmd == "status") {
    printStatus();
  } else if (cmd == "salvar" || cmd == "reiniciar") {
    saveAndRestart();
  } else {
    printHelp();
  }
}

static void consoleTask(void *) {
  String line;
  for (;;) {
    while (Serial.available() > 0) {
      const char c = (char)Serial.read();
      if (c == '\n' || c == '\r') {
        handleLine(line);
        line = "";
      } else if (line.length() < CONSOLE_LINE_MAX) {
        line += c;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(CONSOLE_POLL_MS));
  }
}

void serialConsoleStart(DeviceConfig &config) {
  consoleConfig = &config;
  xTaskCreatePinnedToCore(consoleTask, "console", CONSOLE_STACK_BYTES, nullptr, CONSOLE_PRIORITY, nullptr,
                          APP_CPU_NUM);
  logPrintf("Console serial ativo (digite ajuda).\n");
}
