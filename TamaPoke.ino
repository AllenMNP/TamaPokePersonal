// TamaPoke - tamagotchi pixel art inspirado en la gen 1
// para Waveshare ESP32-S3-Touch-AMOLED-1.75
//
// Librerias (Library Manager o repo de Waveshare):
//   - "GFX Library for Arduino" (moononournation), con soporte CO5300 QSPI
//   - "SensorLib" (Lewis He), driver tactil CST9217
//
// Placa: ESP32S3 Dev Module | Flash 16MB | PSRAM: OPI PSRAM | USB CDC On Boot: Enabled
//
// Los sprites y la tabla de especies se generan con tools/sprites.py (emit).

#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include <SD_MMC.h>
#include <time.h>
#include "Arduino_GFX_Library.h"
#include "TouchDrvCSTXXX.hpp"
#include "pin_config.h"
#include "species.h"
#include "oran_icon.h"
#include "mart_scene.h"
#include "island_icons.h"
#include "gather_flow.h"
#include "berry_catalog.h"
#include "berry_flavors.h"
#include "cook_recipes.h"
#include "cook_grid.h"
#include "ingredient_catalog.h"
#include "shop_selection.h"
#include "contest_layout.h"
#include "contest_round.h"
#include "move_card.h"
#include "inventory_list.h"
#include "pokeball_icon.h"
#include "sleep_icon.h"
#include "bath_icon.h"
#include "gym_badges.h"
#include "food_menu_icons.h"
#include "dex.h"
#include "pet.h"
#include "sdmon.h"
#include "daycare_visit.h"
#include "daycare_selection.h"
#include "daycare_spacing.h"
#include "daycare_policy.h"
#include "rest_standby.h"
#include "condition_chart.h"
#include "guess_game.h"
#include "rps_game.h"
#include "rps_sprite.h"
#include "recall_game.h"
#include "rtcbat.h"
#include "i18n.h"
#include "audio.h"
#include "battle.h"
#include "time_utils.h"
#include "dayphase.h"
#include "imu.h"

// Version del firmware. Subir este numero en cada release (y manifest.json para
// el instalador web). Se muestra en la pantalla de ajustes y por serie al arrancar.
#if defined(TAMAPOKE_LOCAL_TEST) && defined(TAMAPOKE_GEN3_RELEASE)
#error "TAMAPOKE_LOCAL_TEST and TAMAPOKE_GEN3_RELEASE are mutually exclusive"
#endif
#if DEX_COUNT > 251 && !defined(TAMAPOKE_LOCAL_TEST) && !defined(TAMAPOKE_GEN3_RELEASE)
#error "Gen-3 source requires an explicit local-test or release build profile"
#endif
#ifdef TAMAPOKE_LOCAL_TEST
#define FW_VERSION "1.36.2-hoenn-walk-local"
#elif defined(TAMAPOKE_GEN3_RELEASE)
#define FW_VERSION "1.36.2"
#else
#define FW_VERSION "1.35.3-soft-step"
#endif
#define HELP_PAGE_COUNT 8
#define HELP_LINE_COUNT 6

Arduino_DataBus *bus = new Arduino_ESP32QSPI(
  LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
Arduino_CO5300 *panel = new Arduino_CO5300(
  bus, LCD_RESET, 0 /*rotation*/, LCD_WIDTH, LCD_HEIGHT, 6, 0, 0, 0);
// Framebuffer completo en PSRAM: dibujamos todo y hacemos flush() (sin parpadeo)
Arduino_Canvas *gfx = new Arduino_Canvas(LCD_WIDTH, LCD_HEIGHT, panel);

TouchDrvCST92xx touch;
Pet pet;

// sprite animado de la SD para la especie actual (si existe el archivo)
SdMon mon;          // sprite B/N (respaldo y minijuego si no hay PMD)
PmdMon pmd;         // sprite PMD multi-accion (pantalla principal)
PmdMon evoPmd;      // forma anterior, solo durante el parpadeo de evolucion
PmdMon wildPmd;     // rival salvaje en la pantalla de combate
PmdMon rpsPmd;      // optional opponent in RPS (fallback: player's sprite)
PmdMon daycareMons[4]; // blue, orange, yellow, pink; loaded only while Daycare is open
uint16_t daycareDex[4] = {};
uint32_t daycareAnimStart = 0;
int16_t daycareOrangeX = 99;
RpsBounds rpsPlayerBounds[PMD_NACTS], rpsOpponentBounds[PMD_NACTS];
uint8_t rpsPlayerScale = 3, rpsOpponentScale = 3;
int16_t monFor = -2;
bool monShinyFor = false;

// comportamiento del bicho en pantalla
struct {
  uint8_t mode = 0;     // 0 idle, 1 paseo, 2 gesto one-shot
  uint8_t act = PMD_IDLE;
  uint32_t t0 = 0;      // inicio de la animacion en curso
  uint32_t until = 0;   // fin del estado actual
  float x = 233, targetX = 233;
} beh;
#define PET_GROUND 304  // linea de suelo de la mascota
PmdMon galleryPmd;  // sprite grande de la vista detalle de la galeria (PMD/TPK2, legal)

// galeria pokedex
bool galleryOpen = false;
bool galleryFromNav = false;
bool galleryDirty = false;
int galleryPage = 0;        // 10 paginas de 16
int16_t galleryDetail = 0;  // dex en vista detalle, 0 = rejilla
uint8_t galleryFilter = 0;  // 0 todos, 1 criados, 2 capturados
uint8_t galleryRegion = 0;  // 0 all, 1 Kanto, 2 Johto, 3 Hoenn

bool screenOff = false;       // pulsacion corta del boton PWR
bool cardOpen = false;        // ficha del bicho (deslizar vertical)
bool profileOpen = false;     // dedicated pages from right-side left swipe
uint8_t profilePage = 0;      // 0 profile, 1 medals, 2 condition, 3 moves
#define VISIBLE_MEDALS 8        // the retired ninth achievement remains in old saves
uint8_t medalScroll = 0;      // first medal visible: 0 or 4 (one page per swipe)
bool bottomPanelVisible = false;  // hidden on boot; swipe up from bottom to reveal
uint32_t bottomPanelLastTouch = 0;  // touch-only inactivity timer (not ambient game events)
bool kbOpen = false;          // teclado para renombrar al bicho
char nameBuf[12] = "";
uint8_t nameLen = 0;
#define CARD_COUNT 9
uint8_t cardPage = 0;         // 0 perfil ... 7 expedicion, 8 pasos/trail
uint8_t boxPage = 0;
uint8_t boxSort = 0;          // 0 dex, 1 tipo, 2 criados primero
bool expeditionTrainChoiceOpen = false;
ExpeditionSite expeditionSiteChoice = EXP_SITE_COAST;
bool clockOpen = false;       // pantalla de ajuste de hora (deslizar abajo)
int clockH = 12, clockM = 0;  // hora en edicion
bool powerSave = false;       // ahorro opcional: off por defecto
bool helpOpen = false;
uint8_t helpPage = 0;
bool uiDirty = true;
bool cardDirty = true;
bool clockDirty = true;
bool helpDirty = true;
bool keyboardDirty = true;
bool gameMenuDirty = true;
bool battleDirty = true;
bool starterDirty = true;


// escena de bano: espuma sobre el bicho y limpieza al reventar
uint32_t bathUntil = 0;
bool bathPending = false;
struct { int16_t x, y; uint8_t r, ph; } bubbles[14];
uint32_t feedMenuUntil = 0;   // selector de comida abierto hasta este millis
uint32_t nextAmbientSoundAt = 0;

// minijuego "toques": mantener la pokeball en el aire
bool gameOpen = false;
bool gameMenuOpen = false;
bool navOpen = false, shopOpen = false, gatherOpen = false, inventoryOpen = false, daycareOpen = false;
bool daycareOfferOpen = false;
bool berriesOpen = false;
bool contestOpen = false;
int8_t contestSelectedMove = -1;
ContestRound contestRound;
bool contestReady = false;
int16_t contestLogScroll = 0, contestLogDragScroll = 0;
bool contestLogDragged = false;
bool cookOpen = false;
bool cookFromBerries = false;
uint8_t cookGridPage = 0;
int16_t cookScroll = 0, cookDragScroll = 0;
bool cookDragged = false;
int8_t selectedCookRecipe = -1;
uint16_t *cookRecipePixels = nullptr; // eight 96x96 icons for the active category
uint8_t cookRecipeLoadedMask = 0;
uint8_t berryFeedGains[5] = {};
uint8_t berryFeedMaxedMask = 0;
uint32_t berryFeedFeedbackUntil = 0;
int8_t selectedFeedBerry = -1;
uint16_t feedQuantity = 1;
int16_t berriesScroll = 0, berriesDragScroll = 0;
bool berriesDragged = false;
uint16_t *sleepScenePixels = nullptr;
bool sleepSceneTried = false;
#define DAYCARE_OFFER_BUTTON_Y 335
#define DAYCARE_OFFER_BUTTON_H 50
#define DAYCARE_OFFER_BUTTON_W 155
#define DAYCARE_OFFER_BACK_X 72
#define DAYCARE_OFFER_ACCEPT_X 238
uint16_t *daycarePixels = nullptr;
uint16_t *shopIngredientPixels = nullptr; // All 48x48 icons cached for Shop and Inventory
uint32_t shopIngredientLoadedMask = 0;
uint8_t shopOffers[SHOP_OFFER_COUNT] = {egg, apple, milk, cacao, large_leek, tasty_mushroom};
int8_t shopSelectedIngredient = -1;
uint16_t shopQuantity = 1;
int16_t inventoryScroll = 0, inventoryDragScroll = 0;
bool inventoryDragged = false;
uint8_t inventoryCategory = 0; // 0 = Berries, 1 = Ingredients
uint16_t *inventoryBerryPixels = nullptr;
uint32_t inventoryBerryLoadedMask = 0;
#define INVENTORY_TOP 104
#define INVENTORY_BOTTOM 390
#define INVENTORY_ROW_STEP 94
#define INVENTORY_TILE_H 80
uint8_t gatherIsland = 0;    // selected island for berry gathering
bool gatherJourneyOpen = false, gatherRewardsOpen = false;
uint32_t gatherStartedAt = 0;
uint8_t gatherRewards[GATHER_REWARD_SLOTS] = {};
uint8_t gatherBerryChoices[3] = {oran, pecha, cheri};
uint16_t *gatherBerryPixels = nullptr; // 3 x 48x48 RGB565 in PSRAM
uint8_t gatherBerryLoadedMask = 0;
// One scaled island at a time in PSRAM, shared by selection and journey.
#define GATHER_JOURNEY_ISLAND_SIZE 263  // 210 * 1.25, rounded
#define GATHER_ISLAND_Y 67  // same position on selection and journey screens
uint16_t *gatherJourneyIsland = nullptr;
bool navDirty = true;
MoveLearn moveChoices[128] = {};
uint8_t moveChoiceCount = 0;
int16_t moveListScroll = 0, moveDragScroll = 0;
bool moveDragged = false;
int16_t moveCachedSpecies = -1;
uint8_t moveCachedLevel = 0;
int16_t moveModalChoice = -1; // list index
int16_t moveSelectedChoice = -1; // selected list index, -1 if none
int8_t moveReplaceSlot = -1; // pending confirmation
int8_t moveDetailSlot = -1; // read-only equipped-move details
File moveCatalogFile;
// Scroll only the list between the title and BACK button.
#define NAV_TOP 104
#define NAV_BOTTOM 383
#define NAV_STEP 82
#define NAV_TILE_H 62
#define NAV_COUNT 7
#define NAV_MAX_SCROLL (NAV_COUNT * NAV_STEP - 20 - (NAV_BOTTOM - NAV_TOP))
int16_t navScroll = 0, navDragScroll = 0;
bool navDragged = false;
uint8_t gameMode = 0;  // 0 ball, 1 guess, 2 memo, 3 RPS, 4 type
uint32_t gameOverUntil = 0;
float ballX, ballY, ballVX, ballVY, gamePetX;
uint8_t gameScore, gameMisses;
float hitX, hitY;             // ultimo golpe (anillo de impacto)
uint32_t hitTime = 0;
uint32_t ballLastHitAt = 0;
bool gameNewHi = false;
uint8_t gameGain = 0;
int16_t guessChoices[4] = {};
uint8_t guessCorrect = 0;
uint8_t memoSeq[14] = { 0 };
uint8_t memoLen = 0, memoShow = 0, memoInput = 0, memoRounds = 0;
uint32_t memoNextAt = 0;
bool memoShowing = false;
int8_t memoActivePad = -1, memoFlashPad = -1, memoHintPad = -1;
bool memoFlashGood = false;
uint32_t memoFlashUntil = 0, memoFailUntil = 0, memoTurnUntil = 0;
int16_t cleanX[4] = { 0 }, cleanY[4] = { 0 };
bool cleanAlive[4] = { false };
uint32_t cleanUntil = 0, cleanSpawnAt = 0;
uint8_t cleanActive = 0; // legacy Clean implementation (not selectable)
uint8_t rpsPlayerWins = 0, rpsOpponentWins = 0;
uint8_t rpsPlayerMove = 0, rpsOpponentMove = 0;
int8_t rpsLastOutcome = 0;
uint32_t rpsAnimationUntil = 0, rpsAnimationStart = 0;
int16_t rpsOpponentDex = 0;
uint8_t typeEnemy = TYPE_GRASS;
uint8_t typeChoice[3] = { TYPE_FIRE, TYPE_WATER, TYPE_GRASS };
uint8_t typeCorrect = 0;
uint32_t typeUntil = 0;
uint8_t recallUsedDex[DEX_BITMAP_BYTES] = {};
uint8_t recallType1 = TYPE_NONE, recallType2 = TYPE_NONE;
char recallInput[20] = {};
uint8_t recallLength = 0;
int16_t recallExamples[3] = {};
uint8_t recallExampleCount = 0;
uint32_t recallHintsUntil = 0;

// saco de entrenamiento (entrena la fuerza)
bool sackOpen = false;
uint32_t sackUntil = 0, sackOverUntil = 0;
uint16_t sackHits = 0;
float sackShake = 0;
uint8_t sackGain = 0;
bool sackNewHi = false;

bool battleOpen = false;
bool battleResolved = false;
int16_t battleDex = 0;
uint8_t battleLevel = 1;
BattleStats battlePlayer = {};
BattleStats battleEnemy = {};
BattleResult battleResult = {};
BattleRuntime battleRun = {};
BattleTurnResult battleTurn = {};
BattleAction battleLastAction = BATTLE_ATTACK;
BattleReward battleReward = {};
char battleMsg[28] = "";
uint32_t battleAttackMenuUntil = 0;
bool battleCatchOffered = false;
bool battleCatchTried = false;
bool battleCatchDone = false;
bool battleCatchSuccess = false;
bool battleRespectCatch = false;
uint8_t battleCatchChance = 0;
bool battleLowHpWarned = false;

#define WILD_COOLDOWN_MS (20UL * 60UL * 1000UL)
#define WILD_PROMPT_MS 20000UL
#define WILD_CHECK_MS 60000UL
uint32_t wildPromptUntil = 0;
uint32_t nextWildEligible = 0;
uint32_t lastWildCheck = 0;
int16_t wildPromptDex = 0;
uint8_t wildPromptLevel = 1;
bool wildPromptShiny = false;
bool battleShiny = false;

#define PET_EVENT_COOLDOWN_MS (15UL * 60UL * 1000UL)
#define PET_EVENT_PROMPT_MS 18000UL
#define PET_EVENT_CHECK_MS 60000UL
uint32_t petEventUntil = 0;
uint32_t nextPetEventEligible = 0;
uint32_t lastPetEventCheck = 0;
uint8_t petEventType = PET_EVENT_BERRY;
uint32_t petEventFeedbackUntil = 0;
char petEventMsg[18] = "";
uint32_t morningUntil = 0;
uint32_t eggWiggleUntil = 0;

int sceneHour();
uint8_t currentDayPhase();
bool mainScreenReadyForShake();
void maybeOfferMorning(uint32_t now);
uint32_t pmdActTotalMs(const PmdAct &a);
void flushStampedFrame();
void renderSwipeProfilePages();
void renderConditionPage();
void drawProfileBackButton();
void drawNavPage();
void drawContestPreview();
bool prepareContest();
bool playContestRound(uint16_t moveId, uint8_t judge);
void refreshMoveCard();
bool getMoveInfo(uint16_t id, MoveInfo &out);
void moveCardTap(int16_t x, int16_t y);
void renderMoveCard();
uint16_t *loadDayScene(const char *path, const char *magic);
void drawDaycarePage();
void drawDaycareOffer();
void drawRestStandby();
void openDaycare();
void closeDaycare();
void drawShopPage();
void drawShopPurchaseModal();
void loadShopIngredients();
void drawGatherPage();
void drawGatherJourney();
void drawGatherRewards();
void drawInventoryPage();
void drawBerriesPage();
void drawCookPage();
void drawFoodPageDots(uint8_t page);
void drawCookIcon(uint8_t recipe, int x, int y);
void loadCookRecipeImages();
void closeCookPage();
void openCookFromBerries();
void returnCookToBerries();
void drawFeedBerryModal();
void drawBerryFeedFeedback();
int inventoryMaxScroll();
void loadInventoryBerryImages();
void loadGatherBerries();
void drawGatherBerry(uint8_t choice, int x, int y);
void drawPmdActM(PmdMon &m, uint8_t actId, int cx, int groundY, uint32_t t,
                 bool loop, bool sil, uint8_t maxS, bool flipX = false);
void drawRpsAction(PmdMon &m, const RpsBounds *bounds, uint8_t scale, uint8_t act,
                   int cx, uint32_t t, bool loop, bool flip);
void cacheRpsBounds(PmdMon &m, RpsBounds *bounds, uint8_t &scale);
void startBattleWith(int16_t forcedDex, uint8_t forcedLevel, int8_t forcedShiny = -1);
void startBattle();

// las 9 especies con sprite propio en flash (respaldo sin SD): dex -> indice
int flashIdxForDex(int16_t dex) {
  static const int8_t IDX[10] = { -1, 3, 4, 5, 0, 1, 2, 6, 7, 8 };
  return (dex >= 1 && dex <= 9) ? IDX[dex] : -1;
}

#define CX 233  // centro de la pantalla redonda
#define CY 233
#define PET_CY 202  // centro vertical del sprite

static const uint16_t INK_K = 0x18C4;  // spriteColor('k')

void drawButtonIcon48(const uint8_t (&pixels)[48][48], const uint16_t *palette, int x, int y);

void loadPowerSave() {
  Preferences p;
  p.begin("tamapoke", true);
  powerSave = p.getBool("psave", false);
  p.end();
}

void setPowerSave(bool on) {
  powerSave = on;
  Preferences p;
  p.begin("tamapoke", false);
  p.putBool("psave", powerSave);
  p.end();
}

// botones de icono siguiendo el arco inferior de la pantalla redonda
// (los exteriores van mas altos para no salirse del circulo)
struct Btn {
  int16_t cx, cy;
  const char *const *icon;
};
Btn buttons[4] = {
  { 140, 390, SPR_ICON_FOOD },   // comer
  { 202, 404, SPR_ICON_PLAY },   // jugar
  { 264, 404, SPR_ICON_LIGHT },  // luz
  { 326, 390, SPR_ICON_CLEAN },  // bano
};
#define BTN_HALF 26  // boton de 52x52
#define BTN_HIT 36   // radio tactil (un poco mas generoso)

// grietas del huevo (pixeles 'k' sobre el sprite)
static const uint8_t CRACK1[][2] = { {15,8},{16,9},{15,10} };
static const uint8_t CRACK2[][2] = { {11,13},{12,14},{11,15},{20,12},{19,13},{20,14} };
// estrellas del modo noche
static const uint16_t STARS[][2] = { {120,140},{330,120},{370,210},{95,230},{280,90},{160,95} };

bool wasPressed = false;
// eleccion de inicial (primera partida): primero region, despues 3 starters.
static const int16_t STARTER_DEX[3][3] = {
  { 1, 4, 7 },       // Kanto
  { 152, 155, 158 }, // Johto
  { 252, 255, 258 }, // Hoenn
};
static const StrId STARTER_REGION_LABELS[3] = {
  S_RANK_KANTO, S_RANK_JOHTO, S_RANK_HOENN
};
uint8_t starterRegion = 0xFF;  // se elige en cada arranque si el starter sigue pendiente
#define STARTER_ROW_Y 110
#define STARTER_ROW_H 70
#define STARTER_ROW_GAP 8
// boton-CTA de evolucion (centrado, mitad de pantalla)
#define EVO_BTN_W 256
#define EVO_BTN_H 64
#define EVO_BTN_X (CX - EVO_BTN_W / 2)
#define EVO_BTN_Y 172
// boton-CTA de despedida (mas ancho: lleva el nombre + frase)
#define FAR_BTN_W 408
#define FAR_BTN_H 58
#define FAR_BTN_X (CX - FAR_BTN_W / 2)
#define FAR_BTN_Y 176
// el CST9217 avisa por el pin INT cuando hay datos tactiles; lo usamos para no
// leer el bus I2C mientras el chip esta dormido (esa lectura se colgaba ~1s)
volatile bool gTouchIrq = false;
void IRAM_ATTR touchIsr() { gTouchIrq = true; }
uint32_t lastRender = 0;
uint32_t lastLoopStart = 0;
uint32_t perfRenderLastMs = 0, perfRenderMaxMs = 0;
uint32_t perfLoopLastMs = 0, perfLoopMaxMs = 0;
uint32_t perfRenderCount = 0, perfRenderSkipCount = 0;
// proteccion del AMOLED: atenuado por inactividad
uint32_t lastInteract = 0;
uint8_t dimStage = 0;        // 0 despierto, 1 atenuado (90s), 2 casi apagado (5min)
bool swallowGesture = false; // el toque que despierta no acciona nada
uint32_t ignoreTouchUntil = 0;
uint32_t holdStart = 0;     // pulsacion larga sobre el bicho
uint32_t confirmUntil = 0;  // dialogo "soltar?" activo hasta este millis
uint8_t choiceKind = 0;     // 0 ninguno, 1 evolucion, 2 despedida, 3 objetivo de evolucion
uint32_t choiceUntil = 0;   // se cierra solo a este millis
int16_t tX0, tY0, tXl, tYl; // gesto en curso (inicio y ultima posicion)
uint32_t tStart = 0;
bool holdFired = false;

void markUiDirty() {
  uiDirty = true;
  starterDirty = true;
  cardDirty = true;
  clockDirty = true;
  helpDirty = true;
  keyboardDirty = true;
  gameMenuDirty = true;
  navDirty = true;
  battleDirty = true;
  galleryDirty = true;
}

void lockTouchBrief(uint16_t ms = 160) {
  uint32_t until = millis() + ms;
  if (until > ignoreTouchUntil) ignoreTouchUntil = until;
  wasPressed = false;
  swallowGesture = true;
}

const char *screenName() {
  if (pet.awaitingStarter()) return "starter";
  if (galleryOpen) return galleryDetail ? "gallery-detail" : "gallery-grid";
  if (gameOpen) return "game";
  if (sackOpen) return "sack";
  if (battleOpen) return battleResolved ? "battle-result" : "battle";
  if (kbOpen) return "keyboard";
  if (helpOpen) return "help";
  if (clockOpen) return "settings";
  if (cardOpen) return "card";
  if (profileOpen) return "profile";
  if (gatherJourneyOpen) return "gather-journey";
  if (gatherRewardsOpen) return "gather-rewards";
  if (gatherOpen) return "gather";
  if (inventoryOpen) return "inventory";
  if (berriesOpen) return "berries";
  if (cookOpen) return "cook";
  if (daycareOpen) return "daycare";
  if (daycareOfferOpen) return "daycare-offer";
  if (shopOpen) return "shop";
  if (contestOpen) return "contest-preview";
  if (navOpen) return "navigation";
  if (gameMenuOpen) return "game-menu";
  if (pet.sleeping && !pet.isEgg() && !pet.ceremony) return "rest-standby";
  return screenOff ? "screen-off" : "main";
}

bool staticScreenClean() {
  if (pet.awaitingStarter()) return !starterDirty;
  if (galleryOpen && !galleryDetail) return !galleryDirty;
  if (profileOpen && profilePage == 3)
    return !cardDirty && pet.speciesId == moveCachedSpecies && pet.level() == moveCachedLevel;
  if (cardOpen && cardPage == 4)
    return !cardDirty && pet.speciesId == moveCachedSpecies && pet.level() == moveCachedLevel;
  if (battleOpen && battleResolved) return !battleDirty;
  if (kbOpen) return !keyboardDirty;
  if (helpOpen) return !helpDirty;
  if (clockOpen) return !clockDirty;
  if (cardOpen) return !cardDirty;
  if (gameMenuOpen) return !gameMenuDirty;
  if (contestOpen) return !navDirty;
  if (gatherJourneyOpen) return false;
  if (navOpen || gatherOpen || gatherRewardsOpen || inventoryOpen || berriesOpen || cookOpen) return !navDirty;
  if (daycareOfferOpen) return false; // balance and closing time can change
  if (shopOpen) return false;  // partner's idle sprite animates
  return false;
}

void setup() {
  Serial.setRxBufferSize(8192);  // la transferencia a SD llega en bloques de 2 KB
  Serial.begin(115200);
  // CRITICO: sin esto, Serial.print BLOQUEA el juego cuando no hay un
  // monitor serie abierto en el host (el bufer TX del USB CDC se llena
  // y nadie lo vacia) -> con timeout 0 los mensajes se descartan
  Serial.setTxTimeoutMs(0);
  Serial.printf("TamaPoke fw v%s\n", FW_VERSION);
  loadLang();  // idioma guardado (ES por defecto)
  Wire.begin(IIC_SDA, IIC_SCL);
  // CST9217 (tactil), AXP2101 (PMU) y PCF85063 (RTC) comparten este bus I2C.
  // Red de seguridad para PMU/RTC (SensorLib NO respeta este timeout en el
  // tactil; el cuelgue del tactil dormido se resuelve gateando por INT, ver
  // handleTouch).
  Wire.setTimeOut(50);

  // CRITICO: encender la alimentacion del panel (BLDO1=OLED VDD 3.3V) ANTES de
  // inicializar el display. Si el PMU se reseteo (drenaje total), este rail
  // queda OFF y la pantalla se ve negra aunque el resto de la placa funcione.
  pmuEnablePanel();

  // QSPI a 80MHz (por defecto 40): el flush del framebuffer es el cuello de
  // botella del fps (~56ms a 40MHz). Si el panel mostrara basura, bajar a 40M.
  if (!gfx->begin(80000000)) Serial.println("gfx->begin() fallo");
  panel->setBrightness(180);

  touch.setPins(TP_RESET, TP_INT);
  bool touchOk = false;
  for (int i = 0; i < 3 && !touchOk; i++) {  // a veces falla al primer intento
    touchOk = touch.begin(Wire, 0x5A, IIC_SDA, IIC_SCL);
    if (!touchOk) delay(150);
  }
  if (!touchOk) Serial.println("CST9217 no detectado");
  // begin() deja el chip en modo comando (lee la identidad y no sale);
  // hace falta un reset por hardware para que vuelva a reportar toques
  touch.reset();
  touch.setMaxCoordinates(LCD_WIDTH, LCD_HEIGHT);
  touch.setMirrorXY(true, true);  // el panel esta montado girado 180 grados
  // INT activo-bajo: salta cuando hay datos. Gatea las lecturas I2C (ver loop)
  pinMode(TP_INT, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(TP_INT), touchIsr, FALLING);

  pet.begin();
  Serial.printf("SAVE %s spec=%d lv=%u wins=%u losses=%u streak=%u\n",
                pet.saveLoadedFromNvs ? "loaded" : "created",
                pet.speciesId, pet.level(), pet.battleWins, pet.battleLosses, pet.battleStreak);
  sdBegin();
  thumbs.load();

  // reloj real: aplica el tiempo que estuvo apagado
  rtcBegin();
  batBegin();
  pwrSetup();
  uint32_t e = rtcEpoch();
  if (e == 0) {
    rtcSetEpoch(1767225600UL);  // RTC virgen: semilla (la hora absoluta da igual,
    e = rtcEpoch();             // solo importan las diferencias)
    Serial.println("RTC sin hora: sembrado, sin progresion offline esta vez");
  }
  pet.syncClock(e);
  loadPowerSave();
  imuBegin();

  audioBegin();  // ES8311 + I2S + amplificador (suena un jingle de arranque)

  lastInteract = millis();
}

// carga/descarga el sprite de SD cuando cambia la especie
void ensureMon() {
  if (pet.speciesId == monFor && monShinyFor == pet.shiny && !sdDirty) return;
  sdDirty = false;
  monFor = pet.speciesId;
  monShinyFor = pet.shiny;
  mon.unload();
  pmd.unload();
  beh.x = beh.targetX = 233;
  beh.mode = 0;
  beh.until = 0;
  if (pet.speciesId >= 1 && pet.speciesId <= DEX_COUNT) {
    pmd.load(pet.speciesId, pet.shiny);          // principal: PMD
    if (!pmd.loaded) mon.load(pet.speciesId, pet.shiny);  // respaldo: B/N
  }
}

bool mainScreenReadyForAmbientSound() {
  if (audioMode() != SOUND_FULL || screenOff || dimStage > 0) return false;
  if (pet.awaitingStarter() || pet.isEgg() || pet.sleeping || pet.ceremony) return false;
  if (battleOpen || gameOpen || gameMenuOpen || navOpen || contestOpen || shopOpen || cookOpen || gatherOpen || gatherJourneyOpen || gatherRewardsOpen || profileOpen || sackOpen || cardOpen || galleryOpen || kbOpen || clockOpen || helpOpen) return false;
  if (feedMenuUntil || confirmUntil || choiceKind || bathUntil || wildPromptUntil || petEventUntil) return false;
  if (pet.evolving() || pet.wantEvolveButton() || pet.canRunawayNow() || pet.wantFarewellButton()) return false;
  return true;
}

void maybePlayAmbientSound(uint32_t now) {
  if (!mainScreenReadyForAmbientSound()) {
    nextAmbientSoundAt = now + 9000;
    return;
  }
  if (nextAmbientSoundAt == 0) nextAmbientSoundAt = now + 8000 + random(8000);
  if (deadlineActive(now, nextAmbientSoundAt)) return;
  uint8_t r = (uint8_t)random(3);
  sfxPlay(r == 0 ? SFX_HEART : (r == 1 ? SFX_EVENT_SPARKLE : SFX_MENU));
  nextAmbientSoundAt = now + 8000 + random(8000);
}

uint16_t renderIntervalMs() {
  if (screenOff) return 5000;
  if (battleOpen) return battleResolved ? 320 : 190;
  if (gameOpen || sackOpen) return 115;
  if (profileOpen) return powerSave ? 350 : 160;
  if (gatherJourneyOpen) return powerSave ? 190 : 100;
  if (shopOpen) return powerSave ? 350 : 190;
  if (daycareOpen) return powerSave ? 300 : 180;
  if (pet.sleeping && !pet.isEgg()) return powerSave ? 350 : 200;
  if (navOpen || daycareOfferOpen || contestOpen) return powerSave ? 120 : 60;
  if (inventoryOpen || berriesOpen || cookOpen) return powerSave ? 120 : 60;
  if (galleryOpen || cardOpen || kbOpen || clockOpen || helpOpen || gameMenuOpen || gatherOpen || gatherRewardsOpen) return powerSave ? 650 : 320;
  if (!powerSave) return 100;
  if (dimStage >= 2) return 650;
  if (dimStage >= 1) return 350;
  return 180;
}

bool lightSleepAllowed(uint32_t now) {
  if (!powerSave || usbPresent() || audioBusy() || Serial.available()) return false;
  if (!screenOff && dimStage == 0) return false;
  if (!screenOff && now - lastInteract < 1500UL) return false;
  if (wasPressed || gTouchIrq || deadlineActive(now, ignoreTouchUntil)) return false;
  if (gameOpen || sackOpen || battleOpen || bathUntil) return false;
  if (pet.awaitingStarter() || feedMenuUntil || confirmUntil || choiceKind || wildPromptUntil || petEventUntil) return false;
  if (pet.evolving() || pet.ceremony || pet.eating() || pet.showHeart()) return false;
  if (galleryOpen || cardOpen || profileOpen || kbOpen || clockOpen || helpOpen || gameMenuOpen || navOpen || contestOpen || shopOpen || gatherOpen || gatherJourneyOpen || gatherRewardsOpen || inventoryOpen || berriesOpen || cookOpen || daycareOpen || daycareOfferOpen) return false;
  return true;
}

uint16_t lightSleepMs(uint32_t now) {
  if (!lightSleepAllowed(now)) return 0;
  uint16_t maxMs = screenOff ? 750 : (dimStage >= 2 ? 300 : 180);
  // Die Software-Schritterkennung braucht auch bei dunklem Display regelmaessige
  // Rohwerte. Kurze Light-Sleep-Intervalle erhalten sie ohne Dauer-Rendering.
  if (imuOk() && maxMs > 70) maxMs = 70;
  uint16_t ri = renderIntervalMs();
  uint32_t sinceRender = now - lastRender;
  if (sinceRender < ri) {
    uint32_t untilRender = ri - sinceRender;
    if (untilRender < maxMs) maxMs = untilRender;
  }
  if (maxMs < 40) return 0;
  return maxMs;
}

void maybeLightSleep(uint32_t now) {
  uint16_t ms = lightSleepMs(now);
  if (!ms) return;

  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_sleep_enable_timer_wakeup((uint64_t)ms * 1000ULL);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)TP_INT, 0);
  esp_light_sleep_start();

  if (digitalRead(TP_INT) == LOW || esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
    gTouchIrq = true;
  }
}

void loop() {
  uint32_t now = millis();
  uint32_t loopStart = now;
  // The RTC deadline must be observed even while the Daycare page is open.
  static uint32_t lastDaycareClockPoll = 0;
  if (pet.daycareEndEpoch && now - lastDaycareClockPoll >= 1000UL) {
    lastDaycareClockPoll = now;
    uint32_t epoch = rtcEpoch();
    if (epoch) pet.lastSeenEpoch = epoch;
  }
  bool petChanged = pet.update(now);
  if (petChanged && cardOpen && cardPage != 7) cardDirty = true;

  // avisa con un sonido cuando el bicho pasa a estar listo para evolucionar
  // (incluye el caso de cumplir al despertar). canEvolveNow es false durmiendo.
  static bool wasEvoReady = false;
  bool evoReady = pet.wantEvolveButton();
  if (evoReady && !wasEvoReady) sfxPlay(SFX_MEDAL);
  wasEvoReady = evoReady;
  // aviso sombrio cuando el bicho esta a punto de escaparse por abandono
  static bool wasRunReady = false;
  bool runReady = pet.canRunawayNow();
  if (runReady && !wasRunReady) sfxPlay(SFX_DENY);
  wasRunReady = runReady;

  handleTouch();
  if (gatherJourneyOpen && (uint32_t)(millis() - gatherStartedAt) >= GATHER_DURATION_MS) {
    gatherJourneyOpen = false;
    gatherRewardsOpen = true;
    rollGatherRewards(gatherRewards, [](int n) { return random(n); });
    uint8_t earned[GATHER_REWARD_SLOTS];
    uint8_t count = gatherEarnedBerries(gatherRewards, gatherBerryChoices, earned);
    pet.addGatherBerries(earned, count);
    navDirty = true;
    sfxPlay(SFX_MENU);
  }
  if (bottomPanelVisible && !wasPressed && millis() - bottomPanelLastTouch >= 10000UL) {
    bottomPanelVisible = false;
  }
  handleSerial();
  ensureMon();
  setPowerCacheInterval(powerSave ? 10000UL : 2000UL);
  pet.ensureDailyGoals();
  // Wild encounters paused while the Battle card is replaced by the Moves card.
  maybeOfferPetEvent(now);
  maybeOfferMorning(now);
  maybePlayAmbientSound(now);

  uint16_t imuMs = screenOff ? 70 : (dimStage ? 60 : 40);
  imuPoll(now, imuMs);
  uint32_t stepsBefore = pet.stepsToday;
  uint32_t stepDayBefore = pet.stepDay;
  uint16_t walked = imuTakeSteps();
  // Die Erkennung filtert bereits Einzelstoesse und verlangt Geh-Rhythmus.
  // Deshalb auch direkt nach dem Abziehen von USB zaehlen: Der gecachte
  // VBUS-Status kann sonst bis zu zehn Sekunden echte Schritte verwerfen.
  if (walked) {
    pet.applyWalk(walked, rtcEpoch());
    if (cardOpen && cardPage == 7) cardDirty = true;
  }
  if ((pet.stepsToday != stepsBefore || pet.stepDay != stepDayBefore) &&
      cardOpen && cardPage == 8) cardDirty = true;
  if (imuShakeEdge() && !screenOff) {
    if (pet.isEgg()) {
      eggWiggleUntil = now + 450;
      sfxPlay(SFX_TAP);
    } else if (mainScreenReadyForShake()) {
      lastInteract = now;
      if (pmd.has(PMD_POSE)) {
        beh.mode = 2;
        beh.act = PMD_POSE;
        beh.t0 = now;
        beh.until = now + pmdActTotalMs(pmd.acts[PMD_POSE]);
      }
      if (pet.applyShake()) {
        if (audioMode() == SOUND_FULL) speciesChirpPlay(pet.speciesId, true);
        else sfxPlay(SFX_HEART);
        snprintf(petEventMsg, sizeof(petEventMsg), "%s", T(S_HAPPY_FB));
        petEventFeedbackUntil = now + 1600;
      } else {
        sfxPlay(SFX_TAP);
      }
    }
  }

  // Die Expeditionskarte bleibt sonst als statischer Screen stehen. Ein
  // sekundenweises Dirty-Render ist nur aktiv, waehrend ihr Countdown sichtbar ist.
  static uint32_t lastExpeditionCardTick = 0;
  if (cardOpen && cardPage == 7 && now - lastExpeditionCardTick >= 1000UL) {
    lastExpeditionCardTick = now;
    cardDirty = true;
  }

  // pulsacion corta del PWR: pantalla on/off
  static uint32_t lastPwr = 0;
  if (now - lastPwr > 250) {
    lastPwr = now;
    if (pwrShortPressed()) {
      bool wasOff = screenOff;
      screenOff = !screenOff;
      if (!screenOff) {
        lastInteract = now;
        if (wasOff) {
          ignoreTouchUntil = now + 900;
          swallowGesture = true;
          wasPressed = false;
        }
      }
    }
  }

  updateBrightness(now);

  // vuelca el autoguardado periodico SOLO con la pantalla atenuada/apagada o
  // durmiendo: la escritura a NVS congela ~1s ambos cores (caché de flash off),
  // y aqui no hay animacion que se corte ni dedo esperando respuesta. Con 90s
  // de inactividad la pantalla ya atenua, asi que se vuelca enseguida; el uso
  // activo persiste igual por los guardados de cada accion (comer/jugar/...).
  if (pet.savePending() && (screenOff || dimStage >= 1 || pet.sleeping)) {
    pet.flushSave();
  }

  // anota la hora real cada 30 s (se persiste en cada save del juego)
  static uint32_t lastClock = 0;
  uint32_t clockPollMs = powerSave ? 60000UL : 30000UL;
  if (now - lastClock > clockPollMs) {
    lastClock = now;
    uint32_t e = rtcEpoch();
    if (e) pet.lastSeenEpoch = e;
  }

  static bool expeditionWasActive = false;
  bool expeditionActiveNow = pet.expeditionActive(pet.lastSeenEpoch);
  if (expeditionWasActive && !expeditionActiveNow && pet.expeditionEndEpoch) {
    sfxPlay(SFX_EXPEDITION_FOUND);
    if (cardOpen && cardPage == 7) cardDirty = true;
  }
  expeditionWasActive = expeditionActiveNow;

  // latido de salud cada 5 min (para el soak test; se descarta si no hay monitor)
  static uint32_t lastHealth = 0;
  uint32_t healthMs = powerSave ? 600000UL : 300000UL;
  if (now - lastHealth > healthMs) {
    lastHealth = now;
    Serial.printf("HEALTH up=%lus heap=%u min=%u rMax=%lums lMax=%lums screen=%s\n",
                  (unsigned long)(now / 1000), ESP.getFreeHeap(), ESP.getMinFreeHeap(),
                  (unsigned long)perfRenderMaxMs, (unsigned long)perfLoopMaxMs, screenName());
    perfRenderMaxMs = 0;
    perfLoopMaxMs = 0;
  }

  // Juego/combate usan intervalos conservadores para que el redibujado no pise
  // el envio DMA del frame anterior; las pantallas estaticas se saltan si no
  // estan "dirty".
  if (now - lastRender >= renderIntervalMs()) {
    lastRender = now;
    uint32_t rt0 = millis();
    render();
    perfRenderLastMs = millis() - rt0;
    if (perfRenderLastMs > perfRenderMaxMs) perfRenderMaxMs = perfRenderLastMs;
    perfRenderCount++;
  }

  maybeLightSleep(millis());
  perfLoopLastMs = millis() - loopStart;
  if (perfLoopLastMs > perfLoopMaxMs) perfLoopMaxMs = perfLoopLastMs;
  lastLoopStart = loopStart;
}

// brillo segun sueno + inactividad (proteccion del AMOLED)
void updateBrightness(uint32_t now) {
  // los eventos visibles despiertan la pantalla solos
  if (pet.evolving() || pet.ceremony || pet.eating() || pet.showHeart()) {
    lastInteract = now;
  }
  uint32_t idle = now - lastInteract;
  // Rest standby uses a fixed moderate brightness immediately, without an
  // initial full-bright interval. Other screens retain normal idle dimming.
  // A short PWR press still turns the display fully off.
  dimStage = pet.sleeping ? 0 : (idle > 300000) ? 2 : (idle > 90000) ? 1 : 0;
  uint8_t target = pet.sleeping ? 60 : (usbPresent() ? 180 : 145);
  if (!pet.sleeping && dimStage == 1) target = 60;
  else if (!pet.sleeping && dimStage == 2) target = 8;
  if (screenOff) target = 0;
  static uint8_t current = 255;
  if (target != current) {
    current = target;
    panel->setBrightness(target);
  }
}

// ---------- consola serie (provision de SD + depuracion) ----------

void handleSerial() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;
  if (sdSerialCommand(line)) return;

  // Browser save backup protocol: SAVEGET -> "SAVE <bytes>" + hex data + DONE;
  // SAVEPUT <bytes> -> OK + raw data -> DONE and reboot. The Pet checksum
  // rejects altered or incomplete snapshots before NVS is changed.
  if (line == "SAVEGET") {
    uint8_t backup[Pet::BACKUP_MAX_BYTES];
    size_t size = pet.exportBackup(backup, sizeof(backup));
    if (!size) { Serial.println("ERR"); return; }
    // Normal game logs must never block when no terminal is open, hence setup
    // uses a zero TX timeout. A backup is requested by a connected browser,
    // so temporarily wait for its complete (hex) response instead of dropping it.
    Serial.setTxTimeoutMs(1500);
    Serial.printf("SAVE %u\n", (unsigned)size);
    Serial.print("SAVEHEX ");
    static const char HEX_CHARS[] = "0123456789ABCDEF";
    for (size_t i = 0; i < size; ++i) { Serial.print(HEX_CHARS[backup[i] >> 4]); Serial.print(HEX_CHARS[backup[i] & 15]); }
    Serial.println();
    Serial.println("DONE");
    Serial.flush();
    Serial.setTxTimeoutMs(0);
    return;
  }
  if (line.startsWith("SAVEPUT ")) {
    uint32_t size = (uint32_t)line.substring(8).toInt();
    if (size == 0 || size > Pet::BACKUP_MAX_BYTES) { Serial.println("ERR"); return; }
    uint8_t backup[Pet::BACKUP_MAX_BYTES];
    Serial.println("OK");
    Serial.setTimeout(6000);
    size_t got = Serial.readBytes(backup, size);
    Serial.setTimeout(1000);
    if (got != size || !pet.importBackup(backup, size)) { Serial.println("ERR"); return; }
    Serial.println("DONE");
    delay(150);
    ESP.restart();
    return;
  }

  if (line == "PERF") {
    Serial.printf("screen=%s render=%lums max=%lums count=%lu skip=%lu loop=%lums loopMax=%lums interval=%u dirty ui=%d card=%d clock=%d help=%d kb=%d menu=%d battle=%d gallery=%d\n",
                  screenName(),
                  (unsigned long)perfRenderLastMs, (unsigned long)perfRenderMaxMs,
                  (unsigned long)perfRenderCount, (unsigned long)perfRenderSkipCount,
                  (unsigned long)perfLoopLastMs, (unsigned long)perfLoopMaxMs,
                  renderIntervalMs(), uiDirty, cardDirty, clockDirty, helpDirty,
                  keyboardDirty, gameMenuDirty, battleDirty, galleryDirty);
    perfRenderMaxMs = 0;
    perfLoopMaxMs = 0;
    Serial.println("DONE");
  } else if (line == "HATCH") {
    pet.eggTap(); pet.eggTap(); pet.eggTap();
    Serial.println("DONE");
  } else if (line.startsWith("SPEC ")) {
    int n = line.substring(5).toInt();
    if (n >= 1 && n <= DEX_COUNT) {
      pet.prevSpeciesId = pet.speciesId;
      pet.speciesId = n;
      Serial.printf("especie #%d %s\n", n, DEX_TBL[n].name);
    }
    Serial.println("DONE");
  } else if (line.startsWith("LVL ")) {
    pet.ageMinutes = (uint32_t)line.substring(4).toInt() * MINUTES_PER_LEVEL;
    Serial.println("DONE");
  } else if (line.startsWith("TIME ")) {
    uint32_t e = (uint32_t)line.substring(5).toInt();
    rtcSetEpoch(e);
    pet.setClock(e);
    Serial.printf("rtc=%u\n", rtcEpoch());
    Serial.println("DONE");
  } else if (line.startsWith("RTCSET ")) {  // solo RTC (simular apagados en pruebas)
    rtcSetEpoch((uint32_t)line.substring(7).toInt());
    Serial.printf("rtc=%u\n", rtcEpoch());
    Serial.println("DONE");
  } else if (line == "TIME") {
    Serial.printf("rtc=%u\n", rtcEpoch());
    Serial.println("DONE");
  } else if (line == "GAL") {
    galleryOpen = !galleryOpen;
    galleryFromNav = false;
    galleryDetail = 0;
    galleryDirty = true;
    if (!galleryOpen) galleryPmd.unload();
    Serial.println("DONE");
  } else if (line == "EGGS") {
    // simula 20 tiradas de huevo (no cambia el estado del juego)
    for (int i = 0; i < 20; i++) {
      int16_t d = pet.pickEggSpecies();
      Serial.printf("%d:%s(r%u) ", d, DEX_TBL[d].name, DEX_TBL[d].rarity);
    }
    Serial.println();
    Serial.println("DONE");
  } else if (line == "SHINY") {  // alterna shiny del actual (pruebas)
    pet.shiny = !pet.shiny;
    Serial.printf("shiny=%d\n", pet.shiny);
    Serial.println("DONE");
  } else if (line.startsWith("NICK ")) {
    pet.rename(line.substring(5).c_str());
    Serial.printf("nick=%s\n", pet.nick);
    Serial.println("DONE");
  } else if (line == "CAREDAY") {  // simula un dia nuevo cuidado (pruebas)
    pet.setClock(pet.lastSeenEpoch + 86400);
    pet.caress();
    Serial.printf("streak=%u bond=%u medals=0x%X\n", pet.streak, pet.bond, pet.medals);
    Serial.println("DONE");
  } else if (line == "BYE") {
    pet.startFarewell();
    Serial.println("DONE");
  } else if (line == "RUN") {
    pet.startRunaway();
    Serial.println("DONE");
  } else if (line == "BEEP") {
    sfxPlay(SFX_HATCH);  // prueba de audio
    Serial.println("DONE");
  } else if (line == "ABANDON") {
    pet.dbgRunawayReady();  // fuerza el estado "lista para escaparse" (test del boton)
    Serial.println("DONE");
  } else if (line == "WIPE") {
    pet.factoryReset();     // borra NVS y reinicia -> partida nueva (eleccion de inicial)
    Serial.println("DONE");
    delay(100);
    ESP.restart();
  } else if (line == "REG") {
    Serial.printf("pokedex %u/%u:", pet.registeredCount(), DEX_COUNT);
    for (int i = 1; i <= DEX_COUNT; i++)
      if (pet.isRegistered(i)) Serial.printf(" %d", i);
    Serial.println();
    Serial.println("DONE");
#ifdef TAMAPOKE_LOCAL_TEST
  } else if (line.startsWith("SHOPCOINS ")) {
    String amount = line.substring(10);
    bool digits = amount.length() > 0;
    for (unsigned i = 0; i < amount.length(); ++i)
      if (!isDigit(amount[i])) digits = false;
    if (!digits || amount.length() > 5 || amount.toInt() > SHOP_MAX_COINS) Serial.println("ERR");
    else {
      pet.addTestCoins((uint16_t)amount.toInt());
      Serial.printf("coins=%u\n", pet.coins);
      Serial.println("DONE");
    }
  } else if (line == "BERRYFILES") {
    int valid = 0;
    for (int i = 0; i < BERRY_COUNT; ++i) {
      char path[32];
      snprintf(path, sizeof(path), "/%s.rgb565", BERRY_NAMES[i]);
      File f = SD_MMC.open(path, FILE_READ);
      uint8_t header[6] = {};
      bool ok = f && f.size() == 6 + 48 * 48 * 2 &&
                f.read(header, sizeof(header)) == sizeof(header) &&
                memcmp(header, "TPBR\x30\x30", sizeof(header)) == 0;
      if (f) f.close();
      if (ok) valid++;
      else Serial.printf("missing berry: %s\n", BERRY_NAMES[i]);
    }
    Serial.printf("berryfiles=%d/%d\n", valid, BERRY_COUNT);
    Serial.println("DONE");
  } else if (line.startsWith("TESTMON ")) {
    int split = line.indexOf(' ', 8);
    int n = line.substring(8, split < 0 ? line.length() : split).toInt();
    int shinyFlag = split < 0 ? 0 : line.substring(split + 1).toInt();
    if (n >= 1 && n <= DEX_COUNT) {
      pet.prevSpeciesId = pet.speciesId;
      pet.speciesId = n;
      pet.shiny = shinyFlag != 0;
      pet.sleeping = false;
      pet.ceremony = CER_NONE;
      markUiDirty();
      Serial.printf("testmon #%d %s shiny=%d\n", n, DEX_TBL[n].name, pet.shiny);
    }
    Serial.println("DONE");
  } else if (line.startsWith("TESTEVO ")) {
    int split = line.indexOf(' ', 8);
    int source = line.substring(8, split < 0 ? line.length() : split).toInt();
    int target = split < 0 ? 0 : line.substring(split + 1).toInt();
    if (source >= 1 && source <= DEX_COUNT) {
      pet.speciesId = source;
      pet.prevSpeciesId = -1;
      pet.sleeping = false;
      pet.ceremony = CER_NONE;
      pet.resetEvolutionDeferral();
      pet.careMistakes = 0;
      uint8_t requiredLevel = pet.evolutionRequiredLevelFor(target);
      pet.ageMinutes = (uint32_t)(requiredLevel > 0 ? requiredLevel - 1 : 0) * MINUTES_PER_LEVEL;
      pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;
      pet.bond = 60;
      pet.trAtk = pet.trDef = pet.trSpe = 0;
      uint32_t testEpoch = 1767225600UL + 12UL * 3600UL;
      if (target == 197) testEpoch += 9UL * 3600UL;
      pet.setClock(testEpoch);
      if (source == 236) {
        if (target == 106) pet.trAtk = 80;
        else if (target == 107) pet.trDef = 80;
        else pet.trAtk = pet.trDef = 40;
      }
      markUiDirty();
      Serial.printf("testevo #%d -> #%d level=%u bond=%u\n", source, target,
                    pet.level(), pet.bond);
    }
    Serial.println("DONE");
  } else if (line == "CAUGHT") {
    Serial.printf("caught %u/%u:", pet.caughtCount(), DEX_COUNT);
    for (int i = 1; i <= DEX_COUNT; i++)
      if (pet.isCaught(i)) Serial.printf(" %d", i);
    Serial.println();
    Serial.println("DONE");
  } else if (line.startsWith("CAUGHT ")) {
    int n = line.substring(7).toInt();
    if (n < 1 || n > DEX_COUNT) n = pet.speciesId;
    if (n >= 1 && n <= DEX_COUNT) {
      pet.registerCaught((int16_t)n);
      Serial.printf("caught #%d %s\n", n, DEX_TBL[n].name);
    }
    Serial.println("DONE");
  } else if (line.startsWith("BATTLE ")) {
    int split = line.indexOf(' ', 7);
    int n = line.substring(7, split < 0 ? line.length() : split).toInt();
    int8_t shinyOverride = -1;
    if (split >= 0) shinyOverride = line.substring(split + 1).toInt() ? 1 : 0;
    startBattleWith((int16_t)n, pet.level(), shinyOverride);
    Serial.printf("battle #%d %s shiny=%d caught=%d\n", battleDex,
                  (battleDex >= 1 && battleDex <= DEX_COUNT) ? DEX_TBL[battleDex].name : "?",
                  battleShiny, pet.isCaught(battleDex));
    Serial.println("DONE");
  } else if (line == "BATTLE") {
    startBattle();
    Serial.printf("battle #%d %s caught=%d\n", battleDex,
                  (battleDex >= 1 && battleDex <= DEX_COUNT) ? DEX_TBL[battleDex].name : "?",
                  pet.isCaught(battleDex));
    Serial.println("DONE");
#endif
  } else if (line == "SAVEINFO") {
    Serial.printf("fw=%s save=%s createdBoot=%d spec=%d level=%u egg=%d starter=%d age=%lu\n",
                  FW_VERSION, pet.saveLoadedFromNvs ? "loaded" : "created",
                  pet.saveCreatedThisBoot, pet.speciesId, pet.level(), pet.isEgg(),
                  pet.awaitingStarter(), (unsigned long)pet.ageMinutes);
    Serial.printf("battle wins=%u losses=%u streak=%u best=%u nick=%s\n",
                  pet.battleWins, pet.battleLosses, pet.battleStreak,
                  pet.bestBattleStreak, pet.nick);
    Serial.printf("records ball=%u catch=%u memo=%u sack=%u\n",
                  pet.gameHi, pet.catchHi, pet.memoHi, pet.strHi);
    Serial.println("DONE");
  } else if (line == "HEALTH") {
    Serial.printf("up=%lus heap=%u min=%u sd=%d mon=%d\n",
                  (unsigned long)(millis() / 1000), ESP.getFreeHeap(),
                  ESP.getMinFreeHeap(), sdReady, pmd.loaded || mon.loaded);
    Serial.println("DONE");
  } else if (line == "STATS") {
    Serial.printf("spec=%d nv=%u com=%u fel=%u ene=%u lim=%u desc=%u sd=%d mon=%d bat=%d usb=%d rtc=%u\n",
                  pet.speciesId, pet.level(), pet.fullness, pet.joy, pet.energy,
                  pet.hygiene, pet.careMistakes, sdReady, mon.loaded,
                  batPercent(), usbPresent(), rtcEpoch());
    Serial.printf("peso=%u fue=%u def=%u vel=%u genes=%u/%u/%u tr=%u/%u/%u baya=%d\n",
                  pet.weight, pet.atkStat(), pet.defStat(), pet.speStat(),
                  pet.geneAtk, pet.geneDef, pet.geneSpe,
                  pet.trAtk, pet.trDef, pet.trSpe, pet.berryKnown);
    Serial.printf("shiny=%d streak=%u/%u bond=%u medals=0x%X(%u) nick=%s\n",
                  pet.shiny, pet.streak, pet.bestStreak, pet.bond, pet.medals,
                  pet.totalMedals, pet.nick);
    Serial.printf("steps=%lu/%lu trail=%u shinyLuck=%u/4096 catchBonus=%u\n",
                  (unsigned long)pet.stepsToday, (unsigned long)pet.stepsTotal,
                  pet.stepTrailRank(), pet.stepShinyChancePer4096(), pet.stepCatchBonus());
    Serial.println("DONE");
  } else if (line == "IMU") {
    Serial.printf("imu=%d addr=0x%02X mag=%.2f gyro=%.0f rawPed=%lu softPed=%lu phase=%u hour=%d\n",
                  imuOk(), imuAddr(), imuLastMagG(), imuLastGyroDps(),
                  (unsigned long)imuPedometer(), (unsigned long)imuSoftwarePedometer(),
                  currentDayPhase(), sceneHour());
    Serial.println("DONE");
  } else if (line == "SHAKE") {
    bool okShake = pet.applyShake();
    Serial.printf("shake=%d joy=%u\n", okShake, pet.joy);
    Serial.println("DONE");
  } else if (line.startsWith("WALK ")) {
    uint16_t n = (uint16_t)line.substring(5).toInt();
    uint8_t gained = pet.applyWalk(n, rtcEpoch());
    Serial.printf("walk=%u today=%lu total=%lu joy=%u bond=%u\n", gained,
                  (unsigned long)pet.stepsToday, (unsigned long)pet.stepsTotal,
                  pet.joy, pet.bond);
    Serial.println("DONE");
  } else if (line == "STEPS") {
    Serial.printf("steps today=%lu total=%lu rank=%u shiny=%u/4096 catch+%u usb=%d imu=%d raw=%lu soft=%lu\n",
                  (unsigned long)pet.stepsToday, (unsigned long)pet.stepsTotal,
                  pet.stepTrailRank(), pet.stepShinyChancePer4096(), pet.stepCatchBonus(),
                  usbPresent(), imuOk(), (unsigned long)imuPedometer(),
                  (unsigned long)imuSoftwarePedometer());
    Serial.println("DONE");
  }
}

// ---------- entrada tactil ----------

bool inPetZone(int16_t x, int16_t y) {
  return x > 110 && x < 356 && y > 95 && y < 310;
}

bool inProfilePetPortrait(int16_t x, int16_t y) {
  int dx = x - CX, dy = y - 206;
  return dx * dx + dy * dy <= 76 * 76;
}

// el toque se resuelve al LEVANTAR el dedo para distinguir tap de deslizar
void handleTouch() {
  static uint32_t lastPoll = 0;
  uint32_t now = millis();
  if (deadlineActive(now, ignoreTouchUntil)) {
    gTouchIrq = false;
    wasPressed = false;
    return;
  }
  if (now - lastPoll < (powerSave && screenOff ? 80UL : 20UL)) return;  // 50 Hz activo; menos si pantalla apagada
  lastPoll = millis();
  // solo tocamos el bus si el chip aviso por INT o si el dedo sigue abajo (hay
  // que detectar el levantamiento). Leer el CST9217 dormido se colgaba ~1s y
  // congelaba el loop entero; SensorLib no respeta el timeout de Wire.
  if (!gTouchIrq && !wasPressed) return;
  gTouchIrq = false;
  int16_t x, y;
  bool pressed = touch.getPoint(&x, &y, 1) > 0;
  if (pressed && bottomPanelVisible && !screenOff) bottomPanelLastTouch = now;

  // Pantalla apagada por PWR: no despertar por cualquier roce accidental.
  // PWR corto sigue despertando al instante; touch requiere mantener pulsado.
  if (screenOff) {
    if (pressed && !wasPressed) {
      tX0 = tXl = x;
      tY0 = tYl = y;
      tStart = now;
      holdFired = false;
      wasPressed = true;
    } else if (pressed) {
      tXl = x;
      tYl = y;
      if (!holdFired && now - tStart >= 700UL &&
          abs(tXl - tX0) < 42 && abs(tYl - tY0) < 42) {
        screenOff = false;
        dimStage = 0;
        lastInteract = now;
        holdFired = true;
        swallowGesture = true;
        markUiDirty();
        lockTouchBrief(320);
        sfxPlay(SFX_TAP);
      }
    } else {
      wasPressed = false;
      holdFired = false;
    }
    return;
  }

  // saco de entrenamiento: cada toque cuenta al instante (aporrear rapido)
  if (sackOpen) {
    if (pressed && !wasPressed) {
      lastInteract = millis();
      if (y < 72) sackOpen = false;  // tocar arriba = abandonar
      else sackTap();
    }
    wasPressed = pressed;
    return;
  }

  if (pressed && !wasPressed) {  // empieza el gesto
    if (navOpen) { navDragScroll = navScroll; navDragged = false; }
    if (contestOpen && contestRound.phase == CONTEST_LOG) {
      contestLogDragScroll = contestLogScroll; contestLogDragged = false;
    }
    if ((profileOpen && profilePage == 3) || (cardOpen && cardPage == 4)) {
      moveDragScroll = moveListScroll; moveDragged = false;
    }
    if (inventoryOpen) { inventoryDragScroll = inventoryScroll; inventoryDragged = false; }
    if (berriesOpen) { berriesDragScroll = berriesScroll; berriesDragged = false; }
    if (cookOpen) { cookDragScroll = cookScroll; cookDragged = false; }
    tX0 = tXl = x;
    tY0 = tYl = y;
    tStart = millis();
    holdFired = false;
    swallowGesture = (dimStage > 0) || screenOff;  // si estaba a oscuras, solo despierta
    screenOff = false;
    lastInteract = millis();
    if (!swallowGesture && gameOpen && gameMode == 0) {
      gameTap(x, y);         // ball: cuenta al tocar, no al soltar
      swallowGesture = true; // evita doble tap al levantar el dedo
    } else if (!swallowGesture && gameOpen && gameMode == 1) {
      guessTap(x, y);        // one answer per press
      swallowGesture = true; // evita doble tap al levantar el dedo
    }
  } else if (pressed) {  // sigue apoyado
    tXl = x;
    tYl = y;
    if (navOpen && !swallowGesture && tY0 >= NAV_TOP && tY0 < NAV_BOTTOM &&
        abs(tYl - tY0) > 10 && abs(tXl - tX0) < 100) {
      navDragged = true;
      int scroll = constrain((int)navDragScroll + tY0 - tYl, 0, NAV_MAX_SCROLL);
      if (scroll != navScroll) { navScroll = scroll; navDirty = true; }
    }
    if (contestOpen && contestRound.phase == CONTEST_LOG && !swallowGesture &&
        tY0 >= CONTEST_LOG_TOP && tY0 < CONTEST_LOG_BOTTOM &&
        abs(tYl - tY0) > 10 && abs(tYl - tY0) > abs(tXl - tX0)) {
      contestLogDragged = true;
      int scroll = constrain((int)contestLogDragScroll + tY0 - tYl,
                             0, contestLogMaxScroll(contestRound));
      if (scroll != contestLogScroll) { contestLogScroll = scroll; navDirty = true; }
    }
    if (((profileOpen && profilePage == 3) || (cardOpen && cardPage == 4)) &&
        moveModalChoice < 0 && moveReplaceSlot < 0 && !swallowGesture &&
        tY0 >= MOVE_LIST_TOP && tY0 < MOVE_LIST_BOTTOM &&
        moveDetailSlot < 0 && abs(tYl - tY0) > 10 && abs(tYl - tY0) > abs(tXl - tX0)) {
      moveDragged = true;
      int scroll = constrain((int)moveDragScroll + tY0 - tYl, 0, moveListMaxScroll(moveChoiceCount));
      if (scroll != moveListScroll) { moveListScroll = scroll; cardDirty = true; }
    }
    if (inventoryOpen && !swallowGesture && tY0 >= INVENTORY_TOP && tY0 < INVENTORY_BOTTOM &&
        abs(tYl - tY0) > 10 && abs(tYl - tY0) > abs(tXl - tX0)) {
      inventoryDragged = true;
      int maxScroll = inventoryMaxScroll();
      int scroll = constrain((int)inventoryDragScroll + tY0 - tYl, 0, maxScroll);
      if (scroll != inventoryScroll) { inventoryScroll = scroll; navDirty = true; }
    }
    if (berriesOpen && selectedFeedBerry < 0 && !swallowGesture &&
        tY0 >= INVENTORY_TOP && tY0 < INVENTORY_BOTTOM &&
        abs(tYl - tY0) > 10 && abs(tYl - tY0) > abs(tXl - tX0)) {
      berriesDragged = true;
      uint8_t ids[BERRY_COUNT];
      int maxScroll = berryMaxScroll(ownedBerryIds(pet.berryCounts, ids),
                                      INVENTORY_BOTTOM - INVENTORY_TOP,
                                      INVENTORY_ROW_STEP, INVENTORY_TILE_H);
      int scroll = constrain((int)berriesDragScroll + tY0 - tYl, 0, maxScroll);
      if (scroll != berriesScroll) { berriesScroll = scroll; navDirty = true; }
    }
    if (cookOpen && selectedCookRecipe < 0 && !swallowGesture &&
        tY0 >= COOK_GRID_TOP && tY0 < COOK_GRID_BOTTOM &&
        abs(tYl - tY0) > 10 && abs(tYl - tY0) > abs(tXl - tX0)) {
      cookDragged = true;
      int scroll = constrain((int)cookDragScroll + tY0 - tYl, 0, COOK_GRID_MAX_SCROLL);
      if (scroll != cookScroll) { cookScroll = scroll; navDirty = true; }
    }
    // pulsacion larga sin moverse sobre el bicho -> dialogo de soltar
    if (!holdFired && !swallowGesture && !galleryOpen && !cardOpen && !profileOpen &&
        !berriesOpen && !cookOpen && !kbOpen && !clockOpen && !helpOpen &&
        millis() - tStart > 3000 &&
        abs(tXl - tX0) < 30 && abs(tYl - tY0) < 30 && inPetZone(tX0, tY0) &&
        !pet.isEgg() && !confirmUntil && !pet.ceremony) {
      confirmUntil = millis() + 10000;
      holdFired = true;
    }
  } else if (wasPressed) {  // levanta el dedo: resolver gesto
    lastInteract = millis();
    int dx = tXl - tX0, dy = tYl - tY0;
    uint32_t dt = millis() - tStart;
    // Also catch fast flicks that produced no intermediate pressed sample.
    if (navOpen && !swallowGesture && tY0 >= NAV_TOP && tY0 < NAV_BOTTOM &&
        abs(dy) > 10 && abs(dx) < 100) {
      navDragged = true;
      int scroll = constrain((int)navDragScroll - dy, 0, NAV_MAX_SCROLL);
      if (scroll != navScroll) { navScroll = scroll; navDirty = true; }
    }
    if (contestOpen && contestRound.phase == CONTEST_LOG && !swallowGesture &&
        tY0 >= CONTEST_LOG_TOP && tY0 < CONTEST_LOG_BOTTOM &&
        abs(dy) > 10 && abs(dy) > abs(dx)) {
      contestLogDragged = true;
      int scroll = constrain((int)contestLogDragScroll - dy,
                             0, contestLogMaxScroll(contestRound));
      if (scroll != contestLogScroll) { contestLogScroll = scroll; navDirty = true; }
    }
    if (((profileOpen && profilePage == 3) || (cardOpen && cardPage == 4)) &&
        moveModalChoice < 0 && moveReplaceSlot < 0 && !swallowGesture &&
        tY0 >= MOVE_LIST_TOP && tY0 < MOVE_LIST_BOTTOM &&
        moveDetailSlot < 0 && abs(dy) > 10 && abs(dy) > abs(dx)) {
      moveDragged = true;
      int scroll = constrain((int)moveDragScroll - dy, 0, moveListMaxScroll(moveChoiceCount));
      if (scroll != moveListScroll) { moveListScroll = scroll; cardDirty = true; }
    }
    if (inventoryOpen && !swallowGesture && tY0 >= INVENTORY_TOP && tY0 < INVENTORY_BOTTOM &&
        abs(dy) > 10 && abs(dy) > abs(dx)) {
      inventoryDragged = true;
      int maxScroll = inventoryMaxScroll();
      int scroll = constrain((int)inventoryDragScroll - dy, 0, maxScroll);
      if (scroll != inventoryScroll) { inventoryScroll = scroll; navDirty = true; }
    }
    if (berriesOpen && selectedFeedBerry < 0 && !swallowGesture &&
        tY0 >= INVENTORY_TOP && tY0 < INVENTORY_BOTTOM &&
        abs(dy) > 10 && abs(dy) > abs(dx)) {
      berriesDragged = true;
      uint8_t ids[BERRY_COUNT];
      int maxScroll = berryMaxScroll(ownedBerryIds(pet.berryCounts, ids),
                                      INVENTORY_BOTTOM - INVENTORY_TOP,
                                      INVENTORY_ROW_STEP, INVENTORY_TILE_H);
      int scroll = constrain((int)berriesDragScroll - dy, 0, maxScroll);
      if (scroll != berriesScroll) { berriesScroll = scroll; navDirty = true; }
    }
    if (cookOpen && selectedCookRecipe < 0 && !swallowGesture &&
        tY0 >= COOK_GRID_TOP && tY0 < COOK_GRID_BOTTOM &&
        abs(dy) > 10 && abs(dy) > abs(dx)) {
      cookDragged = true;
      int scroll = constrain((int)cookDragScroll - dy, 0, COOK_GRID_MAX_SCROLL);
      if (scroll != cookScroll) { cookScroll = scroll; navDirty = true; }
    }
    if (!holdFired && !swallowGesture && !(navOpen && navDragged) &&
        !(inventoryOpen && inventoryDragged) && !(berriesOpen && berriesDragged) &&
        !(cookOpen && cookDragged) && !moveDragged && !contestLogDragged) {
      if (abs(dx) > 80 && abs(dy) < 70 && dt < 1200) onSwipe(dx > 0 ? 1 : -1, tX0, tXl);
      else if (abs(dy) > 80 && abs(dx) < 70 && dt < 800) onSwipeV(dy > 0 ? 1 : -1, tY0);
      else if (dt < 1500 && abs(dx) < 40 && abs(dy) < 40) onTap(tX0, tY0);
    }
  }
  wasPressed = pressed;
}

// deslizar vertical: abre/cierra la ficha del bicho
void openClock();  // prototipo
int16_t boxDexAt(uint16_t index);
uint8_t boxPageCount();
int sceneHour();
uint8_t currentDayPhase();
StrId dayPhaseTextId(uint8_t phase);
bool mainScreenReadyForShake();
void maybeOfferMorning(uint32_t now);
uint32_t pmdActTotalMs(const PmdAct &a);
void startRpsGame();
void startRecallGame();
void rpsTap(int16_t x, int16_t y);
void recallTap(int16_t x, int16_t y);
void expeditionCardTap(int16_t x, int16_t y);
uint32_t expeditionNowEpoch();
bool expeditionHudVisible();
bool inExpeditionHudHit(int16_t x, int16_t y);
void openExpeditionCard();
void drawExpeditionHud();
bool inStepsHudHit(int16_t x, int16_t y);
void openStepsCard();
void drawStepsHud();

void onSwipeV(int dir, int16_t startY) {
  if (moveModalChoice >= 0 || moveReplaceSlot >= 0 || moveDetailSlot >= 0) return;
  if (contestOpen) return;
  if (cookOpen) return; // category pages use horizontal swipes
  if ((profileOpen && profilePage == 1) || (cardOpen && cardPage == 5)) {
    uint8_t next = dir < 0 ? VISIBLE_MEDALS - 4 : 0;
    if (next != medalScroll) {
      medalScroll = next;
      cardDirty = true;
      sfxPlay(SFX_MENU);
    }
    return;
  }
  if (profileOpen) return;
  if (helpOpen) { helpOpen = false; clockOpen = true; clockDirty = true; lockTouchBrief(); sfxPlay(SFX_TAP); return; }
  if (pet.awaitingStarter()) return;  // bloqueado durante la eleccion de inicial
  if (wildPromptUntil && deadlineActive(millis(), wildPromptUntil)) return;
  if (wildPromptUntil) wildPromptUntil = 0;
  if (gameMenuOpen || navOpen || shopOpen || gatherOpen || gatherJourneyOpen || gatherRewardsOpen || inventoryOpen || berriesOpen || cookOpen || daycareOpen || daycareOfferOpen) return;
  if (gameOpen || galleryOpen || kbOpen || sackOpen || battleOpen || pet.ceremony) return;
  if (clockOpen) { clockOpen = false; markUiDirty(); lockTouchBrief(); sfxPlay(SFX_TAP); return; }
  if (cardOpen) {
    if (dir < 0) { cardOpen = false; expeditionTrainChoiceOpen = false; markUiDirty(); lockTouchBrief(); sfxPlay(SFX_TAP); }  // arriba cierra la ficha
    return;
  }
  if (pet.sleeping && !pet.isEgg() && !pet.ceremony) return;
  // The lower panel has its own gestures. Swipes elsewhere retain their
  // original behavior (up = profile, down = clock/settings).
  if (!pet.isEgg() && !confirmUntil && !feedMenuUntil && !choiceKind) {
    if (dir < 0 && !bottomPanelVisible && startY >= 380) {
      bottomPanelVisible = true;
      bottomPanelLastTouch = millis();
      lockTouchBrief();
      sfxPlay(SFX_MENU);
      return;
    }
    if (dir > 0 && bottomPanelVisible && startY >= 312) {
      bottomPanelVisible = false;
      lockTouchBrief();
      sfxPlay(SFX_TAP);
      return;
    }
  }
  if (dir > 0) {                    // deslizar abajo: ajustar hora
    if (!confirmUntil && !feedMenuUntil) openClock();
  } else if (!pet.isEgg() && !confirmUntil && !feedMenuUntil) {
    cardOpen = true;                // deslizar arriba: ficha
    cardPage = 0;
    cardDirty = true;
    lockTouchBrief();
    sfxPlay(SFX_MENU);
  }
}

// deslizar: dir +1 = hacia la derecha
void onSwipe(int dir, int16_t startX, int16_t endX) {
  if (moveModalChoice >= 0 || moveReplaceSlot >= 0 || moveDetailSlot >= 0) return;
  if (contestOpen) return;
  if (berriesOpen) {
    if (selectedFeedBerry < 0 && dir < 0 && startX >= 300) {
      openCookFromBerries();
      lockTouchBrief(); sfxPlay(SFX_MENU);
    }
    return;
  }
  if (cookOpen) {
    if (selectedCookRecipe >= 0) return;
    if (dir < 0 && startX >= 300 && cookGridPage + 1 < COOK_GRID_PAGE_COUNT) {
      ++cookGridPage; cookScroll = 0;
      loadCookRecipeImages(); navDirty = true;
      lockTouchBrief(); sfxPlay(SFX_MENU);
    } else if (dir > 0 && startX <= 166) {
      if (cookGridPage > 0) {
        --cookGridPage; cookScroll = 0;
        loadCookRecipeImages(); navDirty = true;
      }
      else if (cookFromBerries) returnCookToBerries();
      else return;
      lockTouchBrief(); sfxPlay(SFX_TAP);
    }
    return;
  }
  if (inventoryOpen) {
    uint8_t category = inventoryCategoryAfterSwipe(inventoryCategory, dir, startX);
    if (category != inventoryCategory) {
      inventoryCategory = category;
      inventoryScroll = 0;
      navDirty = true;
      lockTouchBrief();
      sfxPlay(SFX_MENU);
    }
    return;
  }
  if (helpOpen) {
    if (dir < 0 && helpPage + 1 < HELP_PAGE_COUNT) { helpPage++; helpDirty = true; }
    else if (dir > 0 && helpPage > 0) { helpPage--; helpDirty = true; }
    sfxPlay(SFX_MENU);
    return;
  }
  if (pet.awaitingStarter()) return;  // bloqueado durante la eleccion de inicial
  if (wildPromptUntil && deadlineActive(millis(), wildPromptUntil)) return;
  if (wildPromptUntil) wildPromptUntil = 0;
  if (gameMenuOpen || navOpen || shopOpen || gatherOpen || gatherJourneyOpen || gatherRewardsOpen || berriesOpen || cookOpen || daycareOpen || daycareOfferOpen) return;
  if (gameOpen || kbOpen || clockOpen || battleOpen) return;
  if (profileOpen) {
    if (dir < 0 && startX >= 300 && profilePage < 3) {
      profilePage++;
      if (profilePage == 1) medalScroll = 0;
      if (profilePage == 3) { moveCachedSpecies = -1; refreshMoveCard(); }
      lockTouchBrief();
      sfxPlay(SFX_MENU);
    } else if (dir > 0) {
      if (profilePage > 0) profilePage--;
      else { profileOpen = false; markUiDirty(); }
      lockTouchBrief();
      sfxPlay(SFX_TAP);
    }
    return;
  }
  if (cardOpen) {  // dentro de la ficha: cambiar paginas
    int p = (int)cardPage + (dir > 0 ? -1 : 1);  // izquierda avanza
    uint8_t old = cardPage;
    cardPage = p < 0 ? 0 : (p >= CARD_COUNT ? CARD_COUNT - 1 : p);
    if (cardPage != old) {
      if (cardPage == 5) medalScroll = 0;
      if (cardPage == 4) { moveCachedSpecies = -1; refreshMoveCard(); }
      expeditionTrainChoiceOpen = false; cardDirty = true; sfxPlay(SFX_MENU);
    }
    return;
  }
  if (pet.sleeping && !pet.isEgg() && !pet.ceremony) return;
  // A left swipe beginning on the right side opens the Pokemon profile.
  // The touch controller may not report the extreme edge of the round display;
  // the swipe distance is already checked in handleTouch().
  if (!galleryOpen && dir < 0 && startX >= 300) {
    if (!pet.isEgg() && !pet.ceremony && !confirmUntil && !feedMenuUntil &&
        !choiceKind && !bathUntil && !pet.evolving()) {
      profilePage = 0;
      medalScroll = 0;
      profileOpen = true;
      lockTouchBrief();
      sfxPlay(SFX_MENU);
    }
    return;
  }
  if (!galleryOpen && dir > 0 && startX <= 90 && endX >= 180) {
    // Left-edge swipe opens navigation; the Pokeball button opens Play.
    if (!pet.isEgg() && !pet.sleeping && !pet.ceremony &&
        !confirmUntil && !feedMenuUntil && !choiceKind && !bathUntil && !pet.evolving()) {
      navOpen = true;
      navScroll = 0;
      navDirty = true;
      lockTouchBrief();
      sfxPlay(SFX_MENU);
    }
    return;
  }
  if (!galleryOpen) return;  // other main-screen horizontal swipes do nothing
  if (galleryDetail) {  // en detalle: volver a la rejilla
    galleryDetail = 0;
    galleryPmd.unload();
    galleryDirty = true;
    lockTouchBrief();
    return;
  }
  int np = galleryPage - dir;  // deslizar a la izquierda avanza pagina
  int maxPage = galleryPageCount() - 1;
  if (np < 0) {                // retroceder desde la primera = salir
    galleryOpen = false;
    galleryPmd.unload();
    if (galleryFromNav) { galleryFromNav = false; navOpen = true; navDirty = true; }
    else markUiDirty();
    lockTouchBrief();
    sfxPlay(SFX_TAP);
    return;
  }
  if (np > maxPage) np = maxPage;
  if (np != galleryPage) {
    galleryPage = np;
    galleryDirty = true;
    sfxPlay(SFX_MENU);
  }
}

struct GameMenuTile {
  int16_t x, y, w, h;
  uint8_t game;
};

static const GameMenuTile GAME_MENU_TILES[4] = {
  { 88, 100, 290, 54, 1 },  // Guess
  { 88, 176, 290, 54, 2 },  // Recall
  { 88, 252, 290, 54, 3 },  // RPS
  { 88, 328, 290, 54, 4 },  // Type
};

int8_t gameMenuHit(int16_t x, int16_t y) {
  for (uint8_t i = 0; i < 4; i++) {
    const GameMenuTile &t = GAME_MENU_TILES[i];
    if (x >= t.x && x <= t.x + t.w && y >= t.y && y <= t.y + t.h) return i;
  }
  return -1;
}

void startGameMenuChoice(uint8_t idx) {
  switch (GAME_MENU_TILES[idx].game) {
    case 1: startGuessGame(); break;
    case 2: startRecallGame(); break;
    case 3: startRpsGame(); break;
    case 4: startTypeGame(); break;
  }
}

void onTap(int16_t x, int16_t y) {
  if (contestOpen) {
    if (contestSelectedMove >= 0) {
      int8_t action = contestModalActionAt(x, y);
      if (action >= 2 && action <= 4) {
        // Judge choice is recorded only as a touch target; bonuses come later.
        if (playContestRound(pet.knownMoves[contestSelectedMove], action - 2)) {
          contestSelectedMove = -1;
          contestLogScroll = 0;
          navDirty = true; sfxPlay(SFX_MENU);
        } else sfxPlay(SFX_DENY);
      } else if (action == 1) {
        contestSelectedMove = -1;
        navDirty = true; sfxPlay(SFX_TAP);
      } else return; // modal blocks the underlying page
    } else if (contestRound.phase == CONTEST_CATEGORY) {
      int8_t selected = contestCategoryAt(x, y);
      if (selected >= 0 && contestReady && contestRound.selectCategory(selected + 1)) {
        navDirty = true; sfxPlay(SFX_MENU);
      } else if (selected < 0 && x >= 168 && x < 298 && y >= 405 && y < 445) {
        contestOpen = false; contestReady = false; contestRound.reset();
        navOpen = true; navDirty = true; sfxPlay(SFX_TAP);
      } else return;
    } else if (contestRound.phase == CONTEST_LOG) {
      if (contestActionAt(x, y) &&
          (contestRound.revealNext() || contestRound.advance())) {
        contestLogScroll = contestRound.phase == CONTEST_LOG ?
            contestLogMaxScroll(contestRound) : 0;
        navDirty = true; sfxPlay(SFX_MENU);
      } else return;
    } else if (contestRound.phase == CONTEST_RESULTS) {
      if (contestActionAt(x, y)) {
        contestOpen = false; contestReady = false;
        contestRound.reset(); contestLogScroll = 0;
        navDirty = true; markUiDirty(); sfxPlay(SFX_TAP);
      } else return;
    } else {
      int8_t move = contestMoveAt(x, y);
      MoveInfo info;
      if (contestReady && move >= 0 && pet.knownMoves[move] &&
          getMoveInfo(pet.knownMoves[move], info)) {
        contestSelectedMove = move; navDirty = true; sfxPlay(SFX_MENU);
      } else if (move < 0) {
        contestOpen = false; contestReady = false; contestRound.reset();
        contestLogScroll = 0; navOpen = true; navDirty = true; sfxPlay(SFX_TAP);
      } else return; // empty slot or missing SD data, never show a fake move
    }
    lockTouchBrief();
    return;
  }
  // Serial.printf("TOUCH %d %d\n", x, y);  // diagnostico (silenciado: satura el log)
  if (pet.awaitingStarter()) {  // primera partida: region y despues inicial
    if (starterRegion == 0xFF) {
      for (uint8_t i = 0; i < 3; i++) {
        int ry = STARTER_ROW_Y + i * (STARTER_ROW_H + STARTER_ROW_GAP);
        if (x >= 70 && x <= 396 && y >= ry && y <= ry + STARTER_ROW_H) {
          starterRegion = i;
          starterDirty = true;
          lockTouchBrief();
          sfxPlay(SFX_TAP);
          break;
        }
      }
      return;
    }
    for (int i = 0; i < 3; i++) {
      int ry = STARTER_ROW_Y + i * (STARTER_ROW_H + STARTER_ROW_GAP);
      if (x >= 70 && x <= 396 && y >= ry && y <= ry + STARTER_ROW_H) {
        pet.chooseStarter(STARTER_DEX[starterRegion][i]);
        starterRegion = 0xFF;
        markUiDirty();
        lockTouchBrief();
        sfxPlay(SFX_TAP);
        break;
      }
    }
    return;
  }
  if (galleryOpen) {
    galleryTap(x, y);
    return;
  }
  if (kbOpen) {
    keyboardTap(x, y);
    return;
  }
  if (helpOpen) {
    helpTap(x, y);
    return;
  }
  if (clockOpen) {
    clockTap(x, y);
    return;
  }
  if (pet.ceremony) return;  // durante la despedida no hay botones
  // Standby is exited by a tap; it must not accidentally trigger a main-screen button.
  if (pet.sleeping && !profileOpen && !cardOpen && !navOpen && !daycareOpen &&
      !daycareOfferOpen && !gameMenuOpen && !shopOpen && !gatherOpen && !inventoryOpen && !berriesOpen && !cookOpen) {
    pet.toggleLight();
    if (sleepScenePixels) { free(sleepScenePixels); sleepScenePixels = nullptr; }
    sleepSceneTried = false;
    markUiDirty();
    lockTouchBrief();
    sfxPlay(SFX_TAP);
    return;
  }
  if (profileOpen) {
    if (profilePage == 3 && (moveModalChoice >= 0 || moveReplaceSlot >= 0 || moveDetailSlot >= 0)) {
      moveCardTap(x, y); return;
    }
    if (x >= 168 && x < 298 && y >= 405 && y < 445) {
      profileOpen = false;
      profilePage = 0;
      moveModalChoice = moveSelectedChoice = moveReplaceSlot = moveDetailSlot = -1;
      markUiDirty();
      lockTouchBrief();
      sfxPlay(SFX_TAP);
    } else if (profilePage == 0 && y >= 32 && y <= 92 && x >= 70 && x <= 396) {
      openKeyboard();
    } else if (profilePage == 3) {
      moveCardTap(x, y);
    }
    return;
  }
  if (cardOpen) {
    if (cardPage == 4 && (moveModalChoice >= 0 || moveReplaceSlot >= 0 || moveDetailSlot >= 0)) {
      moveCardTap(x, y); return;
    }
    if (cardPage == 0 && inProfilePetPortrait(x, y)) {
      speciesChirpPlay(pet.speciesId, true);
    }
    else if (cardPage == 0 && y < 84) openKeyboard();  // tocar el nombre = renombrar
    else if (cardPage == 0 && y >= 366 && y <= 398) {
      uint8_t count = pet.unlockedCollectionFrameCount();
      uint8_t next = pet.collectionFrame;
      if (x >= 62 && x <= 146) next = pet.collectionFrame == 0 ? count - 1 : pet.collectionFrame - 1;
      else if (x >= 320 && x <= 404) next = (uint8_t)((pet.collectionFrame + 1) % count);
      else return;
      if (pet.setCollectionFrame(next)) {
        cardDirty = true;
        sfxPlay(SFX_MENU);
        lockTouchBrief();
      }
    }
    else if (cardPage == 3) {
      if (x >= 302 && x <= 408 && y >= 62 && y <= 92) {
        boxSort = (boxSort + 1) % 3;
        boxPage = 0;
        cardDirty = true;
        sfxPlay(SFX_TAP);
      } else if (x >= 76 && x <= 170 && y >= 348 && y <= 386) {
        if (boxPage > 0) { boxPage--; cardDirty = true; }
        sfxPlay(SFX_TAP);
      } else if (x >= 296 && x <= 390 && y >= 348 && y <= 386) {
        uint8_t pages = boxPageCount();
        if (boxPage + 1 < pages) { boxPage++; cardDirty = true; }
        sfxPlay(SFX_TAP);
      } else {
        int row = (y - 122) / 42;
        if (row >= 0 && row < 5 && x >= 58 && x <= 408 && y >= 122 + row * 42 && y <= 156 + row * 42) {
          int16_t dex = boxDexAt((uint16_t)boxPage * 5 + row);
          if (dex > 0) {
            cardOpen = false;
            galleryOpen = true;
            galleryFromNav = false;
            galleryDetail = dex;
            galleryDirty = true;
            lockTouchBrief();
            galleryPmd.load(dex, pet.isShinyRegistered(dex));
            sfxPlay(SFX_TAP);
            speciesChirpPlay(dex);
          }
        } else if (y >= 400) {
          cardOpen = false;
          markUiDirty();
          lockTouchBrief();
        }
      }
    } else if (cardPage == 4 && x >= 168 && x < 298 && y >= 405 && y < 445) {
      cardOpen = false;
      moveModalChoice = moveSelectedChoice = moveReplaceSlot = moveDetailSlot = -1;
      markUiDirty(); lockTouchBrief(); sfxPlay(SFX_TAP);
    } else if (cardPage == 4) {
      moveCardTap(x, y);
    } else if (cardPage == 7) {
      expeditionCardTap(x, y);
    } else if (y >= 400 && ((cardPage != 4 && cardPage != 5) ||
                             (x >= 168 && x < 298 && y >= 405 && y < 445))) {
      cardOpen = false;
      moveModalChoice = moveSelectedChoice = moveReplaceSlot = moveDetailSlot = -1;
      markUiDirty();
      lockTouchBrief();
      sfxPlay(SFX_TAP);
    }
    return;
  }
  if (gameOpen) {
    gameTap(x, y);
    return;
  }
  if (battleOpen) {
    battleTap(x, y);
    return;
  }
  if (daycareOfferOpen) {
    if (y >= DAYCARE_OFFER_BUTTON_Y && y < DAYCARE_OFFER_BUTTON_Y + DAYCARE_OFFER_BUTTON_H &&
        x >= DAYCARE_OFFER_BACK_X && x < DAYCARE_OFFER_BACK_X + DAYCARE_OFFER_BUTTON_W) {
      daycareOfferOpen = false; navOpen = true; navDirty = true;
      lockTouchBrief(); sfxPlay(SFX_TAP);
    } else if (y >= DAYCARE_OFFER_BUTTON_Y && y < DAYCARE_OFFER_BUTTON_Y + DAYCARE_OFFER_BUTTON_H &&
               x >= DAYCARE_OFFER_ACCEPT_X && x < DAYCARE_OFFER_ACCEPT_X + DAYCARE_OFFER_BUTTON_W) {
      uint32_t nowEpoch = rtcEpoch();
      if (pet.startDaycare(nowEpoch)) {
        daycareOfferOpen = false;
        openDaycare();
        navDirty = true; lockTouchBrief(); sfxPlay(SFX_MENU);
      } else { navDirty = true; lockTouchBrief(); sfxPlay(SFX_DENY); }
    }
    return;
  }
  if (daycareOpen) {
    if (x >= 168 && x < 298 && y >= 405 && y < 445) {
      pet.retrieveDaycare(rtcEpoch());
      closeDaycare();
      navDirty = true;
      markUiDirty();
      lockTouchBrief(); sfxPlay(SFX_TAP);
    }
    return;
  }
  if (cookOpen) {
    if (selectedCookRecipe >= 0) {
      if (y >= 338 && y < 382) {
        if (selectedCookRecipe >= COOK_RECIPE_COUNT) {
          if (x >= 171 && x < 295) {
            selectedCookRecipe = -1; navDirty = true;
            lockTouchBrief(); sfxPlay(SFX_TAP);
          }
          return;
        }
        bool ready = canCookRecipe(pet.ingredientCounts);
        if (x >= (ready ? 100 : 171) && x < (ready ? 224 : 295)) {
          selectedCookRecipe = -1; navDirty = true;
          lockTouchBrief(); sfxPlay(SFX_TAP);
        } else if (ready && x >= 244 && x < 368) {
          uint8_t stat = COOK_RECIPES[selectedCookRecipe].condition;
          uint8_t before = pet.contestCondition[stat];
          if (pet.cookRecipe(selectedCookRecipe)) {
            memset(berryFeedGains, 0, sizeof(berryFeedGains));
            berryFeedGains[stat] = pet.contestCondition[stat] - before;
            berryFeedMaxedMask = 0;
            berryFeedFeedbackUntil = millis() + EAT_ANIM_MS;
            closeCookPage(); markUiDirty();
            lockTouchBrief(); sfxPlay(SFX_EAT);
          } else { navDirty = true; lockTouchBrief(); sfxPlay(SFX_DENY); }
        }
      }
    } else if (x >= 168 && x < 298 && y >= 405 && y < 445) {
      if (cookFromBerries) returnCookToBerries();
      else { closeCookPage(); navOpen = true; navDirty = true; }
      lockTouchBrief(); sfxPlay(SFX_TAP);
    } else {
      int8_t recipe = cookGridRecipeAt(x, y, cookGridPage, COOK_RECIPE_COUNT, cookScroll);
      if (recipe >= 0) {
        selectedCookRecipe = recipe; navDirty = true;
        lockTouchBrief(); sfxPlay(SFX_MENU);
      }
    }
    return;
  }
  if (berriesOpen) {
    if (selectedFeedBerry >= 0) {
      uint8_t id = (uint8_t)selectedFeedBerry;
      if (x >= 82 && x < 222 && y >= 331 && y < 384) {
        selectedFeedBerry = -1;
      } else if (x >= 244 && x < 384 && y >= 331 && y < 384) {
        uint8_t before[5];
        memcpy(before, pet.contestCondition, sizeof(before));
        if (pet.feedOwnedBerries(id, feedQuantity)) {
          for (uint8_t stat = 0; stat < 5; ++stat)
            berryFeedGains[stat] = pet.contestCondition[stat] - before[stat];
          berryFeedMaxedMask = pet.berryFeedMaxedMask;
          berryFeedFeedbackUntil = millis() + EAT_ANIM_MS;
          selectedFeedBerry = -1;
          berriesOpen = false;
          if (inventoryBerryPixels) { free(inventoryBerryPixels); inventoryBerryPixels = nullptr; }
          inventoryBerryLoadedMask = 0;
          markUiDirty();
          sfxPlay(SFX_EAT);
        } else sfxPlay(SFX_DENY);
      } else if (y >= 240 && y < 305 && x >= 104 && x < 166 && feedQuantity > 1) {
        --feedQuantity;
      } else if (y >= 240 && y < 305 && x >= 300 && x < 362 &&
                 feedQuantity < pet.berryCounts[id] && feedQuantity < 99) {
        ++feedQuantity;
      }
      navDirty = true; lockTouchBrief(); return;
    }
    if (x >= 168 && x < 298 && y >= 405 && y < 445) {
      berriesOpen = false;
      if (inventoryBerryPixels) { free(inventoryBerryPixels); inventoryBerryPixels = nullptr; }
      inventoryBerryLoadedMask = 0;
      markUiDirty(); lockTouchBrief(); sfxPlay(SFX_TAP);
    } else if (x >= 70 && x < 396 && y >= INVENTORY_TOP && y < INVENTORY_BOTTOM) {
      uint8_t ids[BERRY_COUNT];
      uint8_t count = ownedBerryIds(pet.berryCounts, ids);
      int itemY = y - INVENTORY_TOP + berriesScroll;
      int slot = itemY / INVENTORY_ROW_STEP;
      if (slot < count && itemY % INVENTORY_ROW_STEP < INVENTORY_TILE_H &&
          pet.berryCounts[ids[slot]]) {
        selectedFeedBerry = ids[slot]; feedQuantity = 1;
        navDirty = true; lockTouchBrief(); sfxPlay(SFX_MENU);
      }
    }
    return;
  }
  if (inventoryOpen) {
    if (x >= 168 && x < 298 && y >= 405 && y < 445) {
      inventoryOpen = false;
      if (inventoryBerryPixels) { free(inventoryBerryPixels); inventoryBerryPixels = nullptr; }
      inventoryBerryLoadedMask = 0;
      if (shopIngredientPixels) { free(shopIngredientPixels); shopIngredientPixels = nullptr; }
      shopIngredientLoadedMask = 0;
      navOpen = true;
      navDirty = true;
      lockTouchBrief(); sfxPlay(SFX_TAP);
    }
    return;
  }
  if (gatherJourneyOpen) return; // no input during the twenty-second journey
  if (gatherRewardsOpen) {
    if (x >= 168 && x < 298 && y >= 405 && y < 445) {
      gatherRewardsOpen = false;
      gatherOpen = true;
      navDirty = true;
      lockTouchBrief();
      sfxPlay(SFX_TAP);
    }
    return;
  }
  if (petEventUntil && deadlineActive(millis(), petEventUntil) && inPetEventHit(x, y)) {
    acceptPetEvent();
    return;
  }
  if (shopOpen && shopSelectedIngredient >= 0) {
    if (y >= 331 && y < 384 && x >= 82 && x < 222) {
      shopSelectedIngredient = -1; sfxPlay(SFX_TAP);
    } else if (y >= 331 && y < 384 && x >= 244 && x < 384) {
      if (pet.buyIngredient((uint8_t)shopSelectedIngredient, shopQuantity)) {
        shopSelectedIngredient = -1; sfxPlay(SFX_MENU);
      } else sfxPlay(SFX_DENY);
    } else if (y >= 245 && y < 304 && x >= 104 && x < 166 && shopQuantity > 1) {
      --shopQuantity; sfxPlay(SFX_TAP);
    } else if (y >= 245 && y < 304 && x >= 300 && x < 362 && shopQuantity < SHOP_MAX_QUANTITY) {
      ++shopQuantity; sfxPlay(SFX_TAP);
    }
    lockTouchBrief(); navDirty = true; return;
  }
  if (navOpen || shopOpen || gatherOpen) {
    if (x >= 168 && x < 298 && y >= 405 && y < 445) {
      if (shopOpen || gatherOpen) {
        if (gatherOpen) {
          if (gatherJourneyIsland) { free(gatherJourneyIsland); gatherJourneyIsland = nullptr; }
          if (gatherBerryPixels) { free(gatherBerryPixels); gatherBerryPixels = nullptr; }
          gatherBerryLoadedMask = 0;
        }
        if (shopOpen) {
          if (shopIngredientPixels) { free(shopIngredientPixels); shopIngredientPixels = nullptr; }
          shopIngredientLoadedMask = 0;
        }
        shopOpen = false; gatherOpen = false; navOpen = true; navDirty = true;
      }
      else { navOpen = false; markUiDirty(); }
      lockTouchBrief(); sfxPlay(SFX_TAP);
      return;
    }
    if (shopOpen) {
      int8_t slot = shopOfferAt(x, y);
      if (slot >= 0) {
        shopSelectedIngredient = shopOffers[slot]; shopQuantity = 1;
        navDirty = true; lockTouchBrief(); sfxPlay(SFX_MENU);
      }
      return;
    }
    if (gatherOpen && x >= 155 && x < 311 && y >= 274 && y < 316) {
      gatherOpen = false;
      gatherJourneyOpen = true;
      gatherStartedAt = millis();
      lockTouchBrief(); sfxPlay(SFX_MENU);
      return;
    }
    if (gatherOpen && y >= 145 && y < 205) {
      if (x >= 30 && x < 110) {
        gatherIsland = (gatherIsland + GATHER_ISLAND_COUNT - 1) % GATHER_ISLAND_COUNT;
        selectIslandBerries(gatherIsland, gatherBerryChoices, [](int n) { return random(n); });
        loadGatherBerries();
        if (gatherJourneyIsland) { free(gatherJourneyIsland); gatherJourneyIsland = nullptr; }
        navDirty = true; lockTouchBrief(); sfxPlay(SFX_MENU);
      } else if (x >= 356 && x < 436) {
        gatherIsland = (gatherIsland + 1) % GATHER_ISLAND_COUNT;
        selectIslandBerries(gatherIsland, gatherBerryChoices, [](int n) { return random(n); });
        loadGatherBerries();
        if (gatherJourneyIsland) { free(gatherJourneyIsland); gatherJourneyIsland = nullptr; }
        navDirty = true; lockTouchBrief(); sfxPlay(SFX_MENU);
      }
      return;
    }
    if (navOpen && x >= 88 && x < 378 && y >= NAV_TOP && y < NAV_BOTTOM) {
      int itemY = y - NAV_TOP + navScroll;
      int index = itemY / NAV_STEP;
      if (index < NAV_COUNT && itemY % NAV_STEP < NAV_TILE_H) {
        if (index == 0) { // Inventory
          navOpen = false; inventoryOpen = true; inventoryCategory = 0; inventoryScroll = 0;
          navDirty = true;
          loadInventoryBerryImages();
          loadShopIngredients();
          lockTouchBrief(); sfxPlay(SFX_MENU);
        } else if (index == 1) { // Pokedex
          navOpen = false;
          galleryOpen = true; galleryFromNav = true;
          galleryPage = 0; galleryDetail = 0; galleryDirty = true;
          lockTouchBrief(); sfxPlay(SFX_MENU);
        } else if (index == 2) { // Cook
          navOpen = false; cookOpen = true; cookFromBerries = false;
          cookGridPage = 0; cookScroll = 0; selectedCookRecipe = -1;
          loadCookRecipeImages(); navDirty = true;
          lockTouchBrief(); sfxPlay(SFX_MENU);
        } else if (index == 6) { // Contest layout prototype (no game state)
          navOpen = false;
          contestOpen = true;
          contestSelectedMove = -1;
          contestReady = prepareContest();
          contestLogScroll = 0;
          navDirty = true;
          lockTouchBrief(); sfxPlay(SFX_MENU);
        } else if (index == 5) { // Daycare
          navOpen = false;
          if (pet.inDaycare(rtcEpoch())) openDaycare();
          else daycareOfferOpen = true;
          navDirty = true;
          lockTouchBrief(); sfxPlay(SFX_MENU);
        } else if (index == 3 || index == 4) { // Shop or Gather
          navOpen = false;
          shopOpen = index == 3;
          gatherOpen = index == 4;
          if (shopOpen) {
            shopSelectedIngredient = -1;
            chooseShopIngredients(shopOffers, [](int n) { return random(n); });
            loadShopIngredients();
          }
          if (gatherOpen) {
            gatherIsland = 0;
            selectIslandBerries(gatherIsland, gatherBerryChoices, [](int n) { return random(n); });
            loadGatherBerries();
          }
          navDirty = true;
          lockTouchBrief(); sfxPlay(SFX_MENU);
        }
      }
    }
    return; // Cook, berry cards and Gather action are display-only.
  }
  if (gameMenuOpen) {
    if (x >= 168 && x < 298 && y >= 405 && y < 445) {
      gameMenuOpen = false;
      markUiDirty();
      lockTouchBrief(); sfxPlay(SFX_TAP);
      return;
    }
    int8_t hit = gameMenuHit(x, y);
    if (hit >= 0) { lockTouchBrief(140); startGameMenuChoice((uint8_t)hit); }
    return;  // touches outside the page's controls do not dismiss it
  }
  if (wildPromptUntil) {
    if (deadlineActive(millis(), wildPromptUntil)) {
      bool fight = (x >= 93 && x <= 373 && y >= 226 && y <= 270);
      bool later = (x >= 93 && x <= 373 && y >= 278 && y <= 322);
      if (fight) {
        startBattleWith(wildPromptDex, wildPromptLevel, wildPromptShiny ? 1 : 0);
      } else if (later) {
        wildPromptUntil = 0;
        scheduleNextWild(millis());
        sfxPlay(SFX_TAP);
      }
    } else {
      wildPromptUntil = 0;
    }
    return;
  }
  if (inExpeditionHudHit(x, y)) {
    openExpeditionCard();
    return;
  }
  if (inStepsHudHit(x, y)) {
    openStepsCard();
    return;
  }
  if (choiceKind) {          // dialogo de decision o selector de objetivo evolutivo
    if (choiceKind == 3) {
      uint8_t options = pet.evolutionOptionCount();
      for (uint8_t i = 0; i < options; i++) {
        int y = 158 + i * 45;
        if (x >= 82 && x <= 394 && y <= 194 + i * 45 && y >= 158 + i * 45) {
          int16_t target = pet.evolutionOption(i);
          int16_t old = pet.speciesId;
          pet.evolveTo(target);
          evoPmd.load(old, pet.shiny);
          choiceKind = 0;
          return;
        }
      }
      if (y >= 392 && y <= 444) choiceKind = 0;
      return;
    }
    bool b1 = (x >= 93 && x <= 373 && y >= 206 && y <= 258);  // accion
    bool b2 = (x >= 93 && x <= 373 && y >= 268 && y <= 320);  // mantener / quedaros
    if (choiceKind == 1) {                 // evolucion
      if (b1) {
        if (pet.evolutionOptionCount() > 1) {
          choiceKind = 3;
          choiceUntil = millis() + 12000;
          return;
        }
        int16_t old = pet.speciesId;
        pet.evolveTo(pet.evolutionOption(0));
        evoPmd.load(old, pet.shiny);
      }
      else if (b2) pet.declineEvolve();
    } else if (choiceKind == 2) {          // despedida
      if (b1) pet.startFarewell();
      else if (b2) pet.declineFarewell();
    }
    choiceKind = 0;
    return;
  }
  if (confirmUntil) {        // dialogo "soltar?": SI / NO
    if (deadlineActive(millis(), confirmUntil) && x >= 118 && x <= 218 && y >= 252 && y <= 304) {
      pet.release();
    }
    confirmUntil = 0;
    return;
  }
  if (feedMenuUntil) { feedMenuUntil = 0; return; }
  if (pet.isEgg()) {
    pet.eggTap();
    sfxPlay(SFX_TAP);
    return;
  }
  // boton de evolucion: abre el dialogo evolucionar/mantener
  if (pet.wantEvolveButton() && x >= EVO_BTN_X && x <= EVO_BTN_X + EVO_BTN_W &&
      y >= EVO_BTN_Y && y <= EVO_BTN_Y + EVO_BTN_H) {
    if (pet.canEvolveNow()) {
      choiceKind = 1; choiceUntil = millis() + 12000;
    } else {
      StrId blocked = pet.evolutionNeedsMoreBond() ? S_EVO_NEED_BOND : S_EVO_BLOCKED;
      snprintf(petEventMsg, sizeof(petEventMsg), "%s", T(blocked));
      petEventFeedbackUntil = millis() + 1800;
      sfxPlay(SFX_DENY);
    }
    return;
  }
  // botones de final (mismo recuadro): escapada directa; despedida abre dialogo
  if (x >= FAR_BTN_X && x <= FAR_BTN_X + FAR_BTN_W &&
      y >= FAR_BTN_Y && y <= FAR_BTN_Y + FAR_BTN_H) {
    if (pet.canRunawayNow()) { pet.startRunaway(); return; }
    if (pet.wantFarewellButton()) { choiceKind = 2; choiceUntil = millis() + 12000; return; }
  }
  for (int i = 0; bottomPanelVisible && i < 4; i++) {
    int dx = x - buttons[i].cx, dy = y - buttons[i].cy;
    if (dx * dx + dy * dy <= BTN_HIT * BTN_HIT) {
      Serial.printf("BTN %d\n", i);
      sfxPlay(SFX_TAP);
      if (i == 0) {
        if (!pet.sleeping) {
          berriesOpen = true;
          selectedFeedBerry = -1;
          berriesScroll = 0;
          navDirty = true;
          loadInventoryBerryImages();
          lockTouchBrief(); sfxPlay(SFX_MENU);
        }
      } else if (i == 1) {
        gameMenuOpen = true;
        gameMenuDirty = true;
        lockTouchBrief();
        sfxPlay(SFX_MENU);
      } else if (i == 2) {
        pet.toggleLight();
        sleepSceneTried = false;
      } else {
        startBath();
      }
      return;
    }
  }
  // tocar al bicho = caricia
  if (inPetZone(x, y)) {
    Serial.println("PET");
    uint8_t r = pet.interactPet(currentDayPhase() == 2);
    // Der Spezies-Chirp ist direkte Rueckmeldung fuer jeden Pet-Tap. Er darf
    // nicht von der zehnminuetigen Pflege-Belohnung abhaengen.
    if (!pet.sleeping && audioMode() == SOUND_FULL) speciesChirpPlay(pet.speciesId, true);
    if (r == PET_INTERACT_NONE) return;
    StrId msg = S_WAIT;
    if (r & PET_INTERACT_BOND) msg = S_BOND_GAIN;
    else if (r & PET_INTERACT_JOY) msg = S_HAPPY_FB;
    snprintf(petEventMsg, sizeof(petEventMsg), "%s", T(msg));
    petEventFeedbackUntil = millis() + 1600;
    if (!pet.sleeping && audioMode() != SOUND_FULL)
      sfxPlay((r & PET_INTERACT_BOND) ? SFX_HEART : SFX_TAP);
  }
}

// ---------- render ----------

bool gNight = false;  // noche real (por hora) o durmiendo: lo fija render()
uint16_t inkColor() { return gNight ? UI_INK_NIGHT : UI_INK; }

// ---------- escena de fondo: bioma del tipo + hora real del RTC ----------

#define C565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

// Main-screen backgrounds for all times of day. Cache just one image in PSRAM
// so Pokémon animations still have room; missing files use a plain color.
static const char *const SCENE_PATHS[6] = {
  "/meadow-day.rgb565", "/beach-day.rgb565", "/forest-day.rgb565",
  "/volcano-day.rgb565", "/mountain-day.rgb565", "/snow-day.rgb565"
};
static const char *const SCENE_MAGIC[6] = {
  "MDAY", "BDAY", "FDAY", "VDAY", "CDAY", "SDAY"
};
uint16_t *dayScenePixels = nullptr;
uint16_t *guessBackgroundPixels = nullptr;
void drawGameScene();
int8_t cachedDayBiome = -1;
uint16_t *loadDayScene(const char *path, const char *magic) {
  if (!sdReady) return nullptr;
  File file = SD_MMC.open(path, FILE_READ);
  const size_t pixelBytes = 466UL * 466 * sizeof(uint16_t);
  if (!file || file.size() != pixelBytes + 8) { if (file) file.close(); return nullptr; }
  uint8_t header[8];
  if (file.read(header, sizeof(header)) != sizeof(header) ||
      memcmp(header, magic, 4) || header[4] != 0xD2 || header[5] != 0x01 ||
      header[6] != 0xD2 || header[7] != 0x01) {
    file.close();
    return nullptr;
  }
  uint16_t *pixels = (uint16_t *)ps_malloc(pixelBytes);
  if (!pixels) { file.close(); Serial.printf("%s: no PSRAM\n", path); return nullptr; }
  if (file.read((uint8_t *)pixels, pixelBytes) != pixelBytes) {
    free(pixels);
    pixels = nullptr;
    Serial.printf("%s: incomplete file\n", path);
  } else Serial.printf("%s loaded\n", path);
  file.close();
  return pixels;
}
// Normal Gen 1-3 TPK2 files already have left/right Walk, Sleep and front
// Idle. Shuffle once per visit, skip legendary species, and load four distinct
// species; animate the walkers in place and space them by their visible bounds.
void openDaycare() {
  daycareOpen = true;
  if (!daycarePixels) daycarePixels = loadDayScene("/daycare.rgb565", "DCAY");
  uint16_t order[DEX_COUNT];
  for (uint16_t i = 0; i < DEX_COUNT; ++i) order[i] = i + 1;
  for (uint16_t i = DEX_COUNT - 1; i > 0; --i) {
    uint16_t j = random(i + 1);
    uint16_t tmp = order[i]; order[i] = order[j]; order[j] = tmp;
  }
  uint16_t next = 0;
  for (uint8_t slot = 0; slot < 4; ++slot) {
    daycareMons[slot].unload();
    daycareDex[slot] = 0;
    const uint8_t needed = slot == 0 ? PMD_WALKR : slot == 1 ? PMD_WALKL :
                           slot == 2 ? PMD_SLEEP : PMD_IDLE;
    // Missing or oversized files may fail to load; bound SD retries on a
    // damaged card so opening Daycare never scans the entire Dex.
    uint8_t attempts = 0;
    while (next < DEX_COUNT && attempts++ < 32 && sdReady) {
      uint16_t dex = order[next++];
      if (!daycareEligibleDex(dex)) continue;
      if (!daycareMons[slot].load(dex, false)) continue;
      if (daycareMons[slot].has(needed) && daycareMons[slot].acts[needed].frames > 1) {
        daycareDex[slot] = dex;
        break;
      }
      daycareMons[slot].unload();
    }
  }
  daycareOrangeX = 99;
  if (daycareMons[0].has(PMD_WALKR) && daycareMons[1].has(PMD_WALKL)) {
    const PmdAct &blue = daycareMons[0].acts[PMD_WALKR];
    const PmdAct &orange = daycareMons[1].acts[PMD_WALKL];
    RpsBounds blueBounds = rpsVisibleBounds(blue.data, blue.w, blue.h, blue.frames);
    RpsBounds orangeBounds = rpsVisibleBounds(orange.data, orange.w, orange.h, orange.frames);
    if (blueBounds.valid && orangeBounds.valid)
      daycareOrangeX = daycareFacingCenter(48, blue.w, blueBounds, orange.w, orangeBounds);
  }
  daycareAnimStart = millis();
}

void closeDaycare() {
  daycareOpen = false;
  for (uint8_t slot = 0; slot < 4; ++slot) {
    daycareMons[slot].unload();
    daycareDex[slot] = 0;
  }
  if (daycarePixels) { free(daycarePixels); daycarePixels = nullptr; }
}

void drawRestStandby() {
  if (!sleepSceneTried) {
    sleepScenePixels = loadDayScene("/sleep.rgb565", "SLPY");
    sleepSceneTried = true;
  }
  if (sleepScenePixels) gfx->draw16bitRGBBitmap(0, 0, sleepScenePixels, 466, 466);
  else gfx->fillScreen(0x8410); // SD unavailable: standby remains usable
  uint32_t epoch = rtcEpoch();
  char clock[8], date[12];
  gfx->setTextColor(UI_WHITE);
  if (restStandbyDateTime(epoch, clock, sizeof(clock), date, sizeof(date))) {
    gfx->setTextSize(10);
    gfx->setCursor(CX - (int)strlen(clock) * 30, 78);
    gfx->print(clock);
    gfx->setTextSize(3);
    gfx->setCursor(CX - (int)strlen(date) * 9, 388);
    gfx->print(date);
  } else {
    gfx->setTextSize(10);
    gfx->setCursor(CX - 150, 78);
    gfx->print("--:--"); // do not display a fabricated date if RTC is absent
  }
  // Red circle in the reference is centered over the sleeper's belly.
  // Anchor the animated sprite there, not at the bottom of the screen.
  if (pmd.has(PMD_SLEEP))
    drawPmdActM(pmd, PMD_SLEEP, CX, 255, millis(), true, false, 3);
  flushStampedFrame();
}

void drawDaycareOffer() {
  navDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  const char *title = T(S_DAYCARE);
  gfx->setCursor(CX - (int)strlen(title) * 9, 58);
  gfx->print(title);
  gfx->setTextSize(3);
  const StrId lines[] = {S_DAYCARE_OFFER_1, S_DAYCARE_OFFER_2,
                         S_DAYCARE_OFFER_3, S_DAYCARE_OFFER_4};
  for (uint8_t i = 0; i < 4; ++i) {
    const char *line = T(lines[i]);
    gfx->setCursor(CX - (int)strlen(line) * 9, 120 + i * 33);
    gfx->print(line);
  }
  char balance[36];
  snprintf(balance, sizeof(balance), T(S_DAYCARE_BALANCE), pet.coins);
  gfx->setCursor(CX - (int)strlen(balance) * 9, 278);
  gfx->print(balance);
  uint32_t epoch = rtcEpoch();
  const char *accept = pet.coins < DAYCARE_COST ? T(S_DAYCARE_NO_MONEY) :
                       !daycareClosingEpoch(epoch) || pet.isEgg() ? T(S_DAYCARE_CLOSED) :
                       T(S_DAYCARE_ACCEPT);
  const char *labels[] = {T(S_PROFILE_BACK), accept};
  gfx->setTextSize(2);
  for (uint8_t i = 0; i < 2; ++i) {
    int x = i ? DAYCARE_OFFER_ACCEPT_X : DAYCARE_OFFER_BACK_X;
    gfx->fillRoundRect(x, DAYCARE_OFFER_BUTTON_Y, DAYCARE_OFFER_BUTTON_W,
                       DAYCARE_OFFER_BUTTON_H, 12, UI_WHITE);
    gfx->drawRoundRect(x, DAYCARE_OFFER_BUTTON_Y, DAYCARE_OFFER_BUTTON_W,
                       DAYCARE_OFFER_BUTTON_H, 12, UI_INK);
    gfx->setCursor(x + (DAYCARE_OFFER_BUTTON_W - (int)strlen(labels[i]) * 12) / 2,
                   DAYCARE_OFFER_BUTTON_Y + 16);
    gfx->print(labels[i]);
  }
  flushStampedFrame();
}

void drawDaycarePage() {
  navDirty = false;
  if (daycarePixels) gfx->draw16bitRGBBitmap(0, 0, daycarePixels, 466, 466);
  else gfx->fillScreen(UI_BG_DAY); // missing SD file: Retrieve remains usable
  // Blue faces orange: walk right/left in place (x never changes). Yellow
  // loops Sleep as on the main screen; pink loops front-facing Idle.
  const uint8_t actions[4] = { PMD_WALKR, PMD_WALKL, PMD_SLEEP, PMD_IDLE };
  // Match the 2.25x map (previously 2.1x); keep the rightmost mon on screen.
  const int16_t x[4] = { 48, daycareOrangeX, 408, 230 };
  const int16_t ground[4] = { 285, 285, 223, 250 };
  for (uint8_t slot = 0; slot < 4; ++slot)
    if (daycareMons[slot].has(actions[slot]))
      drawPmdActM(daycareMons[slot], actions[slot], x[slot], ground[slot],
                  millis() - daycareAnimStart, true, false, 2);
  // The current Pet walks up the bridge once, hops beside the door, then
  // keeps walking toward the door in place. No save state is changed.
  if (pmd.loaded && !pet.isEgg()) {
    const uint32_t hopMs = pmd.has(PMD_HOP) ?
        min((uint32_t)1000, pmdActTotalMs(pmd.acts[PMD_HOP])) : 0;
    DaycareVisitPose pose = daycareVisitPose(millis(), daycareAnimStart, hopMs);
    uint8_t act = pose.phase == DAYCARE_HOP ? PMD_HOP : PMD_WALK_BACK;
    if (!pmd.has(act)) act = pose.phase == DAYCARE_APPROACH ? PMD_WALKR : PMD_IDLE;
    if (pmd.has(act))
      drawPmdActM(pmd, act, pose.x, pose.groundY,
                  pose.phase == DAYCARE_HOP ? pose.phaseMs : millis() - daycareAnimStart,
                  pose.phase != DAYCARE_HOP, false, 2);
  }
  gfx->setTextColor(UI_WHITE);
  gfx->setTextSize(3);
  const char *title = T(S_DAYCARE);
  gfx->setCursor(CX - (int)strlen(title) * 9, 18);
  gfx->print(title);
  gfx->fillRoundRect(168, 405, 130, 40, 10, UI_WHITE);
  gfx->drawRoundRect(168, 405, 130, 40, 10, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  const char *label = T(S_RETRIEVE);
  gfx->setCursor(168 + (130 - (int)strlen(label) * 12) / 2, 417);
  gfx->print(label);
  flushStampedFrame();
}
void drawGuessBackground() {
  if (guessBackgroundPixels) gfx->draw16bitRGBBitmap(0, 0, guessBackgroundPixels, 466, 466);
  else drawGameScene();  // missing SD file: still playable
}

void cacheDayScene(uint8_t biome) {
  if (biome >= 6 || cachedDayBiome == biome) return;
  if (dayScenePixels) { free(dayScenePixels); dayScenePixels = nullptr; }
  cachedDayBiome = biome;
  dayScenePixels = loadDayScene(SCENE_PATHS[biome], SCENE_MAGIC[biome]);
}

uint16_t lerp565(uint16_t a, uint16_t b, int i, int n) {
  if (n <= 0) return a;
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  return (uint16_t)((((ar + (br - ar) * i / n) << 11)) |
                    (((ag + (bg - ag) * i / n) << 5)) | (ab + (bb - ab) * i / n));
}

void flushStampedFrame() {
  gfx->flush();
}

int sceneHour() {
  return sceneHourFromEpoch(pet.lastSeenEpoch);
}

uint8_t currentDayPhase() {
  return dayPhaseFromHour(sceneHour());
}

StrId dayPhaseTextId(uint8_t phase) {
  switch (phase) {
    case 0: return S_MORNING;
    case 2: return S_EVENING;
    case 3: return S_NIGHT;
    default: return S_DAY;
  }
}

// suelo de cada bioma de dia (de noche se mezcla hacia el azul nocturno)
static const uint16_t BIOME_SOIL[6] = {
  C565(0x7e, 0xc0, 0x7f),  // 0 pradera
  C565(0xdc, 0xca, 0x94),  // 1 playa (arena)
  C565(0x4f, 0x8a, 0x55),  // 2 bosque
  C565(0x8a, 0x55, 0x44),  // 3 volcan
  C565(0xa8, 0x90, 0x6a),  // 4 montana
  C565(0xe6, 0xee, 0xf5),  // 5 nieve
};

// Draw the selected SD image at every hour (including while the pet sleeps).
// Fill the entire canvas if the file is missing so no previous frame leaks through.
void drawScene(uint8_t biome) {
  if (biome < 6) {
    cacheDayScene(biome);
    if (dayScenePixels) {
      gfx->draw16bitRGBBitmap(0, 0, dayScenePixels, 466, 466);
      return;
    }
  }
  gfx->fillScreen(biome < 6 ? BIOME_SOIL[biome] : UI_BG_DAY);
}

// primera partida: elige inicial entre Bulbasaur / Charmander / Squirtle
void renderStarterRegionSelect() {
  if (!starterDirty) { perfRenderSkipCount++; return; }
  starterDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  const char *t = T(S_CHOOSE_REGION);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(t) * 6, 68);
  gfx->print(t);
  for (uint8_t i = 0; i < 3; i++) {
    int ry = STARTER_ROW_Y + i * (STARTER_ROW_H + STARTER_ROW_GAP);
    gfx->fillRoundRect(70, ry, 326, STARTER_ROW_H, 14, lerp565(UI_BAR_OK, UI_WHITE, 6, 8));
    gfx->drawRoundRect(70, ry, 326, STARTER_ROW_H, 14, UI_BAR_OK);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(3);
    const char *label = T(STARTER_REGION_LABELS[i]);
    gfx->setCursor(CX - strlen(label) * 9, ry + 24);
    gfx->print(label);
  }
  flushStampedFrame();
}

void renderStarterSelect() {
  if (!starterDirty) { perfRenderSkipCount++; return; }
  starterDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  const char *t = T(S_CHOOSE_STARTER);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(t) * 6, 68);
  gfx->print(t);
  for (int i = 0; i < 3; i++) {
    int16_t d = STARTER_DEX[starterRegion][i];
    const DexEntry &de = DEX_TBL[d];
    int ry = STARTER_ROW_Y + i * (STARTER_ROW_H + STARTER_ROW_GAP);
    gfx->fillRoundRect(70, ry, 326, STARTER_ROW_H, 14, lerp565(de.accent, UI_WHITE, 6, 8));
    gfx->drawRoundRect(70, ry, 326, STARTER_ROW_H, 14, de.accent);
    const uint8_t *th = thumbs.get(d);     // miniatura del inicial (si la SD esta lista)
    if (th) drawThumb(th, 76, ry - 5, 3, false);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(3);
    gfx->setCursor(178, ry + 24);
    gfx->print(dexName(d));
  }
  flushStampedFrame();
}

void render() {
  if (staticScreenClean()) { perfRenderSkipCount++; return; }
  if (pet.awaitingStarter()) {  // primera partida: region y starter (prioridad total)
    if (starterRegion == 0xFF) renderStarterRegionSelect();
    else renderStarterSelect();
    return;
  }
  if (galleryOpen) {
    renderGallery();
    return;
  }
  if (gameOpen) {
    renderGame();
    return;
  }
  if (sackOpen) {
    renderSack();
    return;
  }
  if (battleOpen) {
    renderBattle();
    return;
  }
  if (kbOpen) {
    renderKeyboard();
    return;
  }
  if (helpOpen) {
    renderHelp();
    return;
  }
  if (clockOpen) {
    renderClock();
    return;
  }
  if (cardOpen) {
    renderCard();
    return;
  }
  if (profileOpen) {
    renderSwipeProfilePages();
    return;
  }
  if (gatherJourneyOpen) { drawGatherJourney(); return; }
  if (gatherRewardsOpen) { drawGatherRewards(); return; }
  if (daycareOfferOpen) { drawDaycareOffer(); return; }
  if (daycareOpen) { drawDaycarePage(); return; }
  if (cookOpen) { drawCookPage(); return; }
  if (berriesOpen) { drawBerriesPage(); return; }
  if (inventoryOpen) { drawInventoryPage(); return; }
  if (shopOpen) { drawShopPage(); return; }
  if (gatherOpen) { drawGatherPage(); return; }
  if (contestOpen) { drawContestPreview(); return; }
  if (navOpen) { drawNavPage(); return; }
  if (gameMenuOpen) {
    drawGameMenu();
    return;
  }
  if (pet.sleeping && !pet.isEgg() && !pet.ceremony) {
    drawRestStandby();
    return;
  }
  int h = sceneHour();
  gNight = isVisualNight(h, pet.sleeping);
  // drawScene cubre los 466x466 completos: sin fillScreen(NEGRO) previo para
  // que un flush DMA solapado nunca capture negro a medias (anti-parpadeo)
  drawScene(pet.isEgg() ? 0 : DEX_TBL[pet.speciesId].biome);

  if (pet.ceremony) {
    const DexEntry &d = DEX_TBL[pet.speciesId];
    const char *msg = (pet.ceremony == CER_FAREWELL) ? T(S_FAREWELL)
                      : (pet.ceremony == CER_RUNAWAY) ? T(S_RUNAWAY)
                                                      : T(S_GOODBYE);
    drawHeader(dexName(pet.speciesId), d.accent, msg);
    drawCeremony();
    flushStampedFrame();
    return;
  }

  if (pet.isEgg()) {
    drawHeader(T(S_EGG_HDR), inkColor(), eggMsg());
    int s = 5, x = CX - 16 * s, y = PET_CY - 16 * s;
    if (deadlineActive(millis(), eggWiggleUntil))
      x += ((millis() / 40) % 2) ? 6 : -6;
    drawMap(SPR_EGG, SPRITE_H, x, y, s, false);
    if (pet.eggCracks() >= 1)
      for (auto &c : CRACK1) gfx->fillRect(x + c[0] * s, y + c[1] * s, s, s, INK_K);
    if (pet.eggCracks() >= 2)
      for (auto &c : CRACK2) gfx->fillRect(x + c[0] * s, y + c[1] * s, s, s, INK_K);
    if (pet.eggRarity() >= R_RARO) {
      const char *rar = (pet.eggRarity() == R_LEGENDARIO) ? T(S_EGG_LEGEND) : T(S_EGG_RARE);
      gfx->setTextColor(pet.eggRarity() == R_LEGENDARIO ? UI_BAR_WARN : 0x4C98);
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(rar) * 6, 316);
      gfx->print(rar);
    }
    char reg[24];
    snprintf(reg, sizeof(reg), T(S_POKEDEX_FMT), pet.registeredCount(), DEX_COUNT);
    gfx->fillRect(0, 312, 466, 154, gNight ? UI_BG_NIGHT : UI_BG_DAY);
    gfx->setTextColor(inkColor());
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(reg) * 6, 348);
    gfx->print(reg);
    drawStepsHud();
  } else {
    const DexEntry &d = DEX_TBL[pet.speciesId];
    char name[28];
    const char *base = pet.nick[0] ? pet.nick : dexName(pet.speciesId);
    snprintf(name, sizeof(name), T(S_NAME_FMT), pet.shiny ? "*" : "", base, pet.level());
    drawHeader(name, gNight ? UI_INK_NIGHT : d.accent, statusMsg());
    drawStreakBadge();
    drawStepsHud();
    drawPet();
    drawBath();
    drawPoops();
    drawExpeditionHud();
    // Leave the landscape visible until the bottom-edge swipe reveals the panel.
    if (bottomPanelVisible) {
      gfx->fillRect(0, 312, 466, 154, gNight ? UI_BG_NIGHT : UI_BG_DAY);
      drawBars();
      drawButtons();
    }
    drawCelebration();
    drawPetEvent();
    drawBerryFeedFeedback();
    if (pet.wantEvolveButton()) drawEvolveButton();        // CTA rojo: evolucionar
    else if (pet.canRunawayNow()) drawRunawayButton();     // CTA sombrio: escapada (abandono)
    else if (pet.wantFarewellButton()) drawFarewellButton();  // CTA dorado: despedida
  }

  if (morningUntil) {
    if (deadlineReached(millis(), morningUntil)) morningUntil = 0;
    else {
      const char *hello = T(S_GOOD_MORNING);
      gfx->fillRoundRect(90, 78, 286, 44, 14, UI_WHITE);
      gfx->drawRoundRect(90, 78, 286, 44, 14, inkColor());
      gfx->setTextColor(inkColor());
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(hello) * 6, 92);
      gfx->print(hello);
    }
  }

  if (wildPromptUntil) {
    if (deadlineReached(millis(), wildPromptUntil)) wildPromptUntil = 0;
    else drawWildPrompt();
  }

  // selector de comida
  if (feedMenuUntil) {
    if (deadlineReached(millis(), feedMenuUntil)) {
      feedMenuUntil = 0;
    } else {
      gfx->fillRoundRect(101, 288, 264, 64, 14, UI_WHITE);
      gfx->drawRoundRect(101, 288, 264, 64, 14, inkColor());
      drawButtonIcon48(ORAN_PIXELS, ORAN_PALETTE, 110, 296);
      drawButtonIcon48(PECHA_PIXELS, PECHA_PALETTE, 176, 296);
      drawButtonIcon48(CHERI_PIXELS, CHERI_PALETTE, 242, 296);
      drawButtonIcon48(RARE_CANDY_PIXELS, RARE_CANDY_PALETTE, 308, 296);
    }
  }

  // dialogo "soltar?" (pulsacion larga sobre el bicho)
  if (confirmUntil) {
    if (deadlineReached(millis(), confirmUntil)) {
      confirmUntil = 0;
    } else {
      gfx->fillRoundRect(94, 168, 278, 152, 16, UI_WHITE);
      gfx->drawRoundRect(94, 168, 278, 152, 16, UI_INK);
      char q[28];
      snprintf(q, sizeof(q), T(S_RELEASE_FMT), dexName(pet.speciesId));
      gfx->setTextColor(UI_INK);
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(q) * 6, 196);
      gfx->print(q);
      gfx->fillRoundRect(118, 252, 100, 52, 12, UI_BAR_OK);
      gfx->setTextColor(UI_WHITE);
      gfx->setCursor(118 + (100 - (int)strlen(T(S_YES)) * 12) / 2, 270);
      gfx->print(T(S_YES));
      gfx->fillRoundRect(248, 252, 100, 52, 12, UI_BAR_BAD);
      gfx->setCursor(248 + (100 - (int)strlen(T(S_NO)) * 12) / 2, 270);
      gfx->print(T(S_NO));
    }
  }

  // dialogo de decision (evolucionar/mantener, despedirse/quedaros)
  if (choiceKind) {
    if (deadlineReached(millis(), choiceUntil)) choiceKind = 0;
    else drawChoiceDialog();
  }

  flushStampedFrame();
}

// ---------- left-edge navigation and shop preview ----------

struct SdMoveReader {
  File &file;
  bool read(uint32_t offset, void *out, size_t length) {
    return file.seek(offset) && file.read((uint8_t *)out, length) == length;
  }
};

bool prepareContest() {
  contestRound.reset();
  if (pet.isEgg() || pet.speciesId < 1 || pet.speciesId > DEX_COUNT) return false;
  moveCachedSpecies = -1;
  refreshMoveCard(); // only fills vacant level-eligible partner slots
  if (!moveCatalogFile) return false;
  bool hasPlayerMove = false;
  for (uint16_t id : pet.knownMoves) if (id) hasPlayerMove = true;
  if (!hasPlayerMove) return false;
  SdMoveReader reader{moveCatalogFile};
  MoveCatalog<SdMoveReader> catalog(reader);
  return catalog.begin() && catalog.complete(moveCatalogFile.size()) &&
         contestBotMoves(catalog, 303, contestRound.botMoves[0]) &&
         contestBotMoves(catalog, 376, contestRound.botMoves[1]);
}

bool playContestRound(uint16_t moveId, uint8_t judge) {
  if (!contestReady || contestRound.phase != CONTEST_CHOOSE) return false;
  bool equipped = false;
  for (uint16_t id : pet.knownMoves) if (id == moveId) equipped = true;
  if (!equipped) return false;
  MoveInfo player, bot[2];
  if (!getMoveInfo(moveId, player) ||
      !getMoveInfo(contestRound.botMove(0), bot[0]) ||
      !getMoveInfo(contestRound.botMove(1), bot[1])) return false;
  const uint8_t appeal[2] = {bot[0].appeal, bot[1].appeal};
  const uint8_t types[2] = {bot[0].contestType, bot[1].contestType};
  const uint8_t effects[CONTEST_PARTICIPANTS] = {
    player.effectId, bot[0].effectId, bot[1].effectId
  };
  const uint8_t judges[2] = {(uint8_t)random(3), (uint8_t)random(3)};
  uint8_t randomOrder[CONTEST_PARTICIPANTS] = {0, 1, 2};
  if (contestRound.randomNext) {
    for (uint8_t i = 0; i < CONTEST_PARTICIPANTS - 1; ++i) {
      uint8_t j = i + (uint8_t)random(CONTEST_PARTICIPANTS - i);
      uint8_t temp = randomOrder[i]; randomOrder[i] = randomOrder[j]; randomOrder[j] = temp;
    }
  }
  return contestRound.submit(moveId, player.appeal, player.contestType,
                             judge, appeal, types, judges, effects, randomOrder);
}

void drawContestAppealHeart(int x, int y) {
  gfx->fillCircle(x + 4, y + 4, 4, UI_BAR_BAD);
  gfx->fillCircle(x + 12, y + 4, 4, UI_BAR_BAD);
  gfx->fillTriangle(x, y + 6, x + 16, y + 6, x + 8, y + 16, UI_BAR_BAD);
}

void drawContestPreview() {
  navDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  if (contestRound.phase == CONTEST_CATEGORY) {
    gfx->setTextColor(UI_INK); gfx->setTextSize(3);
    gfx->setCursor(CX - 126, 41); gfx->print("CONTEST TYPE");
    static const char *const labels[5] = {"COOL", "BEAUTY", "CUTE", "SMART", "TOUGH"};
    for (int i = 0; i < 5; ++i) {
      int y = CONTEST_CATEGORY_TOP + i * CONTEST_CATEGORY_STEP;
      gfx->fillRoundRect(CONTEST_CATEGORY_X, y, CONTEST_CATEGORY_W,
                         CONTEST_CATEGORY_H, 11, UI_WHITE);
      gfx->drawRoundRect(CONTEST_CATEGORY_X, y, CONTEST_CATEGORY_W,
                         CONTEST_CATEGORY_H, 11, UI_INK);
      gfx->setTextColor(UI_INK); gfx->setTextSize(2);
      gfx->setCursor(CX - (int)strlen(labels[i]) * 6, y + 17); gfx->print(labels[i]);
    }
    drawProfileBackButton();
    flushStampedFrame(); return;
  }
  if (contestRound.phase != CONTEST_CHOOSE) {
    const char *names[CONTEST_PARTICIPANTS] = {
      pet.nick[0] ? pet.nick : dexName(pet.speciesId), "Mawile", "Metagross"
    };
    bool log = contestRound.phase == CONTEST_LOG;
    for (uint8_t row = 0; row < (log ? contestRound.visibleEvents : CONTEST_PARTICIPANTS); ++row) {
      int y = log ? CONTEST_LOG_TOP + contestLogRowOffset(contestRound, row) - contestLogScroll
                  : 106 + row * 92;
      int height = log ? contestLogRowHeight(contestRound, row) : 80;
      if (log && (y >= CONTEST_LOG_BOTTOM || y + height <= CONTEST_LOG_TOP)) continue;
      gfx->fillRoundRect(86, y, 294, height, 12, UI_WHITE);
      gfx->drawRoundRect(86, y, 294, height, 12, UI_INK);
      gfx->setTextColor(UI_INK); gfx->setTextSize(2);
      ContestLogEntry logEntry = log ? contestRound.logEvent(row) :
                                      ContestLogEntry{CONTEST_LOG_APPEAL, 0, 0};
      if (log && logEntry.kind == CONTEST_LOG_APPEAL) {
        uint8_t performer = logEntry.participant;
        MoveInfo move;
        const ContestEvent &event = contestRound.events[performer];
        if (!getMoveInfo(event.moveId, move)) continue;
        gfx->setCursor(99, y + 9); gfx->printf("%s appealed to", names[performer]);
        gfx->setCursor(99, y + 33); gfx->printf("Judge #%u with", event.judge + 1);
        gfx->setCursor(99, y + 57); gfx->print(move.name);
        char gained[12], total[20];
        snprintf(gained, sizeof(gained), "+%u", event.appeal);
        snprintf(total, sizeof(total), "Total: %u", contestRound.roundStartTotals[performer] + event.appeal);
        gfx->setCursor(99, y + 92); gfx->print(gained);
        drawContestAppealHeart(99 + (int)strlen(gained) * 12 + 7, y + 90);
        gfx->setCursor(99, y + 125); gfx->print(total);
        drawContestAppealHeart(99 + (int)strlen(total) * 12 + 7, y + 123);
      } else if (log && logEntry.kind == CONTEST_LOG_EFFECT) {
        uint8_t participant = logEntry.participant;
        if (participant >= CONTEST_PARTICIPANTS) continue;
        const ContestEvent &event = contestRound.events[participant];
        MoveInfo move;
        if (!getMoveInfo(event.moveId, move)) continue;
        gfx->setTextColor(UI_INK); gfx->setTextSize(2);
        // Separate lines avoid shrinking names like Metagross or long moves.
        gfx->setCursor(99, y + 10); gfx->printf("%s:", names[participant]);
        gfx->setCursor(99, y + 35); gfx->print(move.name);
        int pos = 0;
        for (int line = 0; line < 3 && pos >= 0; ++line) {
          char text[MOVE_EFFECT_LINE_CHARS + 1];
          pos = moveEffectLine(move.effect, pos, text);
          if (!text[0]) break;
          gfx->setCursor(99, y + 73 + line * 22); gfx->print(text);
        }
      } else if (log && logEntry.kind == CONTEST_LOG_CHANGE) {
        uint8_t participant = logEntry.participant;
        if (participant >= CONTEST_PARTICIPANTS ||
            logEntry.change >= contestRound.events[participant].changeCount) continue;
        const ContestVoltageChange &change = contestRound.events[participant].changes[logEntry.change];
        gfx->setCursor(99, y + 11); gfx->printf("Judge #%u Voltage", change.judge + 1);
        gfx->setCursor(99, y + 42);
        gfx->printf("%u -> %u", change.before, change.after);
      } else if (log && logEntry.kind == CONTEST_LOG_VOLTAGE) {
        uint8_t participant = logEntry.participant;
        if (participant >= CONTEST_PARTICIPANTS) continue;
        const ContestEvent &event = contestRound.events[participant];
        gfx->setCursor(99, y + 11); gfx->printf("Judge #%u MAX VOLTAGE", event.judge + 1);
        gfx->setCursor(99, y + 40);
        gfx->printf("%s +%u", names[participant], event.voltageBonus);
        char label[40];
        snprintf(label, sizeof(label), "%s +%u", names[participant], event.voltageBonus);
        drawContestAppealHeart(99 + (int)strlen(label) * 12 + 7, y + 38);
      } else if (log) {
        uint8_t judge = logEntry.judge;
        gfx->setCursor(99, y + 11); gfx->printf("Judge #%u awarded", judge + 1);
        int line = 0;
        for (uint8_t i = 0; i < CONTEST_PARTICIPANTS; ++i) {
          if (contestRound.events[i].judge != judge) continue;
          char award[36];
          snprintf(award, sizeof(award), "%s +%u", names[i], contestRound.events[i].judgeBonus);
          int lineY = y + 40 + line * 30;
          gfx->setCursor(99, lineY); gfx->print(award);
          drawContestAppealHeart(99 + (int)strlen(award) * 12 + 7, lineY - 2);
          ++line;
        }
      } else {
        uint8_t participant = contestRound.place(row);
        gfx->setCursor(100, y + 24);
        gfx->printf("%u. %s", row + 1, names[participant]);
        gfx->setCursor(100, y + 51);
        gfx->printf("%u Appeal", contestRound.totals[participant]);
      }
    }
    if (log) {
      // Mask scroll overflow, keeping the header and bottom action fixed.
      gfx->fillRect(0, 0, 466, CONTEST_LOG_TOP, UI_BG_DAY);
      gfx->fillRect(0, CONTEST_LOG_BOTTOM, 466, 466 - CONTEST_LOG_BOTTOM, UI_BG_DAY);
    }
    gfx->setTextColor(UI_INK); gfx->setTextSize(3);
    const char *heading = log ? "ROUND LOG" : "RESULTS";
    gfx->setCursor(CX - (int)strlen(heading) * 9, 35); gfx->print(heading);
    gfx->fillRoundRect(CONTEST_ACTION_X, CONTEST_ACTION_Y,
                       CONTEST_ACTION_W, CONTEST_ACTION_H, 12, UI_BAR_OK);
    gfx->drawRoundRect(CONTEST_ACTION_X, CONTEST_ACTION_Y,
                       CONTEST_ACTION_W, CONTEST_ACTION_H, 12, UI_INK);
    gfx->setTextColor(UI_INK); gfx->setTextSize(2);
    const char *button = contestRound.phase == CONTEST_RESULTS ? "HOME" :
                         contestRound.visibleEvents < contestRound.logEventCount() ? "NEXT" : "NEXT ROUND";
    gfx->setCursor(CX - (int)strlen(button) * 6, CONTEST_ACTION_Y + 13); gfx->print(button);
    flushStampedFrame();
    return;
  }
  if (!contestReady) {
    gfx->setTextColor(UI_INK); gfx->setTextSize(2);
    gfx->setCursor(101, 193); gfx->print("CONTEST DATA MISSING");
    gfx->setCursor(119, 233); gfx->print("TAP TO RETURN");
    flushStampedFrame(); return;
  }
  gfx->setTextColor(UI_INK); gfx->setTextSize(3);
  const char *title = T(S_CONTEST);
  gfx->setCursor(CX - (int)strlen(title) * 9, 43); gfx->print(title);

  // Every new contest starts with all three judges at zero voltage.
  for (int i = 0; i < 3; ++i) {
    int x = CONTEST_JUDGE_X[i];
    gfx->fillRoundRect(x, CONTEST_JUDGE_TOP, CONTEST_JUDGE_W, CONTEST_JUDGE_H,
                       12, UI_WHITE);
    gfx->drawRoundRect(x, CONTEST_JUDGE_TOP, CONTEST_JUDGE_W, CONTEST_JUDGE_H, 12, UI_INK);
    gfx->setTextColor(UI_INK); gfx->setTextSize(2);
    gfx->setCursor(x + 33, CONTEST_JUDGE_TOP + 12);
    gfx->printf("J%d", i + 1);
    gfx->setTextSize(1); gfx->setCursor(x + 21, CONTEST_JUDGE_TOP + 42);
    gfx->print("VOLTAGE");
    for (int pip = 0; pip < CONTEST_VOLTAGE_MAX; ++pip) {
      int px = x + CONTEST_VOLTAGE_INSET + pip * CONTEST_VOLTAGE_STEP;
      gfx->fillCircle(px, CONTEST_JUDGE_TOP + 65, CONTEST_VOLTAGE_RADIUS,
                      pip < contestRound.voltage[i] ? UI_BAR_WARN : UI_WHITE);
      gfx->drawCircle(px, CONTEST_JUDGE_TOP + 65, CONTEST_VOLTAGE_RADIUS, UI_INK);
    }
  }

  // Use the partner's actual four equipped slots; leave vacant slots empty.
  for (int i = 0; i < MOVE_SLOT_COUNT; ++i) {
    int x = CONTEST_MOVE_X[i % 2], y = CONTEST_MOVE_Y[i / 2];
    gfx->fillRoundRect(x, y, CONTEST_MOVE_W, CONTEST_MOVE_H, 10, UI_WHITE);
    gfx->drawRoundRect(x, y, CONTEST_MOVE_W, CONTEST_MOVE_H, 10, UI_INK);
    MoveInfo info;
    if (!pet.knownMoves[i]) continue;
    if (!getMoveInfo(pet.knownMoves[i], info)) {
      gfx->setTextColor(UI_TRACK); gfx->setTextSize(2);
      gfx->setCursor(x + 51, y + 22); gfx->print("?");
      continue;
    }
    const char *name = info.name;
    const char *space = strchr(name, ' ');
    if (space) {
      char first[20];
      snprintf(first, sizeof(first), "%.*s", (int)(space - name), name);
      const char *second = space + 1;
      int fontSize = strlen(first) > 9 || strlen(second) > 9 ? 1 : 2;
      gfx->setTextColor(UI_INK); gfx->setTextSize(fontSize);
      int charW = 6 * fontSize;
      gfx->setCursor(x + (CONTEST_MOVE_W - (int)strlen(first) * charW) / 2, y + 8);
      gfx->print(first);
      gfx->setCursor(x + (CONTEST_MOVE_W - (int)strlen(second) * charW) / 2, y + 33);
      gfx->print(second);
    } else {
      int fontSize = strlen(name) > 9 ? 1 : 2;
      gfx->setTextColor(UI_INK); gfx->setTextSize(fontSize);
      gfx->setCursor(x + (CONTEST_MOVE_W - (int)strlen(name) * 6 * fontSize) / 2, y + 22);
      gfx->print(name);
    }
  }
  if (contestSelectedMove >= 0) {
    MoveInfo move;
    if (!getMoveInfo(pet.knownMoves[contestSelectedMove], move)) {
      contestSelectedMove = -1;
      flushStampedFrame();
      return;
    }
    gfx->fillRoundRect(CONTEST_MODAL_X, CONTEST_MODAL_Y,
                       CONTEST_MODAL_W, CONTEST_MODAL_H, 18, UI_WHITE);
    gfx->drawRoundRect(CONTEST_MODAL_X, CONTEST_MODAL_Y,
                       CONTEST_MODAL_W, CONTEST_MODAL_H, 18, UI_INK);
    gfx->setTextColor(UI_INK); gfx->setTextSize(2);
    gfx->setCursor(CX - (int)strlen(move.name) * 6, CONTEST_MODAL_Y + 23);
    gfx->print(move.name);
    gfx->fillRoundRect(171, CONTEST_MODAL_Y + 59, 124, 34, 10, UI_BAR_WARN);
    gfx->setTextColor(UI_INK);
    static const char *const categories[6] = {"-", "COOL", "BEAUTY", "CUTE", "SMART", "TOUGH"};
    const char *category = move.contestType <= 5 ? categories[move.contestType] : "-";
    gfx->setCursor(CX - (int)strlen(category) * 6, CONTEST_MODAL_Y + 66);
    gfx->print(category);
    // Base appeal shown here; move effects and judge awards resolve on use.
    if (move.appeal == 0) {
      gfx->setCursor(CX - 12, CONTEST_MODAL_Y + 103); gfx->print("0");
    } else {
      for (uint8_t heart = 0; heart < move.appeal && heart < 6; ++heart)
        drawContestAppealHeart(CX - move.appeal * 11 + heart * 22, CONTEST_MODAL_Y + 103);
    }
    gfx->setTextSize(2);
    int pos = 0;
    for (int line = 0; line < 3 && pos >= 0; ++line) {
      char text[MOVE_EFFECT_LINE_CHARS + 1];
      pos = moveEffectLine(move.effect, pos, text);
      if (!text[0]) break;
      gfx->setCursor(CX - (int)strlen(text) * 6, CONTEST_MODAL_Y + 133 + line * 21);
      gfx->print(text);
    }
    if (!contestRound.canUse(0, move.id)) {
      gfx->setTextColor(UI_BAR_BAD); gfx->setTextSize(1);
      gfx->setCursor(151, CONTEST_MODAL_Y + 194); gfx->print("CANNOT REPEAT MOVE");
    }
    for (int i = 0; i < 4; ++i) {
      int x = CONTEST_MODAL_BUTTON_X[i];
      gfx->fillRoundRect(x, CONTEST_MODAL_BUTTON_Y, CONTEST_MODAL_BUTTON_W,
                         CONTEST_MODAL_BUTTON_H, 10, i ? UI_BAR_OK : UI_BAR_BAD);
      gfx->drawRoundRect(x, CONTEST_MODAL_BUTTON_Y, CONTEST_MODAL_BUTTON_W,
                         CONTEST_MODAL_BUTTON_H, 10, UI_INK);
      if (i == 0) {
        // Red X: dismiss the preview, no judge chosen.
        int cx = x + CONTEST_MODAL_BUTTON_W / 2;
        int cy = CONTEST_MODAL_BUTTON_Y + CONTEST_MODAL_BUTTON_H / 2;
        for (int offset = -1; offset <= 1; ++offset) {
          gfx->drawLine(cx - 9, cy - 9 + offset, cx + 9, cy + 9 + offset, UI_WHITE);
          gfx->drawLine(cx - 9, cy + 9 + offset, cx + 9, cy - 9 + offset, UI_WHITE);
        }
      } else {
        gfx->setTextColor(UI_INK); gfx->setTextSize(2);
        gfx->setCursor(x + (CONTEST_MODAL_BUTTON_W - 12) / 2,
                       CONTEST_MODAL_BUTTON_Y + 12);
        gfx->print(i);
      }
    }
  }
  flushStampedFrame();
}

void drawNavPage() {
  navDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  const StrId choices[NAV_COUNT] = { S_INVENTORY, S_POKEDEX, S_COOK, S_SHOP, S_GATHER, S_DAYCARE, S_CONTEST };
  for (int i = 0; i < NAV_COUNT; i++) {
    int y = NAV_TOP + i * NAV_STEP - navScroll;
    if (y >= NAV_BOTTOM || y + NAV_TILE_H <= NAV_TOP) continue;
    bool ready = true;
    gfx->fillRoundRect(88, y, 290, NAV_TILE_H, 14, ready ? UI_WHITE : UI_TRACK);
    gfx->drawRoundRect(88, y, 290, NAV_TILE_H, 14, UI_INK);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    const char *label = T(choices[i]);
    gfx->setCursor(CX - (int)strlen(label) * 6, ready ? y + 23 : y + 8);
    gfx->print(label);
    if (!ready) {
      gfx->setTextSize(1);
      const char *soon = T(S_COMING_SOON);
      gfx->setCursor(CX - (int)strlen(soon) * 3, y + 38);
      gfx->print(soon);
    }
  }
  // Mask the moving content outside the list viewport; title and BACK stay fixed.
  gfx->fillRect(0, 0, 466, NAV_TOP, UI_BG_DAY);
  gfx->fillRect(0, NAV_BOTTOM, 466, 466 - NAV_BOTTOM, UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  const char *title = T(S_NAV_TITLE);
  gfx->setCursor(CX - (int)strlen(title) * 9, 40);
  gfx->print(title);
  drawProfileBackButton();
  flushStampedFrame();
}

// Cache owned icons once per visit; scrolling only redraws the framebuffer.
void loadInventoryBerryImages() {
  inventoryBerryLoadedMask = 0;
  if (!sdReady) return;
  if (!inventoryBerryPixels)
    inventoryBerryPixels = (uint16_t *)ps_malloc((size_t)BERRY_COUNT * 48 * 48 * sizeof(uint16_t));
  if (!inventoryBerryPixels) return;
  for (int i = 0; i < BERRY_COUNT; ++i) {
    if (!pet.berryCounts[i]) continue;
    char path[32];
    snprintf(path, sizeof(path), "/%s.rgb565", BERRY_NAMES[i]);
    File f = SD_MMC.open(path, FILE_READ);
    if (!f) continue;
    uint8_t header[6];
    bool valid = f.size() == 6 + 48 * 48 * 2 && f.read(header, sizeof(header)) == sizeof(header) &&
                 memcmp(header, "TPBR\x30\x30", sizeof(header)) == 0;
    if (valid && f.read((uint8_t *)(inventoryBerryPixels + i * 48 * 48), 48 * 48 * 2) == 48 * 48 * 2)
      inventoryBerryLoadedMask |= (1UL << i);
    f.close();
  }
}

int inventoryMaxScroll() {
  uint8_t berries[BERRY_COUNT];
  uint8_t ingredients[INGREDIENT_COUNT];
  uint8_t owned = inventoryCategory == 0
      ? ownedBerryIds(pet.berryCounts, berries)
      : ownedIngredientIds(pet.ingredientCounts, ingredients);
  return berryMaxScroll(owned, INVENTORY_BOTTOM - INVENTORY_TOP,
                        INVENTORY_ROW_STEP, INVENTORY_TILE_H);
}

void loadCookRecipeImages() {
  cookRecipeLoadedMask = 0;
  if (!sdReady) return;
  if (!cookRecipePixels)
    cookRecipePixels = (uint16_t *)ps_malloc((size_t)COOK_RECIPES_PER_CATEGORY * 96 * 96 * sizeof(uint16_t));
  if (!cookRecipePixels) return;
  for (uint8_t slot = 0; slot < COOK_RECIPES_PER_CATEGORY; ++slot) {
    uint8_t recipe = cookGridPage * COOK_RECIPES_PER_CATEGORY + slot;
    File file = SD_MMC.open(String("/") + COOK_RECIPES[recipe].file, FILE_READ);
    if (!file) continue;
    uint8_t header[8];
    bool valid = file.size() == 8 + 96 * 96 * 2 &&
                 file.read(header, sizeof(header)) == sizeof(header) &&
                 memcmp(header, "TPCR\x60\x00\x60\x00", sizeof(header)) == 0;
    if (valid && file.read((uint8_t *)(cookRecipePixels + (size_t)slot * 96 * 96),
                           96 * 96 * 2) == 96 * 96 * 2)
      cookRecipeLoadedMask |= (1u << slot);
    file.close();
  }
}

void closeCookPage() {
  cookOpen = false;
  cookFromBerries = false;
  selectedCookRecipe = -1;
  if (cookRecipePixels) { free(cookRecipePixels); cookRecipePixels = nullptr; }
  cookRecipeLoadedMask = 0;
}

void openCookFromBerries() {
  if (inventoryBerryPixels) { free(inventoryBerryPixels); inventoryBerryPixels = nullptr; }
  inventoryBerryLoadedMask = 0;
  berriesOpen = false;
  cookOpen = true;
  cookFromBerries = true;
  cookGridPage = 0; cookScroll = 0;
  selectedCookRecipe = -1;
  loadCookRecipeImages();
  navDirty = true;
}

void returnCookToBerries() {
  closeCookPage();
  berriesOpen = true;
  selectedFeedBerry = -1;
  loadInventoryBerryImages();
  navDirty = true;
}

void drawCookIcon(uint8_t recipe, int x, int y) {
  uint8_t slot = recipe % COOK_RECIPES_PER_CATEGORY;
  if (!cookRecipePixels || !(cookRecipeLoadedMask & (1u << slot))) return;
  gfx->draw16bitRGBBitmapWithTranColor(x, y,
      cookRecipePixels + (size_t)slot * 96 * 96, 0, 96, 96);
}

void drawFoodPageDots(uint8_t page) {
  // Above BACK and outside the recipe/list viewport on the round display.
  for (uint8_t i = 0; i < 2; ++i) {
    int x = CX + (i == 0 ? -12 : 12);
    if (i == page) gfx->fillCircle(x, 396, 4, UI_INK);
    else gfx->drawCircle(x, 396, 4, UI_INK);
  }
}

void drawCookPage() {
  navDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  const char *title = T(S_COOK);
  const StrId categories[COOK_GRID_PAGE_COUNT] = {
    S_COND_COOL, S_COND_TOUGH, S_COND_BEAUTY, S_COND_SMART, S_COND_CUTE
  };
  const char *flavors[COOK_GRID_PAGE_COUNT] = {"SPICY", "SOUR", "DRY", "BITTER", "SWEET"};
  const StrId stats[5] = {S_COND_COOL, S_COND_BEAUTY, S_COND_CUTE,
                          S_COND_SMART, S_COND_TOUGH};
  for (uint8_t slot = 0; slot < COOK_GRID_PER_PAGE; ++slot) {
    uint8_t recipe = cookGridPage * COOK_GRID_PER_PAGE + slot;
    int x = COOK_GRID_X[slot % 2];
    int y = COOK_GRID_TOP + (slot / 2) * COOK_GRID_ROW_STEP - cookScroll;
    if (y >= COOK_GRID_BOTTOM || y + COOK_GRID_H <= COOK_GRID_TOP) continue;
    gfx->fillRoundRect(x, y, COOK_GRID_W, COOK_GRID_H, 12, UI_WHITE);
    gfx->drawRoundRect(x, y, COOK_GRID_W, COOK_GRID_H, 12, UI_INK);
    drawCookIcon(recipe, x + 22, y + 13);
  }
  // Do not let partially visible tiles draw across the title or page controls.
  gfx->fillRect(0, 0, 466, COOK_GRID_TOP, UI_BG_DAY);
  gfx->fillRect(0, COOK_GRID_BOTTOM, 466, 466 - COOK_GRID_BOTTOM, UI_BG_DAY);
  gfx->setTextColor(UI_INK); gfx->setTextSize(3);
  gfx->setCursor(CX - (int)strlen(title) * 9, 27); gfx->print(title);
  gfx->setTextSize(2);
  char subtitle[32];
  snprintf(subtitle, sizeof(subtitle), "%s - %s", T(categories[cookGridPage]), flavors[cookGridPage]);
  gfx->setCursor(CX - (int)strlen(subtitle) * 6, 68); gfx->print(subtitle);
  if (selectedCookRecipe < 0) {
    for (uint8_t i = 0; i < COOK_GRID_PAGE_COUNT; ++i) {
      int x = CX + (2 * (int)i - (COOK_GRID_PAGE_COUNT - 1)) * 10;
      if (cookGridPage == i) gfx->fillCircle(x, 380, 4, UI_INK);
      else gfx->drawCircle(x, 380, 4, UI_INK);
    }
    if (cookFromBerries) drawFoodPageDots(1);
  }
  drawProfileBackButton();
  if (selectedCookRecipe >= 0) {
    uint8_t recipe = (uint8_t)selectedCookRecipe;
    gfx->fillRoundRect(74, 92, 318, 298, 16, UI_WHITE);
    gfx->drawRoundRect(74, 92, 318, 298, 16, UI_INK);
    gfx->setTextColor(UI_INK); gfx->setTextSize(2);
    const char *name = COOK_RECIPES[recipe].name;
    uint8_t nameSize = strlen(name) > 25 ? 1 : 2;
    gfx->setTextSize(nameSize);
    gfx->setCursor(CX - (int)strlen(name) * nameSize * 3, 103);
    gfx->print(name);
    drawCookIcon(recipe, 90, 140);
    gfx->setTextSize(2);
    gfx->setCursor(202, 172);
    gfx->printf("+5 %s", T(stats[COOK_RECIPES[recipe].condition]));
    gfx->setTextSize(1);
    gfx->setCursor(202, 201); gfx->print(COOK_RECIPES[recipe].flavor);
    gfx->setTextSize(2);
    const uint8_t order[4] = {milk, apple, egg, cacao};
    for (uint8_t j = 0; j < 4; ++j) {
      int x = j % 2 ? 246 : 100, y = j / 2 ? 290 : 252;
      gfx->setCursor(x, y);
      gfx->printf("%s %u/1", INGREDIENT_NAMES[order[j]], pet.ingredientCounts[order[j]]);
    }
    bool ready = canCookRecipe(pet.ingredientCounts);
    int backX = ready ? 100 : 171;
    gfx->fillRoundRect(backX, 338, 124, 44, 9, UI_BG_DAY);
    gfx->setCursor(backX + 33, 350); gfx->print(T(S_PROFILE_BACK));
    if (ready) {
      gfx->fillRoundRect(244, 338, 124, 44, 9, UI_BAR_OK);
      gfx->setCursor(276, 350); gfx->print(T(S_COOK));
    }
  }
  flushStampedFrame();
}

void drawBerriesPage() {
  navDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  uint8_t ids[BERRY_COUNT];
  uint8_t count = ownedBerryIds(pet.berryCounts, ids);
  for (uint8_t slot = 0; slot < count; ++slot) {
    int x = 70, y = INVENTORY_TOP + slot * INVENTORY_ROW_STEP - berriesScroll;
    if (y >= INVENTORY_BOTTOM || y + INVENTORY_TILE_H <= INVENTORY_TOP) continue;
    uint8_t id = ids[slot];
    gfx->fillRoundRect(x, y, 326, INVENTORY_TILE_H, 10, UI_WHITE);
    gfx->drawRoundRect(x, y, 326, INVENTORY_TILE_H, 10, UI_TRACK);
    if (inventoryBerryPixels && (inventoryBerryLoadedMask & (1UL << id)))
      gfx->draw16bitRGBBitmapWithTranColor(x + 6, y + 15,
          inventoryBerryPixels + id * 48 * 48, 0, 48, 48);
    else if (id == oran) drawButtonIcon48(ORAN_PIXELS, ORAN_PALETTE, x + 6, y + 15);
    else if (id == pecha) drawButtonIcon48(PECHA_PIXELS, PECHA_PALETTE, x + 6, y + 15);
    else if (id == cheri) drawButtonIcon48(CHERI_PIXELS, CHERI_PALETTE, x + 6, y + 15);
    char name[20];
    snprintf(name, sizeof(name), "%s", BERRY_NAMES[id]);
    name[0] = (char)toupper((unsigned char)name[0]);
    gfx->setTextColor(UI_INK); gfx->setTextSize(3);
    gfx->setCursor(x + 78, y + 12); gfx->print(name);
    gfx->setTextSize(2); gfx->setCursor(x + 78, y + 49);
    gfx->printf("x%u", pet.berryCounts[id]);
  }
  gfx->fillRect(0, 0, 466, INVENTORY_TOP, UI_BG_DAY);
  gfx->fillRect(0, INVENTORY_BOTTOM, 466, 466 - INVENTORY_BOTTOM, UI_BG_DAY);
  gfx->setTextColor(UI_INK); gfx->setTextSize(3);
  const char *title = "BERRIES";
  gfx->setCursor(CX - (int)strlen(title) * 9, 40); gfx->print(title);
  if (!count) {
    gfx->setTextColor(UI_TRACK); gfx->setTextSize(2);
    gfx->setCursor(CX - 30, 220); gfx->print("EMPTY");
  }
  if (selectedFeedBerry < 0) drawFoodPageDots(0);
  drawProfileBackButton();
  if (selectedFeedBerry >= 0) drawFeedBerryModal();
  flushStampedFrame();
}

void drawFeedBerryModal() {
  uint8_t id = (uint8_t)selectedFeedBerry;
  gfx->fillRoundRect(62, 90, 342, 306, 18, UI_WHITE);
  gfx->drawRoundRect(62, 90, 342, 306, 18, UI_INK);
  gfx->setTextColor(UI_INK); gfx->setTextSize(3);
  const char *name = BERRY_NAMES[id];
  gfx->setCursor(CX - (int)strlen(name) * 9, 108); gfx->print(name);
  if (inventoryBerryPixels && (inventoryBerryLoadedMask & (1UL << id)))
    gfx->draw16bitRGBBitmapWithTranColor(108, 151,
        inventoryBerryPixels + id * 48 * 48, 0, 48, 48);
  gfx->setTextSize(2);
  gfx->setCursor(237, 158); gfx->printf("OWNED %u", pet.berryCounts[id]);
  gfx->setCursor(174, 215); gfx->print("HOW MANY?");
  gfx->fillRoundRect(104, 245, 62, 55, 9, UI_BG_DAY);
  gfx->fillRoundRect(180, 245, 106, 55, 9, UI_BG_DAY);
  gfx->fillRoundRect(300, 245, 62, 55, 9, UI_BG_DAY);
  gfx->setCursor(128, 261); gfx->print("<");
  char amount[8]; snprintf(amount, sizeof(amount), "%u", feedQuantity);
  gfx->setCursor(233 - (int)strlen(amount) * 6, 261); gfx->print(amount);
  gfx->setCursor(324, 261); gfx->print(">");
  gfx->fillRoundRect(82, 331, 140, 53, 10, UI_BG_DAY);
  gfx->fillRoundRect(244, 331, 140, 53, 10, UI_BAR_OK);
  gfx->setTextColor(UI_INK);
  gfx->setCursor(116, 348); gfx->print("CANCEL");
  gfx->setCursor(290, 348); gfx->print("FEED");
}

void drawInventoryPage() {
  navDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  uint8_t berries[BERRY_COUNT];
  uint8_t ingredients[INGREDIENT_COUNT];
  uint8_t count = inventoryCategory == 0
      ? ownedBerryIds(pet.berryCounts, berries)
      : ownedIngredientIds(pet.ingredientCounts, ingredients);
  for (int slot = 0; slot < count; ++slot) {
    int x = 70;
    int y = INVENTORY_TOP + slot * INVENTORY_ROW_STEP - inventoryScroll;
    if (y >= INVENTORY_BOTTOM || y + INVENTORY_TILE_H <= INVENTORY_TOP) continue;
    uint8_t id = inventoryCategory == 0 ? berries[slot] : ingredients[slot];
    gfx->fillRoundRect(x, y, 326, INVENTORY_TILE_H, 10, UI_WHITE);
    gfx->drawRoundRect(x, y, 326, INVENTORY_TILE_H, 10, UI_TRACK);
    if (inventoryCategory == 0) {
      if (inventoryBerryPixels && (inventoryBerryLoadedMask & (1UL << id)))
        gfx->draw16bitRGBBitmapWithTranColor(x + 6, y + 15,
            inventoryBerryPixels + id * 48 * 48, 0, 48, 48);
      else if (id == oran) drawButtonIcon48(ORAN_PIXELS, ORAN_PALETTE, x + 6, y + 15);
      else if (id == pecha) drawButtonIcon48(PECHA_PIXELS, PECHA_PALETTE, x + 6, y + 15);
      else if (id == cheri) drawButtonIcon48(CHERI_PIXELS, CHERI_PALETTE, x + 6, y + 15);
      else { gfx->setTextColor(UI_INK); gfx->setTextSize(2);
             gfx->setCursor(x + 22, y + 31); gfx->print("?"); }
    } else if (shopIngredientPixels && (shopIngredientLoadedMask & (1UL << id)))
      gfx->draw16bitRGBBitmapWithTranColor(x + 6, y + 15,
          shopIngredientPixels + id * 48 * 48, 0, 48, 48);
    else { gfx->setTextColor(UI_INK); gfx->setTextSize(2);
           gfx->setCursor(x + 22, y + 31); gfx->print("?"); }
    char name[32];
    snprintf(name, sizeof(name), "%s", inventoryCategory == 0 ? BERRY_NAMES[id] : INGREDIENT_NAMES[id]);
    name[0] = (char)toupper((unsigned char)name[0]);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(strlen(name) > 17 ? 1 : strlen(name) > 13 ? 2 : 3);
    gfx->setCursor(x + 78, y + 12); gfx->print(name);
    gfx->setTextSize(2); gfx->setCursor(x + 78, y + 49);
    gfx->printf("x%u", inventoryCategory == 0 ? pet.berryCounts[id] : pet.ingredientCounts[id]);
  }
  // Mask content outside the list viewport; keep the title and BACK fixed.
  gfx->fillRect(0, 0, 466, INVENTORY_TOP, UI_BG_DAY);
  gfx->fillRect(0, INVENTORY_BOTTOM, 466, 466 - INVENTORY_BOTTOM, UI_BG_DAY);
  gfx->setTextColor(UI_INK); gfx->setTextSize(3);
  const char *title = T(S_INVENTORY);
  gfx->setCursor(CX - (int)strlen(title) * 9, 29); gfx->print(title);
  gfx->setTextSize(2); gfx->setTextColor(UI_TRACK);
  const char *category = inventoryCategory == 0 ? "BERRIES" : "INGREDIENTS";
  gfx->setCursor(CX - (int)strlen(category) * 6, 66); gfx->print(category);
  if (!count) {
    gfx->setTextColor(UI_TRACK); gfx->setTextSize(2);
    gfx->setCursor(CX - (int)strlen("EMPTY") * 6, 220); gfx->print("EMPTY");
  }
  for (int i = 0; i < 2; ++i) {
    int x = CX + (i == 0 ? -12 : 12);
    if (i == inventoryCategory) gfx->fillCircle(x, 385, 5, UI_INK);
    else gfx->drawCircle(x, 385, 4, UI_INK);
  }
  drawProfileBackButton();
  flushStampedFrame();
}

void drawShopPurchaseModal() {
  int id = shopSelectedIngredient;
  gfx->fillRoundRect(62, 90, 342, 306, 18, UI_WHITE);
  gfx->drawRoundRect(62, 90, 342, 306, 18, UI_INK);
  gfx->setTextColor(UI_INK);
  const char *name = INGREDIENT_NAMES[id];
  uint8_t size = strlen(name) > 17 ? 1 : strlen(name) > 13 ? 2 : 3;
  gfx->setTextSize(size);
  gfx->setCursor(CX - (int)strlen(name) * size * 3, 105); gfx->print(name);
  if (shopIngredientPixels && (shopIngredientLoadedMask & (1UL << id)))
    gfx->draw16bitRGBBitmapWithTranColor(108, 151,
        shopIngredientPixels + id * 48 * 48, 0, 48, 48);
  else {
    gfx->setTextSize(2); gfx->setCursor(125, 166); gfx->print("?");
  }
  gfx->setTextSize(2);
  gfx->setCursor(236, 152); gfx->print("PRICE");
  gfx->setCursor(252, 180); gfx->printf("$%u", INGREDIENT_PRICE);
  gfx->setCursor(174, 215); gfx->print("HOW MANY?");
  gfx->fillRoundRect(104, 245, 62, 55, 9, UI_BG_DAY);
  gfx->fillRoundRect(180, 245, 106, 55, 9, UI_BG_DAY);
  gfx->fillRoundRect(300, 245, 62, 55, 9, UI_BG_DAY);
  gfx->setCursor(128, 261); gfx->print("<");
  char amount[8]; snprintf(amount, sizeof(amount), "%u", shopQuantity);
  gfx->setCursor(233 - (int)strlen(amount) * 6, 261); gfx->print(amount);
  gfx->setCursor(324, 261); gfx->print(">");
  gfx->fillRoundRect(82, 331, 140, 53, 10, UI_BG_DAY);
  gfx->fillRoundRect(244, 331, 140, 53, 10,
                     (uint32_t)shopQuantity * INGREDIENT_PRICE <= pet.coins &&
                     shopQuantity <= UINT16_MAX - pet.ingredientCounts[id] ? UI_BAR_OK : UI_TRACK);
  gfx->setTextColor(UI_INK);
  gfx->setCursor(116, 348); gfx->print("CANCEL");
  gfx->setCursor(290, 348); gfx->print("BUY");
}

void loadShopIngredients() {
  shopIngredientLoadedMask = 0;
  if (!sdReady) return;
  if (!shopIngredientPixels)
    shopIngredientPixels = (uint16_t *)ps_malloc((size_t)INGREDIENT_COUNT * 48 * 48 * sizeof(uint16_t));
  if (!shopIngredientPixels) return;
  for (uint8_t i = 0; i < INGREDIENT_COUNT; ++i) {
    char path[40];
    snprintf(path, sizeof(path), "/%s.rgb565", INGREDIENT_FILES[i]);
    File f = SD_MMC.open(path, FILE_READ);
    if (!f) continue;
    uint8_t header[6];
    bool valid = f.size() == 6 + 48 * 48 * 2 && f.read(header, sizeof(header)) == sizeof(header) &&
                 memcmp(header, "TPIN\x30\x30", sizeof(header)) == 0;
    if (valid && f.read((uint8_t *)(shopIngredientPixels + i * 48 * 48), 48 * 48 * 2) == 48 * 48 * 2)
      shopIngredientLoadedMask |= (1UL << i);
    f.close();
  }
}

void drawShopPage() {
  navDirty = false;
  // Full-screen shop interior. Arduino_Canvas reads this flash bitmap but its
  // API requires a non-const pointer.
  gfx->draw16bitRGBBitmap(0, 0, const_cast<uint16_t *>(MART_PIXELS), MART_WIDTH, MART_HEIGHT);
  // One floor tile behind the old position, in front of the second fridge.
  const int partnerX = 186, partnerGround = 170;
  const PmdAct &idle = pmd.acts[PMD_IDLE];
  // PMD idle frames often have transparent padding below their feet; a.base
  // anchors visible art. Don't reject those sprites or they fall back to a
  // static thumbnail instead of animating.
  if (pmd.loaded && idle.frames && idle.w * 2 <= 82 && idle.h * 2 <= 100 &&
      (idle.base ? idle.base : idle.h) * 2 <= 86) {
    drawPmdAct(PMD_IDLE, partnerX, partnerGround, millis(), true, false, 2);
  } else {
    const uint8_t *thumb = thumbs.get(pet.speciesId);
    if (thumb && thumb[0] <= 80 && thumb[1] <= 80)
      drawThumb(thumb, partnerX - 37, partnerGround - 55 - 37,
                thumb[0] * 2 <= 80 && thumb[1] * 2 <= 80 ? 2 : 1, false);
  }

  // Tap an ingredient to choose a quantity and buy it for $1 each.
  for (uint8_t i = 0; i < SHOP_OFFER_COUNT; ++i) {
    uint8_t id = shopOffers[i];
    int x = SHOP_TILE_X[i % 3], y = SHOP_TILE_TOP + (i / 3) * SHOP_TILE_STEP;
    gfx->fillRoundRect(x, y, SHOP_TILE_W, SHOP_TILE_H, 10, UI_WHITE);
    gfx->drawRoundRect(x, y, SHOP_TILE_W, SHOP_TILE_H, 10, UI_INK);
    // Picture-only tiles; the purchase dialog shows the full ingredient name.
    if (shopIngredientPixels && (shopIngredientLoadedMask & (1UL << id)))
      gfx->draw16bitRGBBitmapWithTranColor(x + (SHOP_TILE_W - 48) / 2, y + 3,
          shopIngredientPixels + (size_t)id * 48 * 48, 0, 48, 48);
    else {
      gfx->setTextColor(UI_INK);
      gfx->setTextSize(2);
      gfx->setCursor(x + (SHOP_TILE_W - 12) / 2, y + 19); gfx->print("?");
    }
  }
  // Put the balance beside the partner instead of above the scene.
  const int signX = partnerX + 120, signY = 150, signW = 120;
  gfx->fillRoundRect(signX, signY, signW, 62, 12, UI_WHITE);
  gfx->drawRoundRect(signX, signY, signW, 62, 12, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  const char *title = T(S_SHOP);
  gfx->setCursor(signX + (signW - (int)strlen(title) * 12) / 2, signY + 9);
  gfx->print(title);
  char balance[12];
  snprintf(balance, sizeof(balance), "$%u", pet.coins);
  gfx->setCursor(signX + (signW - (int)strlen(balance) * 12) / 2, signY + 38);
  gfx->print(balance);
  drawProfileBackButton();
  if (shopSelectedIngredient >= 0) drawShopPurchaseModal();
  flushStampedFrame();
}

// Only the three selected berries are cached in PSRAM. Existing food-menu
// art provides a fallback for Oran/Pecha/Cheri when the SD pack is missing.
void loadGatherBerries() {
  gatherBerryLoadedMask = 0;
  if (!sdReady) return;
  if (!gatherBerryPixels)
    gatherBerryPixels = (uint16_t *)ps_malloc(3UL * 48 * 48 * sizeof(uint16_t));
  if (!gatherBerryPixels) return;
  for (int i = 0; i < 3; ++i) {
    char path[32];
    snprintf(path, sizeof(path), "/%s.rgb565", BERRY_NAMES[gatherBerryChoices[i]]);
    File f = SD_MMC.open(path, FILE_READ);
    if (!f) continue;
    uint8_t header[6];
    bool valid = f.size() == 6 + 48 * 48 * 2 && f.read(header, sizeof(header)) == sizeof(header) &&
                 memcmp(header, "TPBR\x30\x30", sizeof(header)) == 0;
    if (valid && f.read((uint8_t *)(gatherBerryPixels + i * 48 * 48), 48 * 48 * 2) == 48 * 48 * 2)
      gatherBerryLoadedMask |= (1 << i);
    f.close();
  }
}

void drawGatherBerry(uint8_t choice, int x, int y) {
  if (choice > 2) return;
  if (gatherBerryPixels && (gatherBerryLoadedMask & (1 << choice))) {
    const uint16_t *bitmap = gatherBerryPixels + choice * 48 * 48;
    gfx->draw16bitRGBBitmapWithTranColor(x, y, const_cast<uint16_t *>(bitmap), 0, 48, 48);
  } else {
    switch (gatherBerryChoices[choice]) {
      case oran: drawButtonIcon48(ORAN_PIXELS, ORAN_PALETTE, x, y); return;
      case pecha: drawButtonIcon48(PECHA_PIXELS, PECHA_PALETTE, x, y); return;
      case cheri: drawButtonIcon48(CHERI_PIXELS, CHERI_PALETTE, x, y); return;
      default:
        gfx->setTextColor(UI_INK);
        gfx->setTextSize(3);
        gfx->setCursor(x + 16, y + 11);
        gfx->print("?");
    }
  }
}

// Cache the enlarged selected island once; both selection and journey reuse it.
void ensureGatherIslandScaled() {
  if (gatherJourneyIsland) return;
  gatherJourneyIsland = (uint16_t *)ps_malloc((size_t)GATHER_JOURNEY_ISLAND_SIZE *
                                              GATHER_JOURNEY_ISLAND_SIZE * sizeof(uint16_t));
  if (!gatherJourneyIsland) return;
  const uint16_t *source = GATHER_ISLAND_PIXELS[gatherIsland];
  for (int y = 0; y < GATHER_JOURNEY_ISLAND_SIZE; ++y) {
    int sy = y * GATHER_ISLAND_SIZE / GATHER_JOURNEY_ISLAND_SIZE;
    for (int x = 0; x < GATHER_JOURNEY_ISLAND_SIZE; ++x) {
      int sx = x * GATHER_ISLAND_SIZE / GATHER_JOURNEY_ISLAND_SIZE;
      gatherJourneyIsland[y * GATHER_JOURNEY_ISLAND_SIZE + x] =
          source[sy * GATHER_ISLAND_SIZE + sx];
    }
  }
}

// ---------- island selection preview (no gathering or save mutation yet) ----------
void drawGatherPage() {
  navDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  static const StrId islandNames[GATHER_ISLAND_COUNT] = {
    S_GRASSLANDS, S_ISLAND_BEACH, S_ISLAND_CANYON, S_ISLAND_CITY,
    S_ISLAND_LAKE, S_ISLAND_SNOW, S_ISLAND_MOUNTAIN
  };
  const char *title = T(islandNames[gatherIsland]);
  int titleSize = strlen(title) > 13 ? 2 : 3;
  gfx->setTextSize(titleSize);
  gfx->setCursor(CX - (int)strlen(title) * (titleSize == 3 ? 9 : 6), 42);
  gfx->print(title);

  // The 1.25x island may sit behind the Gather button and berry cards.
  ensureGatherIslandScaled();
  if (gatherJourneyIsland)
    gfx->draw16bitRGBBitmapWithTranColor(CX - GATHER_JOURNEY_ISLAND_SIZE / 2, GATHER_ISLAND_Y,
        gatherJourneyIsland, 0, GATHER_JOURNEY_ISLAND_SIZE, GATHER_JOURNEY_ISLAND_SIZE);
  else // If PSRAM is unavailable, keep island selection functional.
    gfx->draw16bitRGBBitmapWithTranColor(CX - GATHER_ISLAND_SIZE / 2, GATHER_ISLAND_Y,
        const_cast<uint16_t *>(GATHER_ISLAND_PIXELS[gatherIsland]), 0,
        GATHER_ISLAND_SIZE, GATHER_ISLAND_SIZE);
  gfx->fillRoundRect(45, 156, 52, 40, 10, UI_WHITE);
  gfx->drawRoundRect(45, 156, 52, 40, 10, UI_INK);
  gfx->fillRoundRect(369, 156, 52, 40, 10, UI_WHITE);
  gfx->drawRoundRect(369, 156, 52, 40, 10, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(60, 164); gfx->print("<");
  gfx->setCursor(384, 164); gfx->print(">");

  // Centered Gather button; earned berries are added when the journey ends.
  gfx->fillRoundRect(155, 274, 156, 42, 11, UI_BAR_OK);
  gfx->drawRoundRect(155, 274, 156, 42, 11, UI_INK);
  gfx->setTextColor(UI_BG_DAY);
  gfx->setTextSize(2);
  const char *gatherLabel = T(S_GATHER);
  gfx->setCursor(CX - (int)strlen(gatherLabel) * 6, 286);
  gfx->print(gatherLabel);

  for (int i = 0; i < 3; i++) {
    int x = 73 + i * 111;
    gfx->fillRoundRect(x, 323, 98, 69, 10, UI_WHITE);
    gfx->drawRoundRect(x, 323, 98, 69, 10, UI_TRACK);
    drawGatherBerry(i, x + 25, 333);
  }
  drawProfileBackButton();
  flushStampedFrame();
}

// ---------- Gather journey and awarded berries ----------
void drawGatherJourney() {
  uint32_t elapsed = millis() - gatherStartedAt;
  GatherPhase phase = gatherPhase(elapsed);
  ensureGatherIslandScaled();
  gfx->fillScreen(UI_BG_DAY);
  if (gatherJourneyIsland)
    gfx->draw16bitRGBBitmapWithTranColor(CX - GATHER_JOURNEY_ISLAND_SIZE / 2, GATHER_ISLAND_Y,
        gatherJourneyIsland, 0, GATHER_JOURNEY_ISLAND_SIZE, GATHER_JOURNEY_ISLAND_SIZE);
  else // Allocation failure: still show the original island and complete the journey.
    gfx->draw16bitRGBBitmapWithTranColor(CX - GATHER_ISLAND_SIZE / 2, GATHER_ISLAND_Y,
        const_cast<uint16_t *>(GATHER_ISLAND_PIXELS[gatherIsland]), 0,
        GATHER_ISLAND_SIZE, GATHER_ISLAND_SIZE);
  int16_t x = gatherPetX(elapsed);
  int groundY = 252;
  if (pmd.loaded) {
    if (phase == GATHER_HOP1 || phase == GATHER_HOP2 || phase == GATHER_HOP3) {
      uint32_t hopTime = elapsed - gatherHopStart(phase);
      if (pmd.has(PMD_HOP))
        drawPmdAct(PMD_HOP, x, groundY, hopTime, false, false, 2);
      else
        drawPmdAct(PMD_IDLE, x, groundY - (hopTime < GATHER_HOP_MS / 2 ?
                   hopTime : GATHER_HOP_MS - hopTime) / 18, hopTime, true, false, 2);
    } else {
      uint8_t act = (phase == GATHER_WALK_IN || phase == GATHER_WALK_RIGHT) ? PMD_WALKR : PMD_WALKL;
      if (!pmd.has(act)) act = PMD_IDLE;
      drawPmdAct(act, x, groundY, elapsed, true, false, 2);
    }
  } else {
    // Sprite pack missing: retain a moving thumbnail so the journey remains visible.
    const uint8_t *thumb = thumbs.get(pet.speciesId);
    if (thumb) drawThumb(thumb, x - 37, groundY - 65 - 37, 2, false);
  }
  gfx->fillRoundRect(82, 329, 302, 62, 14, UI_WHITE);
  gfx->drawRoundRect(82, 329, 302, 62, 14, UI_INK);
  const char *progress = T(S_GATHER_PROGRESS);
  int size = strlen(progress) > 22 ? 1 : 2;
  gfx->setTextSize(size);
  gfx->setTextColor(UI_INK);
  gfx->setCursor(CX - (int)strlen(progress) * 3 * size, 352);
  gfx->print(progress);
  flushStampedFrame();
}

void drawGatherRewards() {
  navDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  const char *title = T(S_GATHER_REWARDS);
  int size = strlen(title) > 21 ? 2 : 3;
  gfx->setTextSize(size);
  gfx->setTextColor(UI_INK);
  gfx->setCursor(CX - (int)strlen(title) * 3 * size, 42);
  gfx->print(title);
  // These earned icons match the berries saved to Inventory at journey completion.
  gfx->fillRoundRect(77, 90, 312, 298, 16, UI_WHITE);
  gfx->drawRoundRect(77, 90, 312, 298, 16, UI_TRACK);
  for (int i = 0; i < GATHER_REWARD_SLOTS && gatherRewards[i] != 255; ++i) {
    int x = 100 + (i % 3) * 94, y = 112 + (i / 3) * 92;
    drawGatherBerry(gatherRewards[i], x, y);
  }
  drawProfileBackButton();
  flushStampedFrame();
}

// ---------- minijuego: toques con la pokeball ----------

void drawGameMenu() {
  gameMenuDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  const char *title = T(S_PLAY);
  gfx->setCursor(CX - strlen(title) * 9, 34);
  gfx->print(title);
  const char *labels[4] = { T(S_GAME_CATCH), T(S_GAME_MEMO), T(S_GAME_CLEAN), T(S_GAME_TYPE) };
  uint16_t cols[4] = { UI_BAR_WARN, 0x4C98, UI_BAR_OK, 0xF3B7 };
  for (int i = 0; i < 4; i++) {
    const GameMenuTile &t = GAME_MENU_TILES[i];
    gfx->fillRoundRect(t.x, t.y, t.w, t.h, 14, cols[i]);
    gfx->drawRoundRect(t.x, t.y, t.w, t.h, 14, UI_INK);
    gfx->setTextColor(i == 0 ? UI_INK : UI_BG_DAY);
    gfx->setTextSize(2);
    gfx->setCursor(t.x + (t.w - (int)strlen(labels[i]) * 12) / 2, t.y + (t.h - 16) / 2);
    gfx->print(labels[i]);
  }
  gfx->fillRoundRect(168, 405, 130, 40, 10, UI_WHITE);
  gfx->drawRoundRect(168, 405, 130, 40, 10, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  static const char *const backLabels[LANG_COUNT] = {
    "VOLVER", "BACK", "RETOUR", "ZURUECK", "INDIETRO", "VOLTAR"
  };
  const char *backLabel = backLabels[gLang];
  gfx->setCursor(168 + (130 - (int)strlen(backLabel) * 12) / 2, 417);
  gfx->print(backLabel);
  flushStampedFrame();
}

void startGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 0;
  gameOverUntil = 0;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  gameGain = 0;
  hitTime = 0;
  ballLastHitAt = 0;
  gamePetX = 233;
  respawnBall();
  sfxPlay(SFX_GAME_START);
}

bool nextGuessQuestion() {
  return makeGuessQuestion(guessChoices, guessCorrect, DEX_COUNT,
                           [](int16_t dex) { return thumbs.get(dex) != nullptr; },
                           [](uint16_t n) { return (uint16_t)random(n); });
}

void startGuessGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 1;
  gameOverUntil = 0;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  gameGain = 0;
  if (!nextGuessQuestion()) {
    gameOpen = false;
    snprintf(petEventMsg, sizeof(petEventMsg), "%s", T(S_LOAD_SPRITES));
    petEventFeedbackUntil = millis() + 2500;
    return;
  }
  // Only keep one full-screen SD image in PSRAM while Guess is active.
  if (dayScenePixels) { free(dayScenePixels); dayScenePixels = nullptr; cachedDayBiome = -1; }
  guessBackgroundPixels = loadDayScene("/guess-background.rgb565", "GDAY");
  sfxPlay(SFX_GAME_START);
}

void startMemoRound() {
  if (memoLen < 14) memoSeq[memoLen++] = random(4);
  memoShow = 0;
  memoInput = 0;
  memoActivePad = -1;
  memoHintPad = -1;
  memoShowing = true;
  memoNextAt = millis() + 350;
  memoTurnUntil = 0;
}

void startMemoGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 2;
  gameOverUntil = 0;
  gameScore = 0;
  gameNewHi = false;
  gameGain = 0;
  memoLen = 0;
  memoRounds = 0;
  memoFlashPad = -1;
  memoHintPad = -1;
  memoFlashUntil = memoFailUntil = memoTurnUntil = 0;
  startMemoRound();
  sfxPlay(SFX_GAME_START);
}

void spawnCleanSpot() {
  for (uint8_t i = 0; i < 4; i++) {
    if (cleanAlive[i]) continue;
    cleanX[i] = 88 + random(290);
    cleanY[i] = 122 + random(224);
    cleanAlive[i] = true;
    cleanActive++;
    return;
  }
}

void startCleanGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 3;
  gameOverUntil = 0;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  gameGain = 0;
  cleanActive = 0;
  for (uint8_t i = 0; i < 4; i++) cleanAlive[i] = false;
  cleanUntil = millis() + 18000;
  cleanSpawnAt = millis();
  spawnCleanSpot();
  sfxPlay(SFX_GAME_START);
}

void startRpsGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 3;
  gameOverUntil = 0;
  rpsAnimationUntil = 0;
  rpsPlayerWins = rpsOpponentWins = 0;
  rpsPmd.unload();
  cacheDayScene(0);  // reserve Meadow before loading optional opponent art
  rpsOpponentDex = 1 + random(DEX_COUNT);
  if (rpsOpponentDex == pet.speciesId && DEX_COUNT > 1)
    rpsOpponentDex = rpsOpponentDex % DEX_COUNT + 1;
  // Failure to load is fine: the right side mirrors the player's species.
  rpsPmd.load(rpsOpponentDex);
  cacheRpsBounds(pmd, rpsPlayerBounds, rpsPlayerScale);
  cacheRpsBounds(rpsPmd.loaded ? rpsPmd : pmd, rpsOpponentBounds, rpsOpponentScale);
  sfxPlay(SFX_GAME_START);
}

static const uint8_t TYPE_DEF_POOL[] = {
  TYPE_GRASS, TYPE_FIRE, TYPE_WATER, TYPE_ELECTRIC, TYPE_ROCK, TYPE_GROUND,
  TYPE_FLYING, TYPE_POISON, TYPE_PSYCHIC, TYPE_GHOST, TYPE_DRAGON, TYPE_ICE
};
static const uint8_t TYPE_COUNTER_POOL[] = {
  TYPE_FIRE, TYPE_WATER, TYPE_GRASS, TYPE_GROUND, TYPE_WATER, TYPE_WATER,
  TYPE_ELECTRIC, TYPE_PSYCHIC, TYPE_BUG, TYPE_GHOST, TYPE_ICE, TYPE_FIRE
};
static const uint8_t TYPE_OPTION_POOL[] = {
  TYPE_NORMAL, TYPE_FIRE, TYPE_WATER, TYPE_ELECTRIC, TYPE_GRASS, TYPE_ICE,
  TYPE_FIGHTING, TYPE_POISON, TYPE_GROUND, TYPE_FLYING, TYPE_PSYCHIC, TYPE_BUG,
  TYPE_ROCK, TYPE_GHOST, TYPE_DRAGON
};

void nextTypeQuestion() {
  uint8_t q = (uint8_t)random(sizeof(TYPE_DEF_POOL));
  typeEnemy = TYPE_DEF_POOL[q];
  uint8_t correct = TYPE_COUNTER_POOL[q];
  typeCorrect = (uint8_t)random(3);
  for (uint8_t i = 0; i < 3; i++) typeChoice[i] = TYPE_NONE;
  typeChoice[typeCorrect] = correct;
  for (uint8_t i = 0; i < 3; i++) {
    if (i == typeCorrect) continue;
    uint8_t cand;
    do {
      cand = TYPE_OPTION_POOL[random(sizeof(TYPE_OPTION_POOL))];
    } while (cand == correct || cand == typeChoice[0] || cand == typeChoice[1] || cand == typeChoice[2] ||
             battleTypeEffectPct(cand, typeEnemy, TYPE_NONE) > 100);
    typeChoice[i] = cand;
  }
  typeUntil = millis() + 4200;
}

// Choose a typing with at least one unused species, uniformly across the
// remaining type categories rather than biasing toward common types.
bool nextRecallQuestion() {
  uint16_t eligibleTypes = 0;
  for (int16_t d = 1; d <= DEX_COUNT; ++d) {
    const DexEntry &candidate = DEX_TBL[d];
    if (recallUsed(recallUsedDex, d) || !recallNameEligible(candidate.name)) continue;
    bool earlier = false;
    for (int16_t previous = 1; previous < d; ++previous) {
      if (!recallUsed(recallUsedDex, previous) && recallNameEligible(DEX_TBL[previous].name) &&
          recallTypeMatches(DEX_TBL[previous].type1, DEX_TBL[previous].type2,
                            candidate.type1, candidate.type2)) { earlier = true; break; }
    }
    if (earlier) continue;
    ++eligibleTypes;
    if (random(eligibleTypes) == 0) {
      recallType1 = candidate.type1;
      recallType2 = candidate.type2;
    }
  }
  recallLength = 0;
  recallInput[0] = 0;
  return eligibleTypes > 0;
}

void finishRecallGame(bool wrong = true) {
  recallExampleCount = 0;
  uint16_t seen = 0;
  for (int16_t d = 1; d <= DEX_COUNT; ++d) {
    const DexEntry &entry = DEX_TBL[d];
    if (!recallNameEligible(entry.name) ||
        !recallTypeMatches(entry.type1, entry.type2, recallType1, recallType2)) continue;
    ++seen;
    if (recallExampleCount < 3) recallExamples[recallExampleCount++] = d;
    else {
      uint16_t slot = random(seen);
      if (slot < 3) recallExamples[slot] = d;
    }
  }
  recallHintsUntil = millis() + 4000;
  gameOverUntil = recallHintsUntil + 4000;
  sfxPlay(wrong ? SFX_MINIGAME_BAD : SFX_LEVEL);
}

void startRecallGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 2;
  gameOverUntil = recallHintsUntil = 0;
  gameScore = 0;
  memset(recallUsedDex, 0, sizeof(recallUsedDex));
  nextRecallQuestion();
  sfxPlay(SFX_GAME_START);
}

void recallTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  if (y < 64) { gameOpen = false; sfxPlay(SFX_TAP); return; }
  const int col = (x - 95) / 46, row = (y - 124) / 42;
  if (x < 95 || y < 124 || col < 0 || col >= 6 || row < 0 || row >= 6 ||
      y >= 124 + row * 42 + 38) return;
  // Row five: SPACE spans columns 4-5; bottom row: DEL and OK span three each.
  int index;
  if (row == 5) {
    if (x >= 95 && x < 229) index = 29; // DEL
    else if (x >= 233 && x < 367) index = 30; // OK
    else return;
  } else if (row == 4 && x >= 279 && x < 367) {
    index = 28; // SPACE
  } else {
    if (x >= 95 + col * 46 + 42) return;
    index = row * 6 + col;
    if (index >= 28) return;
  }
  static const char keys[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ.-";
  if (index == 29) {
    if (recallLength) recallInput[--recallLength] = 0;
  } else if (index == 30) {
    int16_t match = 0;
    for (int16_t d = 1; d <= DEX_COUNT; ++d)
      if (recallNameEquals(recallInput, DEX_TBL[d].name)) { match = d; break; }
    if (match && recallNameEligible(DEX_TBL[match].name) && !recallUsed(recallUsedDex, match) &&
        recallTypeMatches(DEX_TBL[match].type1, DEX_TBL[match].type2, recallType1, recallType2)) {
      recallMarkUsed(recallUsedDex, match);
      if (gameScore < 255) ++gameScore;
      sfxPlay(SFX_MINIGAME_OK);
      if (gameScore == 255 || !nextRecallQuestion()) {
        // Completed the available set; show examples for the last typing.
        finishRecallGame(false);
      }
    } else finishRecallGame();
  } else if (recallLength < sizeof(recallInput) - 1) {
    recallInput[recallLength++] = index == 28 ? ' ' : keys[index];
    recallInput[recallLength] = 0;
  }
}

void startTypeGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 4;
  gameOverUntil = 0;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  gameGain = 0;
  nextTypeQuestion();
  sfxPlay(SFX_GAME_START);
}

void respawnBall() {
  ballX = 112 + random(242);
  ballY = 82;
  float sp = 3.35f + gameScore * 0.14f;
  if (sp > 8.4f) sp = 8.4f;
  ballVX = random(2) ? sp : -sp;
  ballVX += ((int)random(9) - 4) * 0.28f;
  ballVY = 2.05f;
}

int ballHitRadius() {
  if (gameScore >= 20) return 38;
  if (gameScore >= 8) return 44;
  return 50;
}

void gameTap(int16_t x, int16_t y) {
  if (gameMode == 1) {
    guessTap(x, y);
    return;
  }
  if (gameMode == 2) {
    recallTap(x, y);
    return;
  }
  if (gameMode == 3) {
    rpsTap(x, y);
    return;
  }
  if (gameMode == 4) {
    typeTap(x, y);
    return;
  }
  if (gameOverUntil) return;
  if (y < 72) {  // tocar la cabecera = abandonar sin premio
    gameOpen = false;
    sfxPlay(SFX_TAP);
    return;
  }
  float dx = ballX - x, dy = ballY - y;
  int hitRadius = ballHitRadius();
  if (dx * dx + dy * dy < hitRadius * hitRadius) {  // toque a la bola!
    uint32_t now = millis();
    if (now - ballLastHitAt < 260 || ballVY < -0.25f) return;
    gameScore++;
    sfxPlay(SFX_MINIGAME_OK);
    float lift = 4.65f + (gameScore > 16 ? 1.7f : gameScore * 0.11f);
    ballVY = -lift;
    float drift = 0.38f + (gameScore >= 6 ? 0.08f : 0.0f) + (gameScore >= 14 ? 0.10f : 0.0f);
    float chaos = ((int)random(17) - 8) * 0.26f;
    ballVX += dx * drift + chaos;
    if (random(100) < 28) ballVX = -ballVX * (0.72f + random(45) * 0.01f);
    if (ballVX > 11.5f) ballVX = 11.5f;
    if (ballVX < -11.5f) ballVX = -11.5f;
    hitX = ballX;
    hitY = ballY;
    hitTime = now;
    ballLastHitAt = now;
  }
}

void finishGuessGame() {
  gameNewHi = (gameScore > pet.catchHi);
  gameGain = pet.applyGuessResult(gameScore);
  sfxPlay(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
  gameOverUntil = millis() + 4000;
}

void guessTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  if (y < 72) {
    gameOpen = false;
    if (guessBackgroundPixels) { free(guessBackgroundPixels); guessBackgroundPixels = nullptr; }
    sfxPlay(SFX_TAP);
    return;
  }
  // Inset both rows so the lower buttons fit within the circular display.
  int col = x >= 96 && x < 228 ? 0 : x >= 238 && x < 370 ? 1 : -1;
  int row = y >= 326 && y < 380 ? 0 : y >= 386 && y < 440 ? 1 : -1;
  if (col < 0 || row < 0) return;
  uint8_t picked = row * 2 + col;
  if (guessAnswerCorrect(picked, guessCorrect)) {
    if (gameScore < 255) gameScore++;
    sfxPlay(SFX_MINIGAME_OK);
    if (gameScore == 255 || !nextGuessQuestion()) finishGuessGame();
  } else {
    sfxPlay(SFX_MINIGAME_BAD);
    finishGuessGame();
  }
}

void finishMemoGame() {
  gameScore = memoRounds;
  gameNewHi = (memoRounds > pet.memoHi);
  gameGain = pet.applyMemoResult(memoRounds);
  sfxPlay(gameNewHi && memoRounds > 0 ? SFX_MEDAL : SFX_LEVEL);
  gameOverUntil = millis() + 4000;
}

int memoPadAt(int16_t x, int16_t y) {
  const int16_t px[4] = { 142, 324, 142, 324 };
  const int16_t py[4] = { 164, 164, 318, 318 };
  for (int i = 0; i < 4; i++) {
    int dx = x - px[i], dy = y - py[i];
    if (dx * dx + dy * dy <= 54 * 54) return i;
  }
  return -1;
}

void memoPadSound(uint8_t pad) {
  if (pad < 4) sfxPlay((uint8_t)(SFX_MEMO_PAD_0 + pad));
}

void memoTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  if (y < 72) { gameOpen = false; sfxPlay(SFX_TAP); return; }
  if (memoShowing || memoFailUntil || deadlineActive(millis(), memoTurnUntil)) return;
  int pad = memoPadAt(x, y);
  if (pad < 0) return;
  if (pad != memoSeq[memoInput]) {
    memoFlashPad = pad;
    memoFlashGood = false;
    memoFlashUntil = millis() + 620;
    memoHintPad = memoSeq[memoInput];
    memoFailUntil = memoFlashUntil;
    sfxPlay(SFX_MINIGAME_BAD);
    return;
  }
  memoFlashPad = pad;
  memoFlashGood = true;
  memoFlashUntil = millis() + 180;
  memoPadSound((uint8_t)pad);
  memoInput++;
  if (memoInput >= memoLen) {
    memoRounds++;
    if (memoLen >= 14) finishMemoGame();
    else startMemoRound();
  }
}

void rpsTap(int16_t x, int16_t y) {
  if (gameOverUntil || rpsAnimationUntil) return;
  if (y < 72) { gameOpen = false; rpsPmd.unload(); sfxPlay(SFX_TAP); return; }
  // Three buttons fit inside the round screen at the bottom.
  if (y < 354 || y >= 412) return;
  int choice = x >= 90 && x < 180 ? 0 : x >= 188 && x < 278 ? 1 :
               x >= 286 && x < 376 ? 2 : -1;
  if (choice < 0) return;
  rpsPlayerMove = choice;
  rpsOpponentMove = random(3);
  rpsLastOutcome = rpsOutcome(rpsPlayerMove, rpsOpponentMove);
  if (rpsLastOutcome > 0) rpsPlayerWins++;
  else if (rpsLastOutcome < 0) rpsOpponentWins++;
  rpsAnimationStart = millis();
  rpsAnimationUntil = rpsAnimationStart + 1500;
  sfxPlay(rpsLastOutcome < 0 ? SFX_MINIGAME_BAD : SFX_MINIGAME_OK);
}

void finishCleanGame() {
  gameNewHi = (gameScore > pet.cleanHi);
  gameGain = pet.applyCleanResult(gameScore);
  sfxPlay(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
  gameOverUntil = millis() + 4000;
}

void cleanTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  if (y < 72) { gameOpen = false; sfxPlay(SFX_TAP); return; }
  for (uint8_t i = 0; i < 4; i++) {
    if (!cleanAlive[i]) continue;
    int dx = x - cleanX[i], dy = y - cleanY[i];
    if (dx * dx + dy * dy <= 38 * 38) {
      cleanAlive[i] = false;
      if (cleanActive) cleanActive--;
      gameScore++;
      hitX = cleanX[i];
      hitY = cleanY[i];
      hitTime = millis();
      sfxPlay(SFX_MINIGAME_OK);
      return;
    }
  }
  if (++gameMisses >= 3) finishCleanGame();
  else sfxPlay(SFX_MINIGAME_BAD);
}

void finishTypeGame() {
  gameNewHi = (gameScore > pet.typeHi);
  gameGain = pet.applyTypeResult(gameScore);
  sfxPlay(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
  gameOverUntil = millis() + 4000;
}

void typeTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  if (y < 72) { gameOpen = false; sfxPlay(SFX_TAP); return; }
  int idx = -1;
  for (int i = 0; i < 3; i++) {
    int by = 210 + i * 60;
    if (x >= 70 && x <= 396 && y >= by - 8 && y <= by + 56) idx = i;
  }
  if (idx < 0) return;
  if ((uint8_t)idx == typeCorrect) {
    gameScore++;
    sfxPlay(SFX_MINIGAME_OK);
    nextTypeQuestion();
  } else {
    if (++gameMisses >= 3) finishTypeGame();
    else sfxPlay(SFX_MINIGAME_BAD);
  }
}

void stepGame() {
  float grav = 1.14f + gameScore * 0.046f;
  if (gameScore >= 5) grav += 0.14f;
  if (gameScore >= 12) grav += 0.18f;
  if (grav > 2.10f) grav = 2.10f;
  ballVX += sinf((millis() + gameScore * 97) * 0.018f) * 0.11f;
  if (random(100) < 7) ballVX += ((int)random(7) - 3) * 0.22f;
  ballVY += grav;
  ballX += ballVX;
  ballY += ballVY;
  // rebote en la pared circular
  float dx = ballX - CX, dy = ballY - CY;
  float d = sqrtf(dx * dx + dy * dy);
  if (d > 205) {
    float nx = dx / d, ny = dy / d;
    float dot = ballVX * nx + ballVY * ny;
    if (dot > 0) {
      ballVX = (ballVX - 2 * dot * nx) * 1.05f;
      ballVY = (ballVY - 2 * dot * ny) * 0.88f;
      ballVX += ((int)random(9) - 4) * 0.18f;
      sfxPlay(SFX_BALL_BOUNCE);
    }
    ballX = CX + nx * 205;
    ballY = CY + ny * 205;
  }
  if (ballY > 384) {  // al suelo
    if (++gameMisses >= 3) {
      gameNewHi = (gameScore > pet.gameHi);
      pet.playResult(gameScore);  // actualiza el record y da felicidad
      sfxPlay(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
      gameOverUntil = millis() + 4000;
    } else {
      respawnBall();
      sfxPlay(SFX_BALL_MISS);
    }
  }
  // el bicho la sigue por abajo
  float chase = (ballX - gamePetX) * 0.12f;
  if (chase > 7) chase = 7;
  if (chase < -7) chase = -7;
  gamePetX += chase;
}

// ---------- saco de entrenamiento (entrena la fuerza) ----------

void startSack() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  sackOpen = true;
  sackUntil = millis() + 10000;
  sackOverUntil = 0;
  sackHits = 0;
  sackShake = 0;
  sackNewHi = false;
  sfxPlay(SFX_GAME_START);
}

void sackTap() {
  if (deadlineReached(millis(), sackUntil)) return;  // ya termino el tiempo
  sackHits++;
  sackShake = 16;  // sacude el saco
  if ((sackHits & 1) == 1) sfxPlay(SFX_PLAY);
}

void drawGameScene();  // prototipo (definida mas abajo)
const char *battleTypeName(uint8_t type);
uint16_t battleTypeColor(uint8_t type);

void renderSack() {
  uint32_t now = millis();
  drawGameScene();  // fondo del habitat
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;

  // pantalla de resultado
  if (sackOverUntil) {
    if (deadlineReached(now, sackOverUntil)) { sackOpen = false; return; }
    char b[20];
    snprintf(b, sizeof(b), T(S_HITS_FMT), sackHits);
    gfx->setTextColor(ink);
    gfx->setTextSize(4);
    gfx->setCursor(CX - strlen(b) * 12, 150);
    gfx->print(b);
    char g[18];
    snprintf(g, sizeof(g), T(S_STR_GAIN_FMT), sackGain);
    gfx->setTextColor(UI_BAR_BAD);
    gfx->setTextSize(3);
    gfx->setCursor(CX - strlen(g) * 9, 210);
    gfx->print(g);
    gfx->setTextSize(2);
    if (sackNewHi && sackHits > 0) {
      gfx->setTextColor(UI_BAR_WARN);
      gfx->setCursor(CX - strlen(T(S_NEW_RECORD)) * 6, 256);
      gfx->print(T(S_NEW_RECORD));
    } else {
      char r[18];
      snprintf(r, sizeof(r), T(S_RECORD_FMT), pet.strHi);
      gfx->setTextColor(ink);
      gfx->setCursor(CX - strlen(r) * 6, 256);
      gfx->print(r);
    }
    flushStampedFrame();
    return;
  }

  // se acabaron los 10 s: aplicar entrenamiento
  if (deadlineReached(now, sackUntil)) {
    sackNewHi = (sackHits > pet.strHi);
    sackGain = pet.trainStrength(sackHits);
    sfxPlay(sackNewHi ? SFX_MEDAL : SFX_PLAY);
    sackOverUntil = now + 3500;
    flushStampedFrame();
    return;
  }

  // aporreo activo
  sackShake *= 0.84f;
  int off = (int)(sackShake * sinf(now * 0.05f));
  int sx = CX + off, top = 86, sy = 150;
  gfx->fillRect(CX - 3, 56, 6, top - 56, ink);          // gancho/cuerda
  gfx->fillRect(sx - 4, top - 30, 8, 34, ink);          // cadena
  gfx->fillRoundRect(sx - 42, top, 84, 150, 26, C565(0xb5, 0x3a, 0x3a));  // saco
  gfx->fillRoundRect(sx - 42, top, 84, 22, 18, C565(0x7e, 0x28, 0x28));   // tapa
  gfx->drawRoundRect(sx - 42, top, 84, 150, 26, ink);
  gfx->fillRect(sx - 42, top + 70, 84, 4, C565(0x7e, 0x28, 0x28));        // costura

  // contador de golpes
  char buf[8];
  snprintf(buf, sizeof(buf), "%u", sackHits);
  gfx->setTextColor(ink);
  gfx->setTextSize(6);
  gfx->setCursor(CX - strlen(buf) * 18, 268);
  gfx->print(buf);

  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_HIT_FAST)) * 6, 322);
  gfx->print(T(S_HIT_FAST));

  // barra de tiempo
  uint32_t left = sackUntil - now;
  int bw = 280, fw = (int)((uint32_t)bw * left / 10000);
  gfx->fillRoundRect(CX - bw / 2, 350, bw, 16, 5, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(CX - bw / 2, 350, fw, 16, 5, UI_BAR_OK);

  flushStampedFrame();
}

// fondo del minijuego: hatibat del bicho (cielo por hora + suelo del bioma)
void drawGameScene() {
  int hh = sceneHour();
  bool night = hh < 6 || hh >= 20;
  uint16_t top, bot;
  if (night)       { top = C565(0x0c, 0x12, 0x24); bot = C565(0x1e, 0x26, 0x46); }
  else if (hh < 8) { top = C565(0xd1, 0x6a, 0x86); bot = C565(0xf3, 0xb8, 0x7c); }
  else if (hh < 18){ top = C565(0x8f, 0xc8, 0xea); bot = C565(0xdc, 0xee, 0xe6); }
  else             { top = C565(0xc7, 0x5a, 0x4a); bot = C565(0xf0, 0xae, 0x64); }
  int hor = 376;
  for (int y = 0; y < hor; y += 8)
    gfx->fillRect(0, y, 466, 8, lerp565(top, bot, y, hor));
  if (night)
    for (auto &st : STARS) gfx->fillRect(st[0], st[1], 4, 4, UI_WHITE);
  uint8_t bio = pet.isEgg() ? 0 : DEX_TBL[pet.speciesId].biome;
  uint16_t soil = BIOME_SOIL[bio < 6 ? bio : 0];
  if (night) soil = lerp565(soil, C565(0x16, 0x1c, 0x30), 9, 16);
  gfx->fillRect(0, hor, 466, 466 - hor, soil);
}

void drawGameResult(const char *recordFmt, uint16_t record, StrId gainFmt) {
  if (gameMode == 1) drawGuessBackground();
  else drawGameScene();
  if (deadlineReached(millis(), gameOverUntil)) {
    gameOpen = false;
    if (gameMode == 1 && guessBackgroundPixels) {
      free(guessBackgroundPixels);
      guessBackgroundPixels = nullptr;
    }
    return;
  }
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  char buf[22];
  snprintf(buf, sizeof(buf), T(S_SCORE_FMT), gameScore);
  gfx->setTextColor(ink);
  gfx->setTextSize(4);
  gfx->setCursor(CX - strlen(buf) * 12, 148);
  gfx->print(buf);
  char gain[18];
  snprintf(gain, sizeof(gain), T(gainFmt), gameGain);
  gfx->setTextColor(gainFmt == S_DEF_GAIN_FMT ? 0x4C98 : (gainFmt == S_HYG_GAIN_FMT ? UI_BAR_OK : UI_BAR_WARN));
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(gain) * 9, 204);
  gfx->print(gain);
  gfx->setTextSize(2);
  if (gameNewHi && gameScore > 0) {
    gfx->setTextColor(UI_BAR_WARN);
    gfx->setCursor(CX - strlen(T(S_NEW_RECORD)) * 6, 256);
    gfx->print(T(S_NEW_RECORD));
  } else {
    char rec[20];
    snprintf(rec, sizeof(rec), recordFmt, record);
    gfx->setTextColor(ink);
    gfx->setCursor(CX - strlen(rec) * 6, 256);
    gfx->print(rec);
  }
  flushStampedFrame();
}

void renderGuessGame() {
  if (gameOverUntil) {
    drawGameResult(T(S_RECORD_FMT), pet.catchHi, S_SPD_GAIN_FMT);
    return;
  }
  drawGuessBackground();
  uint16_t ink = guessBackgroundPixels ? UI_WHITE :
                 (sceneHour() < 6 || sceneHour() >= 20 ? UI_INK_NIGHT : UI_INK);
  gfx->setTextColor(ink);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_CATCH_TITLE)) * 9, 32);
  gfx->print(T(S_CATCH_TITLE));
  char score[20], rec[20];
  snprintf(score, sizeof(score), T(S_SCORE_FMT), gameScore);
  snprintf(rec, sizeof(rec), T(S_REC_FMT), pet.catchHi);
  gfx->setTextSize(2);
  gfx->setCursor(50, 78); gfx->print(score);
  gfx->setCursor(294, 78); gfx->print(rec);
  const uint8_t *t = thumbs.get(guessChoices[guessCorrect]);
  // Center the 4x thumbnail below the E in GUESS and lower its visible feet
  // onto the bright grass platform. drawThumb uses a 74px alignment cell.
  if (t) drawThumb(t, 193, 210, 4, true);
  for (int i = 0; i < 4; i++) {
    int x = (i & 1) ? 238 : 96;
    int y = (i & 2) ? 386 : 326;
    gfx->fillRoundRect(x, y, 132, 54, 12, UI_WHITE);
    gfx->drawRoundRect(x, y, 132, 54, 12, UI_INK);
    const char *name = dexName(guessChoices[i]);
    int len = strlen(name);
    int textSize = len > 10 ? 1 : 2;
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(textSize);
    gfx->setCursor(x + (132 - len * 6 * textSize) / 2, y + (54 - 8 * textSize) / 2);
    gfx->print(name);
  }
  flushStampedFrame();
}

void stepMemoGame() {
  uint32_t now = millis();
  if (memoFailUntil) {
    if (deadlineReached(now, memoFailUntil)) {
      memoFailUntil = 0;
      memoHintPad = -1;
      finishMemoGame();
    }
    return;
  }
  if (!memoShowing || deadlineActive(now, memoNextAt)) return;
  if (memoActivePad >= 0) {
    memoActivePad = -1;
    memoShow++;
    if (memoShow >= memoLen) {
      memoShowing = false;
      memoInput = 0;
      memoTurnUntil = now + 520;
    } else {
      memoNextAt = now + 150;
    }
    return;
  }
  memoActivePad = memoSeq[memoShow];
  memoPadSound((uint8_t)memoActivePad);
  memoNextAt = now + 480;
}

void renderMemoGame() {
  if (gameOverUntil) {
    drawGameResult(T(S_RECORD_FMT), pet.memoHi, S_DEF_GAIN_FMT);
    return;
  }
  stepMemoGame();
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  char roundBuf[18], rec[16];
  snprintf(roundBuf, sizeof(roundBuf), T(S_ROUND_FMT), memoRounds + 1);
  snprintf(rec, sizeof(rec), T(S_REC_FMT), pet.memoHi);
  gfx->setTextColor(ink);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_GAME_MEMO)) * 9, 34);
  gfx->print(T(S_GAME_MEMO));
  gfx->setTextSize(2);
  gfx->setCursor(60, 82);
  gfx->print(roundBuf);
  gfx->setCursor(310, 82);
  gfx->print(rec);
  const int16_t px[4] = { 142, 324, 142, 324 };
  const int16_t py[4] = { 164, 164, 318, 318 };
  const uint16_t col[4] = { UI_BAR_BAD, UI_BAR_WARN, 0x4C98, UI_BAR_OK };
  int active = memoShowing ? memoActivePad : (memoFailUntil ? memoHintPad : -1);
  for (int i = 0; i < 4; i++) {
    uint16_t fill = i == active ? lerp565(col[i], UI_WHITE, 5, 8) : col[i];
    gfx->fillCircle(px[i], py[i], 48, fill);
    gfx->drawCircle(px[i], py[i], 52, ink);
    if (i == active) {
      int pulse = 56 + (int)((millis() / 70) % 5);
      gfx->drawCircle(px[i], py[i], pulse, col[i]);
    }
    if (i == memoFlashPad && deadlineActive(millis(), memoFlashUntil)) {
      gfx->drawCircle(px[i], py[i], 60, memoFlashGood ? UI_BAR_OK : UI_BAR_BAD);
      gfx->drawCircle(px[i], py[i], 64, memoFlashGood ? UI_BAR_OK : UI_BAR_BAD);
    }
  }
  char phase[28];
  if (memoFailUntil) snprintf(phase, sizeof(phase), "%s", T(S_MEMO_WRONG));
  else if (memoShowing) snprintf(phase, sizeof(phase), "%s", T(S_MEMO_WATCH));
  else snprintf(phase, sizeof(phase), T(S_MEMO_TURN_FMT), memoInput + 1, memoLen);
  // Freier Streifen zwischen den oberen und unteren Pads: dadurch bleibt die
  // Anleitung auf dem runden Display klar lesbar und liegt nicht auf Farben.
  gfx->fillRoundRect(78, 230, 310, 24, 7, night ? UI_BG_NIGHT : UI_BG_DAY);
  gfx->drawRoundRect(78, 230, 310, 24, 7, ink);
  gfx->setTextColor(memoFailUntil ? UI_BAR_BAD : (memoShowing ? UI_BAR_WARN : UI_BAR_OK));
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(phase) * 6, 234);
  gfx->print(phase);
  flushStampedFrame();
}

void renderRpsGame() {
  uint32_t now = millis();
  if (rpsAnimationUntil && deadlineReached(now, rpsAnimationUntil)) {
    rpsAnimationUntil = 0;
    if (rpsFinished(rpsPlayerWins, rpsOpponentWins)) {
      bool won = rpsPlayerWins > rpsOpponentWins;
      pet.applyRpsResult(won);
      gameOverUntil = now + 4000;
      sfxPlay(won ? SFX_LEVEL : SFX_MINIGAME_BAD);
    }
  }
  cacheDayScene(0);
  drawScene(0);  // the same Meadow background used by the main screen
  gfx->fillRoundRect(158, 28, 150, 32, 8, UI_WHITE);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(206, 33); gfx->print("RPS");
  char score[24];
  snprintf(score, sizeof(score), "%u - %u", rpsPlayerWins, rpsOpponentWins);
  gfx->fillRoundRect(160, 68, 146, 28, 8, UI_WHITE);
  gfx->setTextColor(UI_INK); gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(score) * 6, 74); gfx->print(score);
  // Loop side-facing Walk between rounds. Use packed directional Attack/Hurt
  // during the round when available; otherwise lunge/recoil with Walk.
  PmdMon &player = pmd;
  PmdMon &opponent = rpsPmd.loaded ? rpsPmd : player;
  uint32_t elapsed = rpsAnimationUntil ? now - rpsAnimationStart : 0;
  bool leftAttacks = rpsAnimationUntil && rpsLastOutcome >= 0;
  bool rightAttacks = rpsAnimationUntil && rpsLastOutcome <= 0;
  int motion = rpsAnimationUntil ? (elapsed < 520 ? (int)(elapsed * 18 / 520) :
                                     elapsed < 900 ? (int)((900 - elapsed) * 18 / 380) : 0) : 0;
  int leftX = 140 + (leftAttacks ? motion : rpsAnimationUntil ? -motion / 2 : 0);
  int rightX = 326 - (rightAttacks ? motion : rpsAnimationUntil ? -motion / 2 : 0);
  if (player.loaded) {
    uint8_t act = player.has(PMD_WALKR) ? PMD_WALKR : player.has(PMD_WALKL) ? PMD_WALKL : PMD_IDLE;
    bool flip = act == PMD_WALKL;
    bool sideAction = false;
    if (rpsAnimationUntil) {
      uint8_t side = leftAttacks ? PMD_ATTACK_R : PMD_HURT_R;
      if (player.has(side)) { act = side; flip = false; sideAction = true; }
      else if (player.has(leftAttacks ? PMD_ATTACK_L : PMD_HURT_L)) {
        act = leftAttacks ? PMD_ATTACK_L : PMD_HURT_L;
        flip = true; sideAction = true;
      }
    }
    drawRpsAction(player, rpsPlayerBounds, rpsPlayerScale, act, leftX,
                  rpsAnimationUntil ? ((sideAction || leftAttacks) ? elapsed : 0) : now,
                  !rpsAnimationUntil || (!sideAction && leftAttacks), flip);
  } else {
    const uint8_t *thumb = thumbs.get(pet.speciesId);
    if (thumb) drawThumb(thumb, 92, 172, 3, false);
    else {
      int fi = flashIdxForDex(pet.speciesId);
      if (fi < 0) fi = 0;
      drawMap(SPECIES[fi].sprite, SPRITE_H, 108, 202, 2, false);
    }
  }
  if (opponent.loaded) {
    uint8_t act = opponent.has(PMD_WALKL) ? PMD_WALKL : opponent.has(PMD_WALKR) ? PMD_WALKR : PMD_IDLE;
    bool flip = act == PMD_WALKR;
    bool sideAction = false;
    if (rpsAnimationUntil) {
      uint8_t side = rightAttacks ? PMD_ATTACK_L : PMD_HURT_L;
      if (opponent.has(side)) { act = side; flip = false; sideAction = true; }
      else if (opponent.has(rightAttacks ? PMD_ATTACK_R : PMD_HURT_R)) {
        act = rightAttacks ? PMD_ATTACK_R : PMD_HURT_R;
        flip = true; sideAction = true;
      }
    }
    drawRpsAction(opponent, rpsOpponentBounds, rpsOpponentScale, act, rightX,
                  rpsAnimationUntil ? ((sideAction || rightAttacks) ? elapsed : 0) : now,
                  !rpsAnimationUntil || (!sideAction && rightAttacks), flip);
  } else {
    const uint8_t *thumb = thumbs.get(rpsOpponentDex);
    if (!thumb) thumb = thumbs.get(pet.speciesId);
    if (thumb) drawThumb(thumb, 278, 172, 3, false);
    else {
      int fi = flashIdxForDex(pet.speciesId);
      if (fi < 0) fi = 0;
      drawMap(SPECIES[fi].sprite, SPRITE_H, 294, 202, 2, false);
    }
  }
  if (gameOverUntil) {
    gfx->fillRoundRect(98, 316, 270, 52, 10, UI_WHITE);
    gfx->setTextSize(2); gfx->setTextColor(UI_INK);
    const char *result = rpsPlayerWins > rpsOpponentWins ? "YOU WIN" : "YOU LOSE";
    gfx->setCursor(98 + (270 - (int)strlen(result) * 12) / 2, 334);
    gfx->print(result);
    if (deadlineReached(now, gameOverUntil)) {
      gameOpen = false;
      rpsPmd.unload();
    }
  } else if (rpsAnimationUntil) {
    gfx->fillRoundRect(138, 325, 190, 28, 9, UI_WHITE);
    gfx->setTextColor(UI_INK); gfx->setTextSize(2);
    const char *result = rpsLastOutcome > 0 ? "YOU WIN" : rpsLastOutcome < 0 ? "YOU LOSE" : "TIE";
    gfx->setCursor(CX - strlen(result) * 6, 331); gfx->print(result);
  } else {
    const char *labels[3] = { "ROCK", "PAPER", "SCISSORS" };
    for (int i = 0; i < 3; i++) {
      int x = 90 + i * 98;
      gfx->fillRoundRect(x, 354, 90, 58, 12, UI_WHITE);
      gfx->drawRoundRect(x, 354, 90, 58, 12, UI_INK);
      gfx->setTextColor(UI_INK); gfx->setTextSize(1);
      gfx->setCursor(x + (90 - strlen(labels[i]) * 6) / 2, 378);
      gfx->print(labels[i]);
    }
  }
  flushStampedFrame();
}

void renderCleanGame() {
  uint32_t now = millis();
  if (gameOverUntil) {
    drawGameResult(T(S_RECORD_FMT), pet.cleanHi, S_HYG_GAIN_FMT);
    return;
  }
  if (deadlineReached(now, cleanUntil) || gameMisses >= 3) {
    finishCleanGame();
    return;
  }
  if (deadlineReached(now, cleanSpawnAt)) {
    if (cleanActive < 4) spawnCleanSpot();
    cleanSpawnAt = now + 720 - (gameScore > 12 ? 260 : gameScore * 20);
  }
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  gfx->setTextColor(ink);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_CLEAN_TITLE)) * 9, 32);
  gfx->print(T(S_CLEAN_TITLE));
  char score[16], rec[16];
  snprintf(score, sizeof(score), T(S_SCORE_FMT), gameScore);
  snprintf(rec, sizeof(rec), T(S_REC_FMT), pet.cleanHi);
  gfx->setTextSize(2);
  gfx->setCursor(50, 78);
  gfx->print(score);
  gfx->setCursor(294, 78);
  gfx->print(rec);
  for (int i = 0; i < 3; i++) {
    if (i < 3 - gameMisses) gfx->fillCircle(180 + i * 28, 104, 6, UI_BAR_BAD);
    else gfx->drawCircle(180 + i * 28, 104, 6, UI_TRACK);
  }
  for (uint8_t i = 0; i < 4; i++) {
    if (!cleanAlive[i]) continue;
    gfx->fillCircle(cleanX[i], cleanY[i], 26, C565(0x8a, 0x66, 0x45));
    gfx->drawCircle(cleanX[i], cleanY[i], 28, UI_INK);
    gfx->fillCircle(cleanX[i] - 8, cleanY[i] - 8, 5, C565(0x62, 0x45, 0x2e));
    gfx->fillCircle(cleanX[i] + 10, cleanY[i] + 4, 6, C565(0x62, 0x45, 0x2e));
  }
  int bw = 280;
  int fw = (int)((uint32_t)bw * (cleanUntil - now) / 18000);
  if (fw < 0) fw = 0;
  gfx->fillRoundRect(CX - bw / 2, 362, bw, 16, 5, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(CX - bw / 2, 362, fw, 16, 5, UI_BAR_OK);
  uint32_t ht = millis() - hitTime;
  if (hitTime && ht < 220) gfx->drawCircle((int)hitX, (int)hitY, 42 + ht / 8, UI_BAR_OK);
  flushStampedFrame();
}

void renderRecallGame() {
  uint32_t now = millis();
  gfx->fillScreen(UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - 54, 22); gfx->print("RECALL");
  if (gameOverUntil) {
    if (deadlineReached(now, gameOverUntil)) { gameOpen = false; return; }
    if (deadlineActive(now, recallHintsUntil)) {
      char typing[32];
      snprintf(typing, sizeof(typing), "%s%s%s", recallTypeName(recallType1),
               recallType2 == TYPE_NONE ? "" : "/", recallType2 == TYPE_NONE ? "" : recallTypeName(recallType2));
      int typeSize = strlen(typing) > 17 ? 1 : 2;
      gfx->setTextSize(typeSize);
      gfx->setCursor(CX - strlen(typing) * 3 * typeSize, 65); gfx->print(typing);
      // Lower the rows slightly and align the visible bodies (not the padded
      // thumbnail canvases) with the 2x names beside them.
      for (uint8_t i = 0; i < recallExampleCount; ++i) {
        int y = 103 + i * 115;
        const uint8_t *thumb = thumbs.get(recallExamples[i]);
        if (thumb) drawThumb(thumb, 123, y + 18, 3, false);
        const char *name = DEX_TBL[recallExamples[i]].name;
        gfx->setTextSize(2);
        gfx->setCursor(224, y + 30);
        gfx->print(name);
      }
    } else {
      char finalScore[24];
      snprintf(finalScore, sizeof(finalScore), "SCORE: %u", gameScore);
      gfx->setTextSize(3);
      gfx->setCursor(CX - strlen(finalScore) * 9, 198); gfx->print(finalScore);
    }
    flushStampedFrame();
    return;
  }
  char typing[32];
  snprintf(typing, sizeof(typing), "%s%s%s", recallTypeName(recallType1),
           recallType2 == TYPE_NONE ? "" : "/", recallType2 == TYPE_NONE ? "" : recallTypeName(recallType2));
  int typeSize = strlen(typing) > 17 ? 1 : 2;
  gfx->setTextSize(typeSize);
  gfx->setCursor(CX - strlen(typing) * 3 * typeSize, 59); gfx->print(typing);
  char score[18];
  snprintf(score, sizeof(score), "SCORE: %u", gameScore);
  gfx->setTextSize(1);
  gfx->setCursor(CX - strlen(score) * 3, 80); gfx->print(score);
  gfx->fillRoundRect(95, 94, 276, 28, 8, UI_WHITE);
  gfx->drawRoundRect(95, 94, 276, 28, 8, UI_INK);
  gfx->setTextSize(2); gfx->setCursor(103, 101);
  gfx->print(recallLength ? recallInput : "_");
  static const char keys[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ.-";
  for (int i = 0; i < 28; i++) {
    int x = 95 + (i % 6) * 46, y = 124 + (i / 6) * 42;
    gfx->fillRoundRect(x, y, 42, 38, 7, UI_WHITE);
    gfx->drawRoundRect(x, y, 42, 38, 7, UI_INK);
    gfx->setTextColor(UI_INK); gfx->setTextSize(2);
    gfx->setCursor(x + 15, y + 12);
    gfx->print(keys[i]);
  }
  // SPACE fills the two remaining slots on the fifth row.
  gfx->fillRoundRect(279, 292, 88, 38, 7, UI_WHITE);
  gfx->drawRoundRect(279, 292, 88, 38, 7, UI_INK);
  gfx->setTextColor(UI_INK); gfx->setTextSize(2);
  gfx->setCursor(279 + (88 - 5 * 12) / 2, 303);
  gfx->print("SPACE");
  for (int i = 0; i < 2; i++) {
    int x = 95 + i * 138, y = 334;
    const char *label = i == 0 ? "DEL" : "OK";
    gfx->fillRoundRect(x, y, 134, 38, 7, UI_BAR_WARN);
    gfx->drawRoundRect(x, y, 134, 38, 7, UI_INK);
    gfx->setTextColor(UI_INK); gfx->setTextSize(2);
    gfx->setCursor(x + (134 - (int)strlen(label) * 12) / 2, y + 11);
    gfx->print(label);
  }
  flushStampedFrame();
}

void renderTypeGame() {
  uint32_t now = millis();
  if (gameOverUntil) {
    drawGameResult(T(S_RECORD_FMT), pet.typeHi, S_ATK_GAIN_FMT);
    return;
  }
  if (deadlineReached(now, typeUntil)) {
    if (++gameMisses >= 3) {
      finishTypeGame();
      return;
    }
    sfxPlay(SFX_MINIGAME_BAD);
    nextTypeQuestion();
  }
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  gfx->setTextColor(ink);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_TYPE_TITLE)) * 9, 32);
  gfx->print(T(S_TYPE_TITLE));
  char score[16], rec[16];
  snprintf(score, sizeof(score), T(S_SCORE_FMT), gameScore);
  snprintf(rec, sizeof(rec), T(S_REC_FMT), pet.typeHi);
  gfx->setTextSize(2);
  gfx->setCursor(50, 78);
  gfx->print(score);
  gfx->setCursor(294, 78);
  gfx->print(rec);
  for (int i = 0; i < 3; i++) {
    if (i < 3 - gameMisses) gfx->fillCircle(180 + i * 28, 104, 6, UI_BAR_BAD);
    else gfx->drawCircle(180 + i * 28, 104, 6, UI_TRACK);
  }

  const char *enemy = battleTypeName(typeEnemy);
  gfx->fillRoundRect(118, 126, 230, 54, 14, lerp565(battleTypeColor(typeEnemy), UI_WHITE, 4, 8));
  gfx->drawRoundRect(118, 126, 230, 54, 14, ink);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(enemy) * 9, 143);
  gfx->print(enemy);

  for (int i = 0; i < 3; i++) {
    int bx = 88;
    int by = 210 + i * 60;
    const char *label = battleTypeName(typeChoice[i]);
    gfx->fillRoundRect(bx, by, 290, 48, 12, lerp565(battleTypeColor(typeChoice[i]), UI_WHITE, 5, 8));
    gfx->drawRoundRect(bx, by, 290, 48, 12, ink);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(bx + (290 - (int)strlen(label) * 12) / 2, by + 17);
    gfx->print(label);
  }
  int bw = 280;
  int fw = (int)((uint32_t)bw * (typeUntil - now) / 4200);
  if (fw < 0) fw = 0;
  gfx->fillRoundRect(CX - bw / 2, 392, bw, 14, 5, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(CX - bw / 2, 392, fw, 14, 5, UI_BAR_OK);
  flushStampedFrame();
}

void renderGame() {
  // sin fillScreen(NEGRO): drawGameScene cubre los 466x466 completos. Si el
  // DMA del flush anterior aun lee el buffer, vera contenido valido (no negro
  // a medio pintar), que era el parpadeo a 25 fps.
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;

  if (gameMode == 1) {
    renderGuessGame();
    return;
  }
  if (gameMode == 2) {
    renderRecallGame();
    return;
  }
  if (gameMode == 3) {
    renderRpsGame();
    return;
  }
  if (gameMode == 4) {
    renderTypeGame();
    return;
  }

  if (gameOverUntil) {
    drawGameScene();
    if (deadlineReached(millis(), gameOverUntil)) {
      gameOpen = false;
      return;
    }
    char buf[22];
    snprintf(buf, sizeof(buf), T(S_SCORE_FMT), gameScore);
    gfx->setTextColor(ink);
    gfx->setTextSize(4);
    gfx->setCursor(CX - strlen(buf) * 12, 160);
    gfx->print(buf);
    gfx->setTextSize(2);
    if (gameNewHi && gameScore > 0) {
      gfx->setTextColor(UI_BAR_WARN);
      gfx->setCursor(CX - strlen(T(S_NEW_RECORD)) * 6, 214);
      gfx->print(T(S_NEW_RECORD));
    } else {
      char rec[20];
      snprintf(rec, sizeof(rec), T(S_RECORD_FMT), pet.gameHi);
      gfx->setTextColor(ink);
      gfx->setCursor(CX - strlen(rec) * 6, 214);
      gfx->print(rec);
    }
    const char *msg = gameScore >= 10 ? T(S_GREAT_JOY) : T(S_PLUS_JOY);
    gfx->setTextColor(ink);
    gfx->setCursor(CX - strlen(msg) * 6, 250);
    gfx->print(msg);
    flushStampedFrame();
    return;
  }

  drawGameScene();
  stepGame();

  // marcador, record y vidas
  char buf[8];
  snprintf(buf, sizeof(buf), "%u", gameScore);
  gfx->setTextColor(ink);
  gfx->setTextSize(4);
  gfx->setCursor(CX - strlen(buf) * 12, 30);
  gfx->print(buf);
  char rec[12];
  snprintf(rec, sizeof(rec), T(S_REC_FMT), pet.gameHi);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(rec) * 6, 76);
  gfx->print(rec);
  for (int i = 0; i < 3; i++) {
    if (i < 3 - gameMisses) gfx->fillCircle(180 + i * 28, 104, 6, UI_BAR_BAD);
    else gfx->drawCircle(180 + i * 28, 104, 6, UI_TRACK);
  }

  if (pmd.loaded) {
    uint8_t act = (ballX > gamePetX + 4) ? PMD_WALKR : (ballX < gamePetX - 4) ? PMD_WALKL : PMD_IDLE;
    if (!pmd.has(act)) act = PMD_IDLE;
    drawPmdAct(act, (int)gamePetX, 394, millis(), true, false, 3);
  } else if (mon.loaded) {
    int s = (mon.h * 2 > 130) ? 1 : 2;
    int w = mon.w * s, h = mon.h * s;
    uint16_t fm = mon.frameMs ? mon.frameMs : 100;
    uint16_t fi = (millis() / fm) % mon.frames;
    const uint8_t *fr = mon.data + (uint32_t)fi * mon.w * mon.h;
    int px = (int)gamePetX - w / 2, py = 394 - h;
    for (int r = 0; r < mon.h; r++)
      for (int c = 0; c < mon.w; c++) {
        uint8_t idx = fr[r * mon.w + c];
        if (idx == 0xFF) continue;
        gfx->fillRect(px + c * s, py + r * s, s, s, mon.pal[idx]);
      }
  }

  // anillo de impacto que se expande y desvanece (feedback suave del golpe)
  uint32_t ht = millis() - hitTime;
  if (hitTime && ht < 260) {
    int rad = 22 + (int)(ht / 6);
    gfx->drawCircle((int)hitX, (int)hitY, rad, C565(0xff, 0xe7, 0x9f));
    gfx->drawCircle((int)hitX, (int)hitY, rad - 2, C565(0xff, 0xd9, 0x8a));
  }

  // la pokeball
  drawMap(SPR_ICON_PLAY, 16, (int)ballX - 24, (int)ballY - 24, 3, false);

  flushStampedFrame();
}

// ---------- combate salvaje manual ----------

uint16_t battleHpFor(const BattleStats &stats) {
  return stats.hp ? stats.hp : (uint16_t)(30 + stats.level * 5 + stats.def);
}

BattleStats petBattleStats() {
  BattleStats stats = {};
  stats.level = pet.level();
  stats.atk = pet.atkStat();
  stats.def = pet.defStat();
  stats.spe = pet.speStat();
  stats.hp = 0;
  if (!pet.isEgg() && pet.speciesId >= 1 && pet.speciesId <= DEX_COUNT) {
    stats.type1 = DEX_TBL[pet.speciesId].type1;
    stats.type2 = DEX_TBL[pet.speciesId].type2;
  }
  return stats;
}

void scheduleNextWild(uint32_t now) {
  nextWildEligible = now + WILD_COOLDOWN_MS;
}

bool mainScreenReadyForWild() {
  if (screenOff || pet.awaitingStarter() || pet.isEgg() || pet.sleeping || pet.ceremony) return false;
  if (battleOpen || gameOpen || gameMenuOpen || navOpen || shopOpen || gatherOpen || gatherJourneyOpen || gatherRewardsOpen || berriesOpen || cookOpen || daycareOpen || daycareOfferOpen || profileOpen || sackOpen || cardOpen || galleryOpen || kbOpen || clockOpen || helpOpen) return false;
  if (feedMenuUntil || confirmUntil || choiceKind || bathUntil || petEventUntil) return false;
  if (pet.evolving() || pet.wantEvolveButton() || pet.canRunawayNow() || pet.wantFarewellButton()) return false;
  return true;
}

void maybeOfferWildEncounter(uint32_t now) {
  if (nextWildEligible == 0) {
    scheduleNextWild(now);
    return;
  }
  if (wildPromptUntil) return;
  if (now - lastWildCheck < WILD_CHECK_MS) return;
  lastWildCheck = now;
  if (deadlineActive(now, nextWildEligible)) return;
  if (!mainScreenReadyForWild()) return;
  int16_t cand = pickWildSpecies((uint8_t)random(100), currentDayPhase());
  uint8_t phase = currentDayPhase();
  uint8_t chance = (phase == 3) ? 4 : (phase == 0 ? 7 : 8);
  if (phase == 3 && cand >= 1 && cand <= DEX_COUNT) {
    const DexEntry &d = DEX_TBL[cand];
    if (d.type1 == TYPE_GHOST || d.type2 == TYPE_GHOST ||
        d.type1 == TYPE_POISON || d.type2 == TYPE_POISON) chance = 8;
  }
  if ((uint8_t)random(100) >= chance) return;

  wildPromptDex = cand;
  wildPromptLevel = wildLevelFor(pet.level(), (uint8_t)random(100));
  wildPromptShiny = (random(4096) < pet.stepShinyChancePer4096());
  wildPromptUntil = now + WILD_PROMPT_MS;
  scheduleNextWild(now);
  sfxPlay(SFX_MENU);
}

void scheduleNextPetEvent(uint32_t now) {
  nextPetEventEligible = now + PET_EVENT_COOLDOWN_MS;
}

bool mainScreenReadyForPetEvent() {
  if (screenOff || pet.awaitingStarter() || pet.isEgg() || pet.sleeping || pet.ceremony) return false;
  if (battleOpen || gameOpen || gameMenuOpen || navOpen || shopOpen || gatherOpen || gatherJourneyOpen || gatherRewardsOpen || berriesOpen || cookOpen || daycareOpen || daycareOfferOpen || profileOpen || sackOpen || cardOpen || galleryOpen || kbOpen || clockOpen || helpOpen) return false;
  if (feedMenuUntil || confirmUntil || choiceKind || bathUntil || wildPromptUntil) return false;
  if (pet.evolving() || pet.wantEvolveButton() || pet.canRunawayNow() || pet.wantFarewellButton()) return false;
  return true;
}

void maybeOfferPetEvent(uint32_t now) {
  if (nextPetEventEligible == 0) {
    scheduleNextPetEvent(now);
    return;
  }
  if (petEventUntil) {
    if (deadlineReached(now, petEventUntil)) petEventUntil = 0;
    return;
  }
  if (now - lastPetEventCheck < PET_EVENT_CHECK_MS) return;
  lastPetEventCheck = now;
  if (deadlineActive(now, nextPetEventEligible)) return;
  if (!mainScreenReadyForPetEvent()) return;
  uint8_t phase = currentDayPhase();
  uint8_t chance = (phase == 0) ? 14 : (phase == 3 ? 8 : 10);
  if ((uint8_t)random(100) >= chance) return;

  petEventType = (uint8_t)random(3);
  petEventUntil = now + PET_EVENT_PROMPT_MS;
  scheduleNextPetEvent(now);
  sfxPlay(SFX_EVENT_SPARKLE);
}

bool inPetEventHit(int16_t x, int16_t y) {
  int16_t ex = 366, ey = 286;
  int dx = x - ex, dy = y - ey;
  return dx * dx + dy * dy <= 44 * 44;
}

void acceptPetEvent() {
  uint8_t type = petEventType;
  petEventUntil = 0;
  scheduleNextPetEvent(millis());
  if (!pet.applyPetEvent(type)) return;
  StrId msg = S_EVENT_FOUND;
  if (type == PET_EVENT_HEART) msg = S_EVENT_PET;
  else if (type == PET_EVENT_SPARKLE) msg = S_EVENT_LUCKY;
  snprintf(petEventMsg, sizeof(petEventMsg), "%s", T(msg));
  petEventFeedbackUntil = millis() + 1800;
  sfxPlay(type == PET_EVENT_BERRY ? SFX_EAT : (type == PET_EVENT_SPARKLE ? SFX_EVENT_SPARKLE : SFX_HEART));
}

bool mainScreenReadyForShake() {
  if (screenOff || pet.awaitingStarter() || pet.isEgg() || pet.sleeping || pet.ceremony) return false;
  if (battleOpen || gameOpen || gameMenuOpen || navOpen || shopOpen || gatherOpen || gatherJourneyOpen || gatherRewardsOpen || berriesOpen || cookOpen || daycareOpen || daycareOfferOpen || profileOpen || sackOpen || galleryOpen || kbOpen || clockOpen || helpOpen) return false;
  if (feedMenuUntil || confirmUntil || choiceKind || bathUntil) return false;
  if (pet.evolving()) return false;
  return true;
}

void maybeOfferMorning(uint32_t now) {
  if (morningUntil) {
    if (deadlineReached(now, morningUntil)) morningUntil = 0;
    return;
  }
  if (screenOff || pet.awaitingStarter() || pet.ceremony) return;
  if (battleOpen || gameOpen || gameMenuOpen || navOpen || shopOpen || gatherOpen || gatherJourneyOpen || gatherRewardsOpen || berriesOpen || cookOpen || daycareOpen || daycareOfferOpen || profileOpen || sackOpen || cardOpen || galleryOpen || kbOpen || clockOpen || helpOpen) return;
  if (feedMenuUntil || confirmUntil || choiceKind || bathUntil || wildPromptUntil || petEventUntil) return;
  if (currentDayPhase() != 0) return;
  if (!pet.takeMorningGreeting()) return;
  morningUntil = now + 2500UL;
  if (!pet.sleeping && !pet.isEgg() && audioMode() == SOUND_FULL)
    speciesChirpPlay(pet.speciesId, true);
  else if (!pet.sleeping && !pet.isEgg())
    sfxPlay(SFX_HEART);
}

void closeBattle() {
  battleOpen = false;
  battleResolved = false;
  battleAttackMenuUntil = 0;
  battleCatchOffered = false;
  battleCatchTried = false;
  battleCatchDone = false;
  battleCatchSuccess = false;
  battleRespectCatch = false;
  battleCatchChance = 0;
  wildPmd.unload();
  markUiDirty();
  lockTouchBrief();
}

void startBattleWith(int16_t forcedDex, uint8_t forcedLevel, int8_t forcedShiny) {
  if (!canStartWildBattle(pet.isEgg(), pet.sleeping, pet.ceremony)) return;
  wildPromptUntil = 0;
  scheduleNextWild(millis());
  if (forcedDex >= 1 && forcedDex <= DEX_COUNT) {
    battleDex = forcedDex;
    battleLevel = forcedLevel ? forcedLevel : wildLevelFor(pet.level(), (uint8_t)random(100));
  } else {
    uint8_t speciesRoll = random(100);
    uint8_t levelRoll = random(100);
    battleDex = pickWildSpecies(speciesRoll, currentDayPhase());
    battleLevel = wildLevelFor(pet.level(), levelRoll);
  }
  battleShiny = forcedShiny < 0 ? (random(4096) < pet.stepShinyChancePer4096()) : forcedShiny != 0;
  battlePlayer = petBattleStats();
  battleEnemy = wildBattleStats(battleDex, battleLevel);
  battleEnemy.hp = 0;
  battleResult = {};
  battleRun = beginBattleRuntime(battlePlayer, battleEnemy);
  battleTurn = {};
  battleReward = {};
  battleMsg[0] = 0;
  battleAttackMenuUntil = 0;
  battleLowHpWarned = false;
  battleCatchOffered = false;
  battleCatchTried = false;
  battleCatchDone = false;
  battleCatchSuccess = false;
  battleRespectCatch = false;
  battleCatchChance = 0;
  battleResolved = false;
  battleOpen = true;
  battleDirty = true;
  wildPmd.unload();
  wildPmd.load(battleDex, battleShiny);
  sfxPlay(SFX_TAP);
  speciesChirpPlay(battleDex);
}

void startBattle() {
  startBattleWith(0, 0, -1);
}

void finishBattle() {
  if (battleResolved) return;
  battleResolved = true;
  battleDirty = true;
  if (battleTurn.playerWon) {
    bool closeWin = battleRun.playerHp <= battleRun.playerMaxHp / 3;
    battleReward = pet.applyBattleWin(battleDex, closeWin);
    battleCatchOffered = true;
    battleRespectCatch = false;
    battleCatchChance = pet.catchChanceForWild(battleDex, battleLevel, battlePlayer.level, closeWin);
    sfxPlay(SFX_BATTLE_WIN);
  } else {
    battleReward = {};
    pet.applyBattleLoss();
    bool closeLoss = battleRun.enemyHp > 0 && battleRun.enemyHp * 100UL <= battleRun.enemyMaxHp * 30UL;
    battleCatchChance = closeLoss ? pet.respectCatchChanceForWild(battleDex, battleLevel, battlePlayer.level) : 0;
    battleCatchOffered = battleCatchChance > 0;
    battleRespectCatch = battleCatchOffered;
    sfxPlay(SFX_BATTLE_LOSS);
  }
}

void performBattleAction(BattleAction action) {
  if (battleResolved) return;
  battleAttackMenuUntil = 0;
  battleLastAction = action;
  battleTurn = stepBattle(battleRun, action, (uint8_t)random(100));
  if (battleTurn.restFailed) {
    snprintf(battleMsg, sizeof(battleMsg), T(S_NO_REST));
  } else if (battleTurn.counterReady) {
    snprintf(battleMsg, sizeof(battleMsg), T(S_COUNTER_READY));
  } else if (battleTurn.playerRested) {
    char healMsg[18];
    snprintf(healMsg, sizeof(healMsg), T(S_RESTED_FMT), battleTurn.playerHeal);
    snprintf(battleMsg, sizeof(battleMsg), "%s %s", healMsg, T(S_GUARD));
  } else if (battleTurn.playerDamage > 0) {
    if (battleTurn.playerTypePct > 100) snprintf(battleMsg, sizeof(battleMsg), "%s %u", T(S_EFFECTIVE), battleTurn.playerDamage);
    else if (battleTurn.playerTypePct < 100) snprintf(battleMsg, sizeof(battleMsg), "%s %u", T(S_NOT_EFFECTIVE), battleTurn.playerDamage);
    else snprintf(battleMsg, sizeof(battleMsg), T(S_HIT_FMT), battleTurn.playerDamage);
  } else if (battleTurn.enemyDodged) {
    snprintf(battleMsg, sizeof(battleMsg), T(S_ENEMY_DODGED));
  } else if (battleTurn.playerDodged) {
    snprintf(battleMsg, sizeof(battleMsg), T(S_DODGED));
  } else {
    snprintf(battleMsg, sizeof(battleMsg), T(S_MISSED));
  }
  if (battleTurn.battleEnded) {
    finishBattle();
    return;
  }
  if (!battleLowHpWarned && battleRun.playerHp > 0 && battleRun.playerHp <= battleRun.playerMaxHp * 3 / 10) {
    battleLowHpWarned = true;
    sfxPlay(SFX_LOW_HP);
  }
  if (battleTurn.restFailed) sfxPlay(SFX_DENY);
  else if (battleTurn.counterReady) sfxPlay(SFX_COUNTER);
  else if (battleTurn.playerRested) sfxPlay(SFX_REST);
  else if (action == BATTLE_ATTACK_QUICK) sfxPlay(SFX_ATTACK_QUICK);
  else if (action == BATTLE_ATTACK_HEAVY) sfxPlay(SFX_ATTACK_HEAVY);
  else if (battleTurn.playerDamage > 0 && battleTurn.playerTypePct > 100) sfxPlay(SFX_EFFECTIVE);
  else if (battleTurn.playerDamage > 0 && battleTurn.playerTypePct < 100) sfxPlay(SFX_WEAK_HIT);
  else if (battleTurn.enemyDamage > 0) sfxPlay(SFX_ENEMY_HIT);
  else sfxPlay(battleTurn.playerDamage > 0 ? SFX_PLAY : SFX_TAP);
}

void battleTap(int16_t x, int16_t y) {
  if (battleResolved) {
    if (battleCatchOffered && !battleCatchDone) {
      if (x >= 76 && x <= 224 && y >= 392 && y <= 448) {
        bool closeWin = battleRun.playerHp <= battleRun.playerMaxHp / 3;
        battleCatchTried = true;
        battleCatchDone = true;
        if (battleRespectCatch) {
          battleCatchSuccess = pet.tryRespectCatchWild(battleDex, battleLevel, battlePlayer.level,
                                                       (uint8_t)random(100), battleShiny);
          battleCatchChance = pet.respectCatchChanceForWild(battleDex, battleLevel, battlePlayer.level);
        } else {
          battleCatchSuccess = pet.tryCatchWild(battleDex, battleLevel, battlePlayer.level, closeWin,
                                                (uint8_t)random(100), battleShiny);
          battleCatchChance = pet.catchChanceForWild(battleDex, battleLevel, battlePlayer.level, closeWin);
        }
        sfxPlay(battleCatchSuccess ? SFX_CATCH_OK : SFX_CATCH_FAIL);
        galleryDirty = true;
        battleDirty = true;
        return;
      }
      if (x >= 242 && x <= 390 && y >= 392 && y <= 448) {
        battleCatchDone = true;
        battleCatchTried = false;
        battleDirty = true;
        sfxPlay(SFX_TAP);
        return;
      }
      return;
    }
    if (x >= 118 && x <= 348 && y >= 392 && y <= 454) closeBattle();
    return;
  }
  if (battleAttackMenuUntil) {
    if (x >= 66 && x <= 232 && y >= 292 && y <= 352) {
      performBattleAction(BATTLE_ATTACK_QUICK);
      return;
    }
    if (x >= 234 && x <= 400 && y >= 292 && y <= 352) {
      performBattleAction(BATTLE_ATTACK_HEAVY);
      return;
    }
    battleAttackMenuUntil = 0;
    battleDirty = true;
    sfxPlay(SFX_TAP);
    return;
  }
  if (x >= 184 && x <= 282 && y >= 100 && y <= 136) {
    closeBattle();
    sfxPlay(SFX_TAP);
    return;
  }
  if (x >= 46 && x <= 174 && y >= 344 && y <= 428) {
    battleAttackMenuUntil = 1;
    sfxPlay(SFX_TAP);
  } else if (x >= 169 && x <= 297 && y >= 344 && y <= 428) {
    performBattleAction(BATTLE_DODGE);
  } else if (x >= 292 && x <= 420 && y >= 344 && y <= 428) {
    performBattleAction(BATTLE_REST);
  }
}

void drawBattleHpBar(int x, int y, uint16_t cur, uint16_t maxHp, uint16_t color) {
  if (maxHp == 0) maxHp = 1;
  int w = 150;
  int fw = (int)((uint32_t)cur * w / maxHp);
  if (fw > w) fw = w;
  gfx->fillRoundRect(x, y, w, 14, 4, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(x, y, fw, 14, 4, color);
}

void battleRewardText(char *buf, size_t len) {
  if (battleReward.amount == 0) { buf[0] = 0; return; }
  StrId fmt = S_SPD_GAIN_FMT;
  if (battleReward.stat == BATTLE_REWARD_ATK) fmt = S_ATK_GAIN_FMT;
  else if (battleReward.stat == BATTLE_REWARD_DEF) fmt = S_DEF_GAIN_FMT;
  snprintf(buf, len, T(fmt), battleReward.amount);
}

void drawBattleButtonLabel(int x, int y, int w, const char *label) {
  int px = (int)strlen(label) * 12;
  if (px <= w - 8) {
    gfx->setTextSize(2);
    gfx->setCursor(x + (w - px) / 2, y);
    gfx->print(label);
  } else {
    gfx->setTextSize(1);
    gfx->setCursor(x + (w - (int)strlen(label) * 6) / 2, y + 3);
    gfx->print(label);
    gfx->setTextSize(2);
  }
}

const char *battleTypeName(uint8_t type) {
  static const char *const TYPE_NAMES[LANG_COUNT][19] = {
    { "", "NORMAL", "FUEGO", "AGUA", "ELEC", "PLANTA", "HIELO", "LUCHA", "VENENO", "TIERRA", "VUELO", "PSI", "BICHO", "ROCA", "FANT", "DRAGON", "SINIE", "ACERO", "HADA" },
    { "", "NORMAL", "FIRE", "WATER", "ELEC", "GRASS", "ICE", "FIGHT", "POISON", "GROUND", "FLY", "PSY", "BUG", "ROCK", "GHOST", "DRAGON", "DARK", "STEEL", "FAIRY" },
    { "", "NORMAL", "FEU", "EAU", "ELEC", "PLANTE", "GLACE", "COMBAT", "POISON", "SOL", "VOL", "PSY", "INSECT", "ROCHE", "SPECTRE", "DRAGON", "TENEBR", "ACIER", "FEE" },
    { "", "NORMAL", "FEUER", "WASSER", "ELEKTRO", "PFLANZE", "EIS", "KAMPF", "GIFT", "BODEN", "FLUG", "PSYCHO", "KAEFER", "GESTEIN", "GEIST", "DRACHE", "UNLICHT", "STAHL", "FEE" },
    { "", "NORMALE", "FUOCO", "ACQUA", "ELETTRO", "ERBA", "GHIACCIO", "LOTTA", "VELENO", "TERRA", "VOLANTE", "PSICO", "COLEOT", "ROCCIA", "SPETTRO", "DRAGO", "BUIO", "ACCIAIO", "FOLLETTO" },
    { "", "NORMAL", "FOGO", "AGUA", "ELETR", "PLANTA", "GELO", "LUTA", "VENENO", "TERRA", "VOO", "PSI", "INSETO", "PEDRA", "FANT", "DRAGAO", "SOMBRIO", "ACO", "FADA" },
  };
  if (type < 19) return TYPE_NAMES[gLang][type];
  switch (type) {
    case TYPE_NORMAL: return "NORMAL";
    case TYPE_FIRE: return "FIRE";
    case TYPE_WATER: return "WATER";
    case TYPE_ELECTRIC: return "ELEC";
    case TYPE_GRASS: return "GRASS";
    case TYPE_ICE: return "ICE";
    case TYPE_FIGHTING: return "FIGHT";
    case TYPE_POISON: return "POISON";
    case TYPE_GROUND: return "GROUND";
    case TYPE_FLYING: return "FLY";
    case TYPE_PSYCHIC: return "PSY";
    case TYPE_BUG: return "BUG";
    case TYPE_ROCK: return "ROCK";
    case TYPE_GHOST: return "GHOST";
    case TYPE_DRAGON: return "DRAGON";
    case TYPE_DARK: return "DARK";
    case TYPE_STEEL: return "STEEL";
    case TYPE_FAIRY: return "FAIRY";
  }
  return "";
}

uint16_t battleTypeColor(uint8_t type) {
  switch (type) {
    case TYPE_FIRE: return 0xEA87;
    case TYPE_WATER: return 0x4C98;
    case TYPE_ELECTRIC: return 0xBCA1;
    case TYPE_GRASS: return 0x3C49;
    case TYPE_ICE: return 0x5D99;
    case TYPE_FIGHTING: return 0xA2A5;
    case TYPE_POISON: return 0x8A73;
    case TYPE_GROUND: return 0xB447;
    case TYPE_FLYING: return 0x8D7F;
    case TYPE_PSYCHIC: return 0xD28F;
    case TYPE_BUG: return 0x7CC4;
    case TYPE_ROCK: return 0x9407;
    case TYPE_GHOST: return 0x6B33;
    case TYPE_DRAGON: return 0x5A5F;
    case TYPE_DARK: return 0x5ACB;
    case TYPE_STEEL: return 0xA534;
    case TYPE_FAIRY: return 0xF3B7;
    default: return 0x8C4D;
  }
}

void typeText(char *buf, size_t len, const DexEntry &d) {
  if (d.type2 == TYPE_NONE) snprintf(buf, len, "%s", battleTypeName(d.type1));
  else snprintf(buf, len, "%s %s", battleTypeName(d.type1), battleTypeName(d.type2));
}

int typeChipWidth(uint8_t type) {
  return (int)strlen(battleTypeName(type)) * 6 + 14;
}

void drawTypeChip(int x, int y, uint8_t type) {
  if (type == TYPE_NONE) return;
  const char *label = battleTypeName(type);
  int w = typeChipWidth(type);
  gfx->fillRoundRect(x, y, w, 16, 5, lerp565(battleTypeColor(type), UI_WHITE, 5, 8));
  gfx->drawRoundRect(x, y, w, 16, 5, UI_INK);
  gfx->setTextSize(1);
  gfx->setTextColor(UI_INK);
  gfx->setCursor(x + 7, y + 5);
  gfx->print(label);
}

int drawTypeChips(int x, int y, const DexEntry &d, bool alignRight) {
  int w1 = typeChipWidth(d.type1);
  int w2 = d.type2 == TYPE_NONE ? 0 : typeChipWidth(d.type2);
  int total = w1 + (w2 ? 4 + w2 : 0);
  int sx = alignRight ? x - total : x;
  drawTypeChip(sx, y, d.type1);
  if (d.type2 != TYPE_NONE) drawTypeChip(sx + w1 + 4, y, d.type2);
  gfx->setTextSize(2);
  return sx;
}

void drawWildPrompt() {
  gfx->fillRoundRect(82, 156, 302, 178, 18, UI_WHITE);
  gfx->drawRoundRect(82, 156, 302, 178, 18, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_WILD_Q)) * 9, 176);
  gfx->print(T(S_WILD_Q));
  char name[28];
  snprintf(name, sizeof(name), "%s%s Lv.%u", wildPromptShiny ? "*" : "",
           dexName(wildPromptDex), wildPromptLevel);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(name) * 6, 206);
  gfx->print(name);

  gfx->fillRoundRect(93, 226, 280, 44, 12, UI_BAR_BAD);
  gfx->fillRoundRect(93, 278, 280, 44, 12, UI_TRACK);
  gfx->setTextColor(UI_WHITE);
  gfx->setCursor(CX - strlen(T(S_FIGHT)) * 6, 240);
  gfx->print(T(S_FIGHT));
  gfx->setTextColor(UI_BG_DAY);
  gfx->setCursor(CX - strlen(T(S_LATER)) * 6, 292);
  gfx->print(T(S_LATER));
}

void drawBerryFeedFeedback() {
  if (!berryFeedFeedbackUntil || deadlineReached(millis(), berryFeedFeedbackUntil)) {
    berryFeedFeedbackUntil = 0;
    return;
  }
  const StrId names[5] = {S_COND_COOL, S_COND_BEAUTY, S_COND_CUTE,
                          S_COND_SMART, S_COND_TOUGH};
  gfx->setTextSize(2);
  // For each attribute, show the actual gain first, followed by its cap
  // notice if this feeding reached or was already at the berry limit.
  char lines[10][48] = {};
  uint8_t count = 0;
  for (uint8_t i = 0; i < 5; ++i) {
    if (berryFeedGains[i])
      snprintf(lines[count++], sizeof(lines[0]), "+%u %s", berryFeedGains[i], T(names[i]));
    if (berryFeedMaxedMask & (1u << i))
      snprintf(lines[count++], sizeof(lines[0]), T(S_BERRY_MAXED_FMT), T(names[i]));
  }
  if (!count) return;
  const int rowStep = 24;
  uint16_t maxTextWidth = 0;
  int16_t textTop = INT16_MAX, textBottom = INT16_MIN;
  for (uint8_t i = 0; i < count; ++i) {
    int16_t x1, y1; uint16_t w, h;
    gfx->getTextBounds(lines[i], 0, 0, &x1, &y1, &w, &h);
    if (w > maxTextWidth) maxTextWidth = w;
    int16_t lineTop = i * rowStep + y1;
    if (lineTop < textTop) textTop = lineTop;
    if (lineTop + h > textBottom) textBottom = lineTop + h;
  }
  const int top = 118;
  const int boxWidth = maxTextWidth + 28;
  const int boxHeight = textBottom - textTop + 24;
  const int boxX = CX - boxWidth / 2;
  gfx->fillRoundRect(boxX, top, boxWidth, boxHeight, 12, UI_WHITE);
  gfx->drawRoundRect(boxX, top, boxWidth, boxHeight, 12, UI_INK);
  gfx->setTextColor(UI_INK);
  for (uint8_t i = 0; i < count; ++i) {
    int16_t x1, y1; uint16_t w, h;
    gfx->getTextBounds(lines[i], 0, 0, &x1, &y1, &w, &h);
    gfx->setCursor(boxX + (boxWidth - (int)w) / 2 - x1,
                   top + 12 - textTop + i * rowStep);
    gfx->print(lines[i]);
  }
}

void drawPetEvent() {
  uint32_t now = millis();
  if (petEventUntil && deadlineReached(now, petEventUntil)) petEventUntil = 0;
  if (!petEventUntil && (!petEventFeedbackUntil || deadlineReached(now, petEventFeedbackUntil))) return;

  int16_t ex = 366, ey = 286;
  if (petEventUntil) {
    gfx->fillCircle(ex, ey, 32, UI_WHITE);
    gfx->drawCircle(ex, ey, 34, UI_BAR_WARN);
    if (petEventType == PET_EVENT_BERRY) {
      drawMap(SPR_ICON_BERRY_G, 16, ex - 24, ey - 24, 3, false);
    } else if (petEventType == PET_EVENT_HEART) {
      drawMap(SPR_HEART, 32, ex - 32, ey - 32, 2, false);
    } else {
      gfx->setTextColor(UI_BAR_WARN);
      gfx->setTextSize(4);
      gfx->setCursor(ex - 12, ey - 18);
      gfx->print("*");
      gfx->fillCircle(ex - 14, ey + 12, 4, UI_WHITE);
      gfx->fillCircle(ex + 16, ey + 10, 4, UI_WHITE);
    }
  }
  if (petEventFeedbackUntil && deadlineActive(now, petEventFeedbackUntil)) {
    gfx->setTextColor(UI_BAR_WARN);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(petEventMsg) * 6, 292);
    gfx->print(petEventMsg);
  }
}

void renderBattle() {
  if (battleResolved) battleDirty = false;
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  const DexEntry &mine = DEX_TBL[pet.speciesId];
  const DexEntry &wild = DEX_TBL[battleDex];

  gfx->setTextColor(ink);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_WILD_BATTLE)) * 9, 34);
  gfx->print(T(S_WILD_BATTLE));

  char left[24], right[24];
  snprintf(left, sizeof(left), "%s Lv.%u", pet.nick[0] ? pet.nick : dexName(pet.speciesId), battlePlayer.level);
  snprintf(right, sizeof(right), "%s%s Lv.%u", battleShiny ? "*" : "",
           dexName(battleDex), battleLevel);
  gfx->setTextSize(2);
  gfx->setCursor(28, 82);
  gfx->print(left);
  int rightLen = strlen(right);
  int rightTextSize = rightLen <= 12 ? 2 : 1;
  int rightTextW = rightLen * (rightTextSize == 2 ? 12 : 6);
  int rightX = 408 - rightTextW;
  if (rightX < 246) rightX = 246;
  gfx->setTextSize(rightTextSize);
  gfx->setCursor(rightX, rightTextSize == 2 ? 82 : 88);
  gfx->print(right);
  gfx->setTextSize(2);

  uint16_t playerMax = battleRun.playerMaxHp;
  uint16_t enemyMax = battleRun.enemyMaxHp;
  uint16_t playerCur = battleRun.playerHp;
  uint16_t enemyCur = battleRun.enemyHp;
  drawBattleHpBar(28, 110, playerCur, playerMax, UI_BAR_OK);
  drawBattleHpBar(288, 110, enemyCur, enemyMax, UI_BAR_BAD);
  drawTypeChips(28, 130, mine, false);
  int wildChipLeft = drawTypeChips(438, 130, wild, true);

  if (!battleResolved) {
    gfx->fillRoundRect(188, 102, 90, 32, 9, UI_TRACK);
    gfx->setTextColor(UI_BG_DAY);
    gfx->setTextSize(2);
    gfx->setCursor(188 + (90 - (int)strlen(T(S_RUN_BATTLE)) * 12) / 2, 111);
    gfx->print(T(S_RUN_BATTLE));
  }
  // Links neben den Typ-Chips des Gegners (Gift/Flug usw.). Oben rechts
  // neben dem Namen liegt der Marker ausserhalb des runden Displays.
  if (pet.isCaught(battleDex))
    drawCaughtBattleMarker(wildChipLeft - 36, 122);

  if (pmd.loaded) drawPmdAct(PMD_IDLE, 142, 286, millis(), true, false, 3);
  else {
    const uint8_t *th = thumbs.get(pet.speciesId);
    if (th) drawThumb(th, 94, 166, 3, false);
  }
  if (wildPmd.loaded) drawPmdActM(wildPmd, PMD_IDLE, 328, 286, millis(), true, false, 3);
  else {
    const uint8_t *th = thumbs.get(battleDex);
    if (th) drawThumb(th, 280, 166, 3, false);
  }

  if (battleResolved) {
    const char *res = battleTurn.playerWon ? T(S_WIN) : T(S_LOSS);
    gfx->setTextColor(battleTurn.playerWon ? UI_BAR_OK : UI_BAR_BAD);
    gfx->setTextSize(4);
    gfx->setCursor(CX - strlen(res) * 12, 300);
    gfx->print(res);
    char rounds[20], damage[28];
    snprintf(rounds, sizeof(rounds), T(S_ROUNDS_FMT), battleRun.round);
    snprintf(damage, sizeof(damage), T(S_DAMAGE_FMT), battleRun.playerDamageTotal, battleRun.enemyDamageTotal);
    gfx->setTextColor(ink);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(rounds) * 6, 334);
    gfx->print(rounds);
    gfx->setCursor(CX - strlen(damage) * 6, 356);
    gfx->print(damage);
    if (battleTurn.playerWon) {
      char reward[20];
      battleRewardText(reward, sizeof(reward));
      if (reward[0]) {
        gfx->setTextColor(UI_BAR_WARN);
        gfx->setCursor(CX - strlen(reward) * 6, 378);
        gfx->print(reward);
      }
    } else if (battleRespectCatch && battleCatchOffered && !battleCatchDone) {
      gfx->setTextColor(UI_BAR_WARN);
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(T(S_CLOSE_CHANCE)) * 6, 378);
      gfx->print(T(S_CLOSE_CHANCE));
    }
    if (battleCatchOffered && !battleCatchDone) {
      gfx->fillRoundRect(76, 396, 148, 52, 14, UI_BAR_OK);
      gfx->fillRoundRect(242, 396, 148, 52, 14, UI_TRACK);
      gfx->setTextColor(UI_BG_DAY);
      drawBattleButtonLabel(76, 414, 148, T(S_CATCH_WILD));
      drawBattleButtonLabel(242, 414, 148, T(S_LEAVE_WILD));
    } else {
      if (battleCatchDone && battleCatchTried) {
        const char *catchMsg = battleCatchSuccess ? T(S_CAUGHT_OK) : T(S_ESCAPED);
        gfx->setTextColor(battleCatchSuccess ? UI_BAR_OK : UI_BAR_BAD);
        gfx->setTextSize(2);
        gfx->setCursor(CX - strlen(catchMsg) * 6, 378);
        gfx->print(catchMsg);
      }
      gfx->fillRoundRect(118, 396, 230, 52, 14, UI_BAR_OK);
      gfx->setTextColor(UI_BG_DAY);
      gfx->setTextSize(3);
      gfx->setCursor(CX - strlen(T(S_OK)) * 9, 413);
      gfx->print(T(S_OK));
    }
  } else {
    char roundBuf[14];
    snprintf(roundBuf, sizeof(roundBuf), T(S_ROUND_SHORT_FMT), battleRun.round + 1);
    gfx->setTextColor(ink);
    gfx->setTextSize(2);
    gfx->setCursor(32, 318);
    gfx->print(roundBuf);
    if (battleMsg[0]) {
      gfx->setCursor(CX - strlen(battleMsg) * 6, 318);
      gfx->print(battleMsg);
      if (battleTurn.enemyDamage > 0) {
        char eb[16];
        snprintf(eb, sizeof(eb), "-%u", battleTurn.enemyDamage);
        gfx->setTextColor(UI_BAR_BAD);
        gfx->setCursor(CX - strlen(eb) * 6, 340);
        gfx->print(eb);
      }
    }

    if (battleAttackMenuUntil) {
      gfx->fillRoundRect(74, 298, 150, 46, 12, UI_BAR_BAD);
      gfx->fillRoundRect(242, 298, 150, 46, 12, UI_BAR_WARN);
      gfx->setTextColor(UI_BG_DAY);
      drawBattleButtonLabel(74, 312, 150, T(S_QUICK_ATTACK));
      drawBattleButtonLabel(242, 312, 150, T(S_HEAVY_ATTACK));
    }

    gfx->fillRoundRect(58, 358, 108, 58, 13, UI_BAR_BAD);
    gfx->fillRoundRect(179, 358, 108, 58, 13, 0x4C98);
    gfx->fillRoundRect(300, 358, 108, 58, 13, UI_BAR_OK);
    gfx->setTextColor(UI_BG_DAY);
    drawBattleButtonLabel(58, 380, 108, T(S_ATTACK));
    drawBattleButtonLabel(179, 380, 108, T(S_DODGE));
    char restLabel[18];
    snprintf(restLabel, sizeof(restLabel), "%s %u", T(S_REST), battleRun.restUsesLeft);
    drawBattleButtonLabel(300, 380, 108, restLabel);
  }

  flushStampedFrame();
}

// ---------- ficha del bicho (deslizar vertical) ----------

void drawCardStat(int y, const char *label, uint16_t val, uint16_t maxBar, uint16_t color) {
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(96, y);
  gfx->print(label);
  char num[8];
  snprintf(num, sizeof(num), "%u", val);
  gfx->setCursor(330, y);
  gfx->print(num);
  int bw = 160;
  int fw = (int)val * bw / maxBar;
  if (fw > bw) fw = bw;
  gfx->fillRoundRect(150, y + 2, bw, 11, 3, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(150, y + 2, fw, 11, 3, color);
}

// ---------- ajuste de hora en pantalla (deslizar abajo) ----------
// El usuario pone su hora LOCAL a ojo; el firmware la usa tal cual, asi que
// no hay que gestionar zona horaria. Preserva el dia (no rompe racha/edad).

void openClock() {
  uint32_t e = pet.lastSeenEpoch ? pet.lastSeenEpoch : rtcEpoch();
  clockH = (e / 3600) % 24;
  clockM = (e / 60) % 60;
  clockOpen = true;
  clockDirty = true;
  lockTouchBrief();
  sfxPlay(SFX_MENU);
}

void applyClock() {
  uint32_t base = pet.lastSeenEpoch ? pet.lastSeenEpoch : rtcEpoch();
  uint32_t e = (base / 86400) * 86400 + (uint32_t)clockH * 3600 + (uint32_t)clockM * 60;
  rtcSetEpoch(e);
  pet.setClock(e);
  clockOpen = false;
  markUiDirty();
  lockTouchBrief();
}

void drawClockBtn(int x, int y, const char *l) {
  gfx->fillRoundRect(x, y, 58, 58, 12, UI_WHITE);
  gfx->drawRoundRect(x, y, 58, 58, 12, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(4);
  gfx->setCursor(x + 17, y + 15);
  gfx->print(l);
}

// pildoras de idioma centradas en y; rellena la activa
#define LANG_PILL_Y 296
#define LANG_PILL_H 30
#define LANG_PILL_X 336          // pildora de idioma (cicla los 6 al tocar)
#define LANG_PILL_W 96
#define SOUND_PILL_X 24
#define SOUND_PILL_W 116
#define PSAVE_PILL_X 150
#define PSAVE_PILL_W 176

const char *soundModeLabel() {
  switch (audioMode()) {
    case SOUND_FULL: return T(S_SND_FULL);
    case SOUND_MED: return T(S_SND_MED);
    case SOUND_LOW: return T(S_SND_LOW);
    default: return T(S_SND_OFF);
  }
}

uint8_t nextSoundMode() {
  switch (audioMode()) {
    case SOUND_FULL: return SOUND_MED;
    case SOUND_MED: return SOUND_LOW;
    case SOUND_LOW: return SOUND_OFF;
    default: return SOUND_FULL;
  }
}
static const char *const LANG_CODES[LANG_COUNT] = { "ES", "EN", "FR", "DE", "IT", "PT" };

const char *powerSaveLabel() {
  return powerSave ? T(S_PSAVE_ON) : T(S_PSAVE_OFF);
}

void drawStatusLine(int y, const char *label, const char *value, uint16_t valueColor) {
  gfx->setTextSize(1);
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(94, y);
  gfx->print(label);
  gfx->setTextColor(valueColor);
  gfx->setCursor(172, y);
  gfx->print(value);
}

static const char *const HELP_WORD[LANG_COUNT] = { "AYUDA", "HELP", "AIDE", "HILFE", "AIUTO", "AJUDA" };
static const char *const HELP_OK[LANG_COUNT] = { "OK", "OK", "OK", "OK", "OK", "OK" };

static const char *const HELP_TITLES[LANG_COUNT][HELP_PAGE_COUNT] = {
  { "CUIDADO", "SUENO/ENERGIA", "MINIJUEGOS", "COMBATE 1", "COMBATE 2", "COLECCION", "EXTRAS", "EXPEDICION" },
  { "CARE", "SLEEP/ENERGY", "MINIGAMES", "BATTLE 1", "BATTLE 2", "COLLECTION", "EXTRAS", "EXPEDITION" },
  { "SOIN", "SOMMEIL/ENE", "MINI-JEUX", "COMBAT 1", "COMBAT 2", "COLLECTION", "EXTRAS", "EXPEDITION" },
  { "PFLEGE", "SCHLAF/ENERGIE", "MINISPIELE", "KAMPF 1", "KAMPF 2", "SAMMLUNG", "EXTRAS", "EXPEDITION" },
  { "CURA", "SONNO/ENERGIA", "MINIGIOCHI", "LOTTA 1", "LOTTA 2", "COLLEZIONE", "EXTRA", "SPEDIZIONE" },
  { "CUIDADO", "SONO/ENERGIA", "MINIJOGOS", "BATALHA 1", "BATALHA 2", "COLECAO", "EXTRAS", "EXPEDICAO" },
};

static const char *const HELP_LINES[LANG_COUNT][HELP_PAGE_COUNT][HELP_LINE_COUNT] = {
  {
    { "Comida baja = descuido.", "Jugar sube alegria.", "Bano limpia suciedad.", "Tocar da alegria/vinc.", "Peso alto te frena.", "Dulce alegra, engorda." },
    { "Dormir recupera energia.", "Durmiendo todo baja lento.", "Luz despierta o duerme.", "PWR corto apaga pantalla.", "Ahorro usa light sleep.", "Sin borrar conserva save." },
    { "Bola: toca la bola.", "Atrapa: toca iconos.", "Memo: repite secuencia.", "Limpia: toca manchas.", "Tipo: elige ventaja.", "Dan records y entreno." },
    { "Rapido: menos dano.", "Rival esquiva poco.", "Recibes algo menos dano.", "Fuerte: mas dano.", "Riesgo y contra mayor.", "No siempre conviene." },
    { "Esquivar evita dano.", "Si sale: Contra listo.", "Prox ataque pega mas.", "Ruhe/Descanso cura 2x.", "Tambien da Guardia.", "Tipos suben/bajan dano." },
    { "Pokedex: desliza lado.", "Criado y atrapado cuentan.", "10/25/50/100/151/160/200/251/300/386: marcos.", "Perfil: elige marco.", "Detalle conocido: chirp.", "SON TODO: toca pet." },
    { "Diario da metas diarias.", "Eventos salen raros.", "Batallas salvajes opc.", "Captura tras ganar.", "Rachas y medallas quedan.", "Agita: juega. Paseo da FEL." },
    { "Expedicion: 15/30/60 min.", "Cuesta energia al salir.", "El bicho sigue disponible.", "Buen cuidado mejora premio.", "Recoge 1 objeto al volver.", "Chip abre esta tarjeta." },
  },
  {
    { "Low food = slip-up.", "Play raises joy.", "Bath cleans dirt.", "Petting gives joy/bond.", "High weight slows you.", "Candy cheers but fattens." },
    { "Sleep restores energy.", "Needs decay slower asleep.", "Light toggles sleep.", "Short PWR screen off.", "Power Save light-sleeps.", "No erase keeps saves." },
    { "Ball: tap the ball.", "Guess: name silhouette.", "Recall: exact types.", "RPS: first to two wins.", "Type: pick advantage.", "No repeated answers." },
    { "Quick: lower damage.", "Enemy dodges less.", "You take less damage.", "Heavy: more damage.", "More risk/counterplay.", "Not always best." },
    { "Dodge avoids damage.", "Success: Counter ready.", "Next attack hits harder.", "Rest heals only 2x.", "Rest also gives Guard.", "Types change damage." },
    { "Pokedex: side swipe.", "Raised and caught count.", "10/25/50/100/151/160/200/251/300/386: frames.", "Profile: choose frame.", "Known detail: species chirp.", "SND ALL: tap pet." },
    { "Daily gives small goals.", "Events appear rarely.", "Wild battles are optional.", "Catch after winning.", "Streaks/medals persist.", "Shake to play. Walk gives JOY." },
    { "Expedition: 15/30/60 min.", "Energy is spent at start.", "Pet stays available.", "Care and bond improve finds.", "Claim 1 item when back.", "Chip opens this card." },
  },
  {
    { "Faim basse = erreur.", "Jouer monte la joie.", "Bain nettoie.", "Caresse donne lien/joie.", "Poids haut ralentit.", "Bonbon rend gros." },
    { "Sommeil rend energie.", "Besoins baissent moins.", "Lumiere dort/reveille.", "PWR court eteint ecran.", "Eco utilise light sleep.", "Sans erase garde save." },
    { "Balle: touche la balle.", "Attrape: touche icones.", "Memo: repete sequence.", "Nettoie: touche taches.", "Type: choisis avantage.", "Records et entrainement." },
    { "Rapide: degats bas.", "Ennemi esquive moins.", "Tu subis moins.", "Fort: degats hauts.", "Risque plus grand.", "Pas toujours meilleur." },
    { "Esquive evite degats.", "Succes: Contre pret.", "Prochaine attaque plus.", "Repos soigne 2 fois.", "Repos donne Garde.", "Types changent degats." },
    { "Pokedex: glisse cote.", "Eleve et capture comptent.", "10/25/50/100/151/160/200/251/300/386: cadres.", "Profil: choisis cadre.", "Detail connu: chirp.", "SON TOUT: touche pet." },
    { "Quotidien donne buts.", "Events rares.", "Combats sauvages option.", "Capture apres victoire.", "Series/medailles restent.", "Secoue: joue. Marche = JOIE." },
    { "Expedition: 15/30/60 min.", "Energie payee au depart.", "Le pet reste disponible.", "Soin/lien aide le butin.", "Prends 1 objet au retour.", "Chip ouvre cette carte." },
  },
  {
    { "Food 0 = Patzer.", "Spielen hebt Freude.", "Bad reinigt Hygiene.", "Streicheln gibt Bond.", "Hohes Gewicht bremst.", "Candy freut, macht dick." },
    { "Schlaf gibt Energie.", "Needs sinken langsamer.", "Licht: schlafen/wach.", "PWR kurz: Screen aus.", "Sparen nutzt Light Sleep.", "Ohne Erase bleibt Save." },
    { "Ball: Ball antippen.", "Fangen: Icons treffen.", "Memo: Folge merken.", "Putzen: Flecken tippen.", "Typ: Vorteil waehlen.", "Gibt Rekorde/Training." },
    { "Schnell: weniger Schaden.", "Gegner weicht selten aus.", "Du kassierst weniger.", "Stark: mehr Schaden.", "Mehr Risiko/Gegendruck.", "Nicht immer beste Wahl." },
    { "Ausweichen meidet Schaden.", "Klappt es: Konter bereit.", "Naechster Angriff staerker.", "Ruhen heilt nur 2x.", "Ruhen gibt auch Schutz.", "Typen aendern Schaden." },
    { "Pokedex: seitlich wischen.", "Aufz./gefangen zaehlen.", "10/25/50/100/151/160/200/251/300/386: Rahmen.", "Profil: Rahmen waehlen.", "Bekanntes Detail: Chirp.", "TON VIEL: Pet tippen." },
    { "Taeglich gibt Ziele.", "Events sind selten.", "Wildkampf ist optional.", "Fangen nach Sieg.", "Serien/Medaillen bleiben.", "Schuetteln spielt. Gehen = JOY." },
    { "Expedition: 15/30/60 Min.", "Kostet beim Start Energie.", "Pet bleibt verfuegbar.", "Pflege/Bond verbessert Fund.", "Fund danach einsammeln.", "Chip oeffnet diese Karte." },
  },
  {
    { "Cibo 0 = errore.", "Gioca aumenta gioia.", "Bagno pulisce.", "Carezza da legame.", "Peso alto rallenta.", "Dolce rallegra, ingrassa." },
    { "Sonno da energia.", "Bisogni calano meno.", "Luce dorme/sveglia.", "PWR corto spegne schermo.", "Risparmio usa light sleep.", "Senza erase salva." },
    { "Palla: tocca palla.", "Prendi: tocca icone.", "Memo: ripeti sequenza.", "Pulisci: tocca macchie.", "Tipo: scegli vantaggio.", "Record e allenamento." },
    { "Rapido: meno danni.", "Nemico schiva meno.", "Subisci meno danni.", "Forte: piu danni.", "Piu rischio.", "Non sempre migliore." },
    { "Schiva evita danni.", "Successo: contro pronto.", "Prox attacco piu forte.", "Riposo cura solo 2x.", "Riposo da Guardia.", "Tipi cambiano danni." },
    { "Pokedex: scorri lato.", "Allevato e preso contano.", "10/25/50/100/151/160/200/251/300/386: cornici.", "Profilo: scegli cornice.", "Dettaglio noto: chirp.", "SON TUTTO: tocca pet." },
    { "Quotidiano da obiettivi.", "Eventi rari.", "Lotte selvatiche opz.", "Cattura dopo vittoria.", "Serie/medaglie restano.", "Scuoti: gioca. Cammina = GIO." },
    { "Spedizione: 15/30/60 min.", "Energia spesa alla partenza.", "Il pet resta disponibile.", "Cura/legame migliora premio.", "Ritira 1 oggetto al ritorno.", "Chip apre questa carta." },
  },
  {
    { "Comida 0 = falha.", "Jogar sobe alegria.", "Banho limpa.", "Carinho da vinculo.", "Peso alto atrasa.", "Doce alegra, engorda." },
    { "Sono da energia.", "Necessidades caem menos.", "Luz dorme/acorda.", "PWR curto apaga tela.", "Poupanca usa light sleep.", "Sem erase guarda save." },
    { "Bola: toque na bola.", "Pegar: toque icones.", "Memo: repita sequencia.", "Limpa: toque manchas.", "Tipo: escolha vantagem.", "Recordes e treino." },
    { "Rapido: dano menor.", "Rival desvia menos.", "Voce recebe menos.", "Forte: dano maior.", "Mais risco.", "Nem sempre melhor." },
    { "Desviar evita dano.", "Sucesso: contra pronto.", "Prox ataque mais forte.", "Descanso cura so 2x.", "Descanso da Guarda.", "Tipos mudam dano." },
    { "Pokedex: deslize lado.", "Criado e apanhado contam.", "10/25/50/100/151/160/200/251/300/386: molduras.", "Perfil: escolha moldura.", "Detalhe conhecido: chirp.", "SOM TODO: toque pet." },
    { "Diario da metas.", "Eventos sao raros.", "Batalha selvagem opc.", "Captura apos vitoria.", "Series/medalhas ficam.", "Agita: joga. Andar da ALE." },
    { "Expedicao: 15/30/60 min.", "Energia gasta ao sair.", "Pet fica disponivel.", "Cuidado/laco melhora premio.", "Recolhe 1 item ao voltar.", "Chip abre este cartao." },
  },
};

void renderHelp() {
  helpDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  uint8_t lang = (gLang < LANG_COUNT) ? (uint8_t)gLang : (uint8_t)LANG_EN;
  if (helpPage >= HELP_PAGE_COUNT) helpPage = 0;

  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  const char *h = HELP_WORD[lang];
  gfx->setCursor(CX - strlen(h) * 9, 36);
  gfx->print(h);

  gfx->setTextSize(2);
  gfx->setTextColor(UI_BAR_BAD);
  const char *title = HELP_TITLES[lang][helpPage];
  gfx->setCursor(CX - strlen(title) * 6, 76);
  gfx->print(title);

  gfx->setTextColor(UI_INK);
  for (uint8_t i = 0; i < HELP_LINE_COUNT; i++) {
    const char *line = HELP_LINES[lang][helpPage][i];
    gfx->setCursor(CX - strlen(line) * 6, 116 + i * 34);
    gfx->print(line);
  }

  char pg[12];
  snprintf(pg, sizeof(pg), "%u/%u", helpPage + 1, HELP_PAGE_COUNT);
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(CX - strlen(pg) * 6, 340);
  gfx->print(pg);

  if (helpPage > 0) {
    gfx->fillRoundRect(48, 398, 82, 42, 12, UI_WHITE);
    gfx->drawRoundRect(48, 398, 82, 42, 12, UI_INK);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(72, 412);
    gfx->print("<<");
  }
  gfx->fillRoundRect(154, 398, 158, 42, 12, UI_BAR_OK);
  gfx->setTextColor(UI_BG_DAY);
  gfx->setTextSize(2);
  const char *ok = HELP_OK[lang];
  gfx->setCursor(154 + (158 - (int)strlen(ok) * 12) / 2, 412);
  gfx->print(ok);
  if (helpPage + 1 < HELP_PAGE_COUNT) {
    gfx->fillRoundRect(336, 398, 82, 42, 12, UI_WHITE);
    gfx->drawRoundRect(336, 398, 82, 42, 12, UI_INK);
    gfx->setTextColor(UI_INK);
    gfx->setCursor(360, 412);
    gfx->print(">>");
  }
  flushStampedFrame();
}

void openHelp() {
  helpPage = 0;
  helpOpen = true;
  clockOpen = false;
  helpDirty = true;
  lockTouchBrief();
  sfxPlay(SFX_MENU);
}

void helpTap(int16_t x, int16_t y) {
  if (y >= 392 && y <= 448) {
    if (x >= 48 && x <= 130 && helpPage > 0) {
      helpPage--;
      helpDirty = true;
      sfxPlay(SFX_MENU);
      return;
    }
    if (x >= 336 && x <= 418 && helpPage + 1 < HELP_PAGE_COUNT) {
      helpPage++;
      helpDirty = true;
      sfxPlay(SFX_MENU);
      return;
    }
    if (x >= 154 && x <= 312) {
      helpOpen = false;
      clockOpen = true;
      clockDirty = true;
      lockTouchBrief();
      sfxPlay(SFX_TAP);
      return;
    }
  }
  if (x > CX && helpPage + 1 < HELP_PAGE_COUNT) { helpPage++; helpDirty = true; sfxPlay(SFX_MENU); return; }
  if (x < CX && helpPage > 0) { helpPage--; helpDirty = true; sfxPlay(SFX_MENU); return; }
}

void renderClock() {
  clockDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_SET_TIME)) * 9, 44);
  gfx->print(T(S_SET_TIME));

  char t[8];
  snprintf(t, sizeof(t), "%02d:%02d", clockH, clockM);
  gfx->setTextSize(7);
  gfx->setCursor(CX - 105, 108);
  gfx->print(t);

  drawClockBtn(104, 190, "-");  // hora -
  drawClockBtn(170, 190, "+");  // hora +
  drawClockBtn(252, 190, "-");  // min -
  drawClockBtn(318, 190, "+");  // min +
  gfx->setTextSize(2);
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(120, 256);
  gfx->print(T(S_HOUR));
  gfx->setCursor(276, 256);
  gfx->print(T(S_MIN));

  // selector de sonido: mucho / medio / poco / apagado
  uint8_t sndMode = audioMode();
  const char *sl = soundModeLabel();
  gfx->fillRoundRect(SOUND_PILL_X, LANG_PILL_Y, SOUND_PILL_W, LANG_PILL_H, 8, sndMode ? UI_BAR_OK : UI_WHITE);
  gfx->drawRoundRect(SOUND_PILL_X, LANG_PILL_Y, SOUND_PILL_W, LANG_PILL_H, 8, UI_INK);
  gfx->setTextColor(sndMode ? UI_BG_DAY : UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(SOUND_PILL_X + (SOUND_PILL_W - (int)strlen(sl) * 12) / 2, LANG_PILL_Y + 8);
  gfx->print(sl);

  // selector de ahorro opcional: apagado por defecto, persistente
  const char *pl = powerSaveLabel();
  gfx->fillRoundRect(PSAVE_PILL_X, LANG_PILL_Y, PSAVE_PILL_W, LANG_PILL_H, 8, powerSave ? UI_BAR_WARN : UI_WHITE);
  gfx->drawRoundRect(PSAVE_PILL_X, LANG_PILL_Y, PSAVE_PILL_W, LANG_PILL_H, 8, UI_INK);
  gfx->setTextColor(powerSave ? UI_BG_DAY : UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(PSAVE_PILL_X + (PSAVE_PILL_W - (int)strlen(pl) * 12) / 2, LANG_PILL_Y + 8);
  gfx->print(pl);

  // selector de idioma: una pildora que cicla los 6 idiomas al tocar
  gfx->fillRoundRect(LANG_PILL_X, LANG_PILL_Y, LANG_PILL_W, LANG_PILL_H, 8, UI_WHITE);
  gfx->drawRoundRect(LANG_PILL_X, LANG_PILL_Y, LANG_PILL_W, LANG_PILL_H, 8, UI_INK);
  char lp[10];
  snprintf(lp, sizeof(lp), "%s >", LANG_CODES[gLang]);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(LANG_PILL_X + (LANG_PILL_W - (int)strlen(lp) * 12) / 2, LANG_PILL_Y + 8);
  gfx->print(lp);

  char fwLine[34];
  snprintf(fwLine, sizeof(fwLine), "v%s", FW_VERSION);
  drawStatusLine(334, "FW", fwLine, UI_INK);
  drawStatusLine(348, "SAVE", pet.saveLoadedFromNvs ? T(S_OK) : T(S_STATUS_NEW), pet.saveLoadedFromNvs ? UI_BAR_OK : UI_BAR_WARN);
  drawStatusLine(362, "SD", sdReady ? "OK" : "NO", sdReady ? UI_BAR_OK : UI_BAR_WARN);
  drawStatusLine(376, "SPR", (pmd.loaded || mon.loaded) ? T(S_OK) : T(S_STATUS_FLASH_NO), (pmd.loaded || mon.loaded) ? UI_BAR_OK : UI_BAR_WARN);
  char petLine[32];
  if (pet.isEgg()) snprintf(petLine, sizeof(petLine), "%s", T(S_EGG_HDR));
  else {
    char level[12];
    snprintf(level, sizeof(level), T(S_LEVEL_SHORT_FMT), pet.level());
    snprintf(petLine, sizeof(petLine), "#%d %s", pet.speciesId, level);
  }
  drawStatusLine(390, "PET", petLine, UI_INK);

  gfx->fillRoundRect(96, 404, 110, 40, 13, UI_WHITE);
  gfx->drawRoundRect(96, 404, 110, 40, 13, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  const char *hw = HELP_WORD[gLang];
  gfx->setCursor(96 + (110 - (int)strlen(hw) * 12) / 2, 417);
  gfx->print(hw);

  gfx->fillRoundRect(230, 404, 156, 40, 13, UI_BAR_OK);
  gfx->setTextColor(UI_BG_DAY);
  gfx->setTextSize(3);
  gfx->setCursor(230 + (156 - 36) / 2, 414);
  gfx->print(T(S_OK));
  flushStampedFrame();
}

void clockTap(int16_t x, int16_t y) {
  if (y >= 190 && y <= 248) {  // fila de botones +/-
    if (x >= 104 && x < 162) clockH = (clockH + 23) % 24;
    else if (x >= 170 && x < 228) clockH = (clockH + 1) % 24;
    else if (x >= 252 && x < 310) clockM = (clockM + 59) % 60;
    else if (x >= 318 && x < 376) clockM = (clockM + 1) % 60;
    clockDirty = true;
    return;
  }
  if (y >= LANG_PILL_Y && y <= LANG_PILL_Y + LANG_PILL_H) {
    if (x >= SOUND_PILL_X && x < SOUND_PILL_X + SOUND_PILL_W) {
      audioSetMode(nextSoundMode());
      clockDirty = true;
      if (audioEnabled()) sfxPlay(SFX_LEVEL);  // confirma el nuevo modo si no esta apagado
      return;
    }
    if (x >= PSAVE_PILL_X && x < PSAVE_PILL_X + PSAVE_PILL_W) {
      setPowerSave(!powerSave);
      clockDirty = true;
      sfxPlay(powerSave ? SFX_MENU : SFX_TAP);
      return;
    }
    if (x >= LANG_PILL_X && x < LANG_PILL_X + LANG_PILL_W) {  // cicla idioma
      setLang((Lang)((gLang + 1) % LANG_COUNT));
      clockDirty = true;
      sfxPlay(SFX_TAP);
      return;
    }
  }
  if (y >= 404 && y <= 444 && x >= 96 && x <= 206) { openHelp(); return; }
  if (y >= 404 && y <= 444 && x >= 230 && x <= 386) { applyClock(); return; }
}

// llama + numero de racha arriba a la izquierda
void drawStreakBadge() {
  if (pet.streak < 1) return;
  int x = 26, y = 16;
  gfx->fillTriangle(x + 8, y, x + 1, y + 17, x + 15, y + 17, UI_BAR_BAD);
  gfx->fillTriangle(x + 8, y + 7, x + 4, y + 17, x + 12, y + 17, UI_BAR_WARN);
  char s[6];
  snprintf(s, sizeof(s), "%u", pet.streak);
  gfx->setTextColor(inkColor());
  gfx->setTextSize(2);
  gfx->setCursor(x + 22, y + 2);
  gfx->print(s);
}

// banner temporal: medalla nueva o hito de racha
void drawCelebration() {
  const char *l1 = nullptr, *l2 = nullptr;
  char buf[20];
  if (pet.showMedal()) {
    for (int i = 0; i < MED_COUNT; i++)
      if (pet.newMedal & (1 << i)) { l2 = medalName(i); break; }
    l1 = T(S_MEDAL_BANNER);
  } else if (pet.showDexReward()) {
    l1 = T(S_NEW_FRAME);
    l2 = T((StrId)(S_RANK_TRAINER + pet.collectionRank()));
  } else if (pet.showMilestone()) {
    snprintf(buf, sizeof(buf), T(S_STREAK_DAYS_FMT), pet.streak);
    l1 = T(S_GREAT);
    l2 = buf;
  } else if (pet.showStepReward()) {
    l1 = T(S_STEP_REWARD);
    if (pet.lastStepReward() == STEP_REWARD_TRAIL_RANK) {
      snprintf(buf, sizeof(buf), T(S_TRAIL_RANK_FMT), pet.stepTrailRank());
      l2 = buf;
    } else if (pet.lastStepReward() == STEP_REWARD_ENERGY) {
      l2 = T(S_ITEM_ENERGY);
    } else if (pet.lastStepReward() == STEP_REWARD_TRAIN) {
      l2 = T(S_ITEM_TRAIN);
    } else {
      l2 = T(S_ITEM_SNACK);
    }
  }
  if (!l1) return;
  gfx->fillRoundRect(73, 150, 320, 96, 16, UI_BAR_WARN);
  gfx->drawRoundRect(73, 150, 320, 96, 16, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(l1) * 9, 176);
  gfx->print(l1);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(l2) * 6, 212);
  gfx->print(l2);
}

uint16_t collectionFrameColor(uint8_t frame) {
  static const uint16_t COLORS[] = {
    UI_TRACK, UI_BAR_WARN, UI_BAR_OK, 0x4C98, UI_BAR_BAD, 0xF3B7, 0x7B5C,
    0x7BEF, 0xD452, 0xFD20, 0x051D,
  };
  return COLORS[frame < sizeof(COLORS) / sizeof(COLORS[0]) ? frame : 0];
}

void drawCaughtBattleMarker(int x, int y) {
  // Gleicher 16er-Pokeball wie im Minispiel, 2x neben den Typ-Chips (32 px).
  drawMap(SPR_ICON_PLAY, 16, x, y, 2, false);
}

static void drawFrameCorner(int x, int y, int sx, int sy, uint16_t color, uint8_t len) {
  gfx->drawLine(x, y, x + sx * len, y, color);
  gfx->drawLine(x, y, x, y + sy * len, color);
}

void drawCollectionFrame(uint8_t frame) {
  // Rahmen liegen hinter dem Portrait: Der Sprite bleibt voll sichtbar und
  // die frueheren ueberlagernden Kreise koennen nicht wieder auftauchen.
  if (frame >= pet.unlockedCollectionFrameCount()) frame = 0;
  const int left = 108, right = 358, top = 94, bottom = 302;
  uint16_t color = collectionFrameColor(frame);
  uint8_t len = 22 + frame * 3;
  drawFrameCorner(left, top, 1, 1, color, len);
  drawFrameCorner(right, top, -1, 1, color, len);
  drawFrameCorner(left, bottom, 1, -1, color, len);
  drawFrameCorner(right, bottom, -1, -1, color, len);

  if (frame >= 1) {
    uint16_t accent = frame == 4 ? UI_BAR_WARN : color;
    gfx->fillCircle(left + len + 7, top, 3, accent);
    gfx->fillCircle(right - len - 7, top, 3, accent);
    gfx->fillCircle(left + len + 7, bottom, 3, accent);
    gfx->fillCircle(right - len - 7, bottom, 3, accent);
  }
  if (frame >= 2) {
    uint8_t inner = len - 6;
    drawFrameCorner(left + 6, top + 6, 1, 1, color, inner);
    drawFrameCorner(right - 6, top + 6, -1, 1, color, inner);
    drawFrameCorner(left + 6, bottom - 6, 1, -1, color, inner);
    drawFrameCorner(right - 6, bottom - 6, -1, -1, color, inner);
  }
  if (frame >= 3) {
    gfx->fillRect(CX - 3, top - 3, 6, 6, color);
    gfx->fillRect(CX - 3, bottom - 3, 6, 6, color);
  }
  if (frame >= 4) {
    gfx->drawLine(left + 2, top + len + 10, left + 10, top + len + 2, UI_BAR_WARN);
    gfx->drawLine(right - 2, top + len + 10, right - 10, top + len + 2, UI_BAR_WARN);
    gfx->drawLine(left + 2, bottom - len - 10, left + 10, bottom - len - 2, UI_BAR_WARN);
    gfx->drawLine(right - 2, bottom - len - 10, right - 10, bottom - len - 2, UI_BAR_WARN);
  }
  if (frame >= 5) {
    gfx->fillCircle(CX, top - 12, 3, UI_BAR_WARN);
    gfx->fillCircle(CX, bottom + 12, 3, UI_BAR_WARN);
    gfx->fillCircle(left - 12, CY, 3, UI_BAR_WARN);
    gfx->fillCircle(right + 12, CY, 3, UI_BAR_WARN);
  }
}

// medallas en la ficha: badge con etiqueta, color si conseguida
void drawMedalBadge(int x, int y, int i) {
  bool got = pet.hasMedal(1 << i);
  gfx->fillRoundRect(x, y, 100, 24, 6, got ? UI_BAR_OK : UI_TRACK);
  if (!got) gfx->drawRoundRect(x, y, 100, 24, 6, UI_TRACK);
  gfx->setTextColor(got ? UI_BG_DAY : 0x9492);
  gfx->setTextSize(2);
  gfx->setCursor(x + (100 - (int)strlen(medalLabel(i)) * 12) / 2, y + 5);
  gfx->print(medalLabel(i));
}

// pagina 0: perfil (retrato grande, identidad, racha, vinculo, baya)
void renderCardProfile() {
  const DexEntry &d = DEX_TBL[pet.speciesId];
  const char *nm = pet.nick[0] ? pet.nick : dexName(pet.speciesId);
  char head[26];
  snprintf(head, sizeof(head), T(S_NAME_FMT), pet.shiny ? "*" : "", nm, pet.level());
  gfx->setTextColor(d.accent);
  // auto-encoge: a tamano 3 los nombres largos no caben en la franja estrecha de
  // arriba de la pantalla redonda, asi que se cortaban por el borde
  int hlen = strlen(head);
  int hts = (hlen <= 11) ? 3 : 2;
  gfx->setTextSize(hts);
  gfx->setCursor(CX - hlen * (hts == 3 ? 9 : 6), hts == 3 ? 34 : 40);
  gfx->print(head);
  if (pet.nick[0]) {  // especie real bajo el apodo
    gfx->setTextColor(UI_TRACK);
    gfx->setTextSize(2);
    const char *speciesName = dexName(pet.speciesId);
    gfx->setCursor(CX - (strlen(speciesName) + 2) * 6, 64);
    gfx->printf("(%s)", speciesName);
  }

  drawCollectionFrame(pet.collectionFrame);
  if (pmd.loaded) drawPmdAct(PMD_IDLE, CX, 206, millis(), true, false, 4);

  // racha con llama
  int sx = 138, sy = 224;
  gfx->fillTriangle(sx + 8, sy, sx + 1, sy + 18, sx + 15, sy + 18, UI_BAR_BAD);
  gfx->fillTriangle(sx + 8, sy + 7, sx + 4, sy + 18, sx + 12, sy + 18, UI_BAR_WARN);
  char rl[30];
  snprintf(rl, sizeof(rl), T(S_STREAK_FMT), pet.streak, pet.bestStreak);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(sx + 24, sy + 2);
  gfx->print(rl);

  drawCardStat(258, T(S_VIN), pet.bond, 100, C565(0xd4, 0x52, 0x7e));

  const char *berry = !pet.berryKnown ? T(S_BERRY_UNK)
                      : pet.lovesBerry(0) ? T(S_BERRY_RED)
                      : pet.lovesBerry(1) ? T(S_BERRY_BLUE)
                                          : T(S_BERRY_GREEN);
  char info[40];
  snprintf(info, sizeof(info), T(S_INFO_FMT), berry,
           (unsigned long)(pet.ageMinutes / 1440));
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(info) * 6, 296);
  gfx->print(info);

  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(CX - strlen(T(S_RENAME_HINT)) * 6, 326);
  gfx->print(T(S_RENAME_HINT));

  const char *rank = T((StrId)(S_RANK_TRAINER + pet.collectionRank()));
  char known[22], frame[22];
  snprintf(known, sizeof(known), T(S_KNOWN_FMT), pet.knownDexCount(), DEX_COUNT);
  snprintf(frame, sizeof(frame), T(S_FRAME_FMT), pet.collectionFrame + 1, pet.unlockedCollectionFrameCount());
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(1);
  gfx->setCursor(CX - (int)strlen(T(S_COLLECTION)) * 3, 344);
  gfx->print(T(S_COLLECTION));
  gfx->setTextColor(collectionFrameColor(pet.collectionFrame));
  gfx->setCursor(CX - (int)strlen(rank) * 3, 356);
  gfx->print(rank);
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(CX - (int)strlen(known) * 3, 368);
  gfx->print(known);

  gfx->fillRoundRect(74, 374, 52, 18, 6, UI_WHITE);
  gfx->drawRoundRect(74, 374, 52, 18, 6, UI_INK);
  gfx->fillRoundRect(340, 374, 52, 18, 6, UI_WHITE);
  gfx->drawRoundRect(340, 374, 52, 18, 6, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(94, 376);
  gfx->print("<");
  gfx->setCursor(360, 376);
  gfx->print(">");
  gfx->setTextSize(1);
  gfx->setCursor(CX - (int)strlen(frame) * 3, 380);
  gfx->print(frame);
  gfx->setTextSize(2);
}

StrId personalityNameId(PetPersonality p) {
  switch (p) {
    case PERS_PLAYFUL: return S_PERS_PLAYFUL;
    case PERS_BRAVE: return S_PERS_BRAVE;
    case PERS_CALM: return S_PERS_CALM;
    case PERS_LAZY: return S_PERS_LAZY;
    default: return S_PERS_BALANCED;
  }
}

StrId personalityHintId(PetPersonality p) {
  switch (p) {
    case PERS_PLAYFUL: return S_PERS_PLAYFUL_HINT;
    case PERS_BRAVE: return S_PERS_BRAVE_HINT;
    case PERS_CALM: return S_PERS_CALM_HINT;
    case PERS_LAZY: return S_PERS_LAZY_HINT;
    default: return S_PERS_BALANCED_HINT;
  }
}

uint16_t personalityColor(PetPersonality p) {
  switch (p) {
    case PERS_PLAYFUL: return UI_BAR_WARN;
    case PERS_BRAVE: return UI_BAR_BAD;
    case PERS_CALM: return 0x4C98;
    case PERS_LAZY: return 0xB3C8;
    default: return UI_BAR_OK;
  }
}

void drawPersonalityRecord(int x, int y, const char *label, uint16_t val, uint16_t color) {
  gfx->fillRoundRect(x, y, 118, 34, 8, UI_WHITE);
  gfx->drawRoundRect(x, y, 118, 34, 8, color);
  gfx->setTextColor(color);
  gfx->setTextSize(1);
  gfx->setCursor(x + 10, y + 6);
  gfx->print(label);
  char num[8];
  snprintf(num, sizeof(num), "%u", val);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(x + 118 - 12 - (int)strlen(num) * 12, y + 14);
  gfx->print(num);
}

// pagina 1: personalidad calculada + records largos, sin tocar balance
void renderCardPersonality() {
  PetPersonality pers = pet.personality();
  const char *title = T(S_PERSONALITY);
  const char *name = T(personalityNameId(pers));
  const char *hint = T(personalityHintId(pers));
  uint16_t col = personalityColor(pers);

  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(title) * 9, 44);
  gfx->print(title);

  gfx->fillRoundRect(62, 86, 342, 70, 16, col);
  gfx->setTextColor(UI_BG_DAY);
  int nts = (strlen(name) <= 10) ? 3 : 2;
  gfx->setTextSize(nts);
  gfx->setCursor(CX - strlen(name) * (nts == 3 ? 9 : 6), nts == 3 ? 104 : 111);
  gfx->print(name);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(hint) * 6, 136);
  gfx->print(hint);

  drawCardStat(182, T(S_VIN), pet.bond, 100, C565(0xd4, 0x52, 0x7e));
  drawCardStat(220, T(S_BAR_JOY), pet.joy, 100, UI_BAR_WARN);

  char age[20];
  snprintf(age, sizeof(age), T(S_AGE_DAYS_FMT), (unsigned long)(pet.ageMinutes / 1440));
  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(age) * 6, 258);
  gfx->print(age);

  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_RECORDS)) * 6, 270);
  gfx->print(T(S_RECORDS));
  drawPersonalityRecord(52, 294, T(S_GAME_BALL), pet.gameHi, UI_BAR_OK);
  drawPersonalityRecord(178, 294, T(S_GAME_CATCH), pet.catchHi, UI_BAR_WARN);
  // Recall has no record; the old Memo record remains in saves but is hidden.
  // RPS has no high score; the old Clean record remains in saves but is hidden.
  drawPersonalityRecord(178, 334, T(S_GAME_TYPE), pet.typeHi, 0xF3B7);
  drawPersonalityRecord(304, 334, T(S_BATTLE), pet.bestBattleStreak, UI_BAR_BAD);
}

StrId dailyGoalLabelId(uint8_t goalType) {
  switch (goalType) {
    case DAILY_GOAL_CARE: return S_GOAL_CARE;
    case DAILY_GOAL_PLAY: return S_GOAL_PLAY;
    case DAILY_GOAL_BATTLE: return S_GOAL_BATTLE;
    case DAILY_GOAL_CATCH: return S_GOAL_CATCH;
    case DAILY_GOAL_MEMO: return S_GOAL_MEMO;
    default: return S_GOAL_CARE;
  }
}

uint16_t dailyGoalColor(uint8_t goalType) {
  switch (goalType) {
    case DAILY_GOAL_CARE: return C565(0xd4, 0x52, 0x7e);
    case DAILY_GOAL_PLAY: return UI_BAR_WARN;
    case DAILY_GOAL_BATTLE: return UI_BAR_BAD;
    case DAILY_GOAL_CATCH: return UI_BAR_OK;
    case DAILY_GOAL_MEMO: return 0x4C98;
    default: return UI_INK;
  }
}

void drawDailyGoalRow(int y, uint8_t idx) {
  uint8_t type = pet.dailyGoalType[idx];
  uint8_t target = pet.dailyGoalTarget(type);
  uint8_t progress = pet.dailyGoalProgress[idx] > target ? target : pet.dailyGoalProgress[idx];
  bool done = pet.dailyGoalComplete(idx);
  uint16_t col = dailyGoalColor(type);
  gfx->fillRoundRect(58, y, 350, 52, 12, done ? col : UI_WHITE);
  gfx->drawRoundRect(58, y, 350, 52, 12, col);
  gfx->setTextSize(2);
  gfx->setTextColor(done ? UI_BG_DAY : UI_INK);
  gfx->setCursor(82, y + 18);
  gfx->print(T(dailyGoalLabelId(type)));

  char prog[12];
  snprintf(prog, sizeof(prog), "%u/%u", progress, target);
  gfx->setCursor(286, y + 18);
  gfx->print(done ? T(S_DONE) : prog);
  if (done) {
    gfx->fillCircle(374, y + 26, 12, UI_BG_DAY);
    gfx->setTextColor(col);
    gfx->setCursor(368, y + 18);
    gfx->print("v");
  }
}

// pagina 2: objetivos diarios
void renderCardDaily() {
  pet.ensureDailyGoals();
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_DAILY)) * 9, 44);
  gfx->print(T(S_DAILY));
  const char *phase = T(dayPhaseTextId(currentDayPhase()));
  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(phase) * 6, 74);
  gfx->print(phase);

  uint8_t done = 0;
  for (uint8_t i = 0; i < DAILY_GOAL_COUNT; i++) {
    if (pet.dailyGoalComplete(i)) done++;
    drawDailyGoalRow(104 + i * 70, i);
  }

  char bonus[24];
  snprintf(bonus, sizeof(bonus), "%s %u/%u", T(S_REWARD), done, DAILY_GOAL_COUNT);
  gfx->setTextColor(done == DAILY_GOAL_COUNT ? UI_BAR_OK : UI_TRACK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(bonus) * 6, 324);
  gfx->print(bonus);
}

#define BOX_ROWS 5

bool boxComesBefore(int16_t a, int16_t b) {
  if (boxSort == 1) {
    const DexEntry &da = DEX_TBL[a];
    const DexEntry &db = DEX_TBL[b];
    if (da.type1 != db.type1) return da.type1 < db.type1;
    if (da.type2 != db.type2) return da.type2 < db.type2;
  } else if (boxSort == 2) {
    bool ra = pet.isRegistered(a);
    bool rb = pet.isRegistered(b);
    if (ra != rb) return ra;
  }
  return a < b;
}

uint16_t boxBuildList(int16_t *out) {
  uint16_t n = 0;
  for (int16_t dex = 1; dex <= DEX_COUNT; dex++)
    if (pet.isCaught(dex)) out[n++] = dex;
  for (uint16_t i = 1; i < n; i++) {
    int16_t v = out[i];
    int j = i - 1;
    while (j >= 0 && boxComesBefore(v, out[j])) {
      out[j + 1] = out[j];
      j--;
    }
    out[j + 1] = v;
  }
  return n;
}

uint8_t boxPageCount() {
  uint16_t count = pet.caughtCount();
  uint8_t pages = (count + BOX_ROWS - 1) / BOX_ROWS;
  return pages > 0 ? pages : 1;
}

int16_t boxDexAt(uint16_t index) {
  int16_t list[DEX_COUNT];
  uint16_t n = boxBuildList(list);
  return index < n ? list[index] : 0;
}

const char *boxSortLabel() {
  if (boxSort == 1) return T(S_SORT_TYPE);
  if (boxSort == 2) return T(S_SORT_RAISED);
  return T(S_SORT_DEX);
}

void renderCardBox() {
  uint8_t pages = boxPageCount();
  if (boxPage >= pages) boxPage = pages - 1;

  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_BOX)) * 9, 42);
  gfx->print(T(S_BOX));

  const char *sort = boxSortLabel();
  gfx->fillRoundRect(302, 62, 106, 28, 9, UI_WHITE);
  gfx->drawRoundRect(302, 62, 106, 28, 9, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(1);
  gfx->setCursor(302 + (106 - (int)strlen(sort) * 6) / 2, 73);
  gfx->print(sort);

  char caught[24], known[24], goal[22];
  snprintf(caught, sizeof(caught), T(S_CAUGHT_COUNT_FMT), pet.caughtCount(), DEX_COUNT);
  snprintf(known, sizeof(known), T(S_KNOWN_FMT), pet.knownDexCount(), DEX_COUNT);
  snprintf(goal, sizeof(goal), T(S_DEX_GOAL_FMT), pet.nextDexGoal());
  gfx->setTextSize(2);
  gfx->setTextColor(UI_INK);
  gfx->setCursor(72, 70);
  gfx->print(caught);
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(72, 92);
  gfx->print(known);
  gfx->setCursor(258, 92);
  gfx->print(goal);

  if (pet.caughtCount() == 0) {
    gfx->fillRoundRect(82, 178, 302, 72, 16, UI_WHITE);
    gfx->drawRoundRect(82, 178, 302, 72, 16, UI_TRACK);
    gfx->setTextColor(UI_TRACK);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(T(S_NO_CATCHES)) * 6, 207);
    gfx->print(T(S_NO_CATCHES));
    return;
  }

  int16_t boxList[DEX_COUNT];
  uint16_t boxCount = boxBuildList(boxList);
  uint16_t first = (uint16_t)boxPage * BOX_ROWS;
  for (uint8_t i = 0; i < BOX_ROWS; i++) {
    uint16_t index = first + i;
    int16_t dex = index < boxCount ? boxList[index] : 0;
    if (dex <= 0) break;
    const DexEntry &d = DEX_TBL[dex];
    int y = 122 + i * 42;
    bool raised = pet.isRegistered(dex);
    gfx->fillRoundRect(58, y, 350, 34, 9, UI_WHITE);
    gfx->drawRoundRect(58, y, 350, 34, 9, d.accent);
    char name[24];
    snprintf(name, sizeof(name), "#%03d %s", dex, dexName(dex));
    int ts = strlen(name) <= 16 ? 2 : 1;
    gfx->setTextSize(ts);
    gfx->setTextColor(UI_INK);
    gfx->setCursor(72, y + (ts == 2 ? 7 : 5));
    gfx->print(name);
    char types[22];
    typeText(types, sizeof(types), d);
    gfx->setTextSize(1);
    gfx->setTextColor(battleTypeColor(d.type1));
    gfx->setCursor(72, y + 24);
    gfx->print(types);
    if (raised) {
      gfx->setTextColor(UI_BAR_OK);
      gfx->setCursor(330, y + 15);
      gfx->print(T(S_RAISED_MARK));
    }
  }
  gfx->fillRoundRect(76, 348, 94, 38, 11, boxPage > 0 ? UI_TRACK : C565(0xe4, 0xe8, 0xee));
  gfx->fillRoundRect(296, 348, 94, 38, 11, boxPage + 1 < pages ? UI_TRACK : C565(0xe4, 0xe8, 0xee));
  gfx->setTextColor(UI_BG_DAY);
  gfx->setTextSize(3);
  gfx->setCursor(111, 357);
  gfx->print("<");
  gfx->setCursor(331, 357);
  gfx->print(">");
  char pg[12];
  snprintf(pg, sizeof(pg), T(S_PAGE_FMT), boxPage + 1, pages);
  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(pg) * 6, 360);
  gfx->print(pg);
}

// pagina 3: combate (4 barras + botones)
void renderCardStats() {
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_BATTLE)) * 9, 48);
  gfx->print(T(S_BATTLE));

  drawCardStat(112, T(S_STAT_ATK), pet.atkStat(), 260, UI_BAR_BAD);
  drawCardStat(150, T(S_STAT_DEF), pet.defStat(), 260, 0x4C98);
  drawCardStat(188, T(S_STAT_SPE), pet.speStat(), 260, UI_BAR_WARN);
  drawCardStat(226, T(S_STAT_WGT), pet.weight, 100, 0xB3C8);

  char wl[20], bs[18], bb[16];
  snprintf(wl, sizeof(wl), T(S_WL_FMT), pet.battleWins, pet.battleLosses);
  snprintf(bs, sizeof(bs), T(S_BSTREAK_FMT), pet.battleStreak);
  snprintf(bb, sizeof(bb), T(S_BBEST_FMT), pet.bestBattleStreak);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(74, 266);
  gfx->print(wl);
  gfx->setCursor(210, 266);
  gfx->print(bs);
  gfx->setCursor(334, 266);
  gfx->print(bb);

  gfx->fillRoundRect(96, 294, 274, 36, 11, 0x4C98);
  gfx->setTextColor(UI_BG_DAY);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_WILD_BATTLE)) * 6, 305);
  gfx->print(T(S_WILD_BATTLE));

  // boton: saco de entrenamiento de fuerza
  gfx->fillRoundRect(96, 338, 274, 36, 11, UI_BAR_BAD);
  gfx->setTextColor(UI_BG_DAY);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_TRAIN_STR)) * 6, 349);
  gfx->print(T(S_TRAIN_STR));
}

bool getMoveInfo(uint16_t id, MoveInfo &out) {
  if (!id || !moveCatalogFile) return false;
  SdMoveReader reader{moveCatalogFile};
  MoveCatalog<SdMoveReader> catalog(reader);
  return catalog.begin() && catalog.info(id, out);
}

void refreshMoveCard() {
  if (pet.isEgg() || pet.speciesId < 1 || pet.speciesId > DEX_COUNT) return;
  uint8_t level = pet.level();
  if (pet.speciesId == moveCachedSpecies && level == moveCachedLevel) return;
  if (moveCatalogFile) moveCatalogFile.close();
  moveModalChoice = moveSelectedChoice = moveReplaceSlot = moveDetailSlot = -1;
  moveListScroll = 0;
  moveCachedSpecies = -1;
  moveCachedLevel = 0;
  moveChoiceCount = 0;
  if (!sdReady) {
    moveCachedSpecies = pet.speciesId; moveCachedLevel = level;
    cardDirty = true;
    return; // do not change equipped moves when SD is absent
  }
  moveCatalogFile = SD_MMC.open("/contest-moves-dp-v2.bin", FILE_READ);
  if (!moveCatalogFile) {
    moveCachedSpecies = pet.speciesId; moveCachedLevel = level;
    cardDirty = true;
    return;
  }
  SdMoveReader reader{moveCatalogFile};
  MoveCatalog<SdMoveReader> catalog(reader);
  uint32_t offset; uint16_t count;
  if (!catalog.begin() || !catalog.complete(moveCatalogFile.size()) ||
      !catalog.learnset(pet.speciesId, offset, count)) {
    moveCatalogFile.close();
    moveCachedSpecies = pet.speciesId; moveCachedLevel = level;
    cardDirty = true;
    return;
  }
  uint16_t slots[MOVE_SLOT_COUNT];
  memcpy(slots, pet.knownMoves, sizeof(slots));
  if (pet.knownMovesSpecies != pet.speciesId) memset(slots, 0, sizeof(slots));
  if (fillInitialMoves(catalog, pet.speciesId, level, slots) &&
      (memcmp(slots, pet.knownMoves, sizeof(slots)) || pet.knownMovesSpecies != pet.speciesId))
    pet.setKnownMoves(slots);
  // Only level-up and temporarily level-100 machine moves are available.
  for (uint16_t i = 0; i < count; ++i) {
    MoveLearn entry;
    if (!catalog.entry(offset, i, entry)) {
      moveChoiceCount = 0; moveCatalogFile.close();
      moveCachedSpecies = pet.speciesId; moveCachedLevel = level;
      cardDirty = true;
      return;
    }
    if ((entry.method == MOVE_METHOD_LEVEL || entry.method == MOVE_METHOD_MACHINE) &&
        entry.level <= level && moveChoiceCount < 128) {
      bool seen = false;
      for (uint8_t j = 0; j < moveChoiceCount; ++j)
        if (moveChoices[j].id == entry.id) seen = true;
      if (!seen) moveChoices[moveChoiceCount++] = entry;
    }
  }
  if (moveListScroll > moveListMaxScroll(moveChoiceCount))
    moveListScroll = moveListMaxScroll(moveChoiceCount);
  moveCachedSpecies = pet.speciesId;
  moveCachedLevel = level;
  cardDirty = true;
}

void moveCardTap(int16_t x, int16_t y) {
  if (pet.speciesId != moveCachedSpecies || pet.level() != moveCachedLevel) refreshMoveCard();
  if (moveDetailSlot >= 0) {
    if (moveDetailBackAt(x, y)) {
      moveDetailSlot = -1; cardDirty = true; lockTouchBrief(); sfxPlay(SFX_TAP);
    }
    return; // read-only modal; no replacement or underlying taps
  }
  if (moveReplaceSlot >= 0) {
    int button = moveModalButtonAt(x, y);
    if (button == 1 && moveSelectedChoice >= 0 && moveSelectedChoice < moveChoiceCount &&
        pet.replaceKnownMove(moveReplaceSlot, moveChoices[moveSelectedChoice].id)) {
      moveSelectedChoice = -1; sfxPlay(SFX_MENU);
    } else if (button == 1) sfxPlay(SFX_DENY);
    if (button >= 0) { moveReplaceSlot = -1; cardDirty = true; lockTouchBrief(); }
    return;
  }
  if (moveModalChoice >= 0) {
    int button = moveModalButtonAt(x, y);
    if (button == 0) moveModalChoice = -1;
    else if (button == 1) {
      moveSelectedChoice = moveSelectedChoice == moveModalChoice ? -1 : moveModalChoice;
      moveModalChoice = -1;
    } else return;
    cardDirty = true; lockTouchBrief(); sfxPlay(SFX_TAP);
    return;
  }
  int choice = moveListAt(x, y, moveListScroll, moveChoiceCount);
  if (choice >= 0) { moveModalChoice = choice; cardDirty = true; lockTouchBrief(); sfxPlay(SFX_MENU); return; }
  int slot = moveKnownAt(x, y);
  if (slot >= 0) {
    if (moveSelectedChoice >= 0) moveReplaceSlot = slot;
    else if (pet.knownMoves[slot]) moveDetailSlot = slot;
    else return;
    cardDirty = true; lockTouchBrief(); sfxPlay(SFX_MENU);
  }
}

void renderMoveCard() {
  refreshMoveCard();
  if (!moveCatalogFile) {
    gfx->setTextSize(2); gfx->setCursor(117, 160); gfx->print("MOVE DATA MISSING");
    gfx->setTextSize(1); gfx->setCursor(104, 187); gfx->print("SEND contest-moves-dp.bin TO SD");
  } else {
    for (int i = 0; i < moveChoiceCount; ++i) {
      int y = MOVE_LIST_TOP + i * MOVE_LIST_ROW_STEP - moveListScroll;
      if (y >= MOVE_LIST_BOTTOM || y + MOVE_LIST_ROW_H <= MOVE_LIST_TOP) continue;
      MoveInfo info;
      if (!getMoveInfo(moveChoices[i].id, info)) continue;
      gfx->fillRoundRect(MOVE_LIST_X, y, MOVE_LIST_W, MOVE_LIST_ROW_H, 7,
                         i == moveSelectedChoice ? UI_BAR_OK : UI_WHITE);
      gfx->drawRoundRect(MOVE_LIST_X, y, MOVE_LIST_W, MOVE_LIST_ROW_H, 7, UI_INK);
      gfx->setTextSize(strlen(info.name) > 17 ? 1 : 2); gfx->setTextColor(UI_INK);
      gfx->setCursor(99, y + 10); gfx->print(info.name);
      char levelLabel[8];
      snprintf(levelLabel, sizeof(levelLabel), "L%u", moveChoices[i].level);
      gfx->setTextSize(2);
      gfx->setCursor(MOVE_LIST_X + MOVE_LIST_W - 10 - (int)strlen(levelLabel) * 12, y + 10);
      gfx->print(levelLabel);
    }
  }
  // Mask both ends of the scrolling viewport before drawing fixed labels.
  gfx->fillRect(0, 0, 466, MOVE_LIST_TOP, UI_BG_DAY);
  gfx->fillRect(0, MOVE_LIST_BOTTOM, 466, MOVE_KNOWN_TOP - MOVE_LIST_BOTTOM, UI_BG_DAY);
  gfx->setTextColor(UI_INK); gfx->setTextSize(3);
  gfx->setCursor(CX - 45, 42); gfx->print("MOVES");
  for (int slot = 0; slot < MOVE_SLOT_COUNT; ++slot) {
    int x = MOVE_KNOWN_X[slot % 2], y = MOVE_KNOWN_TOP + slot / 2 * MOVE_KNOWN_ROW_STEP;
    gfx->fillRoundRect(x, y, MOVE_KNOWN_W, MOVE_KNOWN_ROW_H, 9, UI_WHITE);
    gfx->drawRoundRect(x, y, MOVE_KNOWN_W, MOVE_KNOWN_ROW_H, 9, UI_INK);
    MoveInfo info;
    char fallback[16];
    snprintf(fallback, sizeof(fallback), "MOVE #%u", pet.knownMoves[slot]);
    const char *label = !pet.knownMoves[slot] ? "-" :
                        getMoveInfo(pet.knownMoves[slot], info) ? info.name : fallback;
    gfx->setTextColor(UI_INK); gfx->setTextSize(strlen(label) > 9 ? 1 : 2);
    gfx->setCursor(x + 8, y + 14); gfx->print(label);
  }
  if (moveModalChoice >= 0 || moveReplaceSlot >= 0 || moveDetailSlot >= 0) {
    gfx->fillRoundRect(MOVE_MODAL_X, MOVE_MODAL_Y, MOVE_MODAL_W, MOVE_MODAL_H, 16, UI_WHITE);
    gfx->drawRoundRect(MOVE_MODAL_X, MOVE_MODAL_Y, MOVE_MODAL_W, MOVE_MODAL_H, 16, UI_INK);
    gfx->setTextColor(UI_INK); gfx->setTextSize(2);
    if (moveReplaceSlot >= 0) {
      if (pet.knownMoves[moveReplaceSlot]) {
        gfx->setCursor(106, 155); gfx->print("Replace previous move");
        gfx->setCursor(160, 185); gfx->print("with new move?");
      } else {
        gfx->setCursor(127, 155); gfx->print("Equip new move?");
      }
    } else {
      MoveInfo info;
      uint16_t id = moveDetailSlot >= 0 ? pet.knownMoves[moveDetailSlot] :
                    moveChoices[moveModalChoice].id;
      if (getMoveInfo(id, info)) {
        gfx->setCursor(CX - (int)strlen(info.name) * 6, 128); gfx->print(info.name);
        const char *categories[6] = {"-", "COOL", "BEAUTY", "CUTE", "SMART", "TOUGH"};
        const char *type = info.contestType <= 5 ? categories[info.contestType] : "-";
        gfx->setCursor(CX - (int)strlen(type) * 6, 163); gfx->print(type);
        gfx->setTextSize(2);
        int pos = 0;
        for (int line = 0; line < 3 && pos >= 0; ++line) {
          char text[MOVE_EFFECT_LINE_CHARS + 1];
          pos = moveEffectLine(info.effect, pos, text);
          if (!text[0]) break;
          gfx->setCursor(CX - (int)strlen(text) * 6, 199 + line * 27);
          gfx->print(text);
        }
      }
    }
    if (moveDetailSlot >= 0) {
      gfx->fillRoundRect(MOVE_DETAIL_BACK_X, MOVE_MODAL_BUTTON_Y,
                         MOVE_DETAIL_BACK_W, MOVE_MODAL_BUTTON_H, 9, UI_BG_DAY);
      gfx->setTextColor(UI_INK); gfx->setTextSize(2);
      gfx->setCursor(CX - 24, MOVE_MODAL_BUTTON_Y + 12); gfx->print("BACK");
    } else {
      gfx->fillRoundRect(100, MOVE_MODAL_BUTTON_Y, 123, MOVE_MODAL_BUTTON_H, 9, UI_BG_DAY);
      gfx->fillRoundRect(243, MOVE_MODAL_BUTTON_Y, 123, MOVE_MODAL_BUTTON_H, 9, UI_BAR_OK);
      gfx->setTextColor(UI_INK); gfx->setTextSize(2);
      gfx->setCursor(137, MOVE_MODAL_BUTTON_Y + 12); gfx->print("BACK");
      const char *label = moveReplaceSlot >= 0 ? "REPLACE" :
                          moveSelectedChoice == moveModalChoice ? "UNSELECT" : "SELECT";
      gfx->setTextSize(strlen(label) > 7 ? 1 : 2);
      gfx->setCursor(304 - (int)strlen(label) * (strlen(label) > 7 ? 3 : 6),
                     MOVE_MODAL_BUTTON_Y + 13);
      gfx->print(label);
    }
  }
  cardDirty = false;
}

// Which row of the source atlas to use for this Pokemon's generation.
uint8_t petBadgeGeneration() {
  if (pet.speciesId <= 151) return 0;
  if (pet.speciesId <= 251) return 1;
  return 2;
}

void drawGymBadge(uint8_t generation, uint8_t badge, int x, int y, bool earned) {
  for (int row = 0; row < GYM_BADGE_SIZE; row++) {
    for (int col = 0; col < GYM_BADGE_SIZE; col++) {
      uint16_t color = GYM_BADGES[generation][badge][row][col];
      if (!color) continue;
      if (!earned) {
        // Keep the silhouette visible until earned, without a checkmark.
        uint8_t r = (color >> 11) & 31, g = (color >> 5) & 63, b = color & 31;
        uint8_t gray = (r * 2 + g + b) / 4;
        color = ((uint16_t)gray << 11) | ((uint16_t)(gray * 2) << 5) | gray;
      }
      gfx->drawPixel(x + col, y + row, color);
    }
  }
}

// Two vertical pages of 4 achievements; the ninth is preserved in saves.
void renderCardMedals() {
  int got = 0;
  for (int i = 0; i < VISIBLE_MEDALS; i++)
    if (pet.hasMedal(1 << i)) got++;
  char head[20];
  snprintf(head, sizeof(head), T(S_MEDALS_FMT), got, VISIBLE_MEDALS);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - (int)strlen(head) * 9, 44);
  gfx->print(head);

  uint8_t generation = petBadgeGeneration();
  for (int slot = 0; slot < 4; slot++) {
    int i = medalScroll + slot, y = 98 + slot * 70;
    bool earned = pet.hasMedal(1 << i);
    gfx->fillRoundRect(72, y, 322, 62, 11, UI_WHITE);
    gfx->drawRoundRect(72, y, 322, 62, 11, earned ? UI_BAR_OK : UI_TRACK);
    drawGymBadge(generation, i, 86, y + 11, earned);
    gfx->setTextColor(earned ? UI_INK : UI_TRACK);
    gfx->setTextSize(2);
    const char *name = medalName(i);
    gfx->setCursor(138, y + 7);
    gfx->print(name);
    gfx->setTextSize(1);
    gfx->setCursor(138, y + 37);
    gfx->print(medalDesc(i));
  }
  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(1);
  gfx->setCursor(370, 82);
  gfx->print(medalScroll + 1);
  gfx->print("-");
  gfx->print(medalScroll + 4);
  gfx->print("/8");
}

// pagina 3: progreso (nivel, evolucion, descuidos) — saca a la luz mecanicas
// que antes eran invisibles (cuanto falta para subir/evolucionar y por que)
void renderCardProgress() {
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_PROGRESS)) * 9, 44);
  gfx->print(T(S_PROGRESS));

  // nivel grande
  char lv[10];
  snprintf(lv, sizeof(lv), T(S_LVL_FMT), pet.level());
  gfx->setTextSize(5);
  gfx->setCursor(CX - strlen(lv) * 15, 86);
  gfx->print(lv);

  // barra de progreso al siguiente nivel (1 nivel = 60 min de juego)
  uint8_t into = pet.ageMinutes % MINUTES_PER_LEVEL;
  int bx = 93, bw = 280, by = 158, bh = 22;
  gfx->fillRoundRect(bx, by, bw, bh, 6, UI_TRACK);
  int fw = (bw - 4) * into / MINUTES_PER_LEVEL;
  if (fw > 0) gfx->fillRoundRect(bx + 2, by + 2, fw, bh - 4, 5, UI_BAR_OK);
  char nx[26];
  snprintf(nx, sizeof(nx), T(S_NEXT_LVL_FMT), MINUTES_PER_LEVEL - into, pet.level() + 1);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(nx) * 6, by + 32);
  gfx->print(nx);

  // estado de evolucion
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(CX - strlen(T(S_EVO_LABEL)) * 6, 230);
  gfx->print(T(S_EVO_LABEL));
  char evoBuf[28];
  const char *evo;
  uint16_t evoCol = UI_INK;
  if (!pet.hasEvolutionPath(pet.speciesId)) {
    evo = T(S_FINAL_FORM);
  } else {
    int needed = pet.evolutionRequiredLevel();
    if (pet.evolutionUnlocked()) {
      if (pet.canEvolveNow()) { evo = T(S_EVO_READY); evoCol = UI_BAR_OK; }
      else { evo = T(S_EVO_BLOCKED); evoCol = UI_BAR_BAD; }
    } else if (pet.level() >= needed) {
      evo = T(pet.evolutionNeedsMoreBond() ? S_EVO_NEED_BOND : S_EVO_BLOCKED);
      evoCol = UI_BAR_BAD;
    } else {
      snprintf(evoBuf, sizeof(evoBuf), T(S_EVO_IN_FMT), needed - pet.level());
      evo = evoBuf;
    }
  }
  gfx->setTextColor(evoCol);
  gfx->setCursor(CX - strlen(evo) * 6, 256);
  gfx->print(evo);

  // descuidos (retrasan la evolucion)
  char ms[24];
  snprintf(ms, sizeof(ms), T(S_MISTAKES_FMT), pet.careMistakes);
  gfx->setTextColor(pet.careMistakes > 0 ? UI_BAR_BAD : UI_INK);
  gfx->setCursor(CX - strlen(ms) * 6, 312);
  gfx->print(ms);
}

StrId stepRewardTextId(uint8_t index) {
  if (index == 0) return S_ITEM_SNACK;
  if (index == 1) return S_ITEM_ENERGY;
  return S_ITEM_TRAIN;
}

void renderCardSteps() {
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_STEPS)) * 9, 44);
  gfx->print(T(S_STEPS));

  char today[28], total[28];
  snprintf(today, sizeof(today), T(S_STEPS_TODAY_FMT), (unsigned long)pet.stepsToday);
  snprintf(total, sizeof(total), T(S_STEPS_TOTAL_FMT), (unsigned long)pet.stepsTotal);
  gfx->fillRoundRect(42, 76, 184, 58, 14, UI_WHITE);
  gfx->drawRoundRect(42, 76, 184, 58, 14, UI_BAR_OK);
  gfx->fillRoundRect(240, 76, 184, 58, 14, UI_WHITE);
  gfx->drawRoundRect(240, 76, 184, 58, 14, UI_BAR_WARN);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(42 + (184 - (int)strlen(today) * 12) / 2, 99);
  gfx->print(today);
  gfx->setCursor(240 + (184 - (int)strlen(total) * 12) / 2, 99);
  gfx->print(total);

  char rank[24], shiny[24], catchBuf[24];
  snprintf(rank, sizeof(rank), T(S_TRAIL_RANK_FMT), pet.stepTrailRank());
  uint16_t units = pet.stepShinyChancePer4096();
  uint16_t denominator = units ? (uint16_t)((4096U + units / 2U) / units) : 0;
  snprintf(shiny, sizeof(shiny), T(S_SHINY_LUCK_FMT), denominator);
  snprintf(catchBuf, sizeof(catchBuf), T(S_CATCH_BONUS_FMT), pet.stepCatchBonus());
  gfx->setTextColor(UI_BAR_WARN);
  gfx->setCursor(CX - (int)strlen(rank) * 6, 158);
  gfx->print(rank);
  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(1);
  gfx->setCursor(76, 184);
  gfx->print(shiny);
  gfx->setCursor(300, 184);
  gfx->print(catchBuf);

  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_DAILY)) * 6, 208);
  gfx->print(T(S_DAILY));
  for (uint8_t i = 0; i < STEP_DAILY_GOAL_COUNT; i++) {
    uint32_t goal = pet.stepGoal(i);
    uint32_t progress = pet.stepsToday < goal ? pet.stepsToday : goal;
    bool done = pet.stepGoalComplete(i);
    int y = 224 + i * 48;
    uint16_t col = i == 0 ? UI_BAR_OK : (i == 1 ? UI_BAR_WARN : UI_BAR_BAD);
    gfx->fillRoundRect(48, y, 370, 38, 10, done ? col : UI_WHITE);
    gfx->drawRoundRect(48, y, 370, 38, 10, col);
    gfx->setTextColor(done ? UI_BG_DAY : UI_INK);
    gfx->setTextSize(1);
    char goalText[18], prog[18];
    snprintf(goalText, sizeof(goalText), T(S_STEP_GOAL_FMT), (unsigned long)goal);
    snprintf(prog, sizeof(prog), "%lu/%lu", (unsigned long)progress, (unsigned long)goal);
    gfx->setCursor(66, y + 9);
    gfx->print(goalText);
    gfx->setCursor(232, y + 9);
    gfx->print(T(stepRewardTextId(i)));
    gfx->setCursor(354, y + 9);
    gfx->print(done ? T(S_DONE) : prog);
  }
}

StrId expeditionItemText(ExpeditionItem item) {
  switch (item) {
    case EXP_ITEM_SNACK: return S_ITEM_SNACK;
    case EXP_ITEM_ENERGY: return S_ITEM_ENERGY;
    case EXP_ITEM_CARE: return S_ITEM_CARE;
    case EXP_ITEM_TRAIN: return S_ITEM_TRAIN;
    default: return S_WAIT;
  }
}

StrId expeditionSiteText(ExpeditionSite site) {
  if (site == EXP_SITE_VOLCANO) return S_EXP_VOLCANO;
  if (site == EXP_SITE_FOREST) return S_EXP_FOREST;
  return S_EXP_COAST;
}

uint16_t expeditionSiteColor(ExpeditionSite site) {
  return site == EXP_SITE_VOLCANO ? UI_BAR_BAD : site == EXP_SITE_FOREST ? UI_BAR_OK : 0x4C98;
}

uint16_t expeditionItemColor(ExpeditionItem item) {
  switch (item) {
    case EXP_ITEM_SNACK: return UI_BAR_WARN;
    case EXP_ITEM_ENERGY: return 0x4C98;
    case EXP_ITEM_CARE: return UI_BAR_OK;
    case EXP_ITEM_TRAIN: return UI_BAR_BAD;
    default: return UI_TRACK;
  }
}

uint32_t expeditionNowEpoch() {
  uint32_t nowEpoch = rtcEpoch();
  return nowEpoch ? nowEpoch : pet.lastSeenEpoch;
}

static const int EXP_HUD_X = 310;
static const int EXP_HUD_Y = 106;
static const int EXP_HUD_W = 112;
static const int EXP_HUD_H = 34;

// Place the step chip inside the visible circle, away from the expedition hint.
static const int STEP_HUD_X = 130;
static const int STEP_HUD_Y = 24;
static const int STEP_HUD_W = 126;
static const int STEP_HUD_H = 22;

bool inStepsHudHit(int16_t x, int16_t y) {
  return x >= STEP_HUD_X && x <= STEP_HUD_X + STEP_HUD_W &&
         y >= STEP_HUD_Y && y <= STEP_HUD_Y + STEP_HUD_H;
}

void openStepsCard() {
  cardOpen = true;
  cardPage = 8;
  expeditionTrainChoiceOpen = false;
  cardDirty = true;
  lockTouchBrief();
  sfxPlay(SFX_MENU);
}

void drawStepsHud() {
  uint16_t color = pet.stepsToday >= 5000UL ? UI_BAR_WARN :
                   pet.stepsToday >= 500UL ? UI_BAR_OK : UI_TRACK;
  char label[24];
  snprintf(label, sizeof(label), "%s %lu", T(S_STEPS), (unsigned long)pet.stepsToday);
  gfx->fillRoundRect(STEP_HUD_X, STEP_HUD_Y, STEP_HUD_W, STEP_HUD_H, 8, UI_WHITE);
  gfx->drawRoundRect(STEP_HUD_X, STEP_HUD_Y, STEP_HUD_W, STEP_HUD_H, 8, color);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(1);
  gfx->setCursor(STEP_HUD_X + (STEP_HUD_W - (int)strlen(label) * 6) / 2, STEP_HUD_Y + 10);
  gfx->print(label);
}

bool expeditionHudVisible() {
  if (pet.isEgg() || pet.ceremony || cardOpen || gameOpen || sackOpen || battleOpen ||
      galleryOpen || kbOpen || clockOpen || helpOpen) return false;
  if (gameMenuOpen || feedMenuUntil || confirmUntil || choiceKind || bathUntil ||
      petEventUntil || wildPromptUntil) return false;
  return pet.expeditionHudState(expeditionNowEpoch()) != EXP_HUD_HIDDEN;
}

bool inExpeditionHudHit(int16_t x, int16_t y) {
  return expeditionHudVisible() && x >= EXP_HUD_X && x <= EXP_HUD_X + EXP_HUD_W &&
         y >= EXP_HUD_Y && y <= EXP_HUD_Y + EXP_HUD_H;
}

void openExpeditionCard() {
  cardOpen = true;
  cardPage = 7;
  expeditionTrainChoiceOpen = false;
  cardDirty = true;
  lockTouchBrief();
  sfxPlay(SFX_MENU);
}

void drawExpeditionHud() {
  if (!expeditionHudVisible()) return;

  uint32_t nowEpoch = expeditionNowEpoch();
  ExpeditionHudState state = pet.expeditionHudState(nowEpoch);
  uint16_t color = state == EXP_HUD_READY ? UI_BAR_OK :
                   state == EXP_HUD_BAG ? UI_BAR_WARN : 0x4C98;
  char label[18];
  if (state == EXP_HUD_ACTIVE) {
    uint32_t left = (pet.expeditionEndEpoch - nowEpoch + 59UL) / 60UL;
    snprintf(label, sizeof(label), "%s %lum", T(expeditionSiteText((ExpeditionSite)pet.expeditionSite)), (unsigned long)left);
  } else if (state == EXP_HUD_READY) {
    snprintf(label, sizeof(label), "%s", T(S_EXP_READY));
  } else {
    snprintf(label, sizeof(label), "%s x%u", T(S_EXP_HUD_BAG), pet.expeditionItemCount());
  }

  gfx->fillRoundRect(EXP_HUD_X, EXP_HUD_Y, EXP_HUD_W, EXP_HUD_H, 8, UI_WHITE);
  gfx->drawRoundRect(EXP_HUD_X, EXP_HUD_Y, EXP_HUD_W, EXP_HUD_H, 8, color);
  gfx->fillCircle(EXP_HUD_X + 17, EXP_HUD_Y + 17, 9, color);
  gfx->setTextColor(UI_WHITE);
  gfx->setTextSize(1);
  gfx->setCursor(EXP_HUD_X + 14, EXP_HUD_Y + 12);
  if (state == EXP_HUD_READY) gfx->print("!");
  else if (state == EXP_HUD_BAG) gfx->print("+");
  else gfx->print(">");
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(1);
  gfx->setCursor(EXP_HUD_X + 31, EXP_HUD_Y + 13);
  gfx->print(label);
}

void drawExpeditionItem(int x, int y, ExpeditionItem item) {
  const int w = 172, h = 54;
  uint8_t count = pet.itemCounts[item];
  uint16_t col = expeditionItemColor(item);
  gfx->fillRoundRect(x, y, w, h, 9, count ? UI_WHITE : C565(0xe4, 0xe8, 0xee));
  gfx->drawRoundRect(x, y, w, h, 9, count ? col : UI_TRACK);
  gfx->fillCircle(x + 22, y + 27, 12, count ? col : UI_TRACK);
  if (item == EXP_ITEM_ENERGY) gfx->fillRect(x + 20, y + 17, 5, 20, UI_WHITE);
  else if (item == EXP_ITEM_CARE) gfx->fillCircle(x + 22, y + 22, 4, UI_WHITE);
  else if (item == EXP_ITEM_TRAIN) gfx->fillRect(x + 16, y + 25, 12, 4, UI_WHITE);

  const char *label = T(expeditionItemText(item));
  gfx->setTextSize(1);
  gfx->setTextColor(count ? UI_INK : UI_TRACK);
  gfx->setCursor(x + 42, y + 16);
  gfx->print(label);
  char amount[6];
  snprintf(amount, sizeof(amount), "x%u", count);
  gfx->setTextSize(2);
  gfx->setCursor(x + 136, y + 29);
  gfx->print(amount);
}

void renderExpeditionTrainChoice() {
  gfx->fillRoundRect(58, 118, 350, 190, 14, UI_WHITE);
  gfx->drawRoundRect(58, 118, 350, 190, 14, UI_INK);
  const char *title = T(S_ITEM_TRAIN);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(title) * 6, 136);
  gfx->print(title);

  const StrId labels[3] = { S_TRAIN_ATK, S_TRAIN_DEF, S_TRAIN_SPE };
  const uint8_t values[3] = { pet.trAtk, pet.trDef, pet.trSpe };
  const uint16_t cols[3] = { UI_BAR_BAD, 0x4C98, UI_BAR_WARN };
  for (uint8_t i = 0; i < 3; i++) {
    int x = 74 + i * 108;
    bool usable = values[i] < 100;
    gfx->fillRoundRect(x, 172, 102, 66, 9, usable ? cols[i] : UI_TRACK);
    gfx->setTextColor(UI_BG_DAY);
    gfx->setTextSize(2);
    const char *label = T(labels[i]);
    gfx->setCursor(x + (102 - (int)strlen(label) * 12) / 2, 184);
    gfx->print(label);
    if (usable) {
      gfx->setTextSize(1);
      gfx->setCursor(x + 37, 210);
      gfx->print("+2");
    } else {
      const char *maxed = T(S_ITEM_MAXED);
      gfx->setTextSize(1);
      gfx->setCursor(x + (102 - (int)strlen(maxed) * 6) / 2, 210);
      gfx->print(maxed);
    }
  }
  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_BACK)) * 6, 268);
  gfx->print(T(S_BACK));
}

void renderCardExpedition() {
  uint32_t nowEpoch = expeditionNowEpoch();
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_EXPEDITION)) * 9, 42);
  gfx->print(T(S_EXPEDITION));

  if (pet.expeditionReady(nowEpoch)) {
    char found[34];
    snprintf(found, sizeof(found), T(S_FOUND_ITEM_FMT), T(expeditionItemText((ExpeditionItem)pet.expeditionRewardItem)));
    gfx->setTextColor(UI_BAR_OK);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(found) * 6, 78);
    gfx->print(found);
    gfx->setTextColor(expeditionSiteColor((ExpeditionSite)pet.expeditionSite));
    gfx->setTextSize(1);
    gfx->setCursor(CX - (int)strlen(T(expeditionSiteText((ExpeditionSite)pet.expeditionSite))) * 3, 92);
    gfx->print(T(expeditionSiteText((ExpeditionSite)pet.expeditionSite)));
    gfx->fillRoundRect(98, 98, 270, 48, 11, UI_BAR_OK);
    gfx->setTextColor(UI_BG_DAY);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(T(S_EXP_CLAIM)) * 6, 111);
    gfx->print(T(S_EXP_CLAIM));
  } else if (pet.expeditionActive(nowEpoch)) {
    uint32_t left = (pet.expeditionEndEpoch - nowEpoch + 59UL) / 60UL;
    char back[28];
    snprintf(back, sizeof(back), T(S_EXP_IN_FMT), (unsigned)left);
    gfx->setTextColor(0x4C98);
    gfx->setTextSize(3);
    gfx->setCursor(CX - strlen(back) * 9, 86);
    gfx->print(back);
    gfx->setTextColor(UI_TRACK);
    gfx->setTextSize(1);
    gfx->setCursor(CX - 90, 116);
    gfx->print(T(S_WAIT));
  } else {
    const ExpeditionSite sites[3] = { EXP_SITE_COAST, EXP_SITE_VOLCANO, EXP_SITE_FOREST };
    const int siteXs[3] = { 50, 180, 310 };
    for (uint8_t i = 0; i < 3; i++) {
      bool selected = expeditionSiteChoice == sites[i];
      uint16_t col = expeditionSiteColor(sites[i]);
      gfx->fillRoundRect(siteXs[i], 60, 106, 28, 8, selected ? col : UI_WHITE);
      gfx->drawRoundRect(siteXs[i], 60, 106, 28, 8, col);
      gfx->setTextColor(selected ? UI_BG_DAY : UI_INK); gfx->setTextSize(1);
      const char *name = T(expeditionSiteText(sites[i]));
      gfx->setCursor(siteXs[i] + (106 - (int)strlen(name) * 6) / 2, 70); gfx->print(name);
    }
    char seals[20]; snprintf(seals, sizeof(seals), T(S_EXP_SEALS_FMT), pet.hoennSealCount());
    gfx->setTextColor(pet.hoennSealCount() == 3 ? UI_BAR_WARN : UI_TRACK); gfx->setTextSize(1);
    gfx->setCursor(CX - (int)strlen(seals) * 3, 90); gfx->print(seals);
    const uint8_t minutes[3] = { 15, 30, 60 };
    const StrId labels[3] = { S_EXP_15, S_EXP_30, S_EXP_60 };
    const int xs[3] = { 50, 180, 310 };
    for (uint8_t i = 0; i < 3; i++) {
      uint8_t cost = Pet::expeditionEnergyCost(minutes[i]);
      bool available = pet.canStartExpedition(minutes[i], nowEpoch);
      uint16_t col = i == 0 ? UI_BAR_OK : i == 1 ? 0x4C98 : UI_BAR_BAD;
      gfx->fillRoundRect(xs[i], 100, 106, 54, 9, available ? col : UI_TRACK);
      gfx->setTextColor(UI_BG_DAY);
      gfx->setTextSize(2);
      const char *label = T(labels[i]);
      gfx->setCursor(xs[i] + (106 - (int)strlen(label) * 12) / 2, 110);
      gfx->print(label);
      char costText[12];
      snprintf(costText, sizeof(costText), "-%u ENE", cost);
      gfx->setTextSize(1);
      gfx->setCursor(xs[i] + (106 - (int)strlen(costText) * 6) / 2, 136);
      gfx->print(costText);
      char goalText[24]; snprintf(goalText, sizeof(goalText), T(S_EXP_WALK_PROGRESS), 0, Pet::expeditionStepGoal(minutes[i]));
      gfx->setCursor(xs[i] + (106 - (int)strlen(goalText) * 6) / 2, 146); gfx->print(goalText);
    }
    if (pet.expeditionInventoryFull()) {
      gfx->setTextColor(UI_BAR_BAD);
      gfx->setTextSize(1);
      gfx->setCursor(CX - strlen(T(S_INV_FULL)) * 3, 164);
      gfx->print(T(S_INV_FULL));
    } else if (pet.energy < 12) {
      char need[24];
      snprintf(need, sizeof(need), T(S_NEED_ENE_FMT), 12);
      gfx->setTextColor(UI_BAR_BAD);
      gfx->setTextSize(1);
      gfx->setCursor(CX - strlen(need) * 3, 164);
      gfx->print(need);
    }
  }

  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_INVENTORY)) * 6, 184);
  gfx->print(T(S_INVENTORY));
  if (pet.expeditionEndEpoch && pet.expeditionMinutes) {
    char progress[48];
    if (pet.expeditionWalkBonusEarned()) snprintf(progress, sizeof(progress), "%s", T(S_EXP_WALK_EARNED));
    else snprintf(progress, sizeof(progress), T(S_EXP_WALK_PROGRESS), pet.expeditionSteps, Pet::expeditionStepGoal(pet.expeditionMinutes));
    gfx->setTextSize(1); gfx->setTextColor(pet.expeditionWalkBonusEarned() ? UI_BAR_OK : UI_INK);
    gfx->setCursor(CX - (int)strlen(progress) * 3, 160); gfx->print(progress);
  }
  drawExpeditionItem(50, 200, EXP_ITEM_SNACK);
  drawExpeditionItem(244, 200, EXP_ITEM_ENERGY);
  drawExpeditionItem(50, 264, EXP_ITEM_CARE);
  drawExpeditionItem(244, 264, EXP_ITEM_TRAIN);
  if (expeditionTrainChoiceOpen) renderExpeditionTrainChoice();
}

int8_t expeditionItemAt(int16_t x, int16_t y) {
  if ((y < 200 || y > 254) && (y < 264 || y > 318)) return -1;
  bool left = x >= 50 && x <= 222;
  bool right = x >= 244 && x <= 416;
  if (!left && !right) return -1;
  uint8_t row = y >= 264 ? 1 : 0;
  return row * 2 + (right ? 1 : 0);
}

void expeditionCardTap(int16_t x, int16_t y) {
  if (expeditionTrainChoiceOpen) {
    if (y >= 172 && y <= 238 && x >= 74 && x <= 398) {
      int8_t stat = (x - 74) / 108;
      if (stat > TRAIN_STAT_SPE || !pet.useExpeditionItem(EXP_ITEM_TRAIN, stat)) sfxPlay(SFX_DENY);
      else sfxPlay(SFX_ITEM_USE);
      expeditionTrainChoiceOpen = false;
      cardDirty = true;
      lockTouchBrief();
      return;
    }
    expeditionTrainChoiceOpen = false;
    cardDirty = true;
    sfxPlay(SFX_TAP);
    return;
  }
  if (y >= 396) {
    cardOpen = false;
    markUiDirty();
    lockTouchBrief();
    sfxPlay(SFX_TAP);
    return;
  }

  uint32_t nowEpoch = expeditionNowEpoch();
  if (pet.expeditionReady(nowEpoch)) {
    if (x >= 98 && x <= 368 && y >= 98 && y <= 146) {
      ExpeditionItem item = pet.claimExpedition(nowEpoch);
      if (item != EXP_ITEM_NONE) sfxPlay(SFX_EXPEDITION_CLAIM);
      else sfxPlay(SFX_DENY);
      cardDirty = true;
      lockTouchBrief();
    }
    return;
  }
  if (!pet.expeditionActive(nowEpoch) && y >= 60 && y <= 88) {
    int idx = x >= 50 && x <= 156 ? 0 : x >= 180 && x <= 286 ? 1 : x >= 310 && x <= 416 ? 2 : -1;
    if (idx >= 0) { expeditionSiteChoice = (ExpeditionSite)idx; cardDirty = true; sfxPlay(SFX_TAP); lockTouchBrief(); }
    return;
  }
  if (!pet.expeditionActive(nowEpoch) && y >= 100 && y <= 154) {
    const uint8_t minutes[3] = { 15, 30, 60 };
    int idx = x >= 50 && x <= 156 ? 0 : x >= 180 && x <= 286 ? 1 : x >= 310 && x <= 416 ? 2 : -1;
    if (idx >= 0 && pet.startExpedition(minutes[idx], nowEpoch, (uint8_t)random(100), (uint8_t)random(4), expeditionSiteChoice, (uint8_t)random(100))) {
      sfxPlay(SFX_EXPEDITION_START);
      cardDirty = true;
      lockTouchBrief();
    } else {
      sfxPlay(SFX_DENY);
    }
    return;
  }

  int8_t item = expeditionItemAt(x, y);
  if (item < 0) return;
  ExpeditionItem selected = (ExpeditionItem)item;
  if (pet.itemCounts[selected] == 0) {
    sfxPlay(SFX_DENY);
    return;
  }
  if (selected == EXP_ITEM_TRAIN) {
    expeditionTrainChoiceOpen = true;
    cardDirty = true;
    sfxPlay(SFX_MENU);
  } else if (pet.useExpeditionItem(selected)) {
    cardDirty = true;
    sfxPlay(SFX_ITEM_USE);
    lockTouchBrief();
  }
}

// Pokemon identity page, opened by a left swipe from the right edge.
// Uses the same live pet data and nickname editor as the existing card.
void renderSwipeProfile() {
  gfx->fillScreen(UI_BG_DAY);
  const char *name = pet.nick[0] ? pet.nick : dexName(pet.speciesId);
  const int nameSize = strlen(name) <= 13 ? 3 : 2;
  gfx->setTextColor(DEX_TBL[pet.speciesId].accent);
  gfx->setTextSize(nameSize);
  gfx->setCursor(CX - (int)strlen(name) * (nameSize == 3 ? 9 : 6), 38);
  gfx->print(name);

  // Square portrait and details share the same top and bottom edges.
  const int portraitX = 82, portraitY = 118, portraitSize = 150;
  const int portraitCX = portraitX + portraitSize / 2;
  const int portraitCY = portraitY + portraitSize / 2;
  gfx->fillRoundRect(portraitX, portraitY, portraitSize, portraitSize, 14, UI_WHITE);
  gfx->drawRoundRect(portraitX, portraitY, portraitSize, portraitSize, 14, DEX_TBL[pet.speciesId].accent);
  const PmdAct &idle = pmd.acts[PMD_IDLE];
  const uint8_t *thumb = thumbs.get(pet.speciesId);
  // Prefer the animated sprite if it fits; otherwise use a centered thumbnail.
  if (pmd.loaded && idle.frames && idle.w * 2 <= 138 && idle.h * 2 <= 138 &&
      (idle.base ? idle.base : idle.h) * 2 <= 138 &&
      (idle.h - (idle.base ? idle.base : idle.h)) * 2 <= 6) {
    drawPmdAct(PMD_IDLE, portraitCX, portraitY + portraitSize - 7, millis(), true, false, 2);
  } else if (thumb && thumb[0] <= 138 && thumb[1] <= 138) {
    int scale = (thumb[0] * 3 <= 138 && thumb[1] * 3 <= 138) ? 3
              : (thumb[0] * 2 <= 138 && thumb[1] * 2 <= 138) ? 2 : 1;
    drawThumb(thumb, portraitCX - 37, portraitCY - 37, scale, false);
  } else if (mon.loaded && mon.frames && mon.w <= 138 && mon.h <= 138) {
    uint16_t frameMs = mon.frameMs ? mon.frameMs : 100;
    const uint8_t *frame = mon.data + (uint32_t)((millis() / frameMs) % mon.frames) * mon.w * mon.h;
    for (int row = 0; row < mon.h; row++) for (int col = 0; col < mon.w; col++) {
      uint8_t idx = frame[row * mon.w + col];
      if (idx != 0xFF) gfx->drawPixel(portraitCX - mon.w / 2 + col,
                                     portraitCY - mon.h / 2 + row, mon.pal[idx]);
    }
  } else {
    gfx->setTextColor(UI_TRACK);
    gfx->setTextSize(1);
    const char *missing = T(S_NO_SPRITES);
    gfx->setCursor(portraitCX - (int)strlen(missing) * 3, portraitCY - 4);
    gfx->print(missing);
  }

  // Personality, Level / Age and pet wallet stay beside the portrait.
  const int detailsX = 252, ageX = 333;
  const char *personality = T(S_PERSONALITY);
  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(strlen(personality) > 12 ? 1 : 2);
  gfx->setCursor(detailsX, portraitY + 2);
  gfx->print(personality);
  const char *trait = T(personalityNameId(pet.personality()));
  gfx->setTextColor(personalityColor(pet.personality()));
  gfx->setTextSize(strlen(trait) > 12 ? 1 : 2);
  gfx->setCursor(detailsX, portraitY + 30);
  gfx->print(trait);

  gfx->setTextSize(2);
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(detailsX, 178);
  gfx->print(T(S_PROFILE_LEVEL));
  gfx->setCursor(ageX, 178);
  gfx->print(T(S_PROFILE_AGE));
  gfx->setTextColor(UI_INK);
  gfx->setCursor(detailsX, 201);
  gfx->print(pet.level());
  char days[24];
  snprintf(days, sizeof(days), "%lud", (unsigned long)(pet.ageMinutes / 1440));
  gfx->setCursor(ageX, 201);
  gfx->print(days);
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(detailsX, 224);
  gfx->print(T(S_CURRENCY));
  gfx->setTextColor(UI_INK);
  gfx->setCursor(detailsX, 247);
  gfx->printf("$%u", pet.coins);

  // Bond spans both the sprite and information columns.
  const int bondX = 82, bondW = 302;
  char bond[8];
  snprintf(bond, sizeof(bond), "%u", pet.bond);
  gfx->setTextSize(2);
  gfx->setTextColor(UI_INK);
  gfx->setCursor(bondX, 303);
  gfx->print(T(S_VIN));
  gfx->setCursor(bondX + bondW - (int)strlen(bond) * 12, 303);
  gfx->print(bond);
  gfx->fillRoundRect(bondX, 332, bondW, 11, 3, UI_TRACK);
  if (pet.bond > 0)
    gfx->fillRoundRect(bondX, 332, (int)pet.bond * bondW / 100, 11, 3, C565(0xd4, 0x52, 0x7e));
}

// Same BACK button dimensions, label and hit area as the Play page.
void drawProfileBackButton() {
  gfx->fillRoundRect(168, 405, 130, 40, 10, UI_WHITE);
  gfx->drawRoundRect(168, 405, 130, 40, 10, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  const char *back = T(S_PROFILE_BACK);
  gfx->setCursor(168 + (130 - (int)strlen(back) * 12) / 2, 417);
  gfx->print(back);
}

void renderConditionPage() {
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  const char *title = T(S_CONDITION);
  gfx->setCursor(CX - (int)strlen(title) * 9, 36);
  gfx->print(title);
  // The outer pentagon is the 255 maximum; the inner rings are 1/4, 1/2,
  // and 3/4. The filled polygon reflects the current pet's five values.
  for (uint8_t ring = 1; ring <= 4; ++ring) {
    ConditionPoint points[5];
    for (uint8_t i = 0; i < 5; ++i)
      points[i] = conditionPoint((uint8_t)(ring == 4 ? 255 : ring * 64), i);
    for (uint8_t i = 0; i < 5; ++i) {
      uint8_t next = (i + 1) % 5;
      gfx->drawLine(points[i].x, points[i].y, points[next].x, points[next].y, UI_TRACK);
    }
  }
  ConditionPoint values[5];
  for (uint8_t i = 0; i < 5; ++i) {
    values[i] = conditionPoint(pet.contestCondition[i], i);
    gfx->drawLine(CONDITION_CENTER.x, CONDITION_CENTER.y,
                  CONDITION_OUTER[i].x, CONDITION_OUTER[i].y, UI_TRACK);
  }
  const uint16_t fill = C565(0x54, 0xb5, 0xb1);
  const uint16_t edge = C565(0x18, 0x65, 0x80);
  for (uint8_t i = 0; i < 5; ++i) {
    uint8_t next = (i + 1) % 5;
    gfx->fillTriangle(CONDITION_CENTER.x, CONDITION_CENTER.y,
                      values[i].x, values[i].y, values[next].x, values[next].y, fill);
    gfx->drawLine(values[i].x, values[i].y, values[next].x, values[next].y, edge);
    gfx->fillCircle(values[i].x, values[i].y, 3, edge);
  }
  const StrId names[5] = {S_COND_COOL, S_COND_BEAUTY, S_COND_CUTE, S_COND_SMART, S_COND_TOUGH};
  // Every vertex uses the same two-line format: name above value. The lower
  // labels use the available space above the page dots and BACK button.
  const int16_t labelCx[5] = {233, 391, 318, 148, 75};
  const int16_t labelY[5] = {71, 142, 296, 296, 142};
  gfx->setTextSize(2);
  for (uint8_t i = 0; i < 5; ++i) {
    const char *name = T(names[i]);
    gfx->setCursor(labelCx[i] - (int)strlen(name) * 6, labelY[i]);
    gfx->print(name);
    char value[4];
    snprintf(value, sizeof(value), "%u", pet.contestCondition[i]);
    gfx->setCursor(labelCx[i] - (int)strlen(value) * 6, labelY[i] + 22);
    gfx->print(value);
  }
}

void renderSwipeProfilePages() {
  if (profilePage == 0) renderSwipeProfile();
  else {
    gfx->fillScreen(UI_BG_DAY);
    if (profilePage == 1) renderCardMedals();
    else if (profilePage == 2) renderConditionPage();
    else renderMoveCard();
  }
  // Four-page indicator above BACK: Profile, Medals, Condition, Battle.
  for (int i = 0; i < 4; i++) {
    int x = CX + (i * 24 - 36);
    if (i == profilePage) gfx->fillCircle(x, 385, 5, UI_INK);
    else gfx->drawCircle(x, 385, 4, UI_INK);
  }
  drawProfileBackButton();
  flushStampedFrame();
}

void renderCard() {
  cardDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  if (cardPage == 0) renderCardProfile();
  else if (cardPage == 1) renderCardPersonality();
  else if (cardPage == 2) renderCardDaily();
  else if (cardPage == 3) renderCardBox();
  else if (cardPage == 4) renderMoveCard();
  else if (cardPage == 5) renderCardMedals();
  else if (cardPage == 6) renderCardProgress();
  else if (cardPage == 7) renderCardExpedition();
  else renderCardSteps();

  if (cardPage == 4 || cardPage == 5) {
    // Battle and Medals use the same BACK button in both navigation paths.
    drawProfileBackButton();
  } else {
    // Other card pages retain their page indicator and existing back hint.
    int dotsX = CX - ((CARD_COUNT - 1) * 24) / 2;
    for (int i = 0; i < CARD_COUNT; i++) {
      if (i == cardPage) gfx->fillCircle(dotsX + i * 24, 400, 5, UI_INK);
      else gfx->drawCircle(dotsX + i * 24, 400, 4, UI_INK);
    }
    gfx->setTextColor(UI_TRACK);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(T(S_BACK)) * 6, 420);
    gfx->print(T(S_BACK));
  }
  flushStampedFrame();
}

// ---------- teclado para renombrar ----------

static const char KB_KEYS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ.-";  // 28 + DEL + OK = 30
#define KB_COLS 6
#define KB_X 40
#define KB_Y 150
#define KB_W 64
#define KB_H 52

void openKeyboard() {
  kbOpen = true;
  keyboardDirty = true;
  lockTouchBrief();
  strncpy(nameBuf, pet.nick, sizeof(nameBuf) - 1);
  nameBuf[sizeof(nameBuf) - 1] = 0;
  nameLen = strlen(nameBuf);
  sfxPlay(SFX_MENU);
}

void renderKeyboard() {
  keyboardDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_NAME)) * 6, 56);
  gfx->print(T(S_NAME));
  // buffer actual
  gfx->fillRoundRect(83, 84, 300, 40, 8, UI_WHITE);
  gfx->drawRoundRect(83, 84, 300, 40, 8, UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(95, 94);
  gfx->print(nameLen ? nameBuf : "_");

  for (int i = 0; i < 30; i++) {
    int x = KB_X + (i % KB_COLS) * KB_W, y = KB_Y + (i / KB_COLS) * KB_H;
    bool special = (i >= 28);
    gfx->fillRoundRect(x, y, KB_W - 6, KB_H - 6, 6, special ? UI_BAR_WARN : UI_WHITE);
    gfx->drawRoundRect(x, y, KB_W - 6, KB_H - 6, 6, UI_INK);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    if (i < 28) {
      gfx->setCursor(x + KB_W / 2 - 9, y + KB_H / 2 - 10);
      gfx->print(KB_KEYS[i]);
    } else {
      const char *lab = (i == 28) ? "<-" : "OK";
      gfx->setCursor(x + KB_W / 2 - 15, y + KB_H / 2 - 10);
      gfx->print(lab);
    }
  }
  flushStampedFrame();
}

void keyboardTap(int16_t x, int16_t y) {
  int col = (x - KB_X) / KB_W, row = (y - KB_Y) / KB_H;
  if (col < 0 || col >= KB_COLS || row < 0 || row >= 5) return;
  int i = row * KB_COLS + col;
  if (i >= 30) return;
  sfxPlay(SFX_TAP);
  if (i == 28) {  // borrar
    if (nameLen) nameBuf[--nameLen] = 0;
    keyboardDirty = true;
  } else if (i == 29) {  // OK
    pet.rename(nameBuf);
    kbOpen = false;
    cardDirty = true;
    lockTouchBrief();
  } else if (nameLen < sizeof(nameBuf) - 1) {
    nameBuf[nameLen++] = KB_KEYS[i];
    nameBuf[nameLen] = 0;
    keyboardDirty = true;
  }
}

// ---------- galeria pokedex ----------

#define GAL_X 73
#define GAL_Y 116
#define GAL_CELL 74

bool galleryDexVisible(int16_t dex) {
  if (dex < 1 || dex > DEX_COUNT) return false;
  if (galleryRegion == 1 && dex > 151) return false;
  if (galleryRegion == 2 && (dex < 152 || dex > 251)) return false;
  if (galleryRegion == 3 && dex < 252) return false;
  if (galleryFilter == 1) return pet.isRegistered(dex);
  if (galleryFilter == 2) return pet.isCaught(dex);
  if (galleryFilter == 3) return pet.isShinyRegistered(dex);
  return true;
}

uint16_t galleryFilteredCount() {
  if (galleryFilter == 0) return DEX_COUNT;
  uint16_t count = 0;
  for (int16_t dex = 1; dex <= DEX_COUNT; dex++)
    if (galleryDexVisible(dex)) count++;
  return count;
}

int galleryPageCount() {
  uint16_t count = galleryFilteredCount();
  int pages = (count + 15) / 16;
  return pages > 0 ? pages : 1;
}

int16_t galleryDexAt(uint16_t index) {
  for (int16_t dex = 1; dex <= DEX_COUNT; dex++) {
    if (!galleryDexVisible(dex)) continue;
    if (index == 0) return dex;
    index--;
  }
  return 0;
}

// dibuja una miniatura centrada en su celda; sil=true la pinta en tinta
void drawThumb(const uint8_t *b, int x, int y, int s, bool sil) {
  uint8_t w = b[0], h = b[1], n = b[2];
  const uint8_t *pal = b + 3;
  const uint8_t *d = pal + n * 2;
  int ox = x + (GAL_CELL - w * s) / 2;
  int oy = y + (GAL_CELL - h * s) / 2;
  for (int r = 0; r < h; r++) {
    for (int c = 0; c < w; c++) {
      uint8_t idx = d[r * w + c];
      if (idx == 0xFF) continue;
      uint16_t col = sil ? INK_K : (uint16_t)(pal[idx * 2] | (pal[idx * 2 + 1] << 8));
      gfx->fillRect(ox + c * s, oy + r * s, s, s, col);
    }
  }
}

void renderGallery() {
  if (galleryDetail) {  // vista detalle: se redibuja siempre (animada)
    gfx->fillScreen(UI_BG_DAY);
    const DexEntry &d = DEX_TBL[galleryDetail];
    bool reg = pet.isRegistered(galleryDetail);
    bool caught = pet.isCaught(galleryDetail);
    bool known = reg || caught;
    char head[24];
    snprintf(head, sizeof(head), "N.%03d %s%s", galleryDetail,
             pet.isShinyRegistered(galleryDetail) ? "*" : "", known ? dexName(galleryDetail) : "???");
    gfx->setTextColor(known ? d.accent : UI_INK);
    int glen = strlen(head);
    int gts = (glen <= 13) ? 3 : 2;  // auto-encoge nombres largos (no caben a t3)
    gfx->setTextSize(gts);
    gfx->setCursor(CX - glen * (gts == 3 ? 9 : 6), gts == 3 ? 56 : 60);
    gfx->print(head);
    if (known) {
      char types[24];
      typeText(types, sizeof(types), d);
      gfx->setTextColor(battleTypeColor(d.type1));
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(types) * 6, 94);
      gfx->print(types);
    }
    if (galleryPmd.loaded) {
      // animado y a color si se conoce; silueta estatica si no (estilo "?")
      drawPmdActM(galleryPmd, PMD_IDLE, CX, 300, known ? millis() : 0, true, !known, 6);
    } else {
      const uint8_t *t = thumbs.get(galleryDetail);
      if (t) drawThumb(t, CX - GAL_CELL, 135, 4, !known);
    }
    if (reg) {
      const char *mark = T(S_RAISED_MARK);
      gfx->setTextColor(UI_BAR_OK);
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(mark) * 6, caught ? 354 : 366);
      gfx->print(mark);
    }
    if (caught) {
      const char *mark = T(S_CAUGHT_MARK);
      gfx->setTextColor(UI_BAR_WARN);
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(mark) * 6, reg ? 376 : 366);
      gfx->print(mark);
    }
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(T(S_DETAIL_BACK)) * 6, 408);
    gfx->print(T(S_DETAIL_BACK));
    flushStampedFrame();
    return;
  }

  if (!galleryDirty) return;  // la rejilla es estatica
  galleryDirty = false;

  gfx->fillScreen(UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - 7 * 9, 28);
  gfx->print("POKEDEX");

  char head[28];
  snprintf(head, sizeof(head), T(S_RAISED_CAUGHT_FMT), pet.registeredCount(), pet.caughtCount());
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(head) * 6, 54);
  gfx->print(head);

  const char *regions[4] = { T(S_FILTER_ALL), "KANTO", "JOHTO", "HOENN" };
  const char *filters[4] = { T(S_FILTER_ALL), T(S_RAISED_MARK), T(S_CAUGHT_MARK), "SHINY" };
  for (int i = 0; i < 4; i++) {
    int fx = 73 + i * 80;
    uint16_t fill = (galleryRegion == i) ? UI_INK : UI_WHITE;
    uint16_t text = (galleryRegion == i) ? UI_BG_DAY : UI_INK;
    gfx->fillRoundRect(fx, 68, 76, 16, 5, fill);
    gfx->drawRoundRect(fx, 68, 76, 16, 5, UI_INK);
    gfx->setTextColor(text); gfx->setTextSize(1);
    gfx->setCursor(fx + (76 - (int)strlen(regions[i]) * 6) / 2, 73); gfx->print(regions[i]);
    fill = (galleryFilter == i) ? UI_INK : UI_WHITE;
    text = (galleryFilter == i) ? UI_BG_DAY : UI_INK;
    gfx->fillRoundRect(fx, 88, 76, 16, 5, fill);
    gfx->drawRoundRect(fx, 88, 76, 16, 5, UI_INK);
    gfx->setTextColor(text); gfx->setTextSize(1);
    gfx->setCursor(fx + (76 - (int)strlen(filters[i]) * 6) / 2, 93); gfx->print(filters[i]);
  }
/*
  for (int i = 0; i < 3; i++) {
    int fx = 74 + i * 106;
    uint16_t fill = (galleryFilter == i) ? UI_INK : UI_WHITE;
    uint16_t text = (galleryFilter == i) ? UI_BG_DAY : UI_INK;
    gfx->fillRoundRect(fx, 74, 96, 18, 6, fill);
    gfx->drawRoundRect(fx, 74, 96, 18, 6, UI_INK);
    gfx->setTextColor(text);
    gfx->setTextSize(1);
    gfx->setCursor(fx + (96 - (int)strlen(filters[i]) * 6) / 2, 80);
    gfx->print(filters[i]);
  }
*/

  for (int r = 0; r < 4; r++) {
    for (int c = 0; c < 4; c++) {
      int16_t dex = galleryDexAt(galleryPage * 16 + r * 4 + c);
      if (dex <= 0) continue;
      int x = GAL_X + c * GAL_CELL, y = GAL_Y + r * GAL_CELL;
      const uint8_t *t = thumbs.get(dex);
      if (t) {
        bool reg = pet.isRegistered(dex);
        bool caught = pet.isCaught(dex);
        bool known = reg || caught;
        drawThumb(t, x, y, 2, !known);
        if (pet.isShinyRegistered(dex)) {
          gfx->setTextColor(UI_BAR_WARN);
          gfx->setTextSize(2);
          gfx->setCursor(x + 62, y + 4);
          gfx->print("*");
        } else if (caught && !reg) {
          gfx->setTextColor(UI_BAR_WARN);
          gfx->setTextSize(1);
          gfx->setCursor(x + 60, y + 6);
          gfx->print("C");
        }
      } else {
        char num[6];
        snprintf(num, sizeof(num), "%d", dex);
        gfx->setTextColor(UI_TRACK);
        gfx->setTextSize(2);
        gfx->setCursor(x + 24, y + 32);
        gfx->print(num);
      }
    }
  }
  // puntos de pagina
  int pages = galleryPageCount();
  int dotX = CX - (pages - 1) * 7;
  for (int i = 0; i < pages; i++) {
    if (i == galleryPage) gfx->fillCircle(dotX + i * 14, 436, 4, UI_INK);
    else gfx->drawCircle(dotX + i * 14, 436, 3, UI_INK);
  }
  flushStampedFrame();
}

void galleryTap(int16_t x, int16_t y) {
  if (galleryDetail) {  // volver a la rejilla
    galleryDetail = 0;
    galleryPmd.unload();
    galleryDirty = true;
    sfxPlay(SFX_TAP);
    return;
  }
  if (y < 46) {  // tocar la cabecera = salir
    galleryOpen = false;
    galleryPmd.unload();
    if (galleryFromNav) { galleryFromNav = false; navOpen = true; navDirty = true; }
    else markUiDirty();
    sfxPlay(SFX_TAP);
    return;
  }
  if (y >= 68 && y < GAL_Y) {
    int f = (x - 73) / 80;
    if (f >= 0 && f < 4 && x >= 73 + f * 80 && x <= 149 + f * 80) {
      if (y < 86) galleryRegion = (uint8_t)f;
      else {
      galleryFilter = (uint8_t)f;
      }
      galleryPage = 0;
      galleryDirty = true;
      sfxPlay(SFX_TAP);
      return;
    }
  }
  if (x < GAL_X || y < GAL_Y) return;
  int c = (x - GAL_X) / GAL_CELL, r = (y - GAL_Y) / GAL_CELL;
  if (c < 0 || c > 3 || r < 0 || r > 3) return;
  int16_t dex = galleryDexAt(galleryPage * 16 + r * 4 + c);
  if (dex <= 0) return;
  galleryDetail = dex;
  galleryPmd.load(dex, pet.isShinyRegistered(dex));
  sfxPlay(SFX_MENU);
  if (pet.isRegistered(dex) || pet.isCaught(dex)) speciesChirpPlay(dex);
}

void drawBattery() {
  int pc = batPercent();
  if (pc < 0) return;  // sin bateria conectada
  int x = CX - 14, y = 12, w = 24, h = 11;
  bool charging = batCharging();
  uint16_t col = charging ? UI_BAR_OK
                 : (pc >= 40) ? inkColor()
                 : (pc >= 15) ? UI_BAR_WARN
                              : UI_BAR_BAD;
  gfx->drawRoundRect(x, y, w, h, 2, col);
  gfx->fillRect(x + w, y + 3, 3, 5, col);  // borne
  if (charging) {
    // rayo de carga (zigzag) en vez de la barra de nivel
    uint16_t bolt = C565(0xff, 0xd9, 0x4a);
    int bx = x + w / 2;
    gfx->fillTriangle(bx + 3, y + 1, bx - 4, y + 6, bx + 1, y + 6, bolt);
    gfx->fillTriangle(bx - 1, y + 5, bx + 4, y + 5, bx - 3, y + 10, bolt);
  } else {
    int fw = (w - 4) * pc / 100;
    if (fw > 0) gfx->fillRect(x + 2, y + 2, fw, h - 4, col);
  }
}

// Draw a one-pixel charcoal outline around each header glyph. Draw the
// original text last so its species color/status color stays intact.
void drawOutlinedHeaderText(const char *text, int x, int y, uint8_t size, uint16_t color) {
  gfx->setTextSize(size);
  gfx->setTextColor(C565(35, 35, 35));
  for (int dy = -1; dy <= 1; dy++) {
    for (int dx = -1; dx <= 1; dx++) {
      if (dx == 0 && dy == 0) continue;
      gfx->setCursor(x + dx, y + dy);
      gfx->print(text);
    }
  }
  gfx->setTextColor(color);
  gfx->setCursor(x, y);
  gfx->print(text);
}

// Add 10 to each 8-bit channel of an RGB565 color, clamping at white.
uint16_t brightenHeaderColor(uint16_t color) {
  int r = min(255, ((color >> 11) & 31) * 255 / 31 + 10);
  int g = min(255, ((color >> 5) & 63) * 255 / 63 + 10);
  int b = min(255, (color & 31) * 255 / 31 + 10);
  return C565(r, g, b);
}

void drawHeader(const char *name, uint16_t nameColor, const char *msg) {
  drawBattery();
  // Apply the same channel boost to every species' name and to the status.
  uint16_t lighterName = brightenHeaderColor(lerp565(nameColor, UI_WHITE, 2, 5));
  uint16_t statusFill = brightenHeaderColor(C565(0xf2, 0xf0, 0xe8));
  drawOutlinedHeaderText(name, CX - strlen(name) * 9, 52, 3, lighterName);
  drawOutlinedHeaderText(msg, CX - strlen(msg) * 6, 90, 2, statusFill);
}

// animacion de la ceremonia (10s): despedida = reverencia con corazones y se
// aleja caminando; escapada = se asusta y sale corriendo. Sustituye al idle.
void drawCeremony() {
  if (!pmd.loaded) { drawPet(); return; }  // respaldo si no hay sprite PMD
  uint32_t now = millis();
  float t = pet.ceremonyT();               // 0..1 a lo largo de los 10s
  bool panic = (pet.ceremony == CER_RUNAWAY);
  int x = CX, y = PET_GROUND;
  uint8_t act = PMD_IDLE;

  if (panic) {
    // final triste: penumbra azulada + lluvia
    for (int i = 0; i < 46; i++) {
      int rx = (i * 47 + now / 3) % 466;
      int ry = (i * 91 + now / 2) % 470;
      gfx->drawLine(rx, ry, rx - 3, ry + 12, C565(0x6a, 0x84, 0xb0));
    }
    bool fade = false;
    if (t < 0.30f) {                       // cabizbajo, temblando
      act = pmd.has(PMD_HURT) ? PMD_HURT : PMD_IDLE;
      x = CX + (int)(4 * sinf(now * 0.04f));
    } else {                               // se aleja despacio y se desvanece
      act = pmd.has(PMD_WALKL) ? PMD_WALKL : PMD_IDLE;
      x = CX - (int)(((t - 0.30f) / 0.70f) * (CX + 120));
      fade = (t > 0.6f) && ((now / 160) % 2 == 0);  // parpadea hacia la silueta
    }
    drawPmdAct(act, x, y, now, true, fade, 5);  // fade=silueta: se difumina al irse
    // lagrima cayendo del bicho
    if (t < 0.55f) {
      int ty = y - 150 + (int)((now / 6) % 40);
      gfx->fillRect(x + 6, ty, 3, 6, C565(0x9a, 0xc4, 0xe8));
    }
    return;
  }

  // despedida epica: halo dorado pulsante + chispas y corazones que ascienden
  int gcy = PET_GROUND - 96;
  for (int k = 0; k < 4; k++) {
    int r = 60 + k * 34 + (int)(10 * sinf(now * 0.02f));
    gfx->drawCircle(CX, gcy, r, C565(0xff, 0xdf, 0x8a));
  }
  for (int i = 0; i < 16; i++) {
    int px = (i * 71 + 28) % 466;
    int py = 410 - (int)((now / 8 + i * 70) % 360);   // suben y reaparecen abajo
    if (py < 30) continue;
    if (i % 4 == 0) drawMap(SPR_HEART, 32, px - 8, py - 8, 1, false);  // corazoncito
    else gfx->fillRect(px, py, 4, 4, (i % 2) ? C565(0xff, 0xe7, 0x9f) : C565(0xff, 0x9a, 0xc0));
  }

  if (t < 0.45f) {                         // reverencia / pose de despedida
    act = pmd.has(PMD_POSE) ? PMD_POSE : (pmd.has(PMD_NOD) ? PMD_NOD : PMD_IDLE);
  } else {                                 // se aleja por la derecha
    act = pmd.has(PMD_WALKR) ? PMD_WALKR : PMD_IDLE;
    x = CX + (int)(((t - 0.45f) / 0.55f) * (CX + 140));
  }
  drawPmdAct(act, x, y, now, true, false, 5);
  if (pet.showHeart())                     // corazon grande siguiendo al bicho
    drawMap(SPR_HEART, 32, x + 50, y - 190, 2, false);
}

// dialogo de decision (2 botones apilados): evolucionar/mantener o despedirse/quedaros
void drawChoiceDialog() {
  if (choiceKind == 3) {
    gfx->fillRoundRect(52, 96, 356, 350, 18, UI_WHITE);
    gfx->drawRoundRect(52, 96, 356, 350, 18, UI_INK);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    const char *title = T(S_EVO_Q);
    gfx->setCursor(CX - (int)strlen(title) * 6, 116);
    gfx->print(title);
    uint8_t options = pet.evolutionOptionCount();
    for (uint8_t i = 0; i < options; i++) {
      int16_t target = pet.evolutionOption(i);
      int y = 158 + i * 45;
      gfx->fillRoundRect(82, y, 312, 36, 10, UI_BAR_OK);
      gfx->setTextColor(UI_WHITE);
      const char *name = dexName(target);
      gfx->setCursor(CX - (int)strlen(name) * 6, y + 11);
      gfx->print(name);
    }
    gfx->fillRoundRect(82, 392, 312, 40, 10, UI_TRACK);
    gfx->setTextColor(UI_INK);
    const char *cancel = T(S_EVO_KEEP);
    gfx->setCursor(CX - (int)strlen(cancel) * 6, 404);
    gfx->print(cancel);
    return;
  }
  const char *q, *o1, *o2;
  uint16_t c1, c2, t1, t2;
  if (choiceKind == 1) {  // evolucion
    q = T(S_EVO_Q); o1 = T(S_EVO_TAP); o2 = T(S_EVO_KEEP);
    c1 = UI_BAR_BAD; t1 = UI_WHITE; c2 = UI_TRACK; t2 = UI_INK;
  } else {                // despedida
    q = T(S_FAR_Q); o1 = T(S_FAR_GO); o2 = T(S_FAR_STAY);
    c1 = UI_BAR_WARN; t1 = UI_INK; c2 = UI_BAR_OK; t2 = UI_WHITE;
  }
  gfx->fillRoundRect(73, 156, 320, 188, 16, UI_WHITE);
  gfx->drawRoundRect(73, 156, 320, 188, 16, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(q) * 6, 176);
  gfx->print(q);
  gfx->fillRoundRect(93, 206, 280, 52, 12, c1);     // boton accion
  gfx->setTextColor(t1);
  gfx->setCursor(CX - (int)strlen(o1) * 6, 224);
  gfx->print(o1);
  gfx->fillRoundRect(93, 268, 280, 52, 12, c2);     // boton mantener/quedaros
  gfx->setTextColor(t2);
  gfx->setCursor(CX - (int)strlen(o2) * 6, 286);
  gfx->print(o2);
}

// boton-CTA rojo y grande para evolucionar (pulsa para llamar la atencion)
void drawEvolveButton() {
  uint32_t now = millis();
  int p = (int)(5 * sinf(now * 0.006f));  // late: -5..5
  int x = EVO_BTN_X - p, y = EVO_BTN_Y - p, w = EVO_BTN_W + 2 * p, h = EVO_BTN_H + 2 * p;
  gfx->fillRoundRect(x, y, w, h, 18, UI_BAR_BAD);
  gfx->drawRoundRect(x, y, w, h, 18, UI_WHITE);
  gfx->drawRoundRect(x + 2, y + 2, w - 4, h - 4, 16, UI_WHITE);
  gfx->setTextColor(UI_WHITE);
  gfx->setTextSize(3);
  const char *t = T(S_EVO_TAP);
  gfx->setCursor(CX - (int)strlen(t) * 9, y + h / 2 - 11);
  gfx->print(t);
}

// boton-CTA dorado de despedida: "<nombre> quiere decirte algo..."
void drawFarewellButton() {
  uint32_t now = millis();
  int p = (int)(4 * sinf(now * 0.005f));
  int x = FAR_BTN_X - p, y = FAR_BTN_Y - p, w = FAR_BTN_W + 2 * p, h = FAR_BTN_H + 2 * p;
  gfx->fillRoundRect(x, y, w, h, 16, UI_BAR_WARN);
  gfx->drawRoundRect(x, y, w, h, 16, UI_INK);
  char buf[52];
  const char *nm = pet.nick[0] ? pet.nick : dexName(pet.speciesId);
  snprintf(buf, sizeof(buf), T(S_FAREWELL_BTN), nm);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(buf) * 6, y + h / 2 - 8);
  gfx->print(buf);
}

// boton-CTA sombrio de escapada por abandono: "<nombre> se siente abandonado..."
// (final triste: azul-gris oscuro, latido lento y apagado)
void drawRunawayButton() {
  uint32_t now = millis();
  int p = (int)(3 * sinf(now * 0.003f));
  int x = FAR_BTN_X - p, y = FAR_BTN_Y - p, w = FAR_BTN_W + 2 * p, h = FAR_BTN_H + 2 * p;
  gfx->fillRoundRect(x, y, w, h, 16, C565(0x3a, 0x44, 0x5a));
  gfx->drawRoundRect(x, y, w, h, 16, C565(0x70, 0x80, 0x98));
  char buf[52];
  const char *nm = pet.nick[0] ? pet.nick : dexName(pet.speciesId);
  snprintf(buf, sizeof(buf), T(S_RUNAWAY_BTN), nm);
  gfx->setTextColor(C565(0xc8, 0xd2, 0xe0));
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(buf) * 6, y + h / 2 - 8);
  gfx->print(buf);
}

// animacion epica de evolucion: halo radial + rayos giratorios + parpadeo del
// sprite acelerando + chispas que salen disparadas + fogonazo final
void drawEvolveFX(uint32_t now) {
  float t = pet.evolveT();          // 0..1
  int cx = CX, cy = PET_GROUND - 96;

  // halo radial que crece y pulsa
  int halo = 36 + (int)(t * 150) + (int)(8 * sinf(now * 0.02f));
  for (int k = 0; k < 4; k++) {
    int r = halo - k * 7;
    if (r > 0) gfx->drawCircle(cx, cy, r, UI_WHITE);
  }
  // rayos giratorios desde el centro del bicho
  float base = now * 0.004f;
  for (int i = 0; i < 12; i++) {
    float a = base + i * (float)(PI / 6);
    int len = 90 + (int)(70 * (0.5f + 0.5f * sinf(now * 0.012f + i)));
    gfx->drawLine(cx, cy, cx + (int)(cosf(a) * len), cy + (int)(sinf(a) * len), UI_WHITE);
  }
  // parpadeo entre la forma ANTERIOR y la NUEVA (siluetas), acelerando; al
  // final (t>0.9) se queda fija en la nueva para el fogonazo de revelado
  int period = 60 + (int)(220 * (1.0f - t));
  bool showOld = t < 0.9f && evoPmd.loaded && ((now / period) % 2) == 0;
  if (showOld) drawPmdActM(evoPmd, PMD_IDLE, cx, PET_GROUND, 0, true, true, 5);
  else drawPmdAct(PMD_IDLE, cx, PET_GROUND, 0, true, true, 5);
  // chispas que salen disparadas
  for (int i = 0; i < 10; i++) {
    float a = i * (float)(PI / 5) + t * 4.0f;
    int d = (int)((now / 14 + i * 33) % 200);
    int sx = cx + (int)(cosf(a) * d), sy = cy + (int)(sinf(a) * d);
    gfx->fillRect(sx - 2, sy - 2, 5, 5, (i & 1) ? C565(0xff, 0xe0, 0x70) : UI_WHITE);
  }
  // fogonazo final antes de revelar la forma nueva
  if (t > 0.9f) gfx->fillCircle(cx, cy, (int)(300 * (t - 0.9f) / 0.1f), UI_WHITE);
}

void drawPet() {
  if (pmd.loaded) {
    drawPetPMD();
    return;
  }
  if (mon.loaded) {
    drawPetSD();
    return;
  }
  int fi = flashIdxForDex(pet.speciesId);
  if (fi < 0) {
    // sin SD y sin sprite de flash: aviso claro de que faltan sprites
    gfx->setTextColor(inkColor());
    gfx->setTextSize(6);
    gfx->setCursor(CX - 18, PET_CY - 80);
    gfx->print("?");
    gfx->setTextSize(2);
    const char *l1 = T(S_NO_SPRITES);
    gfx->setCursor(CX - (int)strlen(l1) * 6, PET_CY - 4);
    gfx->print(l1);
    const char *l2 = T(S_LOAD_SPRITES);
    gfx->setCursor(CX - (int)strlen(l2) * 6, PET_CY + 20);
    gfx->print(l2);
    return;
  }
  const Species &sp = SPECIES[fi];
  int s = sp.scale;
  int x = CX - 16 * s;
  int y = PET_CY - 16 * s;

  // animacion de evolucion: alterna la silueta de la forma anterior y la nueva
  if (pet.evolving()) {
    bool flash = (millis() / 300) % 2;
    int16_t showDex = (flash && pet.prevSpeciesId >= 0) ? pet.prevSpeciesId : pet.speciesId;
    int sfi = flashIdxForDex(showDex);
    if (sfi >= 0) {
      const Species &show = SPECIES[sfi];
      drawMap(show.sprite, SPRITE_H, CX - 16 * show.scale, PET_CY - 16 * show.scale, show.scale, flash);
    }
    return;
  }

  PetMood m = pet.mood();
  if (m == MOOD_HAPPY && (millis() / 500) % 2) y -= 6;  // saltito

  drawMap(sp.sprite, SPRITE_H, x, y, s, false);

  // expresiones superpuestas usando las anclas de la especie
  bool blink = (millis() % 3500 < 300);
  if (m == MOOD_SLEEPING || blink) {
    overlayEye(sp, x, y, s, sp.eyeColL);
    overlayEye(sp, x, y, s, sp.eyeColR);
  }
  if (m == MOOD_EATING) overlayMouth(sp, x, y, s, true);
  else if (m == MOOD_SAD) overlayMouth(sp, x, y, s, false);

  if (pet.showHeart()) drawMap(SPR_HEART, 32, x + 20 * s, y - 2 * s, 2, false);
}

// ---------- escena de bano ----------

void startBath() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony || bathUntil) return;
  bathUntil = millis() + 3000;
  bathPending = true;
  sfxPlay(SFX_EVENT_SPARKLE);
  int cx = (int)beh.x;
  for (auto &b : bubbles) {
    b.x = cx - 70 + random(140);
    b.y = PET_GROUND - random(150);
    b.r = 8 + random(16);
    b.ph = random(64);
  }
}

void drawBath() {
  if (!bathUntil) return;
  uint32_t now = millis();
  if (deadlineReached(now, bathUntil)) {
    bathUntil = 0;
    if (bathPending) {
      bathPending = false;
      pet.clean();
      // pose de alegria al quedar limpio
      if (pmd.has(PMD_POSE)) {
        beh.mode = 2;
        beh.act = PMD_POSE;
        beh.t0 = now;
        beh.until = now + pmdActTotalMs(pmd.acts[PMD_POSE]) * 2;
      }
    }
    return;
  }
  uint32_t left = bathUntil - now;
  if (left > 800) {
    // espuma: pompas meciendose y subiendo poco a poco
    float t = now / 220.0f;
    for (auto &b : bubbles) {
      int bx = b.x + (int)(sinf(t + b.ph) * 6);
      int by = b.y - (int)((3000 - left) / 90);
      gfx->fillCircle(bx, by, b.r, UI_WHITE);
      gfx->drawCircle(bx, by, b.r, 0x7E3D);
      gfx->fillCircle(bx - b.r / 3, by - b.r / 3, b.r / 4, UI_BG_DAY);
    }
  } else {
    // las pompas revientan: destellos
    for (int i = 0; i < 8; i++) {
      auto &b = bubbles[i];
      int sx = b.x + (i % 3) * 6 - 6, sy = b.y - 18;
      uint16_t col = (i % 2) ? UI_BAR_WARN : UI_WHITE;
      gfx->fillRect(sx - 6, sy - 1, 13, 3, col);
      gfx->fillRect(sx - 1, sy - 6, 3, 13, col);
    }
  }
}

// ---------- mascota PMD: comportamiento ----------

uint32_t pmdActTotalMs(const PmdAct &a) {
  uint32_t t = 0;
  for (uint8_t i = 0; i < a.frames; i++) t += a.ms[i];
  return t ? t : 100;
}

uint8_t pmdFrameAt(const PmdAct &a, uint32_t t, bool loop) {
  uint32_t total = pmdActTotalMs(a);
  if (!loop && t >= total) return a.frames - 1;
  t %= total;
  uint8_t i = 0;
  while (t >= a.ms[i]) {
    t -= a.ms[i];
    i = (i + 1) % a.frames;
  }
  return i;
}

// dibuja una accion anclada por la base (centro-x, suelo) y devuelve su escala
// dibuja una accion de un PmdMon concreto (m); drawPmdAct usa el global pmd
void drawPmdActM(PmdMon &m, uint8_t actId, int cx, int groundY, uint32_t t, bool loop, bool sil, uint8_t maxS, bool flipX) {
  const PmdAct &a = m.acts[actId];
  if (!a.frames) return;
  uint8_t sBase = m.acts[PMD_IDLE].h ? 170 / m.acts[PMD_IDLE].h : 5;
  if (sBase < 2) sBase = 2;
  if (sBase > maxS) sBase = maxS;
  uint8_t s = sBase;
  while (s > 2 && a.h * s > 250) s--;  // acciones con frame grande (ataque)
  uint8_t fi = pmdFrameAt(a, t, loop);
  const uint8_t *fr = a.data + (uint32_t)fi * a.w * a.h;
  // anclar por los pies (a.base), no por el alto del lienzo: asi las acciones
  // con padding distinto (Hurt, Eat...) quedan todas a la misma altura de suelo
  int x0 = cx - a.w * s / 2, y0 = groundY - (a.base ? a.base : a.h) * s;
  for (int r = 0; r < a.h; r++) {
    const uint8_t *row = fr + r * a.w;
    for (int c = 0; c < a.w; c++) {
      uint8_t idx = row[c];
      if (idx == 0xFF) continue;
      gfx->fillRect(x0 + (flipX ? a.w - 1 - c : c) * s, y0 + r * s, s, s,
                    sil ? INK_K : m.pal[idx]);
    }
  }
}
void drawPmdAct(uint8_t actId, int cx, int groundY, uint32_t t, bool loop, bool sil, uint8_t maxS) {
  drawPmdActM(pmd, actId, cx, groundY, t, loop, sil, maxS);
}

// RPS uses a single scale for all actions of one species, determined by
// visible pixels rather than the often much larger transparent Attack canvas.
void cacheRpsBounds(PmdMon &m, RpsBounds *bounds, uint8_t &scale) {
  uint8_t maxW = 0, maxH = 0;
  for (uint8_t act : { PMD_WALKL, PMD_WALKR, PMD_IDLE,
                       PMD_ATTACK_L, PMD_ATTACK_R, PMD_HURT_L, PMD_HURT_R }) {
    const PmdAct &a = m.acts[act];
    bounds[act] = rpsVisibleBounds(a.data, a.w, a.h, a.frames);
    if (bounds[act].valid) {
      if (bounds[act].width() > maxW) maxW = bounds[act].width();
      uint8_t height = bounds[act].bottom - bounds[act].top + 1;
      if (height > maxH) maxH = height;
    }
  }
  scale = rpsConsistentScale(maxW, maxH);
}

void drawRpsAction(PmdMon &m, const RpsBounds *bounds, uint8_t scale, uint8_t act,
                   int cx, uint32_t t, bool loop, bool flip) {
  if (!m.has(act) || !bounds[act].valid) return;
  const PmdAct &a = m.acts[act];
  const RpsBounds &b = bounds[act];
  const uint8_t *frame = a.data + (uint32_t)pmdFrameAt(a, t, loop) * a.w * a.h;
  // Anchor the bottom of visible art at the same ground position every time.
  int x0 = cx - (b.left + b.right + 1) * scale / 2;
  int y0 = 296 - (b.bottom + 1) * scale;
  for (uint8_t row = 0; row < a.h; row++) for (uint8_t col = 0; col < a.w; col++) {
    uint8_t idx = frame[(uint32_t)row * a.w + col];
    if (idx == 0xFF) continue;
    int px = flip ? (b.left + b.right - col) : col;
    gfx->fillRect(x0 + px * scale, y0 + row * scale, scale, scale, m.pal[idx]);
  }
}

// elige el siguiente capricho del bicho cuando esta contento
void behNext() {
  uint32_t now = millis();
  beh.t0 = now;
  int r = random(100);
  uint8_t walkChance = (currentDayPhase() == 3) ? 10 : 35;
  if (r < walkChance && (pmd.has(PMD_WALKL) || pmd.has(PMD_WALKR))) {
    beh.mode = 1;  // paseo
    beh.targetX = 150 + random(176);
    beh.until = now + 15000;
  } else if (r < 60) {
    // gesto aleatorio entre los disponibles
    // (Hop fuera: salta demasiado alto; Sit fuera: mira hacia atras)
    static const uint8_t flair[] = { PMD_POSE, PMD_NOD, PMD_BREATH };
    uint8_t pick[3], n = 0;
    for (uint8_t f : flair)
      if (pmd.has(f)) pick[n++] = f;
    if (n) {
      beh.mode = 2;
      beh.act = pick[random(n)];
      beh.until = now + pmdActTotalMs(pmd.acts[beh.act]);
      return;
    }
    beh.mode = 0;
    beh.until = now + 2000 + random(3000);
  } else {
    beh.mode = 0;  // mirar al frente
    beh.until = now + 2000 + random(3000);
  }
}

void drawPetPMD() {
  uint32_t now = millis();

  if (pet.evolving()) {
    drawEvolveFX(now);
    return;
  }
  if (evoPmd.loaded) evoPmd.unload();  // termino la evolucion: libera la forma anterior

  PetMood m = pet.mood();
  uint8_t act;
  bool loop = true;
  if (m == MOOD_SLEEPING && pmd.has(PMD_SLEEP)) {
    act = PMD_SLEEP;
    beh.mode = 0;
  } else if (m == MOOD_EATING && pmd.has(PMD_EAT)) {
    act = PMD_EAT;
    beh.t0 = 0;
  } else if (m == MOOD_SAD && pmd.has(PMD_HURT)) {
    act = PMD_HURT;
  } else {
    // contento: el planificador decide (idle / paseo / gesto)
    if (deadlineReached(now, beh.until)) behNext();
    if (beh.mode == 1) {
      float d = beh.targetX - beh.x;
      if (fabsf(d) < 4) {
        behNext();
        act = PMD_IDLE;
      } else {
        beh.x += (d > 0 ? 3.0f : -3.0f);
        act = (d > 0) ? PMD_WALKR : PMD_WALKL;
      }
    } else {
      act = (beh.mode == 2) ? beh.act : PMD_IDLE;
      loop = false;
    }
    if (!pmd.has(act)) act = PMD_IDLE;
  }

  drawPmdAct(act, (int)beh.x, PET_GROUND, now - beh.t0, loop || act == PMD_IDLE, false, 5);

  if (pet.showHeart()) drawMap(SPR_HEART, 32, (int)beh.x + 50, PET_GROUND - 190, 2, false);
}

// sprite animado desde la SD: zoom entero por pixel, frames a su ritmo
void drawPetSD() {
  int s = mon.scale;
  int w = mon.w * s, h = mon.h * s;
  int x = CX - w / 2;
  int y = PET_CY - h / 2;

  bool sil = false;
  if (pet.evolving()) {
    sil = (millis() / 300) % 2;
  } else if (pet.mood() == MOOD_HAPPY && (millis() / 500) % 2) {
    y -= 6;  // saltito
  }

  uint16_t fm = mon.frameMs ? mon.frameMs : 100;
  uint16_t fi = pet.sleeping ? 0 : (millis() / fm) % mon.frames;
  const uint8_t *fr = mon.data + (uint32_t)fi * mon.w * mon.h;
  for (int r = 0; r < mon.h; r++) {
    const uint8_t *row = fr + r * mon.w;
    for (int c = 0; c < mon.w; c++) {
      uint8_t idx = row[c];
      if (idx == 0xFF) continue;
      gfx->fillRect(x + c * s, y + r * s, s, s, sil ? INK_K : mon.pal[idx]);
    }
  }

  // emotes en vez de expresiones (los sprites importados no tienen anclas)
  if (pet.showHeart()) drawMap(SPR_HEART, 32, x + w - 30, y - 50, 2, false);
}

// ojo cerrado: borra el ojo 3x4 y dibuja el parpado
void overlayEye(const Species &sp, int x, int y, int s, int col) {
  gfx->fillRect(x + col * s, y + sp.eyeRow * s, 3 * s, 4 * s, sp.bodyColor);
  gfx->fillRect(x + col * s, y + (sp.eyeRow + 2) * s, 3 * s, s, INK_K);
}

// borra la sonrisa base y pinta boca abierta (comer) o ceno (triste)
void overlayMouth(const Species &sp, int x, int y, int s, bool open) {
  int mc = sp.mouthCol, mr = sp.mouthRow;
  gfx->fillRect(x + (mc - 3) * s, y + mr * s, 7 * s, 2 * s, sp.bodyColor);
  if (open) {
    gfx->fillRect(x + (mc - 2) * s, y + mr * s, 5 * s, 2 * s, INK_K);
  } else {
    gfx->fillRect(x + (mc - 2) * s, y + mr * s, 5 * s, s, INK_K);
    gfx->fillRect(x + (mc - 3) * s, y + (mr + 1) * s, s, s, INK_K);
    gfx->fillRect(x + (mc + 3) * s, y + (mr + 1) * s, s, s, INK_K);
  }
}

void drawPoops() {
  for (int i = 0; i < pet.poops; i++) {
    drawMap(SPR_POOP, 32, 36 + i * 46, 244, 2, false);
  }
}

void drawBars() {
  drawBar(78, 318, T(S_BAR_FOOD), pet.fullness);
  drawBar(244, 318, T(S_BAR_JOY), pet.joy);
  drawBar(78, 346, T(S_BAR_ENE), pet.energy);
  drawBar(244, 346, T(S_BAR_HYG), pet.hygiene);
}

void drawBar(int x, int y, const char *label, uint8_t val) {
  gfx->setTextColor(inkColor());
  gfx->setTextSize(2);
  gfx->setCursor(x, y);
  gfx->print(label);
  int bx = x + 48, bw = 100, bh = 15;  // +48: deja sitio a etiquetas de 4 letras (EN)
  uint16_t fill = (val >= 50) ? UI_BAR_OK : (val >= 25) ? UI_BAR_WARN : UI_BAR_BAD;
  gfx->fillRoundRect(bx, y, bw, bh, 4, UI_TRACK);
  int fw = (bw - 4) * val / 100;
  if (fw > 0) gfx->fillRoundRect(bx + 2, y + 2, fw, bh - 4, 3, fill);
}

// Draw a native 48x48 icon; index 0 is transparent. Merge adjacent pixels
// of the same color to reduce display calls.
void drawButtonIcon48(const uint8_t (&pixels)[48][48], const uint16_t *palette, int x, int y) {
  for (int row = 0; row < 48; row++) {
    for (int col = 0; col < 48;) {
      uint8_t index = pixels[row][col];
      if (!index) { col++; continue; }
      int start = col++;
      while (col < 48 && pixels[row][col] == index) col++;
      gfx->fillRect(x + start, y + row, col - start, 1, palette[index]);
    }
  }
}

void drawButtons() {
  for (int i = 0; i < 4; i++) {
    bool off = pet.sleeping && i != 2;  // durmiendo solo funciona LUZ
    int bx = buttons[i].cx - BTN_HALF, by = buttons[i].cy - BTN_HALF;
    if (!pet.sleeping) gfx->fillRoundRect(bx, by, 2 * BTN_HALF, 2 * BTN_HALF, 14, UI_WHITE);
    gfx->drawRoundRect(bx, by, 2 * BTN_HALF, 2 * BTN_HALF, 14, inkColor());
    if (!off) {
      if (i == 0) drawButtonIcon48(ORAN_PIXELS, ORAN_PALETTE, buttons[i].cx - 24, buttons[i].cy - 24);
      else if (i == 1) drawButtonIcon48(POKEBALL_PIXELS, POKEBALL_PALETTE, buttons[i].cx - 24, buttons[i].cy - 24);
      else if (i == 2) drawButtonIcon48(SLEEP_PIXELS, SLEEP_PALETTE, buttons[i].cx - 24, buttons[i].cy - 24);
      else drawButtonIcon48(BATH_PIXELS, BATH_PALETTE, buttons[i].cx - 24, buttons[i].cy - 24);
    }
  }
}

const char *eggMsg() {
  switch (pet.eggCracks()) {
    case 0: return T(S_EGG_TOUCH);
    case 1: return T(S_EGG_MOVES);
    default: return T(S_EGG_ALMOST);
  }
}

const char *statusMsg() {
  if (pet.evolving()) return T(S_EVOLVING);
  if (bathUntil) return "Splish splash!";  // onomatopeya universal
  if (pet.sleeping) return "Zzz...";
  if (pet.eating()) return T(S_EATING);
  if (pet.showHeart()) return T(S_LIKES);
  if (pet.fullness < 25) return T(S_HUNGRY);
  if (pet.hygiene < 25) return T(S_NEEDS_BATH);
  if (pet.energy < 25) return T(S_EXHAUSTED);
  if (pet.joy < 25) return T(S_SAD);
  if (pet.weight > 60) return T(S_CHUBBY);
  if (pet.shiny && pet.ageMinutes < 15) return T(S_IS_SHINY);
  return T(S_HAPPY);
}

// dibuja un mapa de n x n pixeles escalado; silhouette=true lo pinta en tinta
void drawMap(const char *const *map, int n, int x, int y, int s, bool silhouette) {
  for (int r = 0; r < n; r++) {
    for (int c = 0; c < n; c++) {
      char ch = map[r][c];
      if (ch == '.') continue;
      gfx->fillRect(x + c * s, y + r * s, s, s, silhouette ? INK_K : spriteColor(ch));
    }
  }
}
