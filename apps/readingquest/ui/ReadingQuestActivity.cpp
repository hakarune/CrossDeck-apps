#include "ReadingQuestActivity.h"

#include <FreeInkUIGfxRenderer.h>
#include <Logging.h>

#include <algorithm>
#include <cstring>

#include "QuestText.h"
#include "deck.h"
#include "kit/QuestSdk.h"

#include "../Shelf.h"
#include "../ui/ToyboxFonts.h"
#include "QuestAvatar.h"
#include "QuestCampaign.h"
#include "QuestJourney.h"
#include "QuestMilestones.h"
#include "QuestRequests.h"
#include "kit/ExtraIcons.h"

namespace fui = freeink::ui;
void ReadingQuestActivity::showCampaign(questui::CampaignTab tab) {
  if (tab == questui::CampaignTab::Path && profile.campaign.phase == quest::BattlePhase::Story &&
      quest::lastPathInSaga(quest::chapter(profile)))
    tab = questui::CampaignTab::Encounter;
  atlasArrival = false;
  view = questui::View::Campaign;
  campaignTab = tab;
  introductionPage = 0;
  preview = -1;
  page = tab == questui::CampaignTab::Saga
             ? quest::book(profile) / questui::sagaPageSize(renderer.getScreenWidth() > renderer.getScreenHeight())
         : tab == questui::CampaignTab::Path
             ? int(quest::chapter(profile) % 10) / (renderer.getScreenWidth() > renderer.getScreenHeight() ? 4 : 5)
             : 0;
}
void ReadingQuestActivity::enterName() {
  navigation.clear();
  ready = false;
  requestUpdate();
  // Straight to the keyboard: the name screen is where it lands afterwards,
  // with the name filled in, a picture of the hero and the confirm button.
  editName();
}
void ReadingQuestActivity::editName() {
  char entered[64];
  const int32_t length = dsn_text_input(tr(STR_QUEST_NAME_TITLE), std::strlen(tr(STR_QUEST_NAME_TITLE)), entered,
                                        sizeof(entered) - 1);
  if (length >= 0) {
    entered[length] = 0;
    // typeName() keeps what a name may hold and stops at NAME_LIMIT characters.
    char typed[quest::NAME_BYTES]{};
    for (const char* ch = entered; *ch; ++ch)
      if (!quest::typeName(typed, *ch)) break;
    std::memcpy(nameDraft, typed, sizeof(nameDraft));
  }
  navigation.clear();
  pendingTouch.clear();
  ready = false;
  requestUpdate();
}

namespace {
constexpr questui::View SECTIONS[] = {questui::View::Hero, questui::View::Campaign, questui::View::Missions,
                                      questui::View::Gear, questui::View::Shop,     questui::View::Settings};
}  // namespace
void ReadingQuestActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  if (!assets.open(questassets::PATH, questassets::COUNT) ||
      !storyAssets.open(questassets::STORY_PATH, questassets::STORY_COUNT) ||
      !rewardAssets.open(questassets::REWARDS_PATH, questassets::REWARDS_COUNT) ||
      !enemyAssets.open(questassets::GUARDIANS_PATH, questassets::GUARDIANS_COUNT) ||
      !outfitAssets.open(questassets::BESTIARY_OUTFITS_PATH, questassets::BESTIARY_OUTFITS_COUNT) ||
      !celebrationAssets.open(questassets::CELEBRATIONS_PATH, questassets::CELEBRATIONS_COUNT)) {
    celebrationAssets.close();
    outfitAssets.close();
    enemyAssets.close();
    rewardAssets.close();
    storyAssets.close();
    assets.close();
    loading = false;
    requestUpdate();
    return;
  }
  today = questreading::today();
  summary.anchorDay = today;
  bool found = false;
  failed = !quest::load(profile, writable, storeWork, &found);
  if (!failed && (!found || profile.campaign.state == quest::AdventureState::Setup)) {
    creating = true;
    view = questui::View::Setup;
  }
  if (!failed && questreturn::pendingEnding(profile)) view = questui::View::Ending;
  repository.begin();
  loading = true;
  requestUpdate();
}
void ReadingQuestActivity::onExit() {
  rememberStoryPosition();
  savePendingChanges();
  readingClock.cancel();
  repository.close();
  celebrationAssets.close();
  outfitAssets.close();
  enemyAssets.close();
  rewardAssets.close();
  storyAssets.close();
  assets.close();
  Activity::onExit();
}
bool ReadingQuestActivity::commitDraft() {
  if (!historyComplete) {
    failed = true;
    return false;
  }
  quest::acknowledgeLevel(draft);
  draft.savedDay = uint32_t(std::clamp(today, 0, 84005));
  failed = !quest::save(draft, writable, storeWork);
  if (!failed) {
    profile = draft;
    profileDirty = false;
  }
  return !failed;
}
void ReadingQuestActivity::rememberStoryPosition() {
  if (!ready || view != questui::View::Book || loading || !historyComplete || selectedBook < 0 ||
      selectedBook >= int(quest::CAMPAIGN_BOOKS))
    return;
  auto& position = profile.sagaPositions[selectedBook];
  if (position == work.storyPosition) return;
  position = work.storyPosition;
  markProfileDirty();
}
void ReadingQuestActivity::markProfileDirty() {
  profileDirty = true;
  profileChangedAt = millis();
}
void ReadingQuestActivity::prepareForSleep() {
  rememberStoryPosition();
  savePendingChanges();
}
void ReadingQuestActivity::requestUpdate(bool immediate) {
  pendingTouch.invalidate();
  Activity::requestUpdate(immediate);
}
void ReadingQuestActivity::savePendingChanges() {
  if (!profileDirty || failed || !historyComplete || !writable) return;
  const auto previousNotice = storeWork.notice;
  draft = profile;
  if (!commitDraft() || previousNotice != storeWork.notice) {
    ready = false;
    requestUpdate();
  }
}
void ReadingQuestActivity::dismissReadingReport() {
  readingClock.cancel();
  const auto next = questreturn::nextPanel(returnPanel, readingReturn, profile);
  if (next != returnPanel) {
    returnPanel = next;
    readingClock.start(next == questreturn::Panel::Request);
    introductionPage = 0;
    navigation.clear();
    return;
  }
  const bool huntReport = returnPanel == questreturn::Panel::Request;
  const bool victory = readingReturn.victory;
  const bool advance = victory && profile.campaign.phase == quest::BattlePhase::Story;
  draft = profile;
  bool changed = false;
  if (huntReport) {
    switch (questreturn::finishHuntReport(draft, readingReturn, summary, today)) {
      case questreturn::HuntAcknowledgement::Rejected:
        denied = true;
        return;
      case questreturn::HuntAcknowledgement::Progress:
      case questreturn::HuntAcknowledgement::Reward:
        changed = true;
        break;
      case questreturn::HuntAcknowledgement::Unchanged:
        break;
    }
  }
  if (advance && !quest::advanceBattle(draft)) return;
  if ((changed || advance) && !commitDraft()) return;
  readingReturn = {};
  returnPanel = questreturn::Panel::Reading;
  returnToMenu();
  introductionPage = 0;
  navigation.clear();
}
void ReadingQuestActivity::returnToMenu() {
  view = questreturn::pendingEnding(profile)                    ? questui::View::Ending
         : questmilestone::pending(profile) >= 0                ? questui::View::Celebration
         : quest::nextOutfitOffer(profile) != quest::kGearCount ? questui::View::TryOut
                                                                : questui::View::Hero;
  navigation.clear();
}
void ReadingQuestActivity::dismissCelebration() {
  draft = profile;
  if (!questmilestone::acknowledge(draft) || !commitDraft()) return;
  returnToMenu();
}
void ReadingQuestActivity::leaveEnding(int reward) {
  const bool gifts = quest::visibleItem(reward) && quest::owns(profile, reward) && quest::hasWon(profile);
  if (writable && historyComplete && (!profile.endingSeen || (gifts && quest::isNewItem(profile, reward)))) {
    draft = profile;
    draft.endingSeen = true;
    if (gifts) quest::markItemSeen(draft, reward);
    if (!commitDraft()) return;
  }
  view = gifts ? questui::View::Gear : questui::View::Hero;
  category = gifts ? int(quest::slot(reward)) : int(quest::Slot::Body);
  page = 0;
  preview = gifts ? reward : -1;
  if (!gifts) returnToMenu();
  navigation.clear();
}
void ReadingQuestActivity::action(fui::ActionId event, int value) {
  using View = questui::View;
  if (!artReady()) {
    if (event == questui::Back) shelf::leave(renderer, mappedInput);
    return;
  }
  if (loading) return;
  const int previousMilestone = questmilestone::pending(profile);
  rememberStoryPosition();
  if (view == View::Setup && event != questui::Gender && event != questui::Start && event != questui::Back) return;
  if (view == View::Name && event != questui::NameKey && event != questui::ConfirmName && event != questui::Back)
    return;
  if (view == View::TryOut && event != questui::TryOutUse && event != questui::TryOutStore && event != questui::Back)
    return;
  if (view == View::Celebration && event != questui::MilestoneContinue && event != questui::Back) return;
  if (view == View::Ending && event != questui::EndingContinue && event != questui::Back) return;
  if (view == View::EndConfirm && event != questui::ConfirmEnd && event != questui::Restart && event != questui::Back)
    return;
  if (questui::isRequestConfirmation(view) && event != questui::ConfirmRequestChange && event != questui::KeepRequest &&
      event != questui::Back)
    return;
  if (view == View::PurchaseConfirm && event != questui::Back && event != questui::ConfirmPurchase) return;
  if (view == View::Experience && event != questui::Back) return;
  if (view == View::ReadingReturn && event != questui::DismissReadingReturn && event != questui::IntroductionPage &&
      event != questui::ShowHuntRewards && event != questui::Back)
    return;
  if (view == View::ReadingReturn && readingClock.playing() && event == questui::DismissReadingReturn) return;
  denied = false;
  switch (event) {
    case questui::ShowExperience:
      if (view != View::Hero) return;
      view = View::Experience;
      break;
    case questui::TryOutUse:
    case questui::TryOutStore:
      if (view != View::TryOut || !writable) return;
      draft = profile;
      if (!quest::finishOutfitOffer(draft, quest::nextOutfitOffer(draft), event == questui::TryOutUse)) return;
      if (event == questui::TryOutUse) quest::settleBattle(draft);
      if (commitDraft()) {
        view = View::Hero;
        navigation.clear();
      }
      break;
    case questui::MilestoneContinue:
      if (view != View::Celebration) return;
      dismissCelebration();
      break;
    case questui::OpenHuntCollection:
      requestListReturn = view == View::Hero ? View::Hero : View::Missions;
      view = View::Requests;
      requestFilter = questui::RequestFilter::Collection;
      page = 0;
      break;
    case questui::EndingContinue:
      if (view != View::Ending || value < 0 || value > 5) return;
      {
        static constexpr int GIFTS[] = {quest::kKingBody, quest::kKingBackground, quest::kKingPet,
                                        quest::kKingDecoration};
        leaveEnding(value == 0 ? -1 : GIFTS[value == 1 ? 0 : value - 2]);
      }
      break;
    case questui::DismissReadingReturn:
      if (view != View::ReadingReturn) return;
      dismissReadingReport();
      break;
    case questui::RecapContinue:
      if (view != View::Recap || work.page + 1 != work.pages) return;
      view = View::Hero;
      [[fallthrough]];
    case questui::ResumeJourney:
      if (view != View::Hero && !(view == View::AtlasPlace && atlasArrival)) return;
      showCampaign(quest::needsPrologue(profile)         ? questui::CampaignTab::Saga
                   : quest::needsEncounterStory(profile) ? questui::CampaignTab::Path
                                                         : questui::CampaignTab::Encounter);
      break;
    case questui::OpenView:
      if (value < int(View::Hero) || value > int(View::Requests) || value == int(view)) return;
      if (value == int(View::Atlas) && !profile.campaign.prologueSeen) return;
      infoReturn = view;
      view = View(value);
      atlasArrival = false;
      preview = -1;
      page = 0;
      if (view == View::Requests) {
        requestListReturn = infoReturn == View::Hero ? View::Hero : View::Missions;
        requestFilter = questui::RequestFilter::Available;
      }
      if (view == View::Atlas)
        page = quest::book(profile) / questui::atlasPageSize(renderer.getScreenWidth() > renderer.getScreenHeight());
      introductionPage = 0;
      if (view == View::Campaign) {
        showCampaign(quest::hasWon(profile) ? questui::CampaignTab::Saga : questui::CampaignTab::Path);
      }
      if (view == View::Lore) selectedEncounter = profile.campaign.encounter;
      break;
    case questui::Tab:
      if (value < 0 || value >= int(sizeof(SECTIONS) / sizeof(SECTIONS[0])) || view == SECTIONS[value]) return;
      view = SECTIONS[value];
      preview = -1;
      page = 0;
      if (view == View::Campaign) showCampaign(questui::CampaignTab::Path);
      break;
    case questui::Category:
      if (value < 0 || value >= quest::kCategoryCount || (category == value && preview < 0)) return;
      category = value;
      page = 0;
      preview = -1;
      break;
    case questui::InventoryView:
      if (view == (value ? View::Gear : View::Shop) && preview < 0) return;
      view = value ? View::Gear : View::Shop;
      page = 0;
      preview = -1;
      break;
    case questui::Page:
      if (preview >= 0) return;
      if (std::clamp(work.page + value, 0, work.pages - 1) == work.page) return;
      page = std::clamp(work.page + value, 0, work.pages - 1);
      break;
    case questui::Preview:
      if ((view != View::Gear && view != View::Shop) || !quest::availableItem(value)) return;
      if (writable && quest::isNewItem(profile, value)) {
        quest::markItemSeen(profile, value);
        markProfileDirty();
      }
      preview = value;
      break;
    case questui::InventoryFilterChange:
      if (view != View::Gear || preview >= 0 || value < 0 || value > int(questui::InventoryFilter::Favorites)) return;
      if (inventoryFilter == questui::InventoryFilter(value)) return;
      inventoryFilter = questui::InventoryFilter(value);
      page = 0;
      break;
    case questui::FavoriteItem:
      if (view != View::Gear || preview != value || !writable || !quest::owns(profile, value)) return;
      if (quest::toggleFavorite(profile, value)) markProfileDirty();
      break;
    case questui::KeepRequest:
      if (!questui::isRequestConfirmation(view)) return;
      [[fallthrough]];
    case questui::Back:
      if (view == View::PurchaseConfirm) {
        view = View::Shop;
        break;
      }
      if (preview >= 0) {
        preview = -1;
        break;
      }
      if ((view == View::Request || view == View::Thanks || view == View::Recap) && introductionPage > 0) {
        --introductionPage;
        break;
      }
      switch (view) {
        case View::TryOut:
        case View::Celebration:
          view = View::Hero;
          navigation.clear();
          break;
        case View::PurchaseConfirm:
          view = View::Shop;
          break;
        case View::HuntRewards:
          view = rewardsReturn;
          break;
        case View::RequestCancelConfirm:
        case View::RequestSwitchConfirm:
          view = View::Request;
          break;
        case View::StoryPages:
          view = storyReturn;
          break;
        case View::ReadingReturn:
          readingClock.cancel();
          readingReturn = {};
          returnPanel = questreturn::Panel::Reading;
          view = View::Hero;
          break;
        case View::Recap:
          view = View::Hero;
          break;
        case View::Request:
          if (infoReturn == View::Hero || profile.activeRequest == selectedRequest) {
            view = View::Hero;
            page = 0;
            break;
          }
          [[fallthrough]];
        case View::Thanks:
          if (view == View::Thanks || profile.activeRequest == selectedRequest) page = 0;
          view = View::Requests;
          break;
        case View::Requests:
          view = requestListReturn;
          break;
        case View::Atlas:
          showCampaign(questui::CampaignTab::Saga);
          break;
        case View::AtlasRegion:
          view = View::Atlas;
          page = selectedBook / questui::atlasPageSize(renderer.getScreenWidth() > renderer.getScreenHeight());
          break;
        case View::AtlasPlace:
          page = (selectedEncounter / 6 % 10) /
                 questui::atlasRegionPageSize(renderer.getScreenWidth() > renderer.getScreenHeight());
          view = View::AtlasRegion;
          break;
        case View::Hero:
        case View::Setup:
          shelf::leave(renderer, mappedInput);
          return;
        case View::Ending:
          leaveEnding(-1);
          if (view == View::Ending) view = View::Hero;
          break;
        case View::Name:
          view = creating ? View::Setup : View::Profile;
          break;
        case View::EndConfirm:
          view = View::Settings;
          break;
        case View::Profile:
        case View::ReadingData:
          view = View::Settings;
          break;
        case View::Info:
        case View::Plan:
          view = infoReturn == View::Gear || infoReturn == View::Shop || infoReturn == View::Campaign ? infoReturn
                                                                                                      : View::Settings;
          break;
        case View::Book:
          view = View::Campaign;
          campaignTab = questui::CampaignTab::Saga;
          break;
        case View::Lore:
          if (infoReturn == View::Recap) {
            view = View::Recap;
            introductionPage = 0;
            break;
          }
          view = View::Campaign;
          campaignTab = questui::CampaignTab::Path;
          break;
        case View::Experience:
        case View::Missions:
        case View::Gear:
        case View::Shop:
        case View::Settings:
        case View::Campaign:
          view = View::Hero;
          break;
      }
      break;
    case questui::Start:
      if (view != View::Setup || chosenGender < 0 || chosenGender > 1) return;
      view = View::Name;
      enterName();
      break;
    case questui::Rename:
      if (view != View::Profile) return;
      chosenGender = int(profile.gender);
      std::memcpy(nameDraft, profile.name, sizeof(nameDraft));
      view = View::Name;
      enterName();
      break;
    case questui::NameKey:
      if (view != View::Name) return;
      if (value == questui::NAME_EDIT) editName();
      return;
    case questui::ConfirmName:
      if (view != View::Name || !quest::finishName(nameDraft)) return;
      draft = profile;
      if (creating) {
        quest::restartAdventure(draft, summary, today);
        draft.gender = quest::Gender(chosenGender);
        draft.campaign.state = quest::AdventureState::Active;
      }
      std::memcpy(draft.name, nameDraft, sizeof(nameDraft));
      if (commitDraft()) {
        creating = false;
        view = View::Hero;
      }
      break;
    case questui::Gender:
      if (value < 0 || value > 1) return;
      if (view == View::Setup) {
        if (chosenGender == value) return;
        chosenGender = value;
        break;
      }
      if (view != View::Profile || int(profile.gender) == value) return;
      draft = profile;
      draft.gender = quest::Gender(value);
      commitDraft();
      break;
    case questui::ConfirmPurchase:
    case questui::Outfit:
      if (!quest::availableItem(value)) return;
      if (event == questui::ConfirmPurchase) {
        if (view != View::PurchaseConfirm || value != preview || quest::owns(profile, value) ||
            quest::storyExclusive(value))
          return;
      } else {
        if (view != View::Gear && view != View::Shop) return;
        if (!quest::owns(profile, value)) {
          if (view != View::Shop || !writable || quest::storyExclusive(value) || !quest::shopUnlocked(profile, value)) {
            denied = true;
            break;
          }
          preview = value;
          view = View::PurchaseConfirm;
          navigation.clear();
          break;
        }
      }
      draft = profile;
      if (!(quest::equipped(draft, value) && quest::slot(value) != quest::Slot::Body ? quest::removeItem(draft, value)
                                                                                     : quest::equip(draft, value))) {
        denied = true;
        break;
      }
      quest::settleBattle(draft);
      if (commitDraft()) {
        view = View::Hero;
        navigation.clear();
        category = int(quest::slot(value));
        page = 0;
        preview = -1;
      }
      break;
    case questui::Claim:
      if (view != View::Missions || value < 0 || value > int(quest::Mission::Weekly)) return;
      draft = profile;
      denied = !quest::claimMission(draft, summary, today, quest::Mission(value));
      if (!denied) commitDraft();
      break;
    case questui::RequestInfo:
      if ((view != View::Requests &&
           !(view == View::Hero && (value == profile.activeRequest || quest::hasWon(profile)))) ||
          !quest::validRequest(value) ||
          (!quest::requestUnlocked(profile, value) && !quest::requestClaimed(profile, value)))
        return;
      selectedRequest = value;
      if (view == View::Hero) requestListReturn = View::Hero;
      infoReturn = view;
      view = View::Request;
      introductionPage = 0;
      break;
    case questui::AcceptRequest:
    case questui::CollectRequest:
      if (view != View::Request || value != selectedRequest || work.page + 1 != work.pages) return;
      if (event == questui::AcceptRequest) {
        value = quest::replayHuntId(value);
        if (!quest::validRequest(value)) return;
        selectedRequest = value;
      }
      if (event == questui::AcceptRequest && quest::validRequest(profile.activeRequest)) {
        if (profile.activeRequest == value || !quest::requestUnlocked(profile, value)) return;
        if (quest::requestValue(profile, profile.activeRequest, &summary) >=
            quest::requestTarget(profile, profile.activeRequest)) {
          selectedRequest = profile.activeRequest;
          introductionPage = 0;
          break;
        }
        view = View::RequestSwitchConfirm;
        break;
      }
      draft = profile;
      denied = event == questui::AcceptRequest ? !quest::acceptRequest(draft, value)
                                               : !quest::collectRequest(draft, value, &summary, today);
      if (!denied && commitDraft()) {
        if (event == questui::CollectRequest) {
          requestFilter = questui::RequestFilter::Collection;
          returnToMenu();
        } else
          infoReturn = View::Hero;
        page = introductionPage = 0;
      }
      break;
    case questui::CancelRequest:
      if (view != View::Request || value != selectedRequest || profile.activeRequest != value) return;
      view = View::RequestCancelConfirm;
      break;
    case questui::ConfirmRequestChange:
      if ((view != View::RequestCancelConfirm && view != View::RequestSwitchConfirm) || value != selectedRequest)
        return;
      draft = profile;
      denied = view == View::RequestCancelConfirm ? !quest::cancelRequest(draft, selectedRequest, &summary)
                                                  : !quest::replaceRequest(draft, selectedRequest, &summary);
      if (!denied && commitDraft()) {
        view = profile.activeRequest == selectedRequest ? View::Request : View::Requests;
        if (view == View::Request) infoReturn = View::Hero;
        requestFilter = questui::RequestFilter::Available;
        page = introductionPage = 0;
      }
      break;
    case questui::ShowHuntRewards:
      if (view == View::ReadingReturn) {
        if (readingClock.playing() || returnPanel != questreturn::Panel::Request ||
            !quest::validRequest(readingReturn.requestId))
          return;
        selectedRequest = readingReturn.requestId;
      } else if (view != View::Request && view != View::Thanks)
        return;
      if (!quest::validRequest(selectedRequest) || quest::requestClaimed(profile, selectedRequest)) return;
      rewardsReturn = view;
      view = View::HuntRewards;
      break;
    case questui::ActiveRequest:
      if (view != View::Request || !quest::validRequest(profile.activeRequest)) return;
      selectedRequest = profile.activeRequest;
      introductionPage = 0;
      break;
    case questui::FilterRequests:
      if (view != View::Requests || value < 0 || value > int(questui::RequestFilter::Collection) ||
          value == int(requestFilter))
        return;
      requestFilter = questui::RequestFilter(value);
      page = 0;
      break;
    case questui::BackToRequests:
      if (view != View::Thanks && view != View::Request) return;
      if (view == View::Thanks || quest::validRequest(profile.activeRequest)) page = 0;
      view = View::Requests;
      introductionPage = 0;
      break;
    case questui::AtlasBook:
      if ((view != View::Atlas && view != View::AtlasPlace) || !profile.campaign.prologueSeen || value < 0 ||
          value > int(quest::book(profile)))
        return;
      selectedBook = value;
      page = 0;
      atlasArrival = false;
      view = View::AtlasRegion;
      introductionPage = 0;
      break;
    case questui::AtlasChapter:
      if (view != View::AtlasRegion || value < 0 || value >= int(quest::CAMPAIGN_CHAPTERS) ||
          !questjourney::canVisit(profile, value) || value / 10 != selectedBook)
        return;
      selectedEncounter = value * 6 + 5;
      atlasArrival = false;
      view = View::AtlasPlace;
      introductionPage = 0;
      break;
    case questui::RecallStory: {
      if (view != View::Recap) return;
      const auto context = questjourney::context(profile);
      if (context.prologue) {
        showCampaign(questui::CampaignTab::Saga);
        break;
      }
      selectedEncounter = questjourney::recallEncounter(context);
      infoReturn = View::Recap;
      view = View::Lore;
      introductionPage = 0;
      break;
    }
    case questui::CampaignSection:
      if (value < 0 || value > 2 || (view == View::Campaign && campaignTab == questui::CampaignTab(value))) return;
      showCampaign(questui::CampaignTab(value));
      break;
    case questui::StoryReward:
      if (view != View::Campaign || campaignTab != questui::CampaignTab::Encounter || (value != 0 && value != 1))
        return;
      draft = profile;
      if (quest::dismissStoryReward(draft, value == 1) && commitDraft()) introductionPage = 0;
      break;
    case questui::BattleReward:
      if (view != View::Campaign || campaignTab != questui::CampaignTab::Encounter) return;
      draft = profile;
      denied = !quest::collectBattleResult(draft);
      if (!denied) commitDraft();
      break;
    case questui::FinishPrologue:
      if (view != View::Campaign || work.page + 1 != work.pages) return;
      draft = profile;
      if (quest::acknowledgePrologue(draft)) {
        quest::normalizeBattles(draft);
        if (!commitDraft()) break;
        showCampaign(questui::CampaignTab::Path);
      }
      break;
    case questui::FinishSagaIntro:
      if (view != View::Campaign || !questui::showsSagaOpening(profile, campaignTab) || work.page + 1 != work.pages)
        return;
      draft = profile;
      if (quest::beginCampaign(draft) && commitDraft()) showCampaign(questui::CampaignTab::Path);
      break;
    case questui::BeginEncounter: {
      if (value != int(quest::battleAnchor(quest::chapter(profile))) || quest::needsPrologue(profile) ||
          quest::needsIntroduction(profile) || quest::chapter(profile) < quest::completedPaths(profile) ||
          profile.campaign.state != quest::AdventureState::Active)
        return;
      const bool path = view == View::Campaign && campaignTab == questui::CampaignTab::Path;
      const bool brief = view == View::Lore && infoReturn == View::Campaign && selectedEncounter == value &&
                         work.page + 1 == work.pages;
      if (!path && !brief) return;
      if (profile.campaign.phase != quest::BattlePhase::Reading ||
          (!quest::needsIntroduction(profile) && !quest::needsEncounterStory(profile) &&
           profile.campaign.encounter == unsigned(value))) {
        if (path) showCampaign(questui::CampaignTab::Encounter);
        break;
      }
      if (!brief) return;
      draft = profile;
      if (!quest::prepareBattle(draft)) return;
      if (commitDraft()) showCampaign(questui::CampaignTab::Encounter);
      break;
    }
    case questui::ReturnPath:
      if (view != View::Book && view != View::Lore) return;
      if (view == View::Lore && infoReturn == View::Recap) {
        view = View::Recap;
        introductionPage = 0;
        break;
      }
      showCampaign(questui::CampaignTab::Path);
      break;
    case questui::IntroductionPage:
      if ((view != View::Book && view != View::Lore && view != View::AtlasPlace && view != View::Request &&
           view != View::Thanks && view != View::Recap && view != View::ReadingReturn &&
           !(view == View::Campaign && questui::showsCampaignReader(profile, campaignTab))) ||
          (value != 1 && value != -1))
        return;
      if (std::clamp(work.page + value, 0, work.pages - 1) == work.page) return;
      introductionPage = std::clamp(work.page + value, 0, work.pages - 1);
      break;
    case questui::StoryPageOpen:
      if (view != View::Book && view != View::Lore && view != View::AtlasPlace &&
          !(view == View::Campaign && questui::showsCampaignReader(profile, campaignTab)))
        return;
      storyReturn = view;
      storyPageCount = work.pages;
      storyPageDraft = 0;
      introductionPage = work.page;
      view = View::StoryPages;
      break;
    case questui::StoryPageDigit:
      if (view != View::StoryPages || value < 0 || value > 9) return;
      if ((storyPageDraft == 0 && value == 0) || storyPageDraft > (storyPageCount - value) / 10 ||
          storyPageDraft * 10 + value > storyPageCount)
        return;
      storyPageDraft = storyPageDraft * 10 + value;
      break;
    case questui::StoryPageErase:
      if (view != View::StoryPages || storyPageDraft == 0) return;
      storyPageDraft /= 10;
      break;
    case questui::StoryPageApply:
      if (view != View::StoryPages || storyPageDraft < 1 || storyPageDraft > storyPageCount) return;
      introductionPage = storyPageDraft - 1;
      view = storyReturn;
      break;
    case questui::StoryContinue:
      if (view != View::Campaign || campaignTab != questui::CampaignTab::Encounter || work.page + 1 != work.pages)
        return;
      draft = profile;
      denied = !quest::advanceBattle(draft);
      if (!denied && commitDraft()) {
        const bool final = profile.campaign.phase == quest::BattlePhase::Complete;
        showCampaign(questui::CampaignTab::Path);
        if (final) {
          view = View::Ending;
        }
      }
      break;
    case questui::EndAdventure:
      if (view != View::Settings || !writable) return;
      view = View::EndConfirm;
      break;
    case questui::ConfirmEnd:
      if (view != View::EndConfirm) return;
      draft = profile;
      denied = !quest::finishAdventure(draft);
      if (!denied && commitDraft()) view = View::Ending;
      break;
    case questui::Restart:
      if (view != View::EndConfirm || !writable) return;
      draft = profile;
      quest::restartAdventure(draft, summary, today);
      if (commitDraft()) {
        creating = true;
        view = View::Setup;
        chosenGender = -1;
        nameDraft[0] = 0;
        category = 0;
        page = 0;
        preview = -1;
        campaignTab = questui::CampaignTab::Saga;
        introductionPage = 0;
      }
      break;
    case questui::SelectBook:
      if (view != View::Campaign || campaignTab != questui::CampaignTab::Saga || quest::needsPrologue(profile) ||
          value < 0 || value > int(quest::book(profile)))
        return;
      selectedBook = value;
      view = View::Book;
      introductionPage = -1;
      break;
    case questui::PlanMinutes:
      if (view != View::Plan || (value != 15 && value != 30 && value != 60)) return;
      dailyMinutes = value;
      break;
    case questui::EncounterInfo:
      if (view != View::Campaign || campaignTab != questui::CampaignTab::Path || quest::needsPrologue(profile) ||
          profile.campaign.state != quest::AdventureState::Active || quest::needsIntroduction(profile) ||
          profile.campaign.phase != quest::BattlePhase::Reading ||
          value != int(quest::battleAnchor(quest::chapter(profile))))
        return;
      selectedEncounter = value;
      infoReturn = View::Campaign;
      introductionPage = 0;
      view = View::Lore;
      break;
    case questui::Milestone:
    case questui::Read:
    case questui::LevelContinue:
      return;
    default:
      return;
  }
  if (!failed && previousMilestone < 0 && questmilestone::pending(profile) >= 0 && view != View::ReadingReturn &&
      !questreturn::pendingEnding(profile))
    view = View::Celebration;
  ready = false;
  requestUpdate();
}
void ReadingQuestActivity::loop() {
  if (!navigation.capture(mappedInput)) LOG_ERR("APP-NAV", "Navigation queue full");
  int touchedX = 0, touchedY = 0;
  if (mappedInput.wasScreenTapped(touchedX, touchedY)) pendingTouch.capture(touchedX, touchedY);
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock()) return;
  rememberStoryPosition();
  if (profileDirty && !failed && !navigation.hasPending() && !pendingTouch.hasPending() &&
      uint32_t(millis() - profileChangedAt) >= 1500)
    savePendingChanges();
  questnav::Input::Event nav{};
  const bool hasNavigation = ((!loading && ready) || navigation.backPending()) && navigation.pop(nav);
  if (hasNavigation) pendingTouch.clear();
  if (hasNavigation && nav.kind == questnav::Input::Kind::Back) {
    if (loading)
      shelf::leave(renderer, mappedInput);
    else
      action(questui::Back, 0);
    return;
  }
  if (loading) {
    for (int n = 0; n < 32; ++n) {
      const auto result = repository.next(record);
      if (result == questreading::ScanResult::Record) {
        summary.add(record);
        if (profile.campaign.initialized)
          firstDayTotal =
              std::min<uint64_t>(86400, firstDayTotal + quest::recordSecondsOnDay(record, profile.campaign.startedDay));
      }
      if (result == questreading::ScanResult::Finished) {
        loading = false;
        historyComplete = true;
        repository.close();
        if (!failed) {
          const bool firstDayRead = firstDayTotal > profile.campaign.startDaySeconds;
          draft = profile;
          quest::ReadingCredit credit;
          const bool changed = quest::syncCampaign(draft, summary, today, credit);
          const bool firstDayChanged =
              draft.campaign.state == quest::AdventureState::Active && firstDayRead && !draft.campaign.firstDayRead;
          draft.campaign.firstDayRead |= firstDayChanged;
          const bool collected =
              draft.campaign.phase == quest::BattlePhase::Victory && quest::collectBattleResult(draft);
          const bool acknowledged = quest::acknowledgeLevel(draft);
          if (!creating) readingReturn = questreturn::capture(profile, draft, credit);
          const bool requestChanged = !creating && questreturn::captureRequest(profile, draft, summary, readingReturn);
          draft.savedDay = uint32_t(std::clamp(today, 0, 84005));
          if (!creating && (changed || collected || acknowledged || firstDayChanged || requestChanged))
            failed = !quest::save(draft, writable, storeWork);
          if (!failed) {
            profile = draft;
            if (readingReturn.kind != questreturn::Kind::None || readingReturn.requestId >= 0) {
              returnPanel =
                  questreturn::huntOnly(readingReturn) ? questreturn::Panel::Request : questreturn::Panel::Reading;
              view = questui::View::ReadingReturn;
              navigation.clear();
              readingClock.start(returnPanel == questreturn::Panel::Request ||
                                 readingReturn.kind == questreturn::Kind::Combat);
            } else if (!creating)
              returnToMenu();
          }
        }
        requestUpdate();
        break;
      }
    }
    return;
  }
  if (!ready) return;
  if (artReady()) {
    if (view == questui::View::ReadingReturn && hasNavigation && nav.kind == questnav::Input::Kind::Confirm) {
      action(questui::DismissReadingReturn, 0);
      return;
    }
    if (view == questui::View::ReadingReturn && readingClock.advance(millis())) requestUpdate();
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Left || swipe == MappedInputManager::SwipeDir::Right) {
      turnPage(swipe == MappedInputManager::SwipeDir::Left ? 1 : -1);
      return;
    }
  }
  int x, y;
  if (!pendingTouch.take(x, y)) return;
  fui::InputSnapshot input;
  input.touchReleased = true;
  input.touchX = x;
  input.touchY = y;
  const auto event = interactions.route(input);
  action(event.action, event.value);
}
// A sideways swipe: the next page of a list or a story, or the next tab.
void ReadingQuestActivity::turnPage(const int direction) {
  using questui::View;
  if (preview >= 0) return;
  switch (view) {
    case View::Gear:
    case View::Shop:
    case View::Atlas:
    case View::AtlasRegion:
    case View::Requests:
      action(questui::Page, direction);
      return;
    case View::Book:
    case View::Lore:
    case View::AtlasPlace:
    case View::Request:
    case View::Thanks:
    case View::Recap:
      action(questui::IntroductionPage, direction);
      return;
    case View::Campaign:
      if (questui::showsCampaignReader(profile, campaignTab))
        action(questui::IntroductionPage, direction);
      else if (campaignTab == questui::CampaignTab::Encounter)
        action(questui::CampaignSection, direction > 0 ? 0 : 1);
      else
        action(questui::Page, direction);
      return;
    default:
      return;
  }
}
void ReadingQuestActivity::render(RenderLock&&) {
  renderer.clearScreen();
  fui::GfxRendererTarget target(renderer);
  target.setFont(0, toybox::kUiFontId);
  target.setFont(1, toybox::kUiFontId);
  target.setFont(questui::HUNT_LABEL_FONT, toybox::kUiFontId);
  target.setFont(3, toybox::kTileFontId);
  target.setFont(4, toybox::kTileFontId);
  target.setFont(questui::COIN_VALUE_FONT, toybox::kDisplayFontId);
  target.setFont(questui::NARRATIVE_FONT, toybox::kUiFontId);
  target.setFont(questsdk::HEADER_CLOCK_FONT, toybox::kUiFontId);
  const fui::InputSnapshot input{};
  questui::Model model;
  model.profile = &profile;
  model.summary = &summary;
  model.view = view;
  model.today = today;
  model.loading = loading;
  model.failed = failed;
  model.denied = denied;
  model.category = category;
  model.page = page;
  model.preview = preview;
  model.questPage = questPage;
  model.assets = &assets;
  model.storyAssets = &storyAssets;
  model.rewardAssets = &rewardAssets;
  model.outfitAssets = &outfitAssets;
  model.enemyAssets = &enemyAssets;
  model.chosenGender = chosenGender;
  model.nameDraft = nameDraft;
  model.creating = creating;
  model.writable = writable && historyComplete;
  model.campaignTab = campaignTab;
  model.selectedBook = selectedBook;
  model.selectedEncounter = selectedEncounter;
  model.dailyMinutes = dailyMinutes;
  model.introductionPage = introductionPage;
  model.storyPageCount = storyPageCount;
  model.storyPageDraft = storyPageDraft;
  model.selectedRequest = selectedRequest;
  model.requestFilter = requestFilter;
  model.inventoryFilter = inventoryFilter;
  model.storeNotice = storeWork.notice;
  model.atlasArrival = atlasArrival;
  model.recalling = view == questui::View::Lore && infoReturn == questui::View::Recap;
  model.readingReturn = &readingReturn;
  model.returnPanel = returnPanel;
  model.celebrationAssets = &celebrationAssets;
  model.attackPhase = readingClock.phase();
  const auto draw = [&](fui::DrawTarget& surface) {
    toybox::Frame frame(surface, target.deviceContext(), input, interactions);
    toybox::Screen screen(frame);
    questui::build(screen, model, work);
  };
  draw(target);
  if (!artReady()) {  // a pack that turned out damaged while it was drawn
    target.setClipRect(fui::makeRect(0, 0, renderer.getScreenWidth(), renderer.getScreenHeight()));
    renderer.clearScreen();
    draw(target);
  }
    ready = true;
  if (interactions.overflowed()) LOG_ERR("QUEST", "Interaction table overflowed");
  target.setClipRect(fui::makeRect(0, 0, renderer.getScreenWidth(), renderer.getScreenHeight()));
  if (view == questui::View::ReadingReturn)
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  else
    renderer.displayBuffer();
  pendingTouch.painted();
  if (view == questui::View::ReadingReturn) readingClock.painted(millis(), model.attackPhase);
}
