#pragma once
namespace esphome {
namespace setup_priority { constexpr float DATA = 600; }
class PollingComponent {
 bool failed_{false};
 public:
 virtual ~PollingComponent() = default;
 virtual void setup() {}
 virtual void update() {}
 virtual float get_setup_priority() const { return 0; }
 void mark_failed() { failed_ = true; }
 bool is_failed() const { return failed_; }
};
}
