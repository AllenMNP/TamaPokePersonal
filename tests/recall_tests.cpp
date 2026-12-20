#include "../recall_game.h"
#include "../dex.h"
#include <cassert>
#include <cstring>

int main() {
  assert(recallNameEquals("mudkip", "MUDKIP"));
  assert(recallNameEquals(recallTypeName(TYPE_PSYCHIC), "PSYCHIC"));
  assert(recallNameEquals(recallTypeName(TYPE_ELECTRIC), "ELECTRIC"));
  assert(recallNameEquals(recallTypeName(TYPE_FIGHTING), "FIGHTING"));
  assert(recallNameEquals("MR. MIME", "mr. mime"));
  assert(recallNameEligible("MR. MIME"));
  assert(recallNameEquals("HO OH", "HO_OH"));
  assert(!recallNameEquals("HOOH", "HO_OH"));
  assert(!recallNameEligible("PORYGON2"));
  assert(!recallNameEligible("123"));
  assert(!recallNameEquals("MR MIME", "MR. MIME"));
  assert(!recallNameEquals("MAGIKAR", "MAGIKARP"));
  assert(recallTypeMatches(DEX_TBL[258].type1, DEX_TBL[258].type2, TYPE_WATER, TYPE_NONE));
  assert(!recallTypeMatches(DEX_TBL[260].type1, DEX_TBL[260].type2, TYPE_WATER, TYPE_NONE));
  assert(recallTypeMatches(DEX_TBL[260].type1, DEX_TBL[260].type2, TYPE_WATER, TYPE_GROUND));
  assert(recallTypeMatches(DEX_TBL[340].type1, DEX_TBL[340].type2, TYPE_WATER, TYPE_GROUND));
  assert(!recallTypeMatches(DEX_TBL[129].type1, DEX_TBL[129].type2, TYPE_WATER, TYPE_GROUND));
  uint8_t used[DEX_BITMAP_BYTES] = {};
  assert(!recallUsed(used, 258));
  recallMarkUsed(used, 258);
  assert(recallUsed(used, 258));
  assert(!recallUsed(used, 260));
}
