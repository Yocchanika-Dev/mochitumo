#pragma once

#include "RequestFlow.h"

namespace terminal {

class CheckpointStorage {
 public:
  virtual ~CheckpointStorage() {}
  virtual bool read(std::string& saved, bool& exists) = 0;
  virtual bool write(const std::string& saved) = 0;
};

enum class PersistenceError { None, ReadFailed, InvalidRecord, IdentityMismatch, WriteFailed };

// Send gate shared by firmware and native fault-injection tests.
class DurableRequest {
 public:
  DurableRequest(CheckpointStorage& storage, const std::string& apiUrl, const std::string& deviceId,
                 Settings settings = Settings())
      : storage_(storage), apiUrl_(apiUrl), deviceId_(deviceId), flow_(settings) {}

  bool initialize(uint32_t now) {
    std::string saved;
    bool exists = false;
    if (!storage_.read(saved, exists)) return fail(PersistenceError::ReadFailed);
    if (exists) {
      const RestoreResult result = flow_.restoreCheckpoint(saved, apiUrl_, deviceId_, now);
      if (result != RestoreResult::Restored) {
        return fail(result == RestoreResult::IdentityMismatch ? PersistenceError::IdentityMismatch : PersistenceError::InvalidRecord);
      }
    }
    initialized_ = true;
    return true;
  }

  bool healthy() const { return initialized_ && error_ == PersistenceError::None; }
  PersistenceError error() const { return error_; }
  bool canStart(uint32_t now) const { return healthy() && flow_.canStart(now); }
  bool due(uint32_t now) const { return healthy() && flow_.due(now); }
  bool start(const std::string& uid, const std::string& id, uint32_t now) {
    return canStart(now) && flow_.start(uid, id, now) && persist();
  }
  bool replay() { return healthy() && flow_.replay() && persist(); }
  bool prepareSend(uint32_t now) { return due(now) && persist(); }
  bool receive(const HttpResponse& response, uint32_t now) {
    if (!due(now)) return false;
    flow_.receive(response, now);
    return persist();
  }

  const RequestFlow& flow() const { return flow_; }
  State state() const { return flow_.state(); }
  const Result& result() const { return flow_.result(); }
  const std::string& body() const { return flow_.body(); }
  const std::string& clientRequestId() const { return flow_.clientRequestId(); }
  unsigned retriesUsed() const { return flow_.retriesUsed(); }

 private:
  bool fail(PersistenceError error) {
    error_ = error;
    return false;
  }
  bool persist() {
    if (!storage_.write(flow_.checkpoint(apiUrl_, deviceId_))) return fail(PersistenceError::WriteFailed);
    return true;
  }

  CheckpointStorage& storage_;
  std::string apiUrl_;
  std::string deviceId_;
  RequestFlow flow_;
  bool initialized_ = false;
  PersistenceError error_ = PersistenceError::None;
};

}  // namespace terminal
