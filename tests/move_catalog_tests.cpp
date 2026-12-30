#include "move_catalog.h"
#include <cassert>
#include <cstdio>
#include <cstring>

struct Reader {
  FILE *file;
  bool read(uint32_t offset, void *out, size_t length) {
    return fseek(file, offset, SEEK_SET) == 0 && fread(out, 1, length, file) == length;
  }
};
int main() {
  FILE *f = fopen("../tools/sdcard/contest-moves-dp-v2.bin", "rb");
  assert(f);
  Reader reader{f}; MoveCatalog<Reader> catalog(reader);
  assert(catalog.begin());
  assert(fseek(f, 0, SEEK_END) == 0);
  assert(catalog.complete((uint32_t)ftell(f)));
  assert(!catalog.complete((uint32_t)ftell(f) - 1));
  uint32_t offset; uint16_t count;
  assert(catalog.learnset(258, offset, count) && count > 0);
  uint16_t slots[MOVE_SLOT_COUNT] = {};
  assert(fillInitialMoves(catalog, 258, 1, slots));
  // Mudkip can only start with its two level-1 moves; machines stay locked.
  assert(slots[0] == 33 && slots[1] == 45 && slots[2] == 0 && slots[3] == 0);
  MoveInfo info;
  assert(catalog.info(33, info) && !strcmp(info.name, "Tackle"));
  assert(catalog.info(98, info) && !strcmp(info.name, "Quick Attack"));
  assert(info.effectId == 1 && info.appeal == 2);
  assert(catalog.info(310, info) && info.effectId == 5); // Astonish: basic appeal
  uint16_t remembered[MOVE_SLOT_COUNT] = {45, 33, 0, 0};
  assert(fillInitialMoves(catalog, 258, 100, remembered));
  assert(remembered[0] == 45 && remembered[1] == 33);
  assert(remembered[2] != 0 && remembered[3] != 0); // fill only vacant slots at higher levels
  assert(fillInitialMoves(catalog, 258, 100, remembered));
  assert(remembered[0] == 45 && remembered[1] == 33); // no auto replacement
  for (uint16_t id : remembered) if (id) assert(id != 57); // Surf is a machine, not auto-learned
  assert(!catalog.learnset(0, offset, count));
  fclose(f);
}
