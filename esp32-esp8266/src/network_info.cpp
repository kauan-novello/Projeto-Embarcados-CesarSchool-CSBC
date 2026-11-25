#include "network_info.h"
#include <WiFi.h>

bool networkHasGlobalIPv6() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  return WiFi.STA.hasGlobalIPv6();
#else
  return false;
#endif
}

bool networkIsIPv6Literal(const char *host) {
  return strchr(host, ':') != nullptr;
}

String networkDeviceIp() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  if (networkHasGlobalIPv6()) return WiFi.globalIPv6().toString();
#endif
  return WiFi.localIP().toString();
}
