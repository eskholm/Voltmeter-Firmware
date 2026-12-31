#pragma once
#include "consumer_settings.h"
#include <functional>
namespace voltmeter {
struct PortalService {
 std::function<std::string()> status;
 std::function<void()> close,updated;
 std::function<void(bool)> lan;
 std::function<bool(float)> trim;
 std::function<bool(unsigned,float)> hardware;
 std::function<bool(unsigned)> display_code;
 std::function<bool()> update_power,upload_busy;
 std::function<bool()> resume;
 std::function<bool(const UserSettings &)> save;
 std::function<bool(const std::string &)> action,radio;
};
inline PortalService portal_service;
}
