#ifdef OPENKNX_SWA_I2C_DIAG
#include "SwitchActuatorDiag.h"
#include "SwitchActuatorModule.h"

static const char *causeNames[SwitchActuatorDiag::CauseCount] = {"OK", "BUS", "CFG", "OUT", "PIN", "12V"};
static const char *recoveryNames[SwitchActuatorDiag::RecoveryCount] = {"-", "reinit", "i2c", "hwreset", "fail"};
// additional checks after a relay pulse: during the pulse, after the pulse, after the contacts switched the load
static const uint16_t pulseCheckDelays[3] = {20, 100, 500};

static bool isFault(SwitchActuatorDiag::Cause cause)
{
    return cause == SwitchActuatorDiag::CauseBus || cause == SwitchActuatorDiag::CauseConfig || cause == SwitchActuatorDiag::CauseOutput;
}

std::string SwitchActuatorDiag::logPrefix()
{
    return "SwitchDiag";
}

void SwitchActuatorDiag::setup()
{
#if OPENKNX_SWA_CHANNEL_COUNT > 0
    _expander = RELAY_SET_PINS[0] >> 8;
#endif
    _setupTime = delayTimerInit();
    _lastCheck = delayTimerInit();
    _last12V = delayTimerInit();

    if (_expander > 0)
        logInfoP("I2C diagnostics active for expander %u", _expander);
}

void SwitchActuatorDiag::notifyPulse(uint8_t channelIndex)
{
    _lastPulse = delayTimerInit();
    _lastPulseChannel = channelIndex;
    _pulseChecks = 0b111;
}

void SwitchActuatorDiag::loop()
{
    if (_expander == 0)
        return;

    measureVoltage();

    bool due = delayCheck(_lastCheck, OPENKNX_SWA_DIAG_CHECK_INTERVAL);
    for (uint8_t i = 0; i < 3; i++)
    {
        if (bitRead(_pulseChecks, i) && delayCheck(_lastPulse, pulseCheckDelays[i]))
        {
            bitClear(_pulseChecks, i);
            due = true;
        }
    }
    if (!due)
        return;

    _lastCheck = delayTimerInit();

    OpenKNX::GPIO::DiagInfo info;
    Cause cause = check(info);
    if (isFault(cause))
    {
        handleFault(cause, info);
        return;
    }

    if (_faulty)
    {
        logInfoP("Fault cleared");
        _faulty = false;
    }

    if (cause == CausePin && !_pinFault)
        recordEvent(cause, info);
    _pinFault = cause == CausePin;
}

SwitchActuatorDiag::Cause SwitchActuatorDiag::check(OpenKNX::GPIO::DiagInfo &info)
{
    bool ok = openknx.gpio.readDiag(_expander, info);

    uint32_t sum = 0;
    for (uint8_t i = 0; i < 7; i++)
        sum += info.wireErrors[i];
    if (sum != _wireErrorSum)
    {
        logInfoP("%lu new I2C errors (last error %u)", sum - _wireErrorSum, info.lastWireError);
        _wireErrorSum = sum;
    }

    if (!ok)
        return CauseBus;
    if (info.config != info.expectedConfig)
        return CauseConfig;
    if (info.output != info.expectedOutput)
        return CauseOutput;
    // input register reflects the pin level, also for outputs
    if ((info.input ^ info.polarity ^ info.output) & ~info.config)
        return CausePin;
    return CauseNone;
}

uint32_t SwitchActuatorDiag::recordEvent(Cause cause, OpenKNX::GPIO::DiagInfo &info)
{
    Event &event = _events[_eventCount % OPENKNX_SWA_DIAG_EVENTS];
    event.uptime = uptime();
    event.sincePulse = _lastPulse > 0 ? millis() - _lastPulse : 0;
    event.voltage = _voltage;
    event.cause = cause;
    event.recovery = RecoveryNone;
    event.input = info.input;
    event.output = info.output;
    event.config = info.config;
    event.expectedOutput = info.expectedOutput;
    event.expectedConfig = info.expectedConfig;
    event.wireError = info.lastWireError;
    event.lines = openknx.gpio.busLines();
    event.pulseChannel = _lastPulseChannel;
    _causeCount[cause]++;

    logErrorP("Event %s: in=%02X out=%02X/%02X cfg=%02X/%02X wire=%u SDA=%u SCL=%u", causeNames[cause], event.input, event.output, event.expectedOutput, event.config, event.expectedConfig, event.wireError, event.lines & 1, (event.lines >> 1) & 1);
    logErrorP("       12V=%umV, last pulse channel %c %lums ago", event.voltage, event.pulseChannel == 0xFF ? '-' : 'a' + event.pulseChannel, event.sincePulse);
    reply(true, "SA %s %lu", causeNames[cause], event.uptime);
    return _eventCount++;
}

void SwitchActuatorDiag::handleFault(Cause cause, OpenKNX::GPIO::DiagInfo &info)
{
    if (!_faulty)
    {
        _faulty = true;
        _lastRecovery = 0;
        _faultEvent = recordEvent(cause, info);
    }

    if (!_auto || (_lastRecovery > 0 && !delayCheck(_lastRecovery, OPENKNX_SWA_DIAG_RETRY_INTERVAL)))
        return;

    bool firstAttempt = _lastRecovery == 0;
    _lastRecovery = delayTimerInit();
    Recovery recovery = recover();
    _recoveryCount[recovery]++;
    if (_eventCount - _faultEvent <= OPENKNX_SWA_DIAG_EVENTS)
        _events[_faultEvent % OPENKNX_SWA_DIAG_EVENTS].recovery = recovery;

    // report a failed retry only in the log, not on the bus
    reply(firstAttempt || recovery != RecoveryFailed, "SA rec %s", recoveryNames[recovery]);
    if (recovery == RecoveryFailed)
        return;

    _faulty = false;
    // pulses may have been lost, bring relays to the expected state
    openknxSwitchActuatorModule.resyncChannels();
}

SwitchActuatorDiag::Recovery SwitchActuatorDiag::recover()
{
    OpenKNX::GPIO::DiagInfo info;

    logInfoP("Recovery: reinit expander");
    openknx.gpio.reinit(_expander);
    if (!isFault(check(info)))
        return RecoveryReinit;

    logInfoP("Recovery: I2C bus recovery");
    openknx.gpio.busRecover();
    openknx.gpio.reinit(_expander);
    if (!isFault(check(info)))
        return RecoveryBus;

    logInfoP("Recovery: hardware reset");
    openknx.gpio.hardwareReset();
    if (!isFault(check(info)))
        return RecoveryHwReset;

    logErrorP("Recovery failed");
    return RecoveryFailed;
}

void SwitchActuatorDiag::measureVoltage()
{
#ifdef OPENKNX_SWA_12V_ADC_PIN
    if (!delayCheck(_last12V, OPENKNX_SWA_DIAG_12V_INTERVAL))
        return;

    _last12V = delayTimerInit();
    // analogRead has 10 bit resolution by default, 3.3V reference
    _voltage = (uint32_t)analogRead(OPENKNX_SWA_12V_ADC_PIN) * 3300 * (OPENKNX_SWA_12V_ADC_R_HIGH + OPENKNX_SWA_12V_ADC_R_LOW) / OPENKNX_SWA_12V_ADC_R_LOW / 1023;

    if (!delayCheck(_setupTime, OPENKNX_SWA_DIAG_12V_STARTUP))
        return;

    if (_voltage < _voltageMin)
        _voltageMin = _voltage;

    if (!_lowVoltage && _voltage < OPENKNX_SWA_DIAG_12V_LOW)
    {
        _lowVoltage = true;
        OpenKNX::GPIO::DiagInfo info;
        check(info);
        recordEvent(CauseLowVoltage, info);
    }
    else if (_lowVoltage && _voltage > OPENKNX_SWA_DIAG_12V_OK)
    {
        _lowVoltage = false;
        logInfoP("12V ok again (%umV)", _voltage);
    }
#endif
}

void SwitchActuatorDiag::reply(bool diagnoseKo, const char *format, ...)
{
    char buffer[40];
    va_list values;
    va_start(values, format);
    vsnprintf(buffer, sizeof(buffer), format, values);
    va_end(values);

    logInfoP("%s", buffer);
#ifdef BASE_KoDiagnose
    // diagnose ko is limited to 14 chars
    if (diagnoseKo && knx.configured())
        openknx.console.writeDiagnoseKo("%s", buffer);
#endif
}

void SwitchActuatorDiag::showEvent(bool diagnoseKo, uint8_t index)
{
    Event &event = _events[(_eventCount - index) % OPENKNX_SWA_DIAG_EVENTS];
    reply(diagnoseKo, "#%u %s %lu", index, causeNames[event.cause], event.uptime);
    reply(diagnoseKo, "o%02X/%02X c%02X/%02X", event.output, event.expectedOutput, event.config, event.expectedConfig);
    reply(diagnoseKo, "i%02X e%u L%u%u", event.input, event.wireError, event.lines & 1, (event.lines >> 1) & 1);
    if (event.pulseChannel == 0xFF)
        reply(diagnoseKo, "no pulse");
    else
        reply(diagnoseKo, "p%c +%lums", 'a' + event.pulseChannel, MIN(event.sincePulse, 999999UL));
    reply(diagnoseKo, "%umV %s", event.voltage, recoveryNames[event.recovery]);
}

void SwitchActuatorDiag::showHelp()
{
    logInfo("sa diag [clr]", "I2C expander diagnostics / clear counters and log");
    logInfo("sa log [1-8]", "list logged events / details of one event (1 = newest)");
    logInfo("sa reinit", "rewrite expander configuration and outputs");
    logInfo("sa i2c reset", "I2C bus recovery and reinit");
    logInfo("sa hwreset", "hardware reset of the expander and reinit");
    logInfo("sa resync", "repeat relay pulses for the current state");
    logInfo("sa auto 0-1", "automatic recovery off/on");
    logInfo("sa clk <kHz>", "set I2C clock");
    logInfo("sa rstdrv 0-1", "drive expander reset pin actively high");
    logInfo("sa fault", "simulate fault: expander reset without reinit");
}

bool SwitchActuatorDiag::processCommand(const std::string cmd, bool diagnoseKo)
{
    if (_expander == 0)
        return false;

    OpenKNX::GPIO::DiagInfo info;
    const uint8_t storedEvents = MIN(_eventCount, (uint32_t)OPENKNX_SWA_DIAG_EVENTS);

    if (cmd == "sa diag")
    {
        Cause cause = check(info);
        uint8_t lines = openknx.gpio.busLines();
        reply(diagnoseKo, "chk %s L%u%u", causeNames[cause], lines & 1, (lines >> 1) & 1);
        reply(diagnoseKo, "o%02X/%02X c%02X/%02X", info.output, info.expectedOutput, info.config, info.expectedConfig);
        reply(diagnoseKo, "i%02X p%02X e%u", info.input, info.polarity, info.lastWireError);
        reply(diagnoseKo, "ev B%lu C%lu O%lu", _causeCount[CauseBus], _causeCount[CauseConfig], _causeCount[CauseOutput]);
        reply(diagnoseKo, "ev P%lu V%lu", _causeCount[CausePin], _causeCount[CauseLowVoltage]);
        reply(diagnoseKo, "rc %lu/%lu/%lu F%lu", _recoveryCount[RecoveryReinit], _recoveryCount[RecoveryBus], _recoveryCount[RecoveryHwReset], _recoveryCount[RecoveryFailed]);
        reply(diagnoseKo, "nak %lu/%lu", info.wireErrors[2], info.wireErrors[3]);
        reply(diagnoseKo, "to %lu x%lu", info.wireErrors[5], info.wireErrors[1] + info.wireErrors[4] + info.wireErrors[6]);
        reply(diagnoseKo, "V%u m%u", _voltage, _voltageMin == 0xFFFF ? 0 : _voltageMin);
        reply(diagnoseKo, "auto%u c%lu r%u", _auto, openknx.gpio.getClock() / 1000, openknx.gpio.getResetPinDrive());
        return true;
    }
    else if (cmd == "sa diag clr")
    {
        memset(_causeCount, 0, sizeof(_causeCount));
        memset(_recoveryCount, 0, sizeof(_recoveryCount));
        _eventCount = 0;
        _voltageMin = 0xFFFF;
        reply(diagnoseKo, "diag cleared");
        return true;
    }
    else if (cmd == "sa log")
    {
        if (storedEvents == 0)
            reply(diagnoseKo, "log empty");
        for (uint8_t i = 1; i <= storedEvents; i++)
        {
            Event &event = _events[(_eventCount - i) % OPENKNX_SWA_DIAG_EVENTS];
            reply(diagnoseKo, "#%u %s %lu", i, causeNames[event.cause], event.uptime);
        }
        return true;
    }
    else if (cmd.length() == 8 && cmd.compare(0, 7, "sa log ") == 0)
    {
        uint8_t index = cmd.at(7) - '0';
        if (index < 1 || index > storedEvents)
            reply(diagnoseKo, "no event %c", cmd.at(7));
        else
            showEvent(diagnoseKo, index);
        return true;
    }
    else if (cmd == "sa reinit")
    {
        openknx.gpio.reinit(_expander);
        reply(diagnoseKo, "reinit %s", causeNames[check(info)]);
        return true;
    }
    else if (cmd == "sa i2c reset")
    {
        bool released = openknx.gpio.busRecover();
        openknx.gpio.reinit(_expander);
        reply(diagnoseKo, "i2c SDA%u %s", released, causeNames[check(info)]);
        return true;
    }
    else if (cmd == "sa hwreset")
    {
        openknx.gpio.hardwareReset();
        reply(diagnoseKo, "hwreset %s", causeNames[check(info)]);
        return true;
    }
    else if (cmd == "sa resync")
    {
        openknxSwitchActuatorModule.resyncChannels();
        reply(diagnoseKo, "resync ok");
        return true;
    }
    else if (cmd == "sa auto 0" || cmd == "sa auto 1")
    {
        _auto = cmd.at(8) == '1';
        reply(diagnoseKo, "auto %u", _auto);
        return true;
    }
    else if (cmd == "sa rstdrv 0" || cmd == "sa rstdrv 1")
    {
        openknx.gpio.setResetPinDrive(cmd.at(10) == '1');
        reply(diagnoseKo, "rstdrv %u", openknx.gpio.getResetPinDrive());
        return true;
    }
    else if (cmd.compare(0, 7, "sa clk ") == 0)
    {
        uint32_t clock = atoi(cmd.c_str() + 7);
        if (clock < 10 || clock > 1000)
            reply(diagnoseKo, "clk 10-1000kHz");
        else
        {
            openknx.gpio.setClock(clock * 1000);
            reply(diagnoseKo, "clk %lukHz", clock);
        }
        return true;
    }
    else if (!diagnoseKo && cmd == "sa fault")
    {
        // simulates a reset of the expander (e.g. by a glitch on the reset line): all pins become inputs
        openknx.gpio.hardwareReset(false);
        logInfoP("Expander reset without reinit");
        return true;
    }

    return false;
}
#endif
