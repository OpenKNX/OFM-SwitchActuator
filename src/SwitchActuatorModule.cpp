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
    // relay hold over a deliberate restart: holds of pins without a driver are released. Without a configuration there
    // is no restore from the flash, kept outputs go to the safe state now (otherwise in the first loop).
    SwaRelayDriver::releaseRemainingHolds();
    if (!configured)
        for (uint8_t i = 0; i < OPENKNX_SWA_CHANNEL_COUNT; i++)
            channel[i]->settleKeptOutput();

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

    // nothing is sent before the startup delay has elapsed (the network is not connected yet)
    const bool sendAllowed = openknx.afterStartupDelay();

    // an alarm set before the startup delay is sent once afterwards
    if (_temperatureAlarmPending && sendAllowed)
    {
        _temperatureAlarmPending = false;
        setTemperatureAlarm(_overTemperature);
    }

    if (!_temperatureSensor->ready())
    {
        // no valid value (sensor shorted or open): no monitoring, an active alarm stays
        _overTemperatureTimer = 0;
        return;
    }

    const float temperature = _temperatureSensor->temperature();

    // send temperature on change and/or cyclic, the first value once after the startup delay
    bool send = false;
    if (ParamSWA_TempSend && sendAllowed)
    {
        const bool cyclic = ParamSWA_TempSendCyclicTimeMS > 0;
        if (!_temperaturePrimed && (ParamSWA_TempSendMinChange > 0 || cyclic))
            send = true;
        else if (ParamSWA_TempSendMinChange > 0 && fabsf(temperature - _temperatureLastSent) >= ParamSWA_TempSendMinChange)
            send = true;

        // the cycle starts with the first value, a change does not restart it
        if (cyclic && (!_temperaturePrimed || delayCheck(_temperatureCyclicTimer, ParamSWA_TempSendCyclicTimeMS)))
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
        else if (ParamSWA_TempMonitorAlarmSend && sendAllowed && ParamSWA_TempMonitorCyclicTimeMS > 0 && delayCheck(_overTemperatureCyclicTimer, ParamSWA_TempMonitorCyclicTimeMS))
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
    if (ParamSWA_TempMonitorAlarmSend && openknx.afterStartupDelay())
        KoSWA_TemperatureAlarm.value(alarm, DPT_Alarm);
    else
    {
        KoSWA_TemperatureAlarm.valueNoSend(alarm, DPT_Alarm);
        // before the startup delay: sent once afterwards (processTemperature), only an active alarm
        _temperatureAlarmPending = ParamSWA_TempMonitorAlarmSend && alarm;
    }
}

bool SwitchActuatorModule::isOverTemperature()
{
    return _overTemperatureSwitchedOff;
}

void SwitchActuatorModule::loop()
{
    // first loop, after the restore from the flash: relays kept over the restart but not restored go to the safe state
    // (all channels, also the hidden ones, e.g. after another hardware selection)
    if (!_keptOutputsSettled)
    {
        _keptOutputsSettled = true;
        for (uint8_t i = 0; i < OPENKNX_SWA_CHANNEL_COUNT; i++)
            channel[i]->settleKeptOutput();
    }

    for (uint8_t i = 0; i < MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT); i++)
        channel[i]->loop();

    processTemperature();
}

// The module does not save on its own: OGM-Common saves the data of all modules ("Zyklisches speichern", manual save,
// forced before a restart and before the tables are unloaded). Only a save right before a deliberate restart marks the
// roller shutter positions as valid, after a power failure or crash they may be outdated and count as unknown.
void SwitchActuatorModule::processBeforeRestart()
{
    _cleanSave = true;
    // the relays keep their state over the restart (no drop out), see SwaRelayDriver::holdForRestart(). Only the visible
    // channels: their loop releases a hold that is not followed by a restart, hidden channels are off anyway.
    if (!knx.configured())
        return;
    for (uint8_t i = 0; i < MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT); i++)
        channel[i]->holdForRestart();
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
        _shutterOwner[i] = -1;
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

        // roller shutter ("Rollladen aktivieren" on the owner)
        if (swaChannelParamByte(owner, SWA_ChShutterActive) & SWA_ChShutterActiveMask)
        {
            _shutterOwner[owner] = owner;
            _shutterOwner[partner] = owner;
            logDebugP("Roller shutter %c/%c", 'A' + owner, 'A' + partner);
        }
    }
}

int8_t SwitchActuatorModule::interlockPartner(uint8_t channelIndex)
{
    return channelIndex < OPENKNX_SWA_CHANNEL_COUNT ? _interlockPartner[channelIndex] : -1;
}

int8_t SwitchActuatorModule::shutterOwner(uint8_t channelIndex)
{
    return channelIndex < OPENKNX_SWA_CHANNEL_COUNT ? _shutterOwner[channelIndex] : -1;
}

// a current older than this is not used (measurement stopped)
#define SWA_CURRENT_MAX_AGE_MS 5000

bool SwitchActuatorModule::relayCurrent(uint8_t channelIndex, float &ampere)
{
    if (channelIndex >= OPENKNX_SWA_CHANNEL_COUNT || _relayCurrentMS[channelIndex] == 0 || delayCheck(_relayCurrentMS[channelIndex], SWA_CURRENT_MAX_AGE_MS))
        return false;
    ampere = _relayCurrent[channelIndex];
    return true;
}

void SwitchActuatorModule::processCurrent(uint8_t channelIndex, float ampere)
{
    if (channelIndex >= OPENKNX_SWA_CHANNEL_COUNT || channel[channelIndex] == nullptr)
        return;
    _relayCurrent[channelIndex] = fabsf(ampere);
    _relayCurrentMS[channelIndex] = millis() | 1; // 0 = no value yet

#ifdef OPENKNX_SWA_OVERLOAD_CURRENT

    if (fabsf(ampere) * 1000.0f <= OPENKNX_SWA_OVERLOAD_CURRENT)
    {
        _overloadAbove[channelIndex] = false;
        return;
    }
    // trips once per rise above the limit: switched on again with the load still too high, it trips again
    if (_overloadAbove[channelIndex])
        return;
    _overloadAbove[channelIndex] = true;

    logInfoP("Overload channel %c: %.2f A above %.2f A, switching off", 'A' + channelIndex, fabsf(ampere), OPENKNX_SWA_OVERLOAD_CURRENT / 1000.0f);
    // without a configuration (test mode) or a hidden channel: only the relay, there is no status
    SwitchActuatorChannel *ch = knx.configured() ? getChannel(channelIndex) : nullptr;
    if (ch != nullptr)
        ch->overloadOff();
    else
        channel[channelIndex]->testRelay(false);
#endif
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

    // version 0 (published in devel) has only the relay states, they are restored anyway
    uint8_t version = openknx.flash.readByte();
    if (version > OPENKNX_SWA_FLASH_VERSION)
    {
        logDebugP("Invalid flash version %u", version);
        logIndentDown();
        return;
    }

    uint32_t magicWord = openknx.flash.readInt();
    if (magicWord != OPENKNX_SWA_FLASH_MAGIC_WORD)
    {
        logDebugP("Flash content invalid");
        logIndentDown();
        return;
    }

    const uint8_t channelsStored = openknx.flash.readByte();
    const uint8_t channels = MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT);

    // read all stored bytes, so the following data stays aligned if the channel count has changed
    const uint8_t relayByteCount = (channelsStored + 7) / 8;
    uint8_t relayBytes[relayByteCount > 0 ? relayByteCount : 1];
    for (uint8_t i = 0; i < relayByteCount; i++)
        relayBytes[i] = openknx.flash.readByte();

    // version 1: flags, per channel roller shutter position, slat position and measured travel times.
    // Data of another layout (unpublished development states) is ignored.
    bool layoutValid = false;
    bool clean = false; // saved right before a deliberate restart (not after a power failure, crash or watchdog)
    if (version >= 1)
    {
        const uint16_t expectedSize = 7 + relayByteCount + 10 * channelsStored;
        layoutValid = size == expectedSize;
        if (layoutValid)
            clean = openknx.flash.readByte() & OPENKNX_SWA_FLASH_FLAG_CLEAN;
        else
            logDebugP("Unexpected flash size %u (expected %u)", size, expectedSize);
    }

    // relay states:
    // - after a deliberate restart (clean): the saved state
    // - with a detection of the (bus) voltage loss (SAVE_INTERRUPT_PIN): the start follows a voltage loss (savePower() has
    //   executed "bei Busspannungsverlust" and saved), "bei Busspannungswiederkehr" applies ("keine Änderung": saved state)
    // - without it (e.g. KNX IP devices): after a power failure the relays stay off, an older state of the cyclic save
    //   would be outdated
#ifdef SAVE_INTERRUPT_PIN
    if (!clean)
    {
        logDebugP("Start after a voltage loss");
        for (uint8_t i = 0; i < channelsStored && i < channels; i++)
            channel[i]->restoreStateAfterPowerLoss(bitRead(relayBytes[i / 8], i % 8));
    }
    else
#endif
    if (clean)
    {
        for (uint8_t i = 0; i < channelsStored && i < channels; i++)
            channel[i]->restoreState(bitRead(relayBytes[i / 8], i % 8));
    }
    else
    {
        // off with a defined status (sent once after the startup delay)
        logDebugP("No clean shutdown, relays stay off");
        for (uint8_t i = 0; i < channels; i++)
            channel[i]->restoreState(false);
    }

    if (version >= 1)
    {
        if (!layoutValid)
        {
            logIndentDown();
            return;
        }
        // positions are only valid after a save right before a deliberate restart (not after a power failure or crash)
        const bool positionsValid = clean;
        if (!positionsValid)
            logDebugP("No clean shutdown, roller shutter positions unknown");

        uint8_t positions[channelsStored];
        for (uint8_t i = 0; i < channelsStored; i++)
            positions[i] = openknx.flash.readByte();
        for (uint8_t i = 0; i < channelsStored; i++)
        {
            const uint8_t slat = openknx.flash.readByte();
            if (i < channels && positionsValid)
                channel[i]->restoreShutterPosition(positions[i], slat);
        }

        for (uint8_t i = 0; i < channelsStored; i++)
        {
            const uint32_t upMS = openknx.flash.readInt();
            const uint32_t downMS = openknx.flash.readInt();
            if (i < channels)
                channel[i]->restoreShutterTimes(upMS, downMS);
        }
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

    // flags: clean = saved right before a deliberate restart (processBeforeRestart), the positions are valid then.
    // The next save (cyclic, manual, before the tables are unloaded) is not clean again.
    const bool clean = _cleanSave;
    _cleanSave = false;
    openknx.flash.writeByte(clean ? OPENKNX_SWA_FLASH_FLAG_CLEAN : 0);

    // roller shutter position per channel (255: unknown or no roller shutter). A roller shutter that is still moving
    // during the restart has no final position, it is saved as unknown.
    for (uint8_t i = 0; i < MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT); i++)
        openknx.flash.writeByte(channel[i]->isShutterAtRest() ? channel[i]->shutterPositionByte() : SWA_SHUTTER_FLASH_UNKNOWN);
    // slat position of a blind per channel (255: unknown or no blind)
    for (uint8_t i = 0; i < MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT); i++)
        openknx.flash.writeByte(channel[i]->isShutterAtRest() ? channel[i]->shutterSlatByte() : SWA_SHUTTER_FLASH_UNKNOWN);
    // measured travel times of a roller shutter per channel (0: not measured)
    for (uint8_t i = 0; i < MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT); i++)
    {
        openknx.flash.writeInt(channel[i]->shutterMeasuredMS(true));
        openknx.flash.writeInt(channel[i]->shutterMeasuredMS(false));
    }

    logDebugP("Relays state and roller shutter data written to flash%s", clean ? " (clean)" : "");
}

uint16_t SwitchActuatorModule::flashSize()
{
    const uint8_t channels = MIN(ParamSWA_VisibleChannels, OPENKNX_SWA_CHANNEL_COUNT);
    return 7 + (channels + 7) / 8 + 10 * channels;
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

    // switch and toggle need the parameters and the group objects: without a configuration the group object table is
    // not loaded, reading a status group object crashes (the test mode switches the relays directly and works)
    if (!knx.configured() && (cmd.substr(0, 10) == "sa switch " || cmd.substr(0, 10) == "sa toggle "))
    {
        logInfoP("Device not configured, use \"sa test mode\" to test the relays");
        if (diagnoseKo)
            openknx.console.writeDiagnoseKo("sa: not configured");
        return true;
    }

    if (cmd.length() == 13 && cmd.substr(0, 10) == "sa switch ")
    {
        uint8_t channelidx = cmd.at(10) - 'a';
        // no std::stoi: it throws on a non-digit, an exception ends in an abort
        uint8_t value = cmd.at(12) - '0';
        if(channelidx > OPENKNX_SWA_CHANNEL_COUNT - 1 || (value != 0 && value != 1))
        {
            logInfoP("wrong sytnax of command sa switch");
            return true;
        }
        if (!channel[channelidx]->isChannelActive() && !channel[channelidx]->isFollower())
        {
            logInfoP("Channel %c not active", channelidx + 'a');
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
        if (!channel[channelidx]->isChannelActive() && !channel[channelidx]->isFollower())
        {
            logInfoP("Channel %c not active", channelidx + 'a');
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
