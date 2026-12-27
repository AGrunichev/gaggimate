#include "DF54CalcPlugin.h"

#include <Arduino.h>
#include <Preferences.h>
#include <cmath>
#include <cstdio>
#include <display/core/Controller.h>

#ifndef GAGGIMATE_HEADLESS
#include <display/ui/default/eez/screens.h>
#include <display/ui/default/eez/ui.h>
#endif

DF54CalcPlugin DF54Calc;

constexpr DF54CalcPlugin::Preset DF54CalcPlugin::PRESETS[DF54CalcPlugin::PRESET_COUNT];

namespace {
constexpr const char *PREFS_NAMESPACE = "df54calc";
constexpr const char *KEY_MICRONS = "microns";
constexpr const char *KEY_ZERO = "zero";
constexpr unsigned long SAVE_DEBOUNCE_MS = 1000;
} // namespace

void DF54CalcPlugin::setup(Controller *ctrl, PluginManager *) {
    controller = ctrl;
    registered = true;
    loadSettings();
}

void DF54CalcPlugin::loop() {
    if (dirtySave && millis() - lastChangeMs >= SAVE_DEBOUNCE_MS) {
        saveSettings();
        dirtySave = false;
    }
}

bool DF54CalcPlugin::isActive() const {
    if (!registered || controller == nullptr) {
        return false;
    }
    return !controller->getSettings().isSmartGrindActive();
}

float DF54CalcPlugin::calculateDialSetting() const {
    return zeroOffset + (static_cast<float>(targetMicrons) / MICRONS_PER_MARK);
}

const char *DF54CalcPlugin::brewZoneForMicrons(int microns) {
    if (microns < 120)
        return "Turkish";
    if (microns <= 300)
        return "Espresso";
    if (microns <= 460)
        return "Moka / AeroPress";
    if (microns <= 680)
        return "Pour-Over / V60";
    return "French Press / Coarse";
}

void DF54CalcPlugin::loadSettings() {
    Preferences prefs;
    if (!prefs.begin(PREFS_NAMESPACE, true)) {
        return;
    }
    const int savedMicrons = prefs.getInt(KEY_MICRONS, DEFAULT_MICRONS);
    const float savedZero = prefs.getFloat(KEY_ZERO, 0.0f);
    prefs.end();

    if (savedMicrons >= MIN_MICRONS && savedMicrons <= MAX_MICRONS) {
        targetMicrons = savedMicrons;
    }
    if (!std::isnan(savedZero) && savedZero >= MIN_ZERO_OFFSET && savedZero <= MAX_ZERO_OFFSET) {
        zeroOffset = savedZero;
    }
}

void DF54CalcPlugin::saveSettings() {
    Preferences prefs;
    if (!prefs.begin(PREFS_NAMESPACE, false)) {
        return;
    }
    prefs.putInt(KEY_MICRONS, targetMicrons);
    prefs.putFloat(KEY_ZERO, zeroOffset);
    prefs.end();
}

void DF54CalcPlugin::markDirtySave() {
    dirtySave = true;
    lastChangeMs = millis();
}

void DF54CalcPlugin::adjustMicrons(int delta) { setMicrons(targetMicrons + delta); }

void DF54CalcPlugin::setMicrons(int microns) {
    if (microns < MIN_MICRONS)
        microns = MIN_MICRONS;
    if (microns > MAX_MICRONS)
        microns = MAX_MICRONS;
    if (microns == targetMicrons)
        return;
    targetMicrons = microns;
    markDirtySave();
#ifndef GAGGIMATE_HEADLESS
    updateLabels();
    applyColors();
#endif
}

void DF54CalcPlugin::adjustZeroOffset(float delta) {
    float next = std::round((zeroOffset + delta) * 2.0f) / 2.0f;
    if (next < MIN_ZERO_OFFSET)
        next = MIN_ZERO_OFFSET;
    if (next > MAX_ZERO_OFFSET)
        next = MAX_ZERO_OFFSET;
    if (std::fabs(next - zeroOffset) < 0.01f)
        return;
    zeroOffset = next;
    markDirtySave();
#ifndef GAGGIMATE_HEADLESS
    updateLabels();
#endif
}

#ifndef GAGGIMATE_HEADLESS

static lv_obj_t *createStyledButton(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, const char *text, const lv_font_t *font,
                                    lv_coord_t radius) {
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_size(btn, w, h);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_SCROLL_WITH_ARROW);
    lv_obj_set_style_radius(btn, radius, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(btn, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_center(lbl);
    return btn;
}

void DF54CalcPlugin::clearWidgetRefs() {
    root = nullptr;
    titleLabel = nullptr;
    dialLabel = nullptr;
    zoneLabel = nullptr;
    micronLabel = nullptr;
    micronMinusBtn = nullptr;
    micronPlusBtn = nullptr;
    for (int i = 0; i < PRESET_COUNT; ++i) {
        presetBtns[i] = nullptr;
    }
    zeroMinusBtn = nullptr;
    zeroPlusBtn = nullptr;
    zeroLabel = nullptr;
}

void DF54CalcPlugin::onRootDeleteCb(lv_event_t *e) {
    auto *self = static_cast<DF54CalcPlugin *>(lv_event_get_user_data(e));
    if (self != nullptr) {
        self->clearWidgetRefs();
    }
}

void DF54CalcPlugin::onMicronMinusCb(lv_event_t *e) {
    auto *self = static_cast<DF54CalcPlugin *>(lv_event_get_user_data(e));
    if (self == nullptr)
        return;
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_SHORT_CLICKED) {
        self->adjustMicrons(-STEP_TAP_UM);
    } else if (code == LV_EVENT_LONG_PRESSED || code == LV_EVENT_LONG_PRESSED_REPEAT) {
        self->adjustMicrons(-STEP_HOLD_UM);
    }
}

void DF54CalcPlugin::onMicronPlusCb(lv_event_t *e) {
    auto *self = static_cast<DF54CalcPlugin *>(lv_event_get_user_data(e));
    if (self == nullptr)
        return;
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_SHORT_CLICKED) {
        self->adjustMicrons(STEP_TAP_UM);
    } else if (code == LV_EVENT_LONG_PRESSED || code == LV_EVENT_LONG_PRESSED_REPEAT) {
        self->adjustMicrons(STEP_HOLD_UM);
    }
}

void DF54CalcPlugin::onPresetCb(lv_event_t *e) {
    auto *self = static_cast<DF54CalcPlugin *>(lv_event_get_user_data(e));
    if (self == nullptr)
        return;
    lv_obj_t *target = lv_event_get_target(e);
    for (int i = 0; i < PRESET_COUNT; ++i) {
        if (self->presetBtns[i] == target) {
            self->setMicrons(PRESETS[i].microns);
            break;
        }
    }
}

void DF54CalcPlugin::onZeroMinusCb(lv_event_t *e) {
    auto *self = static_cast<DF54CalcPlugin *>(lv_event_get_user_data(e));
    if (self != nullptr) {
        self->adjustZeroOffset(-ZERO_STEP);
    }
}

void DF54CalcPlugin::onZeroPlusCb(lv_event_t *e) {
    auto *self = static_cast<DF54CalcPlugin *>(lv_event_get_user_data(e));
    if (self != nullptr) {
        self->adjustZeroOffset(ZERO_STEP);
    }
}

void DF54CalcPlugin::attachToGrindScreen() {
    if (!isActive() || objects.grind_screen == nullptr) {
        return;
    }
    if (root != nullptr && lv_obj_get_parent(root) == objects.grind_screen) {
        updateLabels();
        applyColors();
        return;
    }

    // Hide EEZ's SmartGrind inner container (child 1) while preserving the outer dial ring (child 0).
    if (lv_obj_get_child_cnt(objects.grind_screen) > 1) {
        lv_obj_t *smartGrindPanel = lv_obj_get_child(objects.grind_screen, 1);
        if (smartGrindPanel != nullptr && smartGrindPanel != objects.grind_dials) {
            lv_obj_add_flag(smartGrindPanel, LV_OBJ_FLAG_HIDDEN);
        }
    }

    root = lv_obj_create(objects.grind_screen);
    lv_obj_set_size(root, 340, 340);
    lv_obj_align(root, LV_ALIGN_CENTER, 0, 8);
    lv_obj_set_style_bg_opa(root, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(root, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(root, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(root, onRootDeleteCb, LV_EVENT_DELETE, this);

    // Title
    titleLabel = lv_label_create(root);
    lv_label_set_text(titleLabel, "DF54 Grind");
    lv_obj_set_style_text_font(titleLabel, &lv_font_montserrat_20, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(titleLabel, LV_ALIGN_CENTER, 0, -132);

    // Big DF54 dial readout
    dialLabel = lv_label_create(root);
    lv_obj_set_style_text_font(dialLabel, &lv_font_montserrat_34, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(dialLabel, LV_ALIGN_CENTER, 0, -82);

    // Brew zone subtitle
    zoneLabel = lv_label_create(root);
    lv_obj_set_style_text_font(zoneLabel, &lv_font_montserrat_14, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(zoneLabel, LV_ALIGN_CENTER, 0, -48);

    // Micron input row: [ - ]  200 um  [ + ]
    micronMinusBtn = createStyledButton(root, 58, 48, "-", &lv_font_montserrat_24, 14);
    lv_obj_align(micronMinusBtn, LV_ALIGN_CENTER, -104, 2);
    lv_obj_add_event_cb(micronMinusBtn, onMicronMinusCb, LV_EVENT_SHORT_CLICKED, this);
    lv_obj_add_event_cb(micronMinusBtn, onMicronMinusCb, LV_EVENT_LONG_PRESSED, this);
    lv_obj_add_event_cb(micronMinusBtn, onMicronMinusCb, LV_EVENT_LONG_PRESSED_REPEAT, this);

    micronLabel = lv_label_create(root);
    lv_obj_set_style_text_font(micronLabel, &lv_font_montserrat_24, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_align(micronLabel, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(micronLabel, LV_ALIGN_CENTER, 0, 2);

    micronPlusBtn = createStyledButton(root, 58, 48, "+", &lv_font_montserrat_24, 14);
    lv_obj_align(micronPlusBtn, LV_ALIGN_CENTER, 104, 2);
    lv_obj_add_event_cb(micronPlusBtn, onMicronPlusCb, LV_EVENT_SHORT_CLICKED, this);
    lv_obj_add_event_cb(micronPlusBtn, onMicronPlusCb, LV_EVENT_LONG_PRESSED, this);
    lv_obj_add_event_cb(micronPlusBtn, onMicronPlusCb, LV_EVENT_LONG_PRESSED_REPEAT, this);

    // Quick brew-method presets row
    lv_obj_t *presetRow = lv_obj_create(root);
    lv_obj_set_size(presetRow, 286, 44);
    lv_obj_align(presetRow, LV_ALIGN_CENTER, 0, 62);
    lv_obj_set_style_bg_opa(presetRow, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(presetRow, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(presetRow, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(presetRow, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_left(presetRow, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(presetRow, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_layout(presetRow, LV_LAYOUT_FLEX, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_flex_flow(presetRow, LV_FLEX_FLOW_ROW, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_flex_main_place(presetRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_flex_cross_place(presetRow, LV_FLEX_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(presetRow, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < PRESET_COUNT; ++i) {
        presetBtns[i] = createStyledButton(presetRow, 64, 36, PRESETS[i].label, &lv_font_montserrat_14, 10);
        lv_obj_add_event_cb(presetBtns[i], onPresetCb, LV_EVENT_CLICKED, this);
    }

    // True Zero calibration row: [ - ]  Zero: +0.0  [ + ]
    zeroMinusBtn = createStyledButton(root, 38, 32, "-", &lv_font_montserrat_18, 10);
    lv_obj_align(zeroMinusBtn, LV_ALIGN_CENTER, -82, 114);
    lv_obj_add_event_cb(zeroMinusBtn, onZeroMinusCb, LV_EVENT_CLICKED, this);

    zeroLabel = lv_label_create(root);
    lv_obj_set_style_text_font(zeroLabel, &lv_font_montserrat_16, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(zeroLabel, LV_ALIGN_CENTER, 0, 114);

    zeroPlusBtn = createStyledButton(root, 38, 32, "+", &lv_font_montserrat_18, 10);
    lv_obj_align(zeroPlusBtn, LV_ALIGN_CENTER, 82, 114);
    lv_obj_add_event_cb(zeroPlusBtn, onZeroPlusCb, LV_EVENT_CLICKED, this);

    updateLabels();
    applyColors();
}

void DF54CalcPlugin::refreshTheme() {
    if (root != nullptr) {
        applyColors();
    }
}

void DF54CalcPlugin::updateLabels() {
    if (root == nullptr) {
        return;
    }

    char buf[32];
    const float dial = calculateDialSetting();
    snprintf(buf, sizeof(buf), "%.1f", dial);
    lv_label_set_text(dialLabel, buf);

    snprintf(buf, sizeof(buf), "%s  (%.2f um/mk)", brewZoneForMicrons(targetMicrons), MICRONS_PER_MARK);
    lv_label_set_text(zoneLabel, buf);

    snprintf(buf, sizeof(buf), "%d um", targetMicrons);
    lv_label_set_text(micronLabel, buf);

    snprintf(buf, sizeof(buf), "Zero: %+.1f", zeroOffset);
    lv_label_set_text(zeroLabel, buf);
}

void DF54CalcPlugin::applyColors() {
    if (root == nullptr) {
        return;
    }
    const int theme = eez_flow_get_selected_theme_index();
    const lv_color_t fg = lv_color_hex(theme_colors[theme][0]);
    const lv_color_t bg = lv_color_hex(theme_colors[theme][1]);
    const lv_color_t accent = lv_color_hex(theme_colors[theme][2]);
    const lv_color_t muted = lv_color_hex(theme_colors[theme][3]);
    const lv_color_t surface = lv_color_hex(theme_colors[theme][9]);

    lv_obj_set_style_text_color(titleLabel, fg, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(dialLabel, accent, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(zoneLabel, muted, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(micronLabel, fg, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(zeroLabel, muted, LV_PART_MAIN | LV_STATE_DEFAULT);

    auto styleBtn = [&](lv_obj_t *btn, bool highlighted) {
        if (btn == nullptr)
            return;
        lv_obj_set_style_bg_color(btn, highlighted ? fg : surface, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(btn, highlighted ? fg : muted, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_border_opa(btn, highlighted ? LV_OPA_COVER : LV_OPA_60, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_t *lbl = lv_obj_get_child(btn, 0);
        if (lbl != nullptr) {
            lv_obj_set_style_text_color(lbl, highlighted ? bg : fg, LV_PART_MAIN | LV_STATE_DEFAULT);
        }
    };

    styleBtn(micronMinusBtn, false);
    styleBtn(micronPlusBtn, false);
    styleBtn(zeroMinusBtn, false);
    styleBtn(zeroPlusBtn, false);

    for (int i = 0; i < PRESET_COUNT; ++i) {
        styleBtn(presetBtns[i], targetMicrons == PRESETS[i].microns);
    }
}

#endif // GAGGIMATE_HEADLESS
