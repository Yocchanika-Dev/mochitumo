#include "DurableRequest.h"
#include <cassert>
#include <initializer_list>

struct Storage : terminal::CheckpointStorage {
  std::string saved;
  bool read(std::string& out, bool& exists) override {
    out = saved;
    exists = !saved.empty();
    return true;
  }
  bool write(const std::string& value) override { saved = value; return true; }
};

int main() {
  for (int status : {-1, 429, 500, 503, 599}) {
    Storage storage;
    terminal::DurableRequest request(storage, "https://test.invalid/api/requests", "dummy-device");
    assert(request.initialize(0));
    assert(request.start("0011223344556677", "00000000-0000-4000-8000-000000000001", 0));
    const auto body = request.body();
    assert(request.receive({status, ""}, 0));
    assert(request.state() == terminal::State::Waiting);
    assert(!request.canStart(3000));
    assert(request.due(2000));
    assert(request.prepareSend(2000));
    assert(request.body() == body);
    terminal::DurableRequest restored(storage, "https://test.invalid/api/requests", "dummy-device");
    assert(restored.initialize(5000));
    assert(restored.state() == terminal::State::Exhausted);
    assert(!restored.due(5000));
    assert(restored.replay());
    assert(restored.body() == body);
    assert(restored.receive({200, R"({"success":true,"request_id":"req_test","student_id":"S1001","status":"requesting"})"}, 5001));
    assert(restored.state() == terminal::State::Succeeded);
  }
  for (int status : {400, 401, 403, 404, 409, 426}) {
    terminal::RequestFlow flow;
    assert(flow.start("0011223344556677", "dummy-id", 0));
    flow.receive({status, ""}, 0);
    assert(flow.state() == terminal::State::Rejected);
    assert(!flow.due(3000));
  }
}
