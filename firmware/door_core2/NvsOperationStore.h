#pragma once

#include <nvs.h>
#include "DurableRequest.h"

namespace terminal {

class NvsOperationStore : public CheckpointStorage {
 public:
  bool begin() { return opened_ = nvs_open("mobaeconfc", NVS_READWRITE, &handle_) == ESP_OK; }
  ~NvsOperationStore() { if (opened_) nvs_close(handle_); }

  bool read(std::string& saved, bool& exists) override {
    if (!opened_) return false;
    size_t length = 0;
    const esp_err_t result = nvs_get_blob(handle_, "operation", nullptr, &length);
    if (result == ESP_ERR_NVS_NOT_FOUND) {
      exists = false;
      saved.clear();
      cached_.clear();
      return true;
    }
    if (result != ESP_OK || length == 0 || length > MAX_RECORD_SIZE) return false;
    exists = true;
    std::string value(length, '\0');
    if (nvs_get_blob(handle_, "operation", &value[0], &length) != ESP_OK || length != value.size()) return false;
    saved = value;
    cached_ = saved;
    return true;
  }

  bool write(const std::string& saved) override {
    if (!opened_ || saved.empty() || saved.size() > MAX_RECORD_SIZE) return false;
    if (saved == cached_) return true;
    // One NVS key keeps payload, identity and outcome in the same committed blob.
    if (nvs_set_blob(handle_, "operation", saved.data(), saved.size()) != ESP_OK || nvs_commit(handle_) != ESP_OK) return false;
    std::string verified;
    bool exists = false;
    if (!read(verified, exists) || !exists || verified != saved) return false;
    cached_ = saved;
    return true;
  }

 private:
  static constexpr size_t MAX_RECORD_SIZE = 8192;
  nvs_handle_t handle_ = 0;
  bool opened_ = false;
  std::string cached_;
};

}  // namespace terminal
