#include <cassert>

#include "CardPresentation.h"

int main() {
  terminal::CardPresentation card;
  assert(!card.poll(true));  // Already present at boot.
  for (int i = 0; i < 5; ++i) assert(!card.poll(false));
  assert(card.poll(true));

  for (int i = 0; i < 30; ++i) assert(!card.poll(true));
  for (int i = 0; i < 4; ++i) assert(!card.poll(false));
  assert(!card.poll(true));  // Brief loss of contact does not rearm.
  for (int i = 0; i < 5; ++i) assert(!card.poll(false));
  assert(card.poll(true));
  assert(!card.poll(true));
}
