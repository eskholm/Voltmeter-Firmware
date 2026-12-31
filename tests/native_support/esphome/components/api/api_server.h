#pragma once
#include <memory>
#include <vector>
namespace esphome::api {
struct DisconnectRequest {};
struct Client {
 bool blocked{}; unsigned requests{};
 bool send_message(const DisconnectRequest&) {++requests;return !blocked;}
};
struct Server {
 std::vector<std::unique_ptr<Client>> clients;
 auto &active_clients(){return clients;}
};
inline Server server;
inline Server *global_api_server=&server;
}
