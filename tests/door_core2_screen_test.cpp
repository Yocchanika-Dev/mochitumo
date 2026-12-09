#include <cassert>
#include "TerminalScreen.h"

int main() {
  terminal::Settings settings;
  settings.maxRetries = 0;
  terminal::RequestFlow flow(settings);
  terminal::ScanWindow scan;
  assert(flow.start("0011223344556677", "00000000-0000-4000-8000-000000000001", 0));
  flow.receive({-1, ""}, 0);
  const auto failed = terminal::screenView(scan, flow, true, true, true, false, 0, true);
  assert(failed.title == "通信に失敗しました");
  assert(failed.action == terminal::ScreenAction::Retry);
  assert(flow.replay());
  flow.receive({200, R"({"success":true,"request_id":"req_test","student_id":"S1001","status":"requesting"})"}, 1);
  const auto accepted = terminal::screenView(scan, flow, true, true, true, false, 1, true);
  assert(accepted.line1 == "申請を受け付けました");
}
