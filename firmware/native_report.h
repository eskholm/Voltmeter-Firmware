#pragma once
#include "esphome/components/api/api_server.h"
#include "esphome/components/api/api_connection.h"
#include <cstdint>
namespace voltmeter {
inline uint32_t setup_remaining_ms(uint32_t start, uint32_t now) {
  const uint32_t elapsed = now - start;
  return elapsed >= 300000 ? 0 : 300000 - elapsed;
}
}
// Public native API, no HA actions/events and no permanent server shutdown:
// a late long press may still need the API during setup in this same wake.
static inline void voltmeter_request_api_disconnect() {
  auto *server = esphome::api::global_api_server;
  for (const auto &client : server->active_clients()) {
    const esphome::api::DisconnectRequest request{};
    if (!client->send_message(request)) {
      // A full socket buffer may prevent graceful retention; do not stay awake.
      ESP_LOGW("voltmeter", "API disconnect could not be queued");
    }
  }
}
