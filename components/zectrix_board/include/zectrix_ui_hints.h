#ifndef ZECTRIX_UI_HINTS_H_
#define ZECTRIX_UI_HINTS_H_

#include "sdkconfig.h"

// Footer / prompt strings for the demo UI.
//
// The two boards have different key sets, so every hint that names a key goes
// through this header instead of being spelled out at the call site:
//
//   NM-EPD-420-BW  USER (GPIO45) = next / hold 3 s = off
//                  BOOT (GPIO0)  = confirm / hold 1.5 s = back
//   RockBase Paper4  UP (GPIO45) = previous / hold 1.5 s = back
//                    DOWN (GPIO48) = next / hold 3 s = off
//                    AI (GPIO0)  = confirm (short and long press)
//
// All strings are drawn with the proportional TRMNL16 font at x = 8 on a
// 400 px wide panel, so they must stay below 392 px. tools/check_ui_hints.py
// measures them against the generated font widths.

// Drawn centred on the About page, so it may use the full 400 px panel
// width. Points at the repository this demo is published from.
#define ZECTRIX_ABOUT_URL "github.com/RockBase-lab/rockbase-paper4-demo"

#if defined(CONFIG_ZECTRIX_BOARD_ROCKBASE_PAPER4)

#define ZECTRIX_KEY_OK_NAME "AI"

#define ZECTRIX_ABOUT_TITLE "ROCKBASE PAPER4 SHOWCASE"
#define ZECTRIX_HINT_HOME "UP/DOWN Move  AI Select  Hold DOWN Off"
#define ZECTRIX_HINT_RUN "UP/DOWN Move  AI Run  Hold UP Back"
#define ZECTRIX_HINT_SELECT "UP/DOWN Move  AI Select  Hold UP Back"
#define ZECTRIX_HINT_SCENE_INFO "AI Return   Hold UP Back"
#define ZECTRIX_HINT_TEST_RUN "Follow Prompt  Hold UP Cancel  Hold DOWN Off"
#define ZECTRIX_HINT_ANY_KEY "Any Key Return   Hold DOWN Power Off"
#define ZECTRIX_HINT_HOLD_BACK "Hold UP Back   Hold DOWN Power Off"
#define ZECTRIX_HINT_PRESS_RUN "PRESS AI TO RUN THIS TEST"

#else  // CONFIG_ZECTRIX_BOARD_NM_EPD_420_BW

#define ZECTRIX_KEY_OK_NAME "OK"

#define ZECTRIX_ABOUT_TITLE "NM-EPD-420-BW SHOWCASE"
#define ZECTRIX_HINT_HOME "UP/DOWN Move  OK Select  Hold DOWN Off"
#define ZECTRIX_HINT_RUN "UP/DOWN Move  OK Run  Hold OK Back"
#define ZECTRIX_HINT_SELECT "UP/DOWN Move  OK Select  Hold OK Back"
#define ZECTRIX_HINT_SCENE_INFO "OK Return   Hold OK Back"
#define ZECTRIX_HINT_TEST_RUN "Follow Prompt  Hold OK Cancel  Hold DOWN Off"
#define ZECTRIX_HINT_ANY_KEY "Any Key Return   Hold DOWN Power Off"
#define ZECTRIX_HINT_HOLD_BACK "Hold OK Back   Hold DOWN Power Off"
#define ZECTRIX_HINT_PRESS_RUN "PRESS OK TO RUN THIS TEST"

#endif  // CONFIG_ZECTRIX_BOARD_ROCKBASE_PAPER4

#endif  // ZECTRIX_UI_HINTS_H_
