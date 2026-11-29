#include "met/metsololosescreen.h"

#include <vector>

#include "met/metbuttonlist.h"
#include "met/metfrontendstate.h"
#include "met/metglobalsettingssaverscreen.h"
#include "met/methelpscreen.h"
#include "met/metrenderer.h"
#include "met/metscreentitlescreen.h"
#include "met/metstrings.h"
#include "os/hxstr.h"
#ifdef RESONANCE_HOST
#include "met/metsolostatsscreen.h"

constexpr int kCommandBreakdown = 7;          // Circle, as MetCommandMap codes it
extern "C" const char *HostBattleTitle(void); // host/net/netgame.cpp: an online battle's result
#endif
#ifndef RESONANCE_HOST
#line 12
#endif

namespace {

// The screen name, the directory the container loads from, and the container name.
static const char *const kScreenName = "egb";
static const char *const kDirectory = "metagame/_Solo";
static const char *const kContainerName = "end_game_butts";

// The two buttons EnterAndShow() appends, in ring order, and their prompt keys.
static const char *const kRetryButtonObject = "egb_01.but";
static const char *const kLevelsButtonObject = "egb_02.but";
static const char *const kRetryPrompt = "egsl_again";
static const char *const kLevelsPrompt = "egsl_levels";

// Screens the class pushes and exits by registry key.
static const char *const kOwnScreenName = "MetSoloLoseScreen";
static const char *const kHelpScreen = "MetHelpScreen";
static const char *const kSoloStatsScreen = "MetSoloStatsScreen";
static const char *const kTitleScreen = "MetScreenTitleScreen";
static const char *const kLoadGameScreen = "MetLoadGameScreen";
static const char *const kSoloStagesScreen = "MetSoloStagesScreen";

// The caption key, and the help layout ShowButtons() selects.
static const char *const kCaptionKey = "solo_lose";
static const char *const kPromptLayout = "no_back_title";

// The empty literal the select path passes to clear the panel and the prompt.
static const char *const kNoName = "";

// Configuration codes the button prompts and the caption are read under.
constexpr int kPromptConfigCode = 0x258;
constexpr int kCaptionConfigCode = 0x269;

// The value both MetFrontEndState flags must hold for EnterAndShow() to save the settings first.
constexpr int kFrontEndFlagSet = 1;

// The retry button, which ShowButtons() selects and slot 36 tests for.
constexpr int kRetryButtonIndex = 0;

// The selection slot 36 leaves behind, which is none.
constexpr int kNoSelection = -1;

// The mExitChoice value the select command records.
constexpr int kSelectRequested = 2;

// The selection alternation the select path starts.
constexpr float kSelectAlternateInterval = 30.0f;
constexpr int kSelectAlternateCycles = 2;

// Slot 36 lets the renderer resolve the arena view rather than skipping it.
constexpr int kResolveArenaView = 0;

} // namespace

MetSoloLoseScreen::MetSoloLoseScreen(MetRenderer *pRenderer, int nPriority)
    : MetScreen(pRenderer, nPriority, HxStr(kScreenName), HxStr(kDirectory), HxStr(kContainerName)),
      mButtonList(new MetButtonList()) {
}

MetSoloLoseScreen::~MetSoloLoseScreen() {
    delete mButtonList;
}

MetSoloLoseScreen *MetSoloLoseScreen::New(MetRenderer *pRenderer, int nPriority) {
    return new MetSoloLoseScreen(pRenderer, nPriority);
}

void MetSoloLoseScreen::EnterAndShow() {
    mRenderer->SetActivePanel(this);
    SetShowing(0);
    mButtonList->Clear();

    HxStr retryLabel = MetConfigText(kMetStrEgslAgain, kPromptConfigCode, kRetryPrompt);
    mButtonList->Add(HxStr(kRetryButtonObject), retryLabel);

    HxStr levelsLabel = MetConfigText(kMetStrEgslLevels, kPromptConfigCode, kLevelsPrompt);
    mButtonList->Add(HxStr(kLevelsButtonObject), levelsLabel);

    mHelpKeys.clear();
    mHelpKeys.push_back(MetText(kMetStrHEgslAgain, kRetryPrompt));
    mHelpKeys.push_back(MetText(kMetStrHEgslLevels, kLevelsPrompt));

    if ((MetFrontEndState::shared()->mUsingMemcard == kFrontEndFlagSet) &&
        (MetFrontEndState::shared()->mSettingsDirty == kFrontEndFlagSet)) {
        MetFrontEndState::shared()->mSettingsDirty = 0;
        std::vector<HxStr> screens(1, HxStr());
        screens[0] = kOwnScreenName;
        MetGlobalSettingsSaverScreen::StartSave(screens);
        mActivatePending = 0;
    } else {
        ShowButtons();
    }
}

void MetSoloLoseScreen::HandleCommand(const MetScreenCommand *pCommand) {
    switch (pCommand->mCommand) {
    case kMetScreenCommandPrevious:
        mButtonList->SelectPrevious();
        MetHelpScreen::SetText(mHelpKeys[mButtonList->mSelected], mRenderer->mAnimationFrame);
        break;

    case kMetScreenCommandNext:
        mButtonList->SelectNext();
        MetHelpScreen::SetText(mHelpKeys[mButtonList->mSelected], mRenderer->mAnimationFrame);
        break;

    case kMetScreenCommandSelect:
        ActivateNamedPanel(HxStr(kNoName));
        mExitChoice = kSelectRequested;
        StartRepeatingSound(mRenderer->mAnimationFrame,
                            kSelectAlternateInterval,
                            mButtonList->mSelectedButton,
                            kSelectAlternateCycles);
        MetHelpScreen::SetText(HxStr(kNoName), mRenderer->mAnimationFrame);
        break;

#ifdef RESONANCE_HOST
    case kCommandBreakdown:
        MetSoloStatsScreen::HostToggleBreakdown();
        break;

#endif
#ifndef RESONANCE_HOST
#line 128
#endif
    default:
        break;
    }
}

void MetSoloLoseScreen::PlayLeaveSound([[maybe_unused]] int nSelector) {
}

void MetSoloLoseScreen::PlayCycleLeftSound([[maybe_unused]] int nSelector) {
}

void MetSoloLoseScreen::PlayCycleRightSound([[maybe_unused]] int nSelector) {
}

void MetSoloLoseScreen::OnRepeatingSoundFinished([[maybe_unused]] Rnd::Button *pButton) {
    ExitScreenByName(HxStr(kSoloStatsScreen));
    ExitScreenByName(HxStr(kTitleScreen));
    ExitScreenByName(HxStr(kHelpScreen));
    BeginExit();
}

void MetSoloLoseScreen::OnExitFinished() {
    if ((mButtonList->mSelected == kRetryButtonIndex) && (mExitChoice != 0)) {
        MetFrontEndState::shared()->mReturnScreen = HxStr(kOwnScreenName);
        PushNamedScreen(HxStr(kLoadGameScreen));
        ActivateNamedPanel(HxStr(kLoadGameScreen));
    } else {
        mRenderer->ResolveArenaView(kResolveArenaView);
        mRenderer->OnReturnFromGame();
        mRenderer->OnReturnToMenus();
        PushNamedScreen(HxStr(kSoloStagesScreen));
        ActivateNamedPanel(HxStr(kSoloStagesScreen));
    }
    mButtonList->SetSelected(kNoSelection);
}

void MetSoloLoseScreen::ShowButtons() {
    {
        HxStr caption = MetConfigText(kMetStrTSoloLose, kCaptionConfigCode, kCaptionKey);
        MetScreenTitleScreen::SetTitle(caption);
    }
#ifdef RESONANCE_HOST
    if (const char *pszBattle = HostBattleTitle()) {
        MetScreenTitleScreen::SetTitle(HxStr(pszBattle));
    }
#endif
#ifndef RESONANCE_HOST
#line 169
#endif
    MetHelpScreen::SelectPreset(MetText(kMetStrHNoBackTitle, kPromptLayout));
    PushNamedScreen(HxStr(kHelpScreen));
    PushNamedScreen(HxStr(kSoloStatsScreen));
    mRenderer->SetActivePanel(this);
    mButtonList->SetSelected(kRetryButtonIndex);
    MetHelpScreen::SetText(mHelpKeys[mButtonList->mSelected], mRenderer->mAnimationFrame);
    MetScreen::EnterAndShow();
}
