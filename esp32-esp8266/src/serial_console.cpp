#include "serial_console.h"
#include "logger.h"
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
  logPrintf("Comandos: wifi <rede> | senha <senha> | mqtt <host>[:porta] | mqtt-user <usuario> | "
            "mqtt-pass <senha> | status | salvar\n");
}

static void printStatus() {
  logPrintf("Dispositivo %s | Wi-Fi: %s (%s) | MQTT: %s:%u, usuario '%s', senha %s\n", deviceId(),
            WiFi.SSID().c_str(), WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : "desconectado",
            consoleConfig->brokerHost, consoleConfig->brokerPort, consoleConfig->brokerUser,
            consoleConfig->brokerPassword[0] ? "definida" : "vazia");
  if (hasPendingWifi) logPrintf("Wi-Fi pendente: '%s' (use salvar)\n", pendingSsid);
}

static void setBroker(const String &arg) {
  const int colon = arg.lastIndexOf(':');
  String host = colon > 0 ? arg.substring(0, colon) : arg;
  host.trim();
  host.toCharArray(consoleConfig->brokerHost, sizeof(consoleConfig->brokerHost));
  if (colon > 0) consoleConfig->brokerPort = (uint16_t)arg.substring(colon + 1).toInt();
  deviceConfigSave(*consoleConfig);
  logPrintf("Servidor MQTT salvo: %s:%u (vale no próximo boot; use salvar)\n", consoleConfig->brokerHost,
            consoleConfig->brokerPort);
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
