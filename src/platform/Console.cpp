#include "platform/Console.h"

#include "core/Log.h"

#ifdef __SWITCH__
#include <switch.h>
#else
#include <SDL.h>
#endif

namespace milara {

const char* Console::modelName() const
{
    switch (model_) {
    case Model::Pc: return "PC Windows";
    case Model::Original: return "Switch (2017)";
    case Model::V2: return "Switch V2";
    case Model::Lite: return "Switch Lite";
    case Model::Oled: return "Switch OLED";
    case Model::Unknown: break;
    }
    return "Modèle inconnu";
}

float Console::screenInches() const
{
    if (docked_)
        return 0.0f;
    switch (model_) {
    case Model::Original:
    case Model::V2: return 6.2f;
    case Model::Lite: return 5.5f;
    case Model::Oled: return 7.0f;
    default: return 0.0f;
    }
}

float Console::uiScale() const
{
    const float inches = screenInches();
    return inches > 0.0f && inches < 6.0f ? 1.15f : 1.0f;
}

#ifdef __SWITCH__

void Console::init()
{
    if (R_SUCCEEDED(setsysInitialize())) {
        SetSysProductModel product = SetSysProductModel_Invalid;
        if (R_SUCCEEDED(setsysGetProductModel(&product))) {
            switch (product) {
            case SetSysProductModel_Nx:
            case SetSysProductModel_Copper: model_ = Model::Original; break;
            case SetSysProductModel_Iowa:
            case SetSysProductModel_Calcio: model_ = Model::V2; break;
            case SetSysProductModel_Hoag: model_ = Model::Lite; break;
            case SetSysProductModel_Aula: model_ = Model::Oled; break;
            default: break;
            }
        }
        SetSysFirmwareVersion version;
        if (R_SUCCEEDED(setsysGetFirmwareVersion(&version)))
            firmware_ = version.display_version;
        setsysExit();
    }
    psmReady_ = R_SUCCEEDED(psmInitialize());
    // Reglage officiel de Nintendo pour le mode portable : puce graphique a 460 MHz.
    if (R_SUCCEEDED(apmInitialize())) {
        apmReady_ = true;
        if (R_FAILED(apmSetPerformanceConfiguration(ApmPerformanceMode_Normal, 0x92220007)))
            log::error("Reglage graphique portable refuse");
    }
    update();
    log::info("Console : %s, firmware %s", modelName(), firmware_.c_str());
}

void Console::keepAwake(bool on)
{
    appletSetMediaPlaybackState(on);
}

void Console::shutdown()
{
    if (psmReady_)
        psmExit();
    psmReady_ = false;
    if (apmReady_)
        apmExit();
    apmReady_ = false;
}

void Console::update()
{
    docked_ = appletGetOperationMode() == AppletOperationMode_Console;

    const u32 style1 = hidGetNpadStyleSet(HidNpadIdType_No1);
    const u32 handheld = hidGetNpadStyleSet(HidNpadIdType_Handheld);
    HidNpadIdType id = HidNpadIdType_No1;
    if (style1 & HidNpadStyleTag_NpadFullKey) {
        controller_ = "Manette Pro";
    } else if (style1 & HidNpadStyleTag_NpadJoyDual) {
        controller_ = "Joy-Con détachés";
    } else if (style1 & (HidNpadStyleTag_NpadJoyLeft | HidNpadStyleTag_NpadJoyRight)) {
        controller_ = "Un seul Joy-Con (il manque des touches)";
    } else if (handheld & HidNpadStyleTag_NpadHandheld) {
        controller_ = model_ == Model::Lite ? "Commandes de la Lite" : "Joy-Con sur la console";
        id = HidNpadIdType_Handheld;
    } else {
        controller_ = "Aucune ou non reconnue";
    }

    if (frame_++ % 60 != 0)
        return;
    s32 width = 0;
    s32 height = 0;
    if (R_SUCCEEDED(appletGetDefaultDisplayResolution(&width, &height))) {
        displayWidth_ = width;
        displayHeight_ = height;
    }
    u32 charge = 0;
    battery_ = psmReady_ && R_SUCCEEDED(psmGetBatteryChargePercentage(&charge)) ? static_cast<int>(charge) : -1;
    controllerBattery_ = -1;
    if (controller_ == "Manette Pro") {
        HidPowerInfo power{};
        hidGetNpadPowerInfoSingle(id, &power);
        controllerBattery_ = static_cast<int>(power.battery_level);
    }
}

#else

void Console::init()
{
    model_ = Model::Pc;
    firmware_ = SDL_GetPlatform();
    update();
}

void Console::keepAwake(bool) {}

void Console::shutdown() {}

void Console::update()
{
    if (frame_++ % 60 != 0)
        return;
    SDL_DisplayMode mode;
    if (SDL_GetDesktopDisplayMode(0, &mode) == 0) {
        displayWidth_ = mode.w;
        displayHeight_ = mode.h;
    }
    int percent = -1;
    SDL_GetPowerInfo(nullptr, &percent);
    battery_ = percent;
}

#endif

}
