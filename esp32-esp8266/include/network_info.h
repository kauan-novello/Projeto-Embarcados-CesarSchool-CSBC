#pragma once

#include <Arduino.h>

bool networkHasGlobalIPv6();
bool networkIsIPv6Literal(const char *host);
String networkDeviceIp();
