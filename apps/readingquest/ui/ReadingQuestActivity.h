#pragma once
#include "../../activities/Activity.h"
#include "QuestPendingTouch.h"
#include "QuestReading.h"
#include "QuestScreens.h"
#include "QuestText.h"
#include "kit/SectionNavigation.h"
class ReadingQuestActivity final : public Activity {
 public:
  ReadingQuestActivity(GfxRenderer& r, MappedInputManager& i) : Activity("ReadingQuest", r, i) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void prepareForSleep() override;
  void requestUpdate(bool immediate = false) override;
  void render(RenderLock&&) override;
  bool skipLoopDelay() override { return loading; }

 private:
  questnav::Input navigation;
  questinput::PendingTouch pendingTouch;
  questsd::Pack assets, storyAssets, rewardAssets, enemyAssets, outfitAssets, celebrationAssets;
  quest::Profile profile, draft;
  quest::StoreWork storeWork;
  questreading::Summary summary;
  questreading::Repository repository;
  questreading::Record record;
  uint64_t firstDayTotal = 0;
  questui::Work work;
  toybox::Interactions interactions;
  questui::View view = questui::View::Hero, infoReturn = questui::View::Hero;
  questui::View requestListReturn = questui::View::Missions;
  questui::View rewardsReturn = questui::View::Request;
  int today = 0, category = 0, page = 0, preview = -1, questPage = 0, chosenGender = -1;
  int selectedBook = 0, dailyMinutes = 30;
  int selectedEncounter = 0;
  int introductionPage = 0;
  int storyPageCount = 1, storyPageDraft = 0;
  questui::View storyReturn = questui::View::Book;
  bool profileDirty = false;
  uint32_t profileChangedAt = 0;
  int selectedRequest = -1;
  questui::RequestFilter requestFilter = questui::RequestFilter::Available;
  questui::InventoryFilter inventoryFilter = questui::InventoryFilter::Recent;
  bool atlasArrival = false;
  questui::CampaignTab campaignTab = questui::CampaignTab::Saga;
  questreturn::Report readingReturn;
  questreturn::Clock readingClock;
  questreturn::Panel returnPanel = questreturn::Panel::Reading;
  char nameDraft[quest::NAME_BYTES]{};
  bool creating = false;
  bool loading = true, failed = false, denied = false, ready = false, writable = true, historyComplete = false;
  void action(freeink::ui::ActionId, int);
  bool commitDraft();
  void enterName();
  void showCampaign(questui::CampaignTab);
  bool artReady() const {
    return assets.ready() && storyAssets.ready() && rewardAssets.ready() && enemyAssets.ready() &&
           outfitAssets.ready() && celebrationAssets.ready();
  }
  // Opens the reader's keyboard for the hero's name.
  void editName();
  void turnPage(int direction);
  void leaveEnding(int reward);
  void dismissReadingReport();
  void returnToMenu();
  void dismissCelebration();
  void rememberStoryPosition();
  void savePendingChanges();
  void markProfileDirty();
};
