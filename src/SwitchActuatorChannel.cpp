#include "SwitchActuatorChannel.h"
#include "SwitchActuatorModule.h"

SwitchActuatorChannel::SwitchActuatorChannel(uint8_t iChannelNumber, SwaRelayDriver *relay)
    : _relay(relay)
{
    _channelIndex = iChannelNumber;
}

SwitchActuatorChannel::~SwitchActuatorChannel()
{
    delete _relay;
}

void SwitchActuatorChannel::processInputKo(GroupObject &ko)
{
    if (!isChannelActive())
    {
        // deactivated, suspended or synchronous (a synchronous channel has no KOs)
        logTraceP("processInputKo: channel not active (%u, suspended %u, sync %u)", ParamSWA_ChActive, ParamSWA_ChSuspended, ParamSWA_ChSyncTarget);
        return;
    }

    // roller shutter: the interlocked channel has no KOs, the owner handles its roller shutter KOs
    if (isShutterRelay() && !_shutter)
        return;

    logDebugP("processInputKo: channel %u", _channelIndex);
    logIndentUp();

    if (_shutter && processShutterInput(ko))
    {
        logIndentDown();
        return;
    }

    bool newActive;
    switch (ko.asap())
    {
        case SWA_KoCentralFunction:
            // interlocked channels do not take part in the central function (the ETS hides the setting)
            if (ParamSWA_ChCentralFunction && interlockPartner() == nullptr)
            {
                newActive = ko.value(DPT_Switch);
                logDebugP("SWA_KoCentralFunction: %u", newActive);

                processSwitchInput(newActive);
            }
            break;
    }

    switch (SWA_KoCalcIndex(ko.asap()))
    {
        case SWA_KoChSwitch:
            newActive = ko.value(DPT_Switch);
            logDebugP("SWA_KocSwitch: %u", newActive);

            processSwitchInput(newActive);
            break;
        case SWA_KoChLock:
            newActive = ko.value(DPT_Switch);
            logDebugP("SWA_KocLock: %u", newActive);

            processLockInput(newActive);
            break;
        case SWA_KoChScene:
            processScene((uint8_t)ko.value(Dpt(18, 1, 1)) + 1, ko.value(Dpt(18, 1, 0)));
            break;
    }

    logIndentDown();
}

void SwitchActuatorChannel::processSwitchInput(bool newActive)
{
    logDebugP("processSwitchInput (newActive=%u)", newActive);

    if (KoSWA_ChLockStatus.value(DPT_Switch))
    {
        logDebugP("Channel is locked");

        if (ParamSWA_ChBehaviorUnlock == 3)
        {
            statusDuringLock = newActive;
            logDebugP("statusDuringLock: %u", newActive);
        }

        return;
    }

    if (isStairLight())
    {
        processStairLight(newActive);
        return;
    }

    if (newActive == (bool)KoSWA_ChStatus.value(DPT_Switch))
    {
        // the status does not change yet while a switch is pending: switching off during the switch on delay or the
        // interlock pause cancels the switch on, switching on during the switch off delay cancels the switch off
        if (!newActive && (turnOnDelayTimer > 0 || _interlockPending))
        {
            logDebugP("Pending switch on cancelled");
            turnOnDelayTimer = 0;
            _interlockPending = false;
        }
        else if (newActive && turnOffDelayTimer > 0)
        {
            logDebugP("Pending switch off cancelled");
            turnOffDelayTimer = 0;
        }

        // resend status anyway, so a sender repeating its command because a previous status
        // telegram got lost will receive the status again
        logDebugP("New value equals current status, resend status");
        sendStatus(newActive);
        return;
    }

    doSwitch(newActive);
}

// parameter byte of any channel (synchronous switching needs the parameters of the main channel)
static uint8_t channelParamByte(uint8_t channelIndex, uint16_t offset)
{
    return knx.paramByte(offset + SWA_ParamBlockOffset + channelIndex * SWA_ParamBlockSize);
}

// "Kanalaktivität" (Ch%C%Active) 0 deactivated, 1 activated, and "Suspendiert" (Ch%C%Suspended): a suspended channel keeps
// its settings and KOs in the ETS but works like a deactivated one (formerly "Funktionslos")
bool SwitchActuatorChannel::isEnabled(uint8_t channelIndex)
{
    return ((channelParamByte(channelIndex, SWA_ChActive) & SWA_ChActiveMask) >> SWA_ChActiveShift) == 1 &&
           ((channelParamByte(channelIndex, SWA_ChSuspended) & SWA_ChSuspendedMask) >> SWA_ChSuspendedShift) == 0;
}

// "Synchron schalten mit" (Ch%C%SyncTarget): 0 not synchronous, n synchronous to channel n (1 based)
bool SwitchActuatorChannel::isChannelActive()
{
    return ParamSWA_ChActive && !ParamSWA_ChSuspended && ParamSWA_ChSyncTarget == 0;
}

bool SwitchActuatorChannel::isFollower()
{
    return ParamSWA_ChActive && !ParamSWA_ChSuspended && ParamSWA_ChSyncTarget > 0;
}

int8_t SwitchActuatorChannel::mainChannelIndex()
{
    if (!isFollower())
        return -1;

    const uint8_t main = ParamSWA_ChSyncTarget - 1;
    if (main == _channelIndex || main >= openknxSwitchActuatorModule.visibleChannelCount())
        return -1;

    // the main channel has to be active itself and must not be synchronous to another channel
    if (!isEnabled(main))
        return -1;
    if (channelParamByte(main, SWA_ChSyncTarget) != 0)
        return -1;
    // an interlocked channel cannot be a main channel
    if (openknxSwitchActuatorModule.interlockPartner(main) >= 0)
        return -1;

    return main;
}

void SwitchActuatorChannel::followMain(bool active, bool operationMode)
{
    if (_relay == nullptr)
        return;

    writeOutput(active, operationMode);
    // no KOs on a synchronous channel, the status is kept for isRelayActive()
    KoSWA_ChStatus.valueNoSend(active, DPT_Switch);
}

void SwitchActuatorChannel::setOutput(bool on, bool operationMode)
{
    writeOutput(on, operationMode);
}

void SwitchActuatorChannel::writeOutput(bool on, bool operationMode)
{
    if (_relay == nullptr)
        return;

    if (_outputOn && !on)
    {
        _offSince = millis();
        _offSinceValid = true;
    }
    _outputOn = on;
    _outputWritten = true;
    _relay->set(operationMode ? !on : on);
}

void SwitchActuatorChannel::restoreStateAfterPowerLoss(bool saved)
{
    // roller shutter (stays stopped), synchronous channel (follows its main channel), "keine Änderung": the saved state,
    // that is the state after "bei Busspannungsverlust" (a bistable relay kept its contact without voltage)
    if (isShutterRelay() || isFollower() || ParamSWA_ChBehaviorPowerRegain == 0)
    {
        restoreState(saved);
        return;
    }

    // "bei Busspannungswiederkehr" Aus/Ein, like restorePower() after a short voltage drop without a restart
    const bool active = ParamSWA_ChBehaviorPowerRegain == 2;
    logDebugP("Start after a voltage loss, switch relay (active=%u)", active);
    doSwitchInternal(active);

    // switched on by power regain: a stair light still switches off after its time
    if (active && isStairLight())
    {
        stairPhase = STAIR_ON;
        stairTimer = delayTimerInit();
    }
}

void SwitchActuatorChannel::holdForRestart()
{
    if (_relay == nullptr)
        return;
    // a roller shutter relay drops out: the motor stops during the restart, the roller shutter stays stopped after it
    if (isShutterRelay())
        return;
    _relay->holdForRestart();
}

void SwitchActuatorChannel::settleKeptOutput()
{
    if (_relay != nullptr && _relay->kept() && !_outputWritten)
    {
        logDebugP("Relay kept over the restart, not restored: safe state");
        _relay->set(false);
    }
}

SwitchActuatorChannel *SwitchActuatorChannel::interlockPartner()
{
    const int8_t partner = openknxSwitchActuatorModule.interlockPartner(_channelIndex);
    return partner >= 0 ? openknxSwitchActuatorModule.getChannel(partner) : nullptr;
}

bool SwitchActuatorChannel::isLocked()
{
    return (bool)KoSWA_ChLockStatus.value(DPT_Switch);
}

bool SwitchActuatorChannel::isOffLongerThan(uint32_t ms)
{
    if (_outputOn)
        return false;
    return !_offSinceValid || delayCheck(_offSince, ms);
}

void SwitchActuatorChannel::interlockRelease()
{
    _interlockPending = false;
    turnOnDelayTimer = 0;
    if (isRelayActive() || _outputOn)
    {
        logDebugP("Interlock: switched off by the other channel");
        turnOffDelayTimer = 0;
        doSwitchInternal(false);
    }
}

void SwitchActuatorChannel::setOutputGroup(bool on)
{
    setOutput(on, ParamSWA_ChOperationMode);

    for (uint8_t i = 0; i < openknxSwitchActuatorModule.visibleChannelCount(); i++)
    {
        SwitchActuatorChannel *follower = openknxSwitchActuatorModule.getChannel(i);
        if (follower != nullptr && follower->mainChannelIndex() == _channelIndex)
            follower->setOutput(on, ParamSWA_ChOperationMode);
    }
}

void SwitchActuatorChannel::switchFollowers(bool active)
{
    for (uint8_t i = 0; i < openknxSwitchActuatorModule.visibleChannelCount(); i++)
    {
        SwitchActuatorChannel *follower = openknxSwitchActuatorModule.getChannel(i);
        if (follower != nullptr && follower->mainChannelIndex() == _channelIndex)
        {
            logDebugP("Switch synchronous channel %c (active=%u)", 'A' + i, active);
            follower->followMain(active, ParamSWA_ChOperationMode);
        }
    }
}

bool SwitchActuatorChannel::isStairLight()
{
    // "Zusatzfunktionen" -> "Treppenlicht aktivieren"
    return ParamSWA_ChStairLightActive;
}

void SwitchActuatorChannel::sendStatus(bool active)
{
    // roller shutter: no status KOs (hidden)
    if (isShutterRelay())
        return;

    // before the startup delay has elapsed (e.g. relay states restored from the flash) only the KO values are set,
    // loop() sends the status once afterwards
    if (!openknx.afterStartupDelay())
    {
        KoSWA_ChStatus.valueNoSend(active, DPT_Switch);
        if (ParamSWA_ChStatusInverted)
            KoSWA_ChStatusInverted.valueNoSend(!active, DPT_Switch);
        _statusPending = true;
        return;
    }

    _statusPending = false;
    KoSWA_ChStatus.value(active, DPT_Switch);

    if (ParamSWA_ChStatusInverted)
        KoSWA_ChStatusInverted.value(!active, DPT_Switch);
}

void SwitchActuatorChannel::processStairLight(bool on)
{
    logDebugP("processStairLight (on=%u, phase=%u)", on, stairPhase);

    if (on)
    {
        if (stairPhase != STAIR_IDLE && !ParamSWA_ChStairRetrigger)
        {
            logDebugP("Stair light running, retrigger not allowed");
            sendStatus(isRelayActive());
            return;
        }

        startStairLight();
    }
    else
    {
        if (!ParamSWA_ChStairOff)
        {
            logDebugP("Stair light can not be switched off");
            sendStatus(isRelayActive());
            return;
        }

        logDebugP("Stop stair light");
        stopStairLight();
    }
}

void SwitchActuatorChannel::startStairLight()
{
    logDebugP("Start stair light for %u ms", ParamSWA_ChStairTimeTimeMS);

    const bool wasWarning = stairPhase == STAIR_WARN;
    stairPhase = STAIR_ON;
    stairTimer = delayTimerInit();

    if (!isRelayActive())
    {
        doSwitch(true);
        return;
    }

    // output was switched off by the prewarning, switch it on again
    if (wasWarning)
        setOutputGroup(true);

    sendStatus(true);
}

void SwitchActuatorChannel::stopStairLight()
{
    stairPhase = STAIR_IDLE;
    doSwitch(false);
}

void SwitchActuatorChannel::loopStairLight()
{
    switch (stairPhase)
    {
        case STAIR_IDLE:
            return;

        case STAIR_ON:
            if (!delayCheck(stairTimer, ParamSWA_ChStairTimeTimeMS))
                return;

            if (!ParamSWA_ChStairWarn)
            {
                logDebugP("Stair light time elapsed");
                stopStairLight();
                return;
            }

            // prewarning: switch output off for the warning duration, the status stays on
            logDebugP("Stair light time elapsed, prewarning for %u ms", ParamSWA_ChStairWarnDurationTimeMS);
            stairPhase = STAIR_WARN;
            stairTimer = delayTimerInit();
            setOutputGroup(false);
            return;

        case STAIR_WARN:
            if (!delayCheck(stairTimer, ParamSWA_ChStairWarnDurationTimeMS))
                return;

            // switch output on again for the prewarning time
            logDebugP("Prewarning done, light on for %u ms", ParamSWA_ChStairPrewarnTimeMS);
            stairPhase = STAIR_PREWARN;
            stairTimer = delayTimerInit();
            setOutputGroup(true);
            return;

        case STAIR_PREWARN:
            if (!delayCheck(stairTimer, ParamSWA_ChStairPrewarnTimeMS))
                return;

            logDebugP("Prewarning time elapsed");
            stopStairLight();
            return;
    }
}

void SwitchActuatorChannel::restoreState(bool active)
{
    // a synchronous channel is restored together with its main channel
    if (isFollower())
        return;
    // a roller shutter stays stopped after a restart (and after an overtemperature)
    if (isShutterRelay())
        return;

    if (active && isStairLight())
        processStairLight(true);
    // relay held over the restart: it never dropped out, no switch on/off delay
    else if (_relay != nullptr && _relay->kept())
        doSwitchInternal(active, false);
    else
        doSwitch(active, false);
}

void SwitchActuatorChannel::processLockInput(bool newActive)
{
    if (newActive == (bool)KoSWA_ChLockStatus.value(DPT_Switch))
    {
        logDebugP("New value equals current status");
        return;
    }

    KoSWA_ChLockStatus.value(newActive, DPT_Switch);

    if (newActive)
    {
        // a lock freezes the channel, a running stair light time is stopped. If the output
        // is just off because of the prewarning, it is switched on again to match the status.
        if (stairPhase == STAIR_WARN)
            setOutputGroup(true);
        stairPhase = STAIR_IDLE;

        statusDuringLock = (bool)KoSWA_ChStatus.value(DPT_Switch);

        if (ParamSWA_ChBehaviorLock > 0)
        {
            bool active = ParamSWA_ChBehaviorLock == 2;
            logDebugP("Lock active, switch relay (active=%u)", active);

            doSwitch(active);
        }
    }
    else
    {
        switch (ParamSWA_ChBehaviorUnlock)
        {
            case 1:
                logDebugP("Lock inative, switch relay (active=0)");
                doSwitch(false);
                break;
            case 2:
                logDebugP("Lock inative, switch relay (active=1)");
                doSwitch(true);
                break;
            case 3:
            case 4:
                logDebugP("Lock inative, switch relay (active=%u)", statusDuringLock);
                doSwitch(statusDuringLock);
                break;
        }
    }
}

void SwitchActuatorChannel::processScene(uint8_t sceneNumber, bool learn)
{
    logDebugP("processScene (sceneNumber=%u, learn=%u)", sceneNumber, learn);

    if (learn)
    {
        logInfoP("Scene learning not supported");
        return;
    }

    if (ParamSWA_ChSceneAActive &&
        ParamSWA_ChSceneANumber == sceneNumber)
    {
        switch (ParamSWA_ChSceneABehavior)
        {
            case 0:
                processSwitchInput(false);
                break;
            case 1:
                processSwitchInput(true);
                break;
            case 2: // ETS: Sperren
                processLockInput(true);
                break;
            case 3: // ETS: Entsperren
                processLockInput(false);
                break;
        }
    }
    else if (ParamSWA_ChSceneBActive &&
             ParamSWA_ChSceneBNumber == sceneNumber)
    {
        switch (ParamSWA_ChSceneBBehavior)
        {
            case 0:
                processSwitchInput(false);
                break;
            case 1:
                processSwitchInput(true);
                break;
            case 2: // ETS: Sperren
                processLockInput(true);
                break;
            case 3: // ETS: Entsperren
                processLockInput(false);
                break;
        }
    }
    else if (ParamSWA_ChSceneCActive &&
             ParamSWA_ChSceneCNumber == sceneNumber)
    {
        switch (ParamSWA_ChSceneCBehavior)
        {
            case 0:
                processSwitchInput(false);
                break;
            case 1:
                processSwitchInput(true);
                break;
            case 2: // ETS: Sperren
                processLockInput(true);
                break;
            case 3: // ETS: Entsperren
                processLockInput(false);
                break;
        }
    }
    else if (ParamSWA_ChSceneDActive &&
             ParamSWA_ChSceneDNumber == sceneNumber)
    {
        switch (ParamSWA_ChSceneDBehavior)
        {
            case 0:
                processSwitchInput(false);
                break;
            case 1:
                processSwitchInput(true);
                break;
            case 2: // ETS: Sperren
                processLockInput(true);
                break;
            case 3: // ETS: Entsperren
                processLockInput(false);
                break;
        }
    }
    else if (ParamSWA_ChSceneEActive &&
             ParamSWA_ChSceneENumber == sceneNumber)
    {
        switch (ParamSWA_ChSceneEBehavior)
        {
            case 0:
                processSwitchInput(false);
                break;
            case 1:
                processSwitchInput(true);
                break;
            case 2: // ETS: Sperren
                processLockInput(true);
                break;
            case 3: // ETS: Entsperren
                processLockInput(false);
                break;
        }
    }
    else if (ParamSWA_ChSceneFActive &&
             ParamSWA_ChSceneFNumber == sceneNumber)
    {
        switch (ParamSWA_ChSceneFBehavior)
        {
            case 0:
                processSwitchInput(false);
                break;
            case 1:
                processSwitchInput(true);
                break;
            case 2: // ETS: Sperren
                processLockInput(true);
                break;
            case 3: // ETS: Entsperren
                processLockInput(false);
                break;
        }
    }
    else if (ParamSWA_ChSceneGActive &&
             ParamSWA_ChSceneGNumber == sceneNumber)
    {
        switch (ParamSWA_ChSceneGBehavior)
        {
            case 0:
                processSwitchInput(false);
                break;
            case 1:
                processSwitchInput(true);
                break;
            case 2: // ETS: Sperren
                processLockInput(true);
                break;
            case 3: // ETS: Entsperren
                processLockInput(false);
                break;
        }
    }
    else if (ParamSWA_ChSceneHActive &&
             ParamSWA_ChSceneHNumber == sceneNumber)
    {
        switch (ParamSWA_ChSceneHBehavior)
        {
            case 0:
                processSwitchInput(false);
                break;
            case 1:
                processSwitchInput(true);
                break;
            case 2: // ETS: Sperren
                processLockInput(true);
                break;
            case 3: // ETS: Entsperren
                processLockInput(false);
                break;
        }
    }
}

void SwitchActuatorChannel::doSwitch(bool active, bool syncSwitch)
{
    logDebugP("doSwitch (active=%u, syncSwitch=%u)", active, syncSwitch);

    // a synchronous channel is switched by its main channel (e.g. front button, console)
    if (isFollower())
    {
        const int8_t main = mainChannelIndex();
        if (main >= 0)
            openknxSwitchActuatorModule.doSwitchChannel(main, active);
        return;
    }

    if (active && ParamSWA_ChTurnOnDelayTimeMS > 0)
    {
        turnOnDelayTimer = delayTimerInit();

        // if switch on during switch off delay, we won't turn off anymore
        turnOffDelayTimer = 0;
    }
    else if (!active && ParamSWA_ChTurnOffDelayTimeMS > 0)
    {
        turnOffDelayTimer = delayTimerInit();

        // if switch off during switch on delay, we won't turn on anymore
        turnOnDelayTimer = 0;
    }
    else
        doSwitchInternal(active, syncSwitch);
}

void SwitchActuatorChannel::doSwitchInternal(bool active, bool syncSwitch)
{
#if OPENKNX_SWA_CHANNEL_COUNT > 0
    // a synchronous channel never switches on its own, the request goes to its main channel
    if (isFollower())
    {
        const int8_t main = mainChannelIndex();
        if (main >= 0)
            openknxSwitchActuatorModule.doSwitchChannel(main, active);
        else
            logDebugP("doSwitchInternal: synchronous channel without valid main channel (%u)", ParamSWA_ChSyncTarget);
        return;
    }

    if (!isChannelActive())
    {
        logDebugP("doSwitchInternal: Channel not active (%u, suspended %u)", ParamSWA_ChActive, ParamSWA_ChSuspended);
        return;
    }

    // any switch off ends a running stair light (including its prewarning) and a pending switch on (interlock)
    if (!active)
    {
        stairPhase = STAIR_IDLE;
        _interlockPending = false;
    }

    if (_relay == nullptr)
    {
        logErrorP("No relay driver for channel index %u (hardware channel count %u)", _channelIndex, OPENKNX_SWA_CHANNEL_COUNT);
        return;
    }

    if (active)
    {
        // no switching on while the device is too hot
        if (openknxSwitchActuatorModule.isOverTemperature())
        {
            logInfoP("Overtemperature, channel is not switched on");
            stairPhase = STAIR_IDLE;
            sendStatus(isRelayActive());
            return;
        }

        // interlock: the other channel goes off first, this one goes on after the pause (loop)
        SwitchActuatorChannel *partner = interlockPartner();
        if (partner != nullptr)
        {
            if (partner->isLocked() && partner->isRelayActive())
            {
                logInfoP("Interlock: channel %c is locked and on, channel is not switched on", 'A' + openknxSwitchActuatorModule.interlockPartner(_channelIndex));
                _interlockPending = false;
                stairPhase = STAIR_IDLE;
                sendStatus(isRelayActive());
                return;
            }

            partner->interlockRelease();
            const uint16_t pause = openknxSwitchActuatorModule.interlockPauseMS(_channelIndex);
            if (!_outputOn && pause > 0 && !partner->isOffLongerThan(pause))
            {
                logDebugP("Interlock: switch on after %u ms", pause);
                _interlockPending = true;
                return;
            }
            _interlockPending = false;
        }
    }

    // switched in the meantime (e.g. switched off manually): no reactivation after an overtemperature
    // (protectionOff sets it again after its own switch off)
    _reactivatePending = false;

    // invert in case of operation mode is opening contact
    // a roller shutter motor is always switched by normally open contacts (the operation mode is hidden then)
    const bool operationMode = isShutterRelay() ? false : ParamSWA_ChOperationMode;
    logDebugP("Switch %s relay (active=%u, operation mode %u)", _relay->name(), active, operationMode);
    writeOutput(active, operationMode);

    // roller shutter: no status KOs (hidden), the status is kept for isRelayActive()
    if (isShutterRelay())
        KoSWA_ChStatus.valueNoSend(active, DPT_Switch);
    else
    {
        logDebugP("Set channel status %u", active);
        sendStatus(active);
    }

    // all channels synchronous to this channel follow (output and status, with the operation mode of this channel)
    switchFollowers(active);
#endif
}

void SwitchActuatorChannel::setup(bool configured)
{
#if OPENKNX_SWA_CHANNEL_COUNT > 0
    // always bring hardware into a defined state
    if (_relay != nullptr)
        _relay->init();

    if (configured)
    {
        if (ParamSWA_ChStatusCyclicTimeMS > 0)
            statusCyclicSendTimer = delayTimerInit();

        // roller shutter (owner of an interlocked pair)
        setupShutter();
    }
#endif
}

void SwitchActuatorChannel::loop()
{
#if OPENKNX_SWA_CHANNEL_COUNT > 0
    if (_relay != nullptr)
        _relay->loop();

    loopStairLight();

    if (turnOnDelayTimer > 0 && delayCheck(turnOnDelayTimer, ParamSWA_ChTurnOnDelayTimeMS))
    {
        logDebugP("Turn relay on after turn on delay");
        doSwitchInternal(true);
        turnOnDelayTimer = 0;
    }
    if (turnOffDelayTimer > 0 && delayCheck(turnOffDelayTimer, ParamSWA_ChTurnOffDelayTimeMS))
    {
        logDebugP("Turn relay off after turn off delay");
        doSwitchInternal(false);
        turnOffDelayTimer = 0;
    }

    // interlock: switch on as soon as the other channel is off for the pause
    if (_interlockPending)
    {
        SwitchActuatorChannel *partner = interlockPartner();
        if (partner == nullptr || partner->isOffLongerThan(openknxSwitchActuatorModule.interlockPauseMS(_channelIndex)))
        {
            logDebugP("Interlock: pause passed, switch on");
            _interlockPending = false;
            doSwitchInternal(true);
        }
    }

    // On/off status is sent immediately on change in doSwitchInternal(); here we only handle the
    // cyclic resend through the shared helper so all status outputs use the same mechanism.
    // not for a roller shutter (no status KO). Nothing is sent before the startup delay has elapsed, a status set
    // before is sent once afterwards.
    if (!isShutterRelay() && openknx.afterStartupDelay())
    {
        if (_statusPending)
        {
            sendStatus(isRelayActive());
            if (ParamSWA_ChStatusCyclicTimeMS > 0)
                statusCyclicSendTimer = delayTimerInit();
        }
        SwaStatus::sendSwitch(KoSWA_ChStatus, true, isRelayActive(), ParamSWA_ChStatusCyclicTimeMS, statusCyclicSendTimer);
    }

#ifdef OPENKNX_SWA_SWITCH_PINS
    if (ParamSWA_FrontControlInput)
    {
        if (delayCheck(switchLastTrigger, SWITCH_DEBOUNCE) &&
            openknx.gpio.digitalRead(RELAY_SWITCH_PINS[_channelIndex]) == OPENKNX_SWA_SWITCH_ACTIVE_ON)
        {
            logDebugP("Button channel %u pressed", _channelIndex + 1);
            switchLastTrigger = delayTimerInit();
            const int8_t shutterOwner = openknxSwitchActuatorModule.shutterOwner(_channelIndex);
            SwitchActuatorChannel *shutter = shutterOwner >= 0 ? openknxSwitchActuatorModule.getChannel(shutterOwner) : nullptr;
            if (shutter != nullptr)
                // roller shutter: the button drives into the direction of its relay, stops a movement
                shutter->shutterButton(shutter->shutterRelay(true) == this);
            else if (isStairLight())
                // button starts (or retriggers) the stair light, switches off if allowed
                processStairLight(!(isRelayActive() && ParamSWA_ChStairOff));
            else
                doSwitch(!isRelayActive());
        }
    }
#endif
    openknx.ledFunctions.get(OPENKNX_LEDFUNC_SWA_CHANNEL_STATUS)->on(isRelayActive());
#ifdef OPENKNX_SWA_STATUS_PINS
    if (ParamSWA_FrontControlOutput)
        openknx.gpio.digitalWrite(RELAY_STATUS_PINS[_channelIndex], isRelayActive() ? OPENKNX_SWA_STATUS_ACTIVE_ON : !OPENKNX_SWA_STATUS_ACTIVE_ON);
#endif

    loopShutter();
#endif
}

void SwitchActuatorChannel::protectionOff(bool reactivate)
{
    // a synchronous channel is switched off together with its group by the main channel
    if (isFollower())
    {
        const int8_t main = mainChannelIndex();
        SwitchActuatorChannel *mainChannel = main >= 0 ? openknxSwitchActuatorModule.getChannel(main) : nullptr;
        if (mainChannel != nullptr)
            mainChannel->protectionOff(reactivate);
        return;
    }

    turnOnDelayTimer = 0;
    turnOffDelayTimer = 0;
    stairPhase = STAIR_IDLE;

    // this relay and all relays synchronous to it; only a channel that was on is reactivated
    // (a second call, e.g. for a synchronous channel, keeps the pending reactivation)
    if (isRelayActive())
    {
        doSwitchInternal(false);
        _reactivatePending = reactivate;
    }
}

void SwitchActuatorChannel::overloadOff()
{
    // roller shutter: the owner stops the movement (both relays off, position and status stay right)
    const int8_t owner = openknxSwitchActuatorModule.shutterOwner(_channelIndex);
    if (owner >= 0)
    {
        SwitchActuatorChannel *ownerChannel = openknxSwitchActuatorModule.getChannel(owner);
        if (ownerChannel != nullptr)
            ownerChannel->shutterStop();
        return;
    }
    protectionOff(false);
}

void SwitchActuatorChannel::reactivate()
{
    if (!_reactivatePending)
        return;

    _reactivatePending = false;

    // a locked channel is not switched, it is on after the unlock (like a switch command during the lock)
    if (KoSWA_ChLockStatus.value(DPT_Switch))
    {
        logInfoP("Reactivate after overtemperature: channel is locked, on after unlock");
        statusDuringLock = true;
        return;
    }

    logInfoP("Reactivate after overtemperature");
    // like restoring after a restart: switch on delay, stair light starts again, synchronous channels follow
    restoreState(true);
}

void SwitchActuatorChannel::testRelay(bool active)
{
    // never both relays of an interlocked pair on, also not in the test mode
    SwitchActuatorChannel *partner = active ? interlockPartner() : nullptr;
    if (partner != nullptr)
        partner->testRelay(false);

    if (_relay != nullptr)
        _relay->setBlocking(active);
}

bool SwitchActuatorChannel::isRelayActive()
{
    return (bool)KoSWA_ChStatus.value(DPT_Switch);
}

void SwitchActuatorChannel::savePower()
{
    // roller shutter: stop
    if (isShutterRelay())
    {
        if (_shutter)
            shutterStop();
        return;
    }

    // a synchronous channel follows the behavior of its main channel
    if (isFollower())
        return;

    if (ParamSWA_ChBehaviorPowerLoss > 0)
    {
        bool active = ParamSWA_ChBehaviorPowerLoss == 2;
        logDebugP("Save power, switch relay (active=%u)", active);

        doSwitchInternal(active);
    }
}

bool SwitchActuatorChannel::restorePower()
{
    // roller shutter: stays stopped
    if (isShutterRelay())
        return true;

    // a synchronous channel follows the behavior of its main channel
    if (isFollower())
        return true;

    if (ParamSWA_ChBehaviorPowerRegain > 0)
    {
        bool active = ParamSWA_ChBehaviorPowerRegain == 2;
        doSwitchInternal(active);

        // switched on by power regain: a stair light still switches off after its time
        if (active && isStairLight())
        {
            stairPhase = STAIR_ON;
            stairTimer = delayTimerInit();
        }

        logDebugP("Restore power, switch relay (active=%u)", active);
    }

    return true;
}

const std::string SwitchActuatorChannel::name()
{
    return "SwitchChannel";
}
