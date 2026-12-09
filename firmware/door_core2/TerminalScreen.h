#pragma once

#include "ScanWindow.h"

namespace terminal {

enum class ScreenAction { None, Start, CancelScan, Retry, Dismiss };

struct ScreenView {
  std::string title, line1, line2, button;
  ScreenAction action = ScreenAction::None;
};

inline ScreenView screenView(const ScanWindow& scan, const RequestFlow& flow,
                             bool configured, bool healthy, bool online,
                             bool dismissed, uint32_t now, bool directReader = false,
                             bool readerReady = true) {
  ScreenView view;
  if (!healthy) {
    view.title = "保存データを確認";
    view.line1 = "送信を停止しています";
    view.line2 = "記録を消さず管理者へ";
  } else if (!configured) {
    view.title = "端末設定が必要";
    view.line1 = "Wi-Fi・接続先を確認";
  } else if (scan.active()) {
    view.title = scan.phase() == ScanPhase::Arming ? "読取の準備中" : "カードをかざす";
    view.line1 = scan.phase() == ScanPhase::Arming ? "まだカードを置かないで" : "Macのリーダーにかざす";
    view.line2 = "残り " + std::to_string((scan.remainingMs(now) + 999) / 1000) + " 秒";
    view.button = "受付をやめる";
    view.action = ScreenAction::CancelScan;
  } else if (scan.phase() == ScanPhase::TimedOut || scan.phase() == ScanPhase::Failed ||
             scan.phase() == ScanPhase::Cancelled) {
    view.title = scan.phase() == ScanPhase::TimedOut ? "読取時間切れ" :
                 scan.phase() == ScanPhase::Cancelled ? "読取を終了" : "読取できません";
    view.line1 = "申請は作成していません";
    view.line2 = scan.phase() == ScanPhase::Failed ? "リーダー・接続を確認" : "カードを離してやり直す";
    view.button = "受付画面へ戻る";
    view.action = ScreenAction::Dismiss;
  } else if (flow.state() == State::Ready || flow.state() == State::Waiting) {
    view.title = online ? "申請を送信中" : "Wi-Fi接続待ち";
    view.line1 = "同じ申請を保持しています";
    view.line2 = "カードの再読取は不要です";
  } else if (flow.state() == State::Exhausted || flow.state() == State::ProtocolError) {
    view.title = directReader ? "通信に失敗しました" : "申請結果を確認中";
    view.line1 = "通信結果が未確定です";
    view.line2 = online ? "同じ申請で確認できます" : "Wi-Fiの復旧を待っています";
    if (online) { view.button = "同じ申請を再送"; view.action = ScreenAction::Retry; }
  } else if (!dismissed && flow.state() == State::Succeeded) {
    const std::string& status = flow.result().status;
    view.title = "申請結果";
    if (status == "requesting") { view.line1 = "申請を受け付けました"; view.line2 = "貸し手の承認をお待ちください"; }
    else if (status == "approved") { view.line1 = "貸し手が承認しました"; view.line2 = "対象ロックで学生証をタッチ"; }
    else if (status == "rented") { view.line1 = "解錠確認済み・貸出中"; }
    else if (status == "returned") { view.line1 = "返却済み"; }
    else if (status == "cancelled") { view.line1 = "キャンセル済み"; }
    view.button = "受付画面へ戻る";
    view.action = ScreenAction::Dismiss;
  } else if (!dismissed && flow.state() == State::Rejected) {
    view.title = "申請できません";
    const std::string& error = flow.result().error;
    if (error == "CARD_NOT_REGISTERED") view.line1 = "カードが未登録です";
    else if (error == "CARD_DISABLED") view.line1 = "このカードは利用できません";
    else if (error == "ACTIVE_REQUEST_EXISTS") view.line1 = "進行中の申請があります";
    else view.line1 = "管理者に確認してください";
    view.line2 = error;
    view.button = "受付画面へ戻る";
    view.action = ScreenAction::Dismiss;
  } else if (!readerReady) {
    view.title = "NFCリーダーを確認";
    view.line1 = "Port Aの接続を確認";
    view.line2 = "接続後に端末を再起動";
  } else if (!online) {
    view.title = "Wi-Fi接続待ち";
    view.line1 = "接続後に受付を開始します";
  } else if (directReader) {
    view.title = "モバエコ";
    view.line1 = "学生証をリーダーにかざす";
    view.line2 = "起動時から置いたカードは離してください";
  } else {
    view.title = "モバエコ";
    view.line1 = "自転車を借りたい方へ";
    view.line2 = "ボタンを押してからカードをかざす";
    if (flow.canStart(now)) { view.button = "借りたい"; view.action = ScreenAction::Start; }
  }
  return view;
}

}  // namespace terminal
