#pragma once
namespace esphome::sensor {
class Sensor { public: float state{0}; int publications{0}; void publish_state(float x) { state=x; ++publications; } };
}
