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

namespace {
constexpr const char *PREFS_NAMESPACE = "df54calc";
constexpr const char *KEY_MICRONS = "microns";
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

float DF54CalcPlugin::micronsToDial(int microns) {
    const float dial = (static_cast<float>(microns) - MIN_OUTPUT_MICRONS) / MICRONS_PER_DIAL_STEP;
    return dial < MIN_DIAL_SETTING ? MIN_DIAL_SETTING : dial;
}

float DF54CalcPlugin::calculateDialSetting() const { return micronsToDial(targetMicrons); }

void DF54CalcPlugin::loadSettings() {
    Preferences prefs;
    if (!prefs.begin(PREFS_NAMESPACE, true)) {
        return;
    }
    const int savedMicrons = prefs.getInt(KEY_MICRONS, DEFAULT_MICRONS);
    prefs.end();

    if (savedMicrons >= MIN_MICRONS && savedMicrons <= MAX_MICRONS) {
        targetMicrons = ((savedMicrons + STEP_MICRONS / 2) / STEP_MICRONS) * STEP_MICRONS;
    }
}

void DF54CalcPlugin::saveSettings() {
    Preferences prefs;
    if (!prefs.begin(PREFS_NAMESPACE, false)) {
        return;
    }
    prefs.putInt(KEY_MICRONS, targetMicrons);
    prefs.end();
}

void DF54CalcPlugin::markDirtySave() {
    dirtySave = true;
    lastChangeMs = millis();
}

void DF54CalcPlugin::adjustMicrons(int delta) { setMicrons(targetMicrons + delta, false); }

void DF54CalcPlugin::setMicrons(int microns, bool fromSlider) {
    microns = ((microns + STEP_MICRONS / 2) / STEP_MICRONS) * STEP_MICRONS;
    if (microns < MIN_MICRONS)
        microns = MIN_MICRONS;
    if (microns > MAX_MICRONS)
        microns = MAX_MICRONS;
    if (microns == targetMicrons)
        return;
    targetMicrons = microns;
    markDirtySave();
#ifndef GAGGIMATE_HEADLESS
    updateLabels(!fromSlider);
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
    micronLabel = nullptr;
    micronMinusBtn = nullptr;
    micronPlusBtn = nullptr;
    micronSlider = nullptr;
}

void DF54CalcPlugin::onRootDeleteCb(lv_event_t *e) {
    auto *self = static_cast<DF54CalcPlugin *>(lv_event_get_user_data(e));
    if (self != nullptr) {
        self->clearWidgetRefs();
    }
}

void DF54CalcPlugin::onSliderChangedCb(lv_event_t *e) {
    auto *self = static_cast<DF54CalcPlugin *>(lv_event_get_user_data(e));
    if (self == nullptr)
        return;
    lv_obj_t *slider = lv_event_get_target(e);
    const int stepVal = static_cast<int>(lv_slider_get_value(slider));
    self->setMicrons(stepVal * STEP_MICRONS, true);
}

void DF54CalcPlugin::onMicronMinusCb(lv_event_t *e) {
    auto *self = static_cast<DF54CalcPlugin *>(lv_event_get_user_data(e));
    if (self == nullptr)
        return;
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_SHORT_CLICKED) {
        self->adjustMicrons(-STEP_MICRONS);
    } else if (code == LV_EVENT_LONG_PRESSED || code == LV_EVENT_LONG_PRESSED_REPEAT) {
        self->adjustMicrons(-STEP_HOLD_MICRONS);
    }
}

void DF54CalcPlugin::onMicronPlusCb(lv_event_t *e) {
    auto *self = static_cast<DF54CalcPlugin *>(lv_event_get_user_data(e));
    if (self == nullptr)
        return;
    const lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_SHORT_CLICKED) {
        self->adjustMicrons(STEP_MICRONS);
    } else if (code == LV_EVENT_LONG_PRESSED || code == LV_EVENT_LONG_PRESSED_REPEAT) {
        self->adjustMicrons(STEP_HOLD_MICRONS);
    }
}

void DF54CalcPlugin::attachToGrindScreen() {
    if (!isActive() || objects.grind_screen == nullptr) {
        return;
    }
    if (root != nullptr && lv_obj_get_parent(root) == objects.grind_screen) {
        updateLabels(false);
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
    lv_obj_set_style_text_font(titleLabel, &lv_font_montserrat_24, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(titleLabel, LV_ALIGN_CENTER, 0, -114);

    // Large DF54 dial readout
    dialLabel = lv_label_create(root);
    lv_obj_set_style_text_font(dialLabel, &lv_font_montserrat_34, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(dialLabel, LV_ALIGN_CENTER, 0, -54);

    // Large micron adjustment row: [ - ]   250 um   [ + ]
    micronMinusBtn = createStyledButton(root, 68, 56, "-", &lv_font_montserrat_34, 16);
    lv_obj_align(micronMinusBtn, LV_ALIGN_CENTER, -112, 14);
    lv_obj_add_event_cb(micronMinusBtn, onMicronMinusCb, LV_EVENT_SHORT_CLICKED, this);
    lv_obj_add_event_cb(micronMinusBtn, onMicronMinusCb, LV_EVENT_LONG_PRESSED, this);
    lv_obj_add_event_cb(micronMinusBtn, onMicronMinusCb, LV_EVENT_LONG_PRESSED_REPEAT, this);

    micronLabel = lv_label_create(root);
    lv_obj_set_style_text_font(micronLabel, &lv_font_montserrat_24, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_align(micronLabel, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align(micronLabel, LV_ALIGN_CENTER, 0, 14);

    micronPlusBtn = createStyledButton(root, 68, 56, "+", &lv_font_montserrat_34, 16);
    lv_obj_align(micronPlusBtn, LV_ALIGN_CENTER, 112, 14);
    lv_obj_add_event_cb(micronPlusBtn, onMicronPlusCb, LV_EVENT_SHORT_CLICKED, this);
    lv_obj_add_event_cb(micronPlusBtn, onMicronPlusCb, LV_EVENT_LONG_PRESSED, this);
    lv_obj_add_event_cb(micronPlusBtn, onMicronPlusCb, LV_EVENT_LONG_PRESSED_REPEAT, this);

    // Large 10 um-step slider (range 11..90 -> 110..900 um)
    micronSlider = lv_slider_create(root);
    lv_obj_set_size(micronSlider, 256, 20);
    lv_obj_align(micronSlider, LV_ALIGN_CENTER, 0, 86);
    lv_slider_set_range(micronSlider, MIN_MICRONS / STEP_MICRONS, MAX_MICRONS / STEP_MICRONS);
    lv_obj_set_ext_click_area(micronSlider, 20);
    lv_obj_set_style_radius(micronSlider, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(micronSlider, LV_RADIUS_CIRCLE, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(micronSlider, LV_RADIUS_CIRCLE, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(micronSlider, 10, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(micronSlider, 3, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_add_event_cb(micronSlider, onSliderChangedCb, LV_EVENT_VALUE_CHANGED, this);

    updateLabels(false);
    applyColors();
}

void DF54CalcPlugin::refreshTheme() {
    if (root != nullptr) {
        applyColors();
    }
}

void DF54CalcPlugin::updateLabels(bool animateSlider) {
    if (root == nullptr) {
        return;
    }

    char buf[32];
    const float roundedTenths = std::round(calculateDialSetting() * 10.0f) / 10.0f;
    if (std::fabs(roundedTenths - std::round(roundedTenths)) < 0.01f) {
        snprintf(buf, sizeof(buf), "%d", static_cast<int>(std::round(roundedTenths)));
    } else {
        snprintf(buf, sizeof(buf), "%.1f", roundedTenths);
    }
    lv_label_set_text(dialLabel, buf);

    snprintf(buf, sizeof(buf), "%d um", targetMicrons);
    lv_label_set_text(micronLabel, buf);

    if (micronSlider != nullptr) {
        const int desiredVal = targetMicrons / STEP_MICRONS;
        if (lv_slider_get_value(micronSlider) != desiredVal) {
            lv_slider_set_value(micronSlider, desiredVal, animateSlider ? LV_ANIM_ON : LV_ANIM_OFF);
        }
    }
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

    lv_obj_set_style_text_color(titleLabel, fg, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(dialLabel, accent, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(micronLabel, fg, LV_PART_MAIN | LV_STATE_DEFAULT);

    if (micronSlider != nullptr) {
        lv_obj_set_style_bg_color(micronSlider, muted, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(micronSlider, LV_OPA_30, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(micronSlider, accent, LV_PART_INDICATOR | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(micronSlider, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(micronSlider, fg, LV_PART_KNOB | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(micronSlider, LV_OPA_COVER, LV_PART_KNOB | LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(micronSlider, bg, LV_PART_KNOB | LV_STATE_DEFAULT);
        lv_obj_set_style_border_opa(micronSlider, LV_OPA_COVER, LV_PART_KNOB | LV_STATE_DEFAULT);
    }

    auto styleBtn = [&](lv_obj_t *btn) {
        if (btn == nullptr)
            return;
        lv_obj_set_style_bg_color(btn, bg, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(btn, muted, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_border_opa(btn, LV_OPA_60, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_t *lbl = lv_obj_get_child(btn, 0);
        if (lbl != nullptr) {
            lv_obj_set_style_text_color(lbl, fg, LV_PART_MAIN | LV_STATE_DEFAULT);
        }
    };

    styleBtn(micronMinusBtn);
    styleBtn(micronPlusBtn);
}

#endif // GAGGIMATE_HEADLESS
