#ifndef DF54CALCPLUGIN_H
#define DF54CALCPLUGIN_H

#include <display/core/Plugin.h>
#ifndef GAGGIMATE_HEADLESS
#include <lvgl.h>
#endif

class DF54CalcPlugin : public Plugin {
  public:
    static constexpr int MIN_MICRONS = 50;
    static constexpr int MAX_MICRONS = 900;
    static constexpr int DEFAULT_MICRONS = 200;
    static constexpr int STEP_TAP_UM = 10;
    static constexpr int STEP_HOLD_UM = 50;

    struct Preset {
        const char *label;
        int microns;
    };
    static constexpr int PRESET_COUNT = 4;
    static constexpr Preset PRESETS[PRESET_COUNT] = {
        {"Esp", 200},
        {"Aero", 400},
        {"V60", 550},
        {"FrP", 800},
    };

    void setup(Controller *controller, PluginManager *pluginManager) override;
    void loop() override;

    bool isActive() const;
    float calculateDialSetting() const;
    static float micronsToDial(int microns);
    static const char *brewZoneForMicrons(int microns);

    void adjustMicrons(int delta);
    void setMicrons(int microns);

#ifndef GAGGIMATE_HEADLESS
    void attachToGrindScreen();
    void refreshTheme();
#endif

  private:
    void loadSettings();
    void saveSettings();
    void markDirtySave();

#ifndef GAGGIMATE_HEADLESS
    void updateLabels();
    void applyColors();
    void clearWidgetRefs();

    static void onMicronMinusCb(lv_event_t *e);
    static void onMicronPlusCb(lv_event_t *e);
    static void onPresetCb(lv_event_t *e);
    static void onRootDeleteCb(lv_event_t *e);

    lv_obj_t *root = nullptr;
    lv_obj_t *titleLabel = nullptr;
    lv_obj_t *dialLabel = nullptr;
    lv_obj_t *zoneLabel = nullptr;
    lv_obj_t *micronLabel = nullptr;
    lv_obj_t *micronMinusBtn = nullptr;
    lv_obj_t *micronPlusBtn = nullptr;
    lv_obj_t *presetBtns[PRESET_COUNT] = {nullptr};
#endif

    Controller *controller = nullptr;
    bool registered = false;
    int targetMicrons = DEFAULT_MICRONS;
    bool dirtySave = false;
    unsigned long lastChangeMs = 0;
};

extern DF54CalcPlugin DF54Calc;

#endif // DF54CALCPLUGIN_H
