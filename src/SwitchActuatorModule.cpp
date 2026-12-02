#include "SwitchActuatorModule.h"
#include "OpenKNX.h"
#include "ModuleVersionCheck.h"

SwitchActuatorModule openknxSwitchActuatorModule;

SwitchActuatorModule::SwitchActuatorModule()
{
}

SwitchActuatorModule::~SwitchActuatorModule()
{
}

const std::string SwitchActuatorModule::name()
{
    return "Switch";
}

const std::string SwitchActuatorModule::version()
{
    return MODULE_SwitchActuator_Version;
}

void SwitchActuatorModule::processInputKo(GroupObject &iKo)
{
    if (iKo.asap() != SWA_KoCentralFunction &&
        (iKo.asap() < SWA_KoBlockOffset ||
         iKo.asap() > SWA_KoBlockOffset + ParamSWA_VisibleChannels * SWA_KoBlockSize - 1))
        return;

    logDebugP("processInputKo");
    logIndentUp();

    for (uint8_t i = 0; i < MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT); i++)
        channel[i]->processInputKo(iKo);

    logIndentDown();
}

void SwitchActuatorModule::setup(bool configured)
{
#ifdef OPENKNX_SWA_STATUS_PINS
    for(int i = 0; i < OPENKNX_SWA_CHANNEL_COUNT; i++)
        openknx.gpio.pinMode(RELAY_STATUS_PINS[i], OUTPUT, true, !OPENKNX_SWA_STATUS_ACTIVE_ON);
#endif

#ifdef OPENKNX_SWA_SWITCH_PINS
    for(int i = 0; i < OPENKNX_SWA_CHANNEL_COUNT; i++)
        openknx.gpio.pinMode(RELAY_SWITCH_PINS[i], INPUT);
#endif

    // before the channels: their setup needs the interlock (synchronous switching with an interlocked channel is not valid)
    setupInterlock(configured);

    // always setup all channels to ensure defined relay state
    for (uint8_t i = 0; i < OPENKNX_SWA_CHANNEL_COUNT; i++)
    {
        channel[i] = new SwitchActuatorChannel(i, SwaDrivers::createRelayDriver(i));
        channel[i]->setup(configured);
    }

    _temperatureSensor = SwaDrivers::createTemperatureSensor();
    if (_temperatureSensor != nullptr)
    {
        logDebugP("Temperature sensor %s", _temperatureSensor->name());
        _temperatureSensor->init();
    }

    if (configured)
        KoSWA_TemperatureAlarm.valueNoSend(false, DPT_Alarm);
}

void SwitchActuatorModule::processTemperature()
{
    if (_temperatureSensor == nullptr)
        return;

    _temperatureSensor->loop();

    if (!_temperatureSensor->ready())
    {
        // no valid value (sensor shorted or open): no monitoring, an active alarm stays
        _overTemperatureTimer = 0;
        return;
    }

    const float temperature = _temperatureSensor->temperature();

    // send temperature on change and/or cyclic
    bool send = false;
    if (ParamSWA_TempSend)
    {
        if (ParamSWA_TempSendMinChange > 0 &&
            (!_temperaturePrimed || fabsf(temperature - _temperatureLastSent) >= ParamSWA_TempSendMinChange))
            send = true;

        if (ParamSWA_TempSendCyclicTimeMS > 0 && delayCheck(_temperatureCyclicTimer, ParamSWA_TempSendCyclicTimeMS))
        {
            send = true;
            _temperatureCyclicTimer = delayTimerInit();
        }
    }

    if (send)
    {
        KoSWA_Temperature.value(temperature, DPT_Value_Temp);
        _temperatureLastSent = temperature;
        _temperaturePrimed = true;
    }
    else
    {
        KoSWA_Temperature.valueNoSend(temperature, DPT_Value_Temp);
    }

    // overtemperature:
    // the threshold is reached longer than the delay -> alarm, optionally all relays off (switching on is blocked).
    // The alarm ends below threshold - hysteresis. The switch-off (lock) ends below the lock value ("Sperre"),
    // with "Kanäle reaktivieren" the relays are switched on again then.
    if (!ParamSWA_TempMonitorActive)
        return;

    const float threshold = ParamSWA_TempMonitorThreshold;
    const uint8_t channelCount = MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT);

    if (_overTemperature)
    {
        if (temperature <= threshold - ParamSWA_TempMonitorHysteresis)
        {
            logInfoP("Temperature %.1f C, overtemperature alarm ended", temperature);
            _overTemperature = false;
            setTemperatureAlarm(false);
        }
        // resend the active alarm cyclically
        else if (ParamSWA_TempMonitorAlarmSend && ParamSWA_TempMonitorCyclicTimeMS > 0 && delayCheck(_overTemperatureCyclicTimer, ParamSWA_TempMonitorCyclicTimeMS))
        {
            KoSWA_TemperatureAlarm.value(true, DPT_Alarm);
            _overTemperatureCyclicTimer = delayTimerInit();
        }
    }

    if (_overTemperatureSwitchedOff)
    {
        // a lock value above the threshold is limited to the threshold
        const float lockThreshold = MIN((float)ParamSWA_TempMonitorLockThreshold, threshold);
        const bool reactivate = ParamSWA_TempMonitorReactivate;
        if (temperature < lockThreshold)
        {
            logInfoP("Temperature %.1f C, switch-off ended%s", temperature, reactivate ? ", reactivate relays" : "");
            _overTemperatureSwitchedOff = false;
            if (reactivate)
                for (uint8_t i = 0; i < channelCount; i++)
                    channel[i]->reactivate();
        }
    }

    // nothing left to trigger
    const bool switchOff = ParamSWA_TempMonitorSwitchOff;
    if (_overTemperature && (!switchOff || _overTemperatureSwitchedOff))
    {
        _overTemperatureTimer = 0;
        return;
    }

    if (temperature < threshold)
    {
        _overTemperatureTimer = 0;
        return;
    }

    if (_overTemperatureTimer == 0)
    {
        _overTemperatureTimer = delayTimerInit();
        return;
    }

    if (!delayCheck(_overTemperatureTimer, ParamSWA_TempMonitorDelayTimeMS))
        return;

    logErrorP("Overtemperature %.1f C (>= %.0f C)%s", temperature, threshold, switchOff ? ", switch off all relays" : "");
    _overTemperatureTimer = 0;
    if (!_overTemperature)
    {
        _overTemperature = true;
        setTemperatureAlarm(true);
    }
    if (switchOff && !_overTemperatureSwitchedOff)
    {
        _overTemperatureSwitchedOff = true;
        for (uint8_t i = 0; i < channelCount; i++)
            channel[i]->protectionOff(ParamSWA_TempMonitorReactivate);
    }
}

void SwitchActuatorModule::setTemperatureAlarm(bool alarm)
{
    _overTemperatureCyclicTimer = delayTimerInit();
    if (ParamSWA_TempMonitorAlarmSend)
        KoSWA_TemperatureAlarm.value(alarm, DPT_Alarm);
    else
        KoSWA_TemperatureAlarm.valueNoSend(alarm, DPT_Alarm);
}

bool SwitchActuatorModule::isOverTemperature()
{
    return _overTemperatureSwitchedOff;
}

void SwitchActuatorModule::loop()
{
    for (uint8_t i = 0; i < MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT); i++)
        channel[i]->loop();

    processTemperature();
}

// parameter byte of any channel
static uint8_t swaChannelParamByte(uint8_t channelIndex, uint16_t offset)
{
    return knx.paramByte(offset + SWA_ParamBlockOffset + channelIndex * SWA_ParamBlockSize);
}

// interlock: the channel with the checked box (owner) stores the interlocked channel (Ch%C%InterlockTarget, 1 based).
// Valid if both channels are visible and active, neither is synchronous and each channel is part of one pair only
// (the ETS calculation SWA_Relation ensures this, it is checked again here)
void SwitchActuatorModule::setupInterlock(bool configured)
{
    for (uint8_t i = 0; i < OPENKNX_SWA_CHANNEL_COUNT; i++)
    {
        _interlockPartner[i] = -1;
        _interlockOwner[i] = -1;
    }

    if (!configured)
        return;

    const uint8_t channels = visibleChannelCount();
    auto active = [](uint8_t i) {
        return ((swaChannelParamByte(i, SWA_ChActive) & SWA_ChActiveMask) >> SWA_ChActiveShift) == 1 &&
               swaChannelParamByte(i, SWA_ChSyncTarget) == 0;
    };
    for (uint8_t owner = 0; owner < channels; owner++)
    {
        const uint8_t target = swaChannelParamByte(owner, SWA_ChInterlockTarget);
        if (target == 0)
            continue;

        const uint8_t partner = target - 1;
        if (partner == owner || partner >= channels || !active(owner) || !active(partner) ||
            swaChannelParamByte(partner, SWA_ChInterlockTarget) != 0 ||
            _interlockPartner[owner] >= 0 || _interlockPartner[partner] >= 0)
        {
            logDebugP("Interlock %c with %c not valid", 'A' + owner, 'A' + partner);
            continue;
        }

        _interlockPartner[owner] = partner;
        _interlockPartner[partner] = owner;
        _interlockOwner[owner] = owner;
        _interlockOwner[partner] = owner;
        logDebugP("Interlock %c with %c", 'A' + owner, 'A' + partner);
    }
}

int8_t SwitchActuatorModule::interlockPartner(uint8_t channelIndex)
{
    return channelIndex < OPENKNX_SWA_CHANNEL_COUNT ? _interlockPartner[channelIndex] : -1;
}

uint16_t SwitchActuatorModule::interlockPauseMS(uint8_t channelIndex)
{
    if (channelIndex >= OPENKNX_SWA_CHANNEL_COUNT || _interlockOwner[channelIndex] < 0)
        return 0;

    return knx.paramWord(SWA_ChInterlockPause + SWA_ParamBlockOffset + _interlockOwner[channelIndex] * SWA_ParamBlockSize);
}

void SwitchActuatorModule::doSwitchChannel(uint8_t channelIndex, bool active, bool syncSwitch)
{
    channel[channelIndex]->doSwitch(active, syncSwitch);
}

uint8_t SwitchActuatorModule::visibleChannelCount()
{
    return MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT);
}

SwitchActuatorChannel *SwitchActuatorModule::getChannel(uint8_t channelIndex)
{
    if (channelIndex >= visibleChannelCount())
        return nullptr;

    return channel[channelIndex];
}

bool SwitchActuatorModule::getChannelStatus(uint8_t channelIndex)
{
    if (channelIndex >= OPENKNX_SWA_CHANNEL_COUNT)
        return false;

    return channel[channelIndex]->isRelayActive();
}

void SwitchActuatorModule::readFlash(const uint8_t *data, const uint16_t size)
{
    if (size == 0)
        return;

    logDebugP("Reading state from flash");
    logIndentUp();

    uint8_t version = openknx.flash.readByte();
    if (version != OPENKNX_SWA_FLASH_VERSION)
    {
        logDebugP("Invalid flash version %u", version);
        return;
    }

    uint32_t magicWord = openknx.flash.readInt();
    if (magicWord != OPENKNX_SWA_FLASH_MAGIC_WORD)
    {
        logDebugP("Flash content invalid");
        return;
    }

    uint8_t relayChannelsStored = openknx.flash.readByte();

    uint8_t byteValue = 0;
    for (uint8_t i = 0; i < MIN(relayChannelsStored, MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT)); i++)
    {
        uint8_t bitIndex = i % 8;
        if (bitIndex == 0)
            byteValue = openknx.flash.readByte();

        channel[i]->restoreState(bitRead(byteValue, bitIndex));
    }
    
    logIndentDown();
}

void SwitchActuatorModule::writeFlash()
{
    openknx.flash.writeByte(OPENKNX_SWA_FLASH_VERSION);
    openknx.flash.writeInt(OPENKNX_SWA_FLASH_MAGIC_WORD);

    openknx.flash.writeByte(MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT));

    uint8_t byteValue = 0;
    for (uint8_t i = 0; i < MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT); i++)
    {
        uint8_t bitIndex = i % 8;
        if (bitIndex == 0)
        {
            if (i > 0)
                openknx.flash.writeByte(byteValue);

            byteValue = 0;
        }

        bitWrite(byteValue, bitIndex, channel[i]->isRelayActive());
    }
    if (MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT) > 0)
        openknx.flash.writeByte(byteValue);

    logDebugP("Relays state written to flash");
}

uint16_t SwitchActuatorModule::flashSize()
{
    return 6 + ceil(MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT) / 8.0);
}

void SwitchActuatorModule::savePower()
{
    for (uint8_t i = 0; i < MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT); i++)
        channel[i]->savePower();
}

bool SwitchActuatorModule::restorePower()
{
    bool success = true;
    for (uint8_t i = 0; i < MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT); i++)
        success &= channel[i]->restorePower();
    
    return success;
}

void SwitchActuatorModule::showHelp()
{
    logInfo("sa switch <channel> 0-1", "set (1) / reset (0) channel a-%c", OPENKNX_SWA_CHANNEL_COUNT-1+'a');
    logInfo("sa toggle <channel>", "toggle channel a-%c", OPENKNX_SWA_CHANNEL_COUNT-1+'a');
    logInfo("sa test mode", "Test all channels one after the other.");
}

bool SwitchActuatorModule::processCommand(const std::string cmd, bool diagnoseKo)
{
    if (cmd.substr(0, 2) != "sa")
        return false;

    if (cmd.length() == 13 && cmd.substr(0, 10) == "sa switch ")
    {
        uint8_t channelidx = cmd.at(10) - 'a';
        uint8_t value = std::stoi(cmd.substr(12, 1));
        if(channelidx > OPENKNX_SWA_CHANNEL_COUNT - 1 || (value != 0 && value != 1))
        {
            logInfoP("wrong sytnax of command sa switch");
            return true;
        }
        
        logInfoP("Switch Channel %c to %d", channelidx+'a', value);
        channel[channelidx]->doSwitch(value);

        return true;
    }
    else if (cmd.length() == 11 && cmd.substr(0, 10) == "sa toggle ")
    {
        uint8_t channelidx = cmd.at(10) - 'a';
        if(channelidx > OPENKNX_SWA_CHANNEL_COUNT - 1)
        {
            logInfoP("wrong sytnax of command sa toggle");
            return true;
        }

        uint8_t value = !channel[channelidx]->isRelayActive();
        logInfoP("Switch Channel %c to %d", channelidx+'a', value);
        channel[channelidx]->doSwitch(value);

        return true;
    }
    else if (cmd.length() == 12 && cmd.substr(0, 12) == "sa test mode")
    {
        runTestMode();
        return true;
    }

    // Commands starting with sa are our diagnose commands
    logInfoP("sa (SwitchActuator) command with bad args");
    if (diagnoseKo)
        openknx.console.writeDiagnoseKo("sa: bad args");

    return true;
}

void SwitchActuatorModule::testSwitchRelay(uint8_t channelIndex, bool active)
{
#if OPENKNX_SWA_CHANNEL_COUNT > 0
    channel[channelIndex]->testRelay(active);
  #ifdef OPENKNX_SWA_STATUS_PINS
    openknx.gpio.digitalWrite(RELAY_STATUS_PINS[channelIndex], active ? OPENKNX_SWA_STATUS_ACTIVE_ON : !OPENKNX_SWA_STATUS_ACTIVE_ON);
  #endif
#endif
}

void SwitchActuatorModule::runTestMode()
{
#if OPENKNX_SWA_CHANNEL_COUNT > 0
    logInfoP("Starting test mode");
    logIndentUp();

    for (uint8_t i = 0; i < OPENKNX_SWA_CHANNEL_COUNT; i++)
    {
        logInfoP("Switch channel %u:", i);
        logIndentUp();

        for (uint8_t cycle = 0; cycle < 2; cycle++)
        {
            logInfoP("ON");
            testSwitchRelay(i, true);
            delay(500);

            logInfoP("OFF");
            testSwitchRelay(i, false);
            delay(500);
        }

        logIndentDown();
    }

    logInfoP("Testing finished.");
    logIndentDown();
#endif
}
