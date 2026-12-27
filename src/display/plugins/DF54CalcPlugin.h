#ifndef DF54CALCPLUGIN_H
#define DF54CALCPLUGIN_H

#include <display/core/Plugin.h>
#ifndef GAGGIMATE_HEADLESS
#include <lvgl.h>
#endif

class DF54CalcPlugin : public Plugin {
  public:
    // Matches Df54Calculator.kt (110-900 um across 0-90 dial -> 8.7778 um/step)
    static constexpr float MIN_DIAL_SETTING = 0.0f;
    static constexpr float MAX_DIAL_SETTING = 90.0f;
    static constexpr float MIN_OUTPUT_MICRONS = 110.0f;
    static constexpr float MAX_OUTPUT_MICRONS = 900.0f;
    static constexpr float MICRONS_PER_DIAL_STEP =
        (MAX_OUTPUT_MICRONS - MIN_OUTPUT_MICRONS) / (MAX_DIAL_SETTING - MIN_DIAL_SETTING);

    static constexpr int MIN_MICRONS = 110;
    static constexpr int MAX_MICRONS = 900;
    static constexpr int DEFAULT_MICRONS = 250;
    static constexpr int STEP_MICRONS = 10;
    static constexpr int STEP_HOLD_MICRONS = 50;

    void setup(Controller *controller, PluginManager *pluginManager) override;
    void loop() override;

    bool isActive() const;
    float calculateDialSetting() const;
    static float micronsToDial(int microns);

    void adjustMicrons(int delta);
    void setMicrons(int microns, bool fromSlider = false);

#ifndef GAGGIMATE_HEADLESS
    void attachToGrindScreen();
    void refreshTheme();
#endif

  private:
    void loadSettings();
    void saveSettings();
    void markDirtySave();

#ifndef GAGGIMATE_HEADLESS
    void updateLabels(bool animateSlider = false);
    void applyColors();
    void clearWidgetRefs();

    static void onSliderChangedCb(lv_event_t *e);
    static void onMicronMinusCb(lv_event_t *e);
    static void onMicronPlusCb(lv_event_t *e);
    static void onRootDeleteCb(lv_event_t *e);

    lv_obj_t *root = nullptr;
    lv_obj_t *titleLabel = nullptr;
    lv_obj_t *dialLabel = nullptr;
    lv_obj_t *micronLabel = nullptr;
    lv_obj_t *micronMinusBtn = nullptr;
    lv_obj_t *micronPlusBtn = nullptr;
    lv_obj_t *micronSlider = nullptr;
#endif

    Controller *controller = nullptr;
    bool registered = false;
    int targetMicrons = DEFAULT_MICRONS;
    bool dirtySave = false;
    unsigned long lastChangeMs = 0;
};

extern DF54CalcPlugin DF54Calc;

#endif // DF54CALCPLUGIN_H
