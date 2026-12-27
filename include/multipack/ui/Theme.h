/**
 * @file Theme.h
 * @brief Shared look of the HMI: colours, stylesheet, small widget helpers
 *
 * The stylesheet lives in resources/styles/hmi.qss. Colours used from code
 * (state texts, list highlights) are defined here so both stay in sync.
 */
#ifndef MULTIPACK_UI_THEME_H
#define MULTIPACK_UI_THEME_H

#include <QString>

class QApplication;
class QLabel;
class QMessageBox;
class QWidget;

namespace multipack {
namespace ui {
namespace Theme {

// Typeface, bundled in resources/fonts (weights 500, 600 and 700)
constexpr const char* FONT_FAMILY = "Barlow Semi Condensed";

// Type sizes in pixels of the 1280x720 design; the stylesheet uses the same five
constexpr int FONT_META = 17;
constexpr int FONT_SECONDARY = 20;
constexpr int FONT_TEXT = 23;
constexpr int FONT_VALUE = 28;
constexpr int FONT_ACTION = 34;

// Text
constexpr const char* TEXT = "#141b27";
constexpr const char* TEXT_MUTED = "#4f5b6d";
constexpr const char* TEXT_DISABLED = "#8f99a8";

// Surfaces
constexpr const char* BACKGROUND = "#e2e6ec";  ///< Page behind the panels
constexpr const char* SURFACE = "#ffffff";     ///< Panels and controls
constexpr const char* BORDER = "#d5dae2";      ///< Hairline between contents
constexpr const char* OUTLINE = "#9aa5b4";     ///< Edge of a control: "you can touch this"

// Brand and states. Green, amber and red follow the machine convention
// (go, attention, stop) and are never used as decoration.
constexpr const char* PRIMARY = "#1d2f5e";
constexpr const char* PRIMARY_TINT = "#e8edf7";  ///< Background of a selected row
constexpr const char* INFO = "#1f5fbf";
constexpr const char* SUCCESS = "#1e7d32";
constexpr const char* WARNING = "#b85c00";       ///< Attention as a text colour
constexpr const char* ATTENTION = "#f2b33d";     ///< Attention as a fill, with ATTENTION_TEXT on it
constexpr const char* ATTENTION_TEXT = "#2b1d00";
constexpr const char* DANGER = "#b3261e";
constexpr const char* HIGHLIGHT_ROW = "#ffe3a6";

/// Semantic state of a status text.
enum class Tone {
    Neutral,
    Info,
    Success,
    Warning,
    Danger
};

/// Colour (hex) for a status text of the given tone.
[[nodiscard]] QString toneColor(Tone tone);

/// The HMI stylesheet (resources/styles/hmi.qss); empty when the resource is missing.
/// Registers the bundled typeface the sheet asks for.
[[nodiscard]] QString styleSheet();

/// Application-wide look: Fusion style, the HMI palette and typeface. Call once at startup.
void applyApplicationLook(QApplication& app);

/// Apply the HMI stylesheet to a top-level window; dialogs parented to it inherit it.
void applyTo(QWidget* window);

/// Pick a stylesheet variant, e.g. setRole(button, "primary"). Repolishes the widget.
void setRole(QWidget* widget, const char* role);

/// Pick a size variant, e.g. setScale(button, "medium"). Repolishes the widget.
void setScale(QWidget* widget, const char* scale);

/// Mark a container as a card or as a dense admin area. Repolishes the widget.
void setCard(QWidget* widget);
void setCompact(QWidget* widget);

/// Colour a status label by tone without touching its font.
void setTone(QLabel* label, Tone tone);

/**
 * @brief Yes/no confirmation with German, touch-sized buttons
 * @return true when the operator chose "Ja"; "Nein" is the default
 */
[[nodiscard]] bool confirm(QMessageBox& box);
[[nodiscard]] bool confirm(QWidget* parent, const QString& title, const QString& text);

} // namespace Theme
} // namespace ui
} // namespace multipack

#endif // MULTIPACK_UI_THEME_H
