#pragma once

// Screens, header band and shapes. From CrossRetro. GPL-3.0-or-later.

#include <FreeInkApp.h>
#include <FreeInkUI.h>
#include <FreeInkUIIcon.h>
#include <Icon.h>

#include "../../../lib/GfxRenderer/RevealedInteractions.h"
#include "ToyboxText.h"
#include "ToyboxTokens.h"

namespace toybox {

constexpr size_t kMaxInteractions = 24;

using Interactions = paintclock::RevealedInteractions<kMaxInteractions>;

namespace detail {
struct OwnedDevice {
  freeink::ui::DeviceContext ownedDevice;
};

struct BuildMark {
  explicit BuildMark(Interactions& interactions) { interactions.beginBuild(); }
};
}  // namespace detail

class Frame : private detail::BuildMark, private detail::OwnedDevice, public freeink::ui::Frame<kMaxInteractions> {
 public:
  Frame(freeink::ui::DrawTarget& target, const freeink::ui::DeviceContext& device,
        const freeink::ui::InputSnapshot& input, Interactions& interactions,
        freeink::ui::AssetResolver* assets = nullptr)
      : detail::BuildMark(interactions),
        detail::OwnedDevice{device},
        freeink::ui::Frame<kMaxInteractions>(target, OwnedDevice::ownedDevice, input, interactions, assets) {}
};

class Screen : public freeink::ui::Screen<kMaxInteractions> {
 public:
  explicit Screen(freeink::ui::Frame<kMaxInteractions>& frame)
      : freeink::ui::Screen<kMaxInteractions>(frame, themeTokens()) {}

  Screen(freeink::ui::Frame<kMaxInteractions>& frame, const freeink::ui::ThemeTokens& theme)
      : freeink::ui::Screen<kMaxInteractions>(frame, theme) {}

  Screen(freeink::ui::Frame<kMaxInteractions>&, freeink::ui::ThemeTokens&&) = delete;
};

inline void absoluteChrome(Screen& screen) { screen.setContentMarginAbsolute(freeink::ui::Insets{}); }

inline int16_t headerTitleWidth(Screen& screen, const freeink::ui::Rect& band, const freeink::ui::HeaderProps& props) {
  namespace fui = freeink::ui;
  const int16_t sidePad = props.sidePadding < 0 ? 6 : props.sidePadding;
  int16_t width = static_cast<int16_t>(band.width - sidePad * 2);
  if (props.leftReserve > 0) width = static_cast<int16_t>(width - props.leftReserve);
  if (props.rightReserve > 0) width = static_cast<int16_t>(width - props.rightReserve);

  const fui::BitmapRef leading =
      props.leadingIcon ? props.leadingIcon : fui::resolveBitmap(screen.frame().assets(), props.leadingIconAsset);
  if (leading && props.leadingAction != fui::NO_ACTION && !props.centered) {
    const int16_t btn = props.leadingSize > 0 ? props.leadingSize : static_cast<int16_t>(band.height - 8);
    const fui::StyleSet face = props.leadingStyles.unset() ? fui::defaultButtonStyles() : props.leadingStyles;
    const bool drawn = face.normal.background.kind != fui::PaintKind::None ||
                       (face.normal.borderWidth > 0 && face.normal.border.kind != fui::PaintKind::None);
    const int16_t iconEnd = drawn ? static_cast<int16_t>(props.leadingInset + btn)
                                  : static_cast<int16_t>(props.leadingInset + (btn + leading.width) / 2);
    const int16_t inset = static_cast<int16_t>(iconEnd + 6 - sidePad);
    if (inset > 0) width = static_cast<int16_t>(width - inset);
  }

  const fui::BitmapRef trailing =
      props.trailingIcon ? props.trailingIcon : fui::resolveBitmap(screen.frame().assets(), props.trailingIconAsset);
  if ((props.trailingLabel != nullptr || trailing) && props.trailingAction != fui::NO_ACTION) {
    int16_t buttonW = static_cast<int16_t>(band.height - 8);
    if (props.trailingLabel != nullptr) {
      const fui::Size label =
          screen.target().measureText(props.trailingText.font, props.trailingLabel, props.trailingText);
      buttonW = static_cast<int16_t>(label.width + 20 + (trailing ? trailing.width + 4 : 0));
    }
    if (!props.centered) width = static_cast<int16_t>(width - buttonW - 8);
  }

  if (props.rightLabel != nullptr) {
    const fui::Size label = screen.target().measureText(props.subtitleText.font, props.rightLabel, props.subtitleText);
    const int16_t used = static_cast<int16_t>(label.width + 6);
    width = static_cast<int16_t>(width - (props.centered ? used * 2 : used));
  }
  return width > 0 ? width : 0;
}

inline constexpr uint8_t kHeaderBackBits[] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xE7, 0xFF, 0xFF, 0xFF, 0xC7, 0xFF, 0xFF, 0xFF,
    0x8F, 0xFF, 0xFF, 0xFF, 0x1F, 0xFF, 0xFF, 0xFE, 0x3F, 0xFF, 0xFF, 0xFC, 0x7F, 0xFF, 0xFF, 0xF8, 0xFF, 0xFF, 0xFF,
    0xF1, 0xFF, 0xFF, 0xFF, 0xE3, 0xFF, 0xFF, 0xFF, 0xE3, 0xFF, 0xFF, 0xFF, 0xF1, 0xFF, 0xFF, 0xFF, 0xF8, 0xFF, 0xFF,
    0xFF, 0xFC, 0x7F, 0xFF, 0xFF, 0xFE, 0x3F, 0xFF, 0xFF, 0xFF, 0x1F, 0xFF, 0xFF, 0xFF, 0x8F, 0xFF, 0xFF, 0xFF, 0xC7,
    0xFF, 0xFF, 0xFF, 0xE7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
};
inline const freeink::Icon& headerBackIcon() {
  static const freeink::Icon icon = {32, 32, 16, kHeaderBackBits};
  return icon;
}
inline void setHeaderBack(freeink::ui::HeaderProps& header);

inline freeink::ui::HeaderProps bandFitted(Screen& screen, const freeink::ui::HeaderProps& props,
                                           const bool chevron = true) {
  namespace fui = freeink::ui;
  fui::HeaderProps fitted = props;
  if (chevron && !fitted.leadingIcon && !fitted.leadingIconAsset && fitted.leadingAction == fui::NO_ACTION &&
      !fitted.centered) {
    setHeaderBack(fitted);
  }
  if (fui::textStyleUnset(fitted.titleText)) {
    fitted.titleText = screen.theme().titleText;
    fitted.titleText.align = screen.theme().headerTitleAlign;
  }
  if (fui::textStyleUnset(fitted.subtitleText)) fitted.subtitleText = screen.theme().smallText;
  if (fui::textStyleUnset(fitted.trailingText)) fitted.trailingText = screen.theme().bodyText;
  if (fitted.sidePadding < 0) fitted.sidePadding = screen.theme().headerSidePadding;
  fitted.leadingInset = freeink::ui::kHeaderTrailingInset;
  return fitted;
}

constexpr freeink::ui::ActionId kHeaderBack = 0xFB00;

inline void setHeaderBack(freeink::ui::HeaderProps& header) {
  namespace fui = freeink::ui;
  fui::StyleSet back;
  back.explicitlySet = true;
  back.normal.background = fui::Paint::solid(fui::Color::Black);
  back.normal.foreground = fui::Paint::solid(fui::Color::White);
  back.normal.border = fui::Paint::solid(fui::Color::White);
  back.normal.borderWidth = kHairline;
  back.selected = back.normal;
  back.focused = back.normal;
  back.active = back.normal;
  header.leadingIcon = fui::bitmapFromIcon(headerBackIcon());
  header.leadingAction = kHeaderBack;
  header.leadingStyles = back;
  header.leadingRadius = kPillRadius / 2;
}

inline void headerBand(Screen& screen, const freeink::ui::HeaderProps& props, const bool chevron = true) {
  namespace fui = freeink::ui;
  absoluteChrome(screen);
  const fui::Rect band = screen.takeTop(screen.theme().headerHeight, kBandRuleGap + kRule);
  const int16_t safeTop = screen.frame().safeRect().y;
  const int16_t inkTop = band.y > safeTop ? band.y : safeTop;
  const fui::StyleSet& styles = props.styles.unset() ? screen.theme().popup : props.styles;
  screen.target().fill(fui::makeRect(0, 0, screen.device().screen().width, band.bottom()),
                       styles.resolve(fui::StateNormal).background);
  screen.target().fill(
      fui::makeRect(0, static_cast<int16_t>(band.bottom() + kBandRuleGap), screen.device().screen().width, kRule),
      fui::Paint::solid(fui::Color::Black));

  const fui::Rect ink = fui::makeRect(band.x, inkTop, band.width, static_cast<int16_t>(band.bottom() - inkTop));

  fui::HeaderProps fitted = bandFitted(screen, props, chevron);
  const fui::TextStyle asked = fitted.titleText;
  std::string title =
      fittedTitle(screen.target(), fitted.title, headerTitleWidth(screen, ink, fitted), fitted.titleText);
  if (fui::textStyleUnset(fitted.titleText) && !fui::textStyleUnset(asked)) {
    fitted.titleText = asked;
    title = fitLines(screen.target(), props.title, headerTitleWidth(screen, ink, fitted), 1, fitted.titleText);
  }
  if (fitted.title != nullptr) fitted.title = title.c_str();

  fui::Rect titleRect = ink;
  if (fitted.title != nullptr) {
    const int16_t lineHeight = screen.target().lineHeight(fitted.titleText.font);
    const CutMetrics* cut = cutForLineHeight(lineHeight);
    if (cut != nullptr && lineHeight > ink.height) {
      const int16_t wantedCapTop = static_cast<int16_t>(band.y + (band.height - cut->inkHeight) / 2);
      const int16_t capTopNow = static_cast<int16_t>(ink.y + (cut->ascender - cut->inkHeight));
      titleRect.y = static_cast<int16_t>(ink.y - (capTopNow - wantedCapTop));
      titleRect.height = static_cast<int16_t>(ink.height + (capTopNow - wantedCapTop));
    }
  }

  fui::HeaderLayout layout;
  if (fitted.layoutOut == nullptr) fitted.layoutOut = &layout;
  screen.header(fitted, titleRect);
}

inline freeink::ui::Rect headerBandRect(Screen& screen) {
  return freeink::ui::makeRect(0, 0, screen.device().screen().width, screen.theme().headerHeight);
}

inline freeink::ui::Rect headerInkRect(Screen& screen) {
  const freeink::ui::Rect band = headerBandRect(screen);
  const int16_t top = band.y > screen.frame().safeRect().y ? band.y : screen.frame().safeRect().y;
  return freeink::ui::makeRect(band.x, top, band.width, static_cast<int16_t>(band.bottom() - top));
}

inline freeink::ui::Rect headerLabelRect(Screen& screen, const int16_t margin) {
  const freeink::ui::Rect ink = headerInkRect(screen);
  const int16_t half = static_cast<int16_t>(ink.width / 2);
  return freeink::ui::makeRect(static_cast<int16_t>(ink.x + half), ink.y,
                               static_cast<int16_t>(ink.width - half - margin), ink.height);
}

inline int16_t bandTitleWidth(Screen& screen, const freeink::ui::HeaderProps& props) {
  return headerTitleWidth(screen, headerInkRect(screen), bandFitted(screen, props));
}

inline int16_t bandCenterY(Screen& screen, const int16_t elementH) {
  const int16_t visibleTop = screen.frame().safeRect().y;
  const int16_t bandH = screen.theme().headerHeight;
  return static_cast<int16_t>(visibleTop + (bandH - visibleTop - elementH) / 2);
}

inline void headerRule(Screen& screen) { (void)screen; }

constexpr int16_t kIconSize = 32;

inline bool listRowRect(Screen& screen, const freeink::ui::Rect& band, const int index, const int topIndex,
                        freeink::ui::Rect& out) {
  const int16_t rowHeight = screen.theme().rowHeight;
  const int16_t rowGap = screen.theme().listRowGap;
  const int row = index - topIndex;
  if (row < 0) return false;
  const int16_t rowY = static_cast<int16_t>(band.y + row * (rowHeight + rowGap));
  if (rowY + rowHeight > band.y + band.height) return false;
  out = freeink::ui::makeRect(band.x, rowY, band.width, rowHeight);
  return true;
}

inline void iconAtRowRight(Screen& screen, const freeink::ui::Rect& band, const int index, const int topIndex,
                           const freeink::Icon& icon, const bool selected) {
  namespace fui = freeink::ui;
  fui::Rect row;
  if (!listRowRect(screen, band, index, topIndex, row)) return;
  const fui::Rect where =
      fui::makeRect(static_cast<int16_t>(row.x + row.width - kIconSize - kGutter * 2),
                    static_cast<int16_t>(row.y + (row.height - kIconSize) / 2), kIconSize, kIconSize);
  screen.target().bitmap(where, fui::bitmapFromIcon(icon), fui::BitmapMode::Contain,
                         fui::Paint::solid(selected ? fui::Color::White : fui::Color::Black));
}

inline void disc(Screen& screen, const int16_t cx, const int16_t cy, const int16_t r, const freeink::ui::Paint& paint) {
  namespace fui = freeink::ui;
  for (int16_t dy = static_cast<int16_t>(-r); dy <= r; ++dy) {
    int16_t half = 0;
    while ((half + 1) * (half + 1) + dy * dy <= r * r) ++half;
    if (half <= 0) continue;
    screen.target().fill(fui::makeRect(static_cast<int16_t>(cx - half), static_cast<int16_t>(cy + dy),
                                       static_cast<int16_t>(half * 2), 1),
                         paint);
  }
}

inline void disc(Screen& screen, const int16_t cx, const int16_t cy, const int16_t r, const freeink::ui::Color colour) {
  disc(screen, cx, cy, r, freeink::ui::Paint::solid(colour));
}

inline void ring(Screen& screen, const int16_t cx, const int16_t cy, const int16_t r, const int16_t weight,
                 const freeink::ui::Color edge, const freeink::ui::Color fill) {
  disc(screen, cx, cy, r, edge);
  disc(screen, cx, cy, static_cast<int16_t>(r - weight), fill);
}

inline void bracket(Screen& screen, const freeink::ui::Rect& box, const int16_t arm, const int16_t weight) {
  namespace fui = freeink::ui;
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const int16_t right = static_cast<int16_t>(box.x + box.width - arm);
  const int16_t bottom = static_cast<int16_t>(box.y + box.height - weight);
  const int16_t far = static_cast<int16_t>(box.x + box.width - weight);
  const int16_t low = static_cast<int16_t>(box.y + box.height - arm);
  screen.target().fill(fui::makeRect(box.x, box.y, arm, weight), ink);
  screen.target().fill(fui::makeRect(right, box.y, arm, weight), ink);
  screen.target().fill(fui::makeRect(box.x, bottom, arm, weight), ink);
  screen.target().fill(fui::makeRect(right, bottom, arm, weight), ink);
  screen.target().fill(fui::makeRect(box.x, box.y, weight, arm), ink);
  screen.target().fill(fui::makeRect(far, box.y, weight, arm), ink);
  screen.target().fill(fui::makeRect(box.x, low, weight, arm), ink);
  screen.target().fill(fui::makeRect(far, low, weight, arm), ink);
}

}  // namespace toybox
