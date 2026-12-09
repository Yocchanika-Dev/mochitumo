#include "../firmware/door_core2/TransportPolicy.h"
#include <cassert>

int main() {
  assert(terminal::transportConfigured("https://example.invalid/api/requests", "trusted-ca", false));
  assert(!terminal::transportConfigured("https://example.invalid/api/requests", "", true));
  assert(!terminal::transportConfigured("http://192.0.2.1/api/requests", "ca", false));
  assert(terminal::transportConfigured("http://192.0.2.1/api/requests", "", true));
  assert(!terminal::transportConfigured("ftp://example.invalid", "ca", true));
  assert(!terminal::transportReady("https://example.invalid", true, 0));
  assert(!terminal::transportReady("https://example.invalid", false, 1800000000));
  assert(terminal::transportReady("https://example.invalid", true, 1800000000));
  assert(terminal::transportReady("http://192.0.2.1", true, 0));
}
