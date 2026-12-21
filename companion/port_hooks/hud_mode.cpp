// Thin game-thread per-element TGCConsole2 top-screen HUD hiding hook
// compiled inside sms_game (-std=gnu++03).
//
// Elements are hidden ONLY around TGCConsole2::perform's draw pass
// (eclipse_ds_hud_draw(this, 0) before drawConsole, eclipse_ds_hud_draw(this, 1)
// after). Every pane's original visibility and the FLUDD tank state flags are
// restored immediately after drawConsole() returns, so slide-in animations,
// audio cues, FLUDD dialogue boxes, subtitles, and pause menus remain intact.
#include "hud_mode.h"
#include "eclipse_ds/bridge_c.h"

#include <GC2D/BoundPane.hpp>
#include <GC2D/ExPane.hpp>
#include <GC2D/GCConsole2.hpp>
#include <JSystem/J2D/J2DPane.hpp>
#include <JSystem/J2D/J2DPicture.hpp>
#include <JSystem/J2D/J2DScreen.hpp>
#include <JSystem/JParticle/JPAEmitter.hpp>
#include <System/MarDirector.hpp>

namespace {

enum { kMaxSavedPanes = 64 };
J2DPane* s_savedPane[kMaxSavedPanes];
bool s_savedVisible[kMaxSavedPanes];
int s_savedCount = 0;
u8 s_savedTankAppearing = 0;
u8 s_savedTankUp = 0;
bool s_savedTank = false;

static uint8_t currentGameplayPhase() {
    TMarDirector* dir = gpMarDirector;
    if (!dir) {
        return ECLIPSE_DS_PHASE_LOADING;
    }
    if (dir->mState == TMarDirector::STATE_PAUSE_MENU ||
        dir->mState == TMarDirector::STATE_GUIDE ||
        dir->mState == TMarDirector::STATE_CARD_SAVE) {
        return ECLIPSE_DS_PHASE_PAUSE;
    }
    if (dir->mState == TMarDirector::STATE_UNK0 || dir->mState == TMarDirector::STATE_UNK1) {
        return ECLIPSE_DS_PHASE_LOADING;
    }
    if (dir->isDemoModeNow()) {
        return ECLIPSE_DS_PHASE_CUTSCENE;
    }
    return ECLIPSE_DS_PHASE_IN_STAGE;
}

static void hideForDraw(J2DPane* pane) {
    if (!pane || s_savedCount >= kMaxSavedPanes) {
        return;
    }
    s_savedPane[s_savedCount] = pane;
    s_savedVisible[s_savedCount] = pane->isVisible();
    ++s_savedCount;
    pane->hide();
}

static void hideForDraw(TExPane* pane) {
    if (pane) {
        hideForDraw(pane->getPane());
    }
}

static void hideForDraw(TBoundPane* pane) {
    if (pane) {
        hideForDraw(pane->getPane());
    }
}

static void updateSparkleEmitter(JPABaseEmitter* emitter, bool hidden) {
    if (!emitter) {
        return;
    }
    if (hidden) {
        emitter->stopDrawParticle();
    } else {
        emitter->playDrawParticle();
    }
}

static void beforeDraw(TGCConsole2* c) {
    s_savedCount = 0;
    s_savedTank = false;

    const unsigned mask = eclipse_ds_hud_hidden();

    // Keep counter sparkle emitters synchronized whether hidden or visible so
    // switching back to Classic Top or pausing immediately restores sparkles.
    updateSparkleEmitter(c->unk124, (mask & ECLIPSE_DS_HUD_COINS) != 0u);
    updateSparkleEmitter(c->unk144, (mask & ECLIPSE_DS_HUD_SHINES) != 0u);
    updateSparkleEmitter(c->unk164, (mask & ECLIPSE_DS_HUD_BLUE_COINS) != 0u);

    if (mask == 0u) {
        return;
    }

    if (mask & ECLIPSE_DS_HUD_COINS) {
        hideForDraw(c->unk108);
    }
    if (mask & ECLIPSE_DS_HUD_SHINES) {
        hideForDraw(c->unk140);
    }
    if (mask & ECLIPSE_DS_HUD_BLUE_COINS) {
        hideForDraw(c->unk160);
    }
    if (mask & ECLIPSE_DS_HUD_HEALTH) {
        hideForDraw(c->unk1C4);
    }
    if (mask & ECLIPSE_DS_HUD_LIVES) {
        hideForDraw(c->unk3A8);
    }
    if (mask & ECLIPSE_DS_HUD_RED_COINS) {
        hideForDraw(c->unk428);
    }
    if (mask & ECLIPSE_DS_HUD_WATER) {
        hideForDraw(c->unk2F8);
        hideForDraw(c->unk26C);
        hideForDraw(c->unk270);
        hideForDraw(c->unk29C);
        for (int i = 0; i < 4; ++i) {
            hideForDraw(c->unk278[i]);
            hideForDraw(c->unk28C[i]);
            hideForDraw(c->unk314[i]);
        }
        hideForDraw(c->unk324);
        hideForDraw(c->unk328);
        hideForDraw(c->unk32C);

        // Eclipse Shadow Mario Magic Brush card ('sm_0' in game_6/standard_1.blo).
        if (c->unkB0) {
            hideForDraw(c->unkB0->search('sm_0'));
        }

        // Prevent drawWaterBack() from painting the FLUDD gauge backdrop during this draw only.
        s_savedTankAppearing = c->unk45;
        s_savedTankUp = c->unk46;
        s_savedTank = true;
        c->unk45 = 0;
        c->unk46 = 0;
    }
}

static void afterDraw(TGCConsole2* c) {
    for (int i = s_savedCount - 1; i >= 0; --i) {
        if (s_savedVisible[i]) {
            s_savedPane[i]->show();
        } else {
            s_savedPane[i]->hide();
        }
    }
    s_savedCount = 0;
    if (s_savedTank) {
        c->unk45 = s_savedTankAppearing;
        c->unk46 = s_savedTankUp;
        s_savedTank = false;
    }
}

}  // namespace

extern "C" unsigned eclipse_ds_hud_hidden(void) {
    return static_cast<unsigned>(eclipse_ds_get_top_hud_hidden_mask(currentGameplayPhase()));
}

extern "C" void eclipse_ds_hud_draw(void* console, int after) {
    TGCConsole2* c = static_cast<TGCConsole2*>(console);
    if (!c) {
        return;
    }
    if (after) {
        afterDraw(c);
    } else {
        beforeDraw(c);
    }
}
