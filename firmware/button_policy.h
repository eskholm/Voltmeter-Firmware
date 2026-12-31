#pragma once
#include <cstdint>
namespace voltmeter {
enum class Press { WAIT, SHORT, CONFIGURE };
struct ButtonPress { uint32_t started{}, released{}; bool release_seen{}; };
inline Press classify_press(ButtonPress &p, uint32_t now, bool held) {
  if (held) {
    p.release_seen=false;
    return uint32_t(now-p.started)>=10000 ? Press::CONFIGURE : Press::WAIT;
  }
  if (!p.release_seen) { p.release_seen=true; p.released=now; }
  return uint32_t(now-p.released)>=30 ? Press::SHORT : Press::WAIT;
}
}

static voltmeter::ButtonPress voltmeter_button_press;
