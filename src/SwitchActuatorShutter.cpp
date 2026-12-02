// Roller shutter ("Rollladen") and blind ("Jalousie"): the channel with the checked interlock box (owner) of a valid pair
// drives both relays, one up and one down (Ch%C%ShutterDirection). The interlock of the relays
// (SwitchActuatorChannel::doSwitchInternal) keeps them from being on together and waits the pause ("Umschaltpause") before
// the direction changes.
// The position is calculated from the travel times: 0 top (open) .. 1 bottom (closed), integrated from the relay outputs,
// so the pause and a switch off by the protection (overtemperature, load switch off) are taken into account.
// With "Automatische Fahrzeitmessung" the end positions and travel times are detected by the motor current, read from a
// KO: an existing KO of the device by its number ("Bestehendes KO verwenden", like OFM-Meter, e.g. the KO "Strom" of an
// OFM-PowerSensor channel, updated on every measurement without sending) or the own KOs "Motorstrom Auf/Ab"
// of an external measurement (with "Verzögerung der Strommessung"). No C++ interface to OFM-PowerSensor is used for it.
// Blind: at the start of each movement the slats turn first (down: close, up: open, "Wendezeit"), only then the blind
// moves. Slat 0 open .. 1 closed. A slat movement therefore never changes the position.
#include "SwitchActuatorChannel.h"
#include "SwitchActuatorModule.h"

// lock and unlock action (PT-SWAShutterAction)
#define SWA_SHUTTER_ACTION_UP 1
#define SWA_SHUTTER_ACTION_DOWN 2
#define SWA_SHUTTER_ACTION_STOP 3

// position in the flash: 0..200 (0.5 % steps), unknown: SWA_SHUTTER_FLASH_UNKNOWN (SwitchActuatorChannel.h)
#define SWA_SHUTTER_FLASH_STEPS 200

// shortest slat step
#define SWA_BLIND_MIN_STEP_MS 50

// end position detection: ignored after switching on (motor starts), current below the threshold for this time
#define SWA_SHUTTER_END_START_MS 1000
#define SWA_SHUTTER_END_LOW_MS 500
// travel time until the first measurement ("Automatische Fahrzeitmessung")
#define SWA_SHUTTER_DEFAULT_TRAVEL_MS 45000
// longest movement of the travel time measurement without a drop of the current
#define SWA_SHUTTER_MEASURE_MAX_MS 300000

bool SwitchActuatorChannel::isShutterRelay()
{
    return openknxSwitchActuatorModule.shutterOwner(_channelIndex) >= 0;
}

SwitchActuatorChannel *SwitchActuatorChannel::shutterRelay(bool up)
{
    SwitchActuatorChannel *partner = interlockPartner();
    if (partner == nullptr)
        return nullptr;

    // "Fahrtrichtung" 0: this channel drives up, 1: this channel drives down
    const bool thisUp = !ParamSWA_ChShutterDirection;
    return (up == thisUp) ? this : partner;
}

void SwitchActuatorChannel::setupShutter()
{
    _shutter = openknxSwitchActuatorModule.shutterOwner(_channelIndex) == _channelIndex;
    if (!_shutter)
        return;

    _blind = ParamSWA_ChShutterType;
    // "Automatische Fahrzeitmessung": end positions and travel times by the motor current from a KO: an existing KO of the
    // device for each direction ("Bestehendes KO verwenden", number from the ETS, like OFM-Meter) or the own KOs
    // "Motorstrom Auf/Ab" (measurement in another device). Without a usable KO like without measurement (travel time 45 s).
    _shCurExternal = !ParamSWA_ChShutterCurrentExistingKo;
    _shExtValid[0] = _shExtValid[1] = false;
    if (_shCurExternal)
    {
        _shCurDelayMS = ParamSWA_ChShutterCurrentDelay;
        _shAuto = ParamSWA_ChShutterAutoMeasure;
    }
    else
    {
        _shCurDelayMS = 0;
        _shCurKo[0] = shutterCurrentKo(ParamSWA_ChShutterCurrentKoUp);
        _shCurKo[1] = shutterCurrentKo(ParamSWA_ChShutterCurrentKoDown);
        _shAuto = ParamSWA_ChShutterAutoMeasure && _shCurKo[0] > 0 && _shCurKo[1] > 0;
        if (ParamSWA_ChShutterAutoMeasure && !_shAuto)
            logInfoP("Roller shutter: no usable current KO, travel time measurement off");
    }
    _shEndDetect = _shAuto;
    _shSwitchOffCurrent = _shAuto && ParamSWA_ChShutterSwitchOff;
    if (_blind)
        logDebugP("Blind, slats %u ms in %u steps", ParamSWA_ChBlindTurnTime, ParamSWA_ChBlindSteps);
    if (_shAuto && _shCurExternal)
        logDebugP("Roller shutter, travel time measurement below %u mA (external KO, delay %u ms), switch off %s", ParamSWA_ChShutterEndCurrent, _shCurDelayMS, _shSwitchOffCurrent ? "by current" : "after the time");
    else if (_shAuto)
        logDebugP("Roller shutter, travel time measurement below %u mA (KO %u/%u), switch off %s", ParamSWA_ChShutterEndCurrent, _shCurKo[0], _shCurKo[1], _shSwitchOffCurrent ? "by current" : "after the time");
    else
        logDebugP("Roller shutter, up %lu ms, down %lu ms", (unsigned long)shutterTravelMS(true), (unsigned long)shutterTravelMS(false));
    _shLastLoop = millis();
    _shDir = SH_STOP;
    KoSWA_ChShutterMoving.valueNoSend(false, DPT_State);
    KoSWA_ChShutterDirectionStatus.valueNoSend(false, DPT_UpDown);
    sendShutterStatus(false);
}

// scene number 1..64: the first active scene with this number
void SwitchActuatorChannel::processShutterScene(uint8_t sceneNumber)
{
    for (uint8_t i = 0; i < 8; i++)
    {
        const bool active = knx.paramByte(SWA_ParamCalcIndex(SWA_ChSceneAActive + 2 * i)) & SWA_ChSceneAActiveMask;
        if (!active || knx.paramByte(SWA_ParamCalcIndex(SWA_ChSceneANumber + 2 * i)) != sceneNumber)
            continue;

        const float position = MIN(knx.paramByte(SWA_ParamCalcIndex(SWA_ChSceneAShPosition + 2 * i)), (uint8_t)100) / 100.0f;
        const float slat = MIN(knx.paramByte(SWA_ParamCalcIndex(SWA_ChSceneAShSlat + 2 * i)), (uint8_t)100) / 100.0f;
        logDebugP("Roller shutter scene %u: position %u %%, slats %u %%", sceneNumber, (uint8_t)(position * 100.0f + 0.5f), (uint8_t)(slat * 100.0f + 0.5f));

        shutterGoto(position);
        if (!_blind)
            return;
        // slats after the position (instead of "Lamellen nach Positionsfahrt")
        if (!_shPosKnown)
            _slAfterReference = slat;
        else if (_shDir != SH_STOP)
            _slRestore = slat;
        else
            slatGoto(slat);
        return;
    }
    logDebugP("Roller shutter scene %u not configured", sceneNumber);
}

// existing current KO of a direction (number from the ETS), 0 = no usable KO
uint16_t SwitchActuatorChannel::shutterCurrentKo(uint16_t number)
{
    if (number == 0 || number > MAIN_MaxKoNumber)
        return 0;
    // DPT 14.019 (4 bytes), another size could not be read as a current
    if (knx.getGroupObject(number).valueSize() != 4)
    {
        logInfoP("Roller shutter: KO %u is not a current (DPT 14.019)", number);
        return 0;
    }
    return number;
}

// motor current of a direction in A (absolute value), false while there is no value yet
bool SwitchActuatorChannel::shutterReadCurrent(bool up, float &current)
{
    if (_shCurExternal)
    {
        const uint8_t idx = up ? 0 : 1;
        if (!_shExtValid[idx])
            return false;
        current = _shExtCurrent[idx];
        return true;
    }

    const uint16_t number = _shCurKo[up ? 0 : 1];
    if (number == 0)
        return false;
    GroupObject &ko = knx.getGroupObject(number);
    if (!ko.initialized())
        return false;
    current = fabsf((float)ko.value(DPT_Value_Electric_Current));
    return true;
}

// end position detection: the motor current (polled from the KO) is below the threshold for a while (the motor's limit
// switch has switched off), not in the first second after switching on (plus the delay of an external measurement)
bool SwitchActuatorChannel::shutterEndDetected(SwitchActuatorChannel *relay, bool up, uint32_t dt)
{
    if (!_shEndDetect || !relay->_outputOn)
    {
        _shRunMS = 0;
        _shLowMS = 0;
        return false;
    }

    _shRunMS += dt;
    // once per movement (with "nach Fahrzeitverlängerung" the relay stays on after the detection), only with a valid current
    float current;
    if (_shEndSeen || _shRunMS < SWA_SHUTTER_END_START_MS + _shCurDelayMS || !shutterReadCurrent(up, current))
        return false;

    if (current * 1000.0f < ParamSWA_ChShutterEndCurrent)
        _shLowMS += dt;
    else
        _shLowMS = 0;
    return _shLowMS >= SWA_SHUTTER_END_LOW_MS;
}

// "Fahrzeitmessung starten": to the top, down (measures the time down), up (measures the time up)
void SwitchActuatorChannel::startTravelMeasure()
{
    logDebugP("Roller shutter travel time measurement started");
    _shPosKnown = false;
    shutterMove(SH_UP, 0.0f);
    _tmPhase = 1;
}

// end position reached (detected by the current): measured time, next phase of the measurement or running correction
void SwitchActuatorChannel::shutterEndReached(bool up)
{
    // movement time of the motor: relay time without the detection, the delay of an external measurement, the start
    // delay and the turn of the slats
    const int32_t runMS = (int32_t)_shRunMS - SWA_SHUTTER_END_LOW_MS - (int32_t)_shCurDelayMS - shutterStartDelayMS() - (_blind ? (int32_t)ParamSWA_ChBlindTurnTime : 0);
    const uint8_t idx = up ? 0 : 1;
    logDebugP("Roller shutter end position %s detected by the current after %ld ms", up ? "top" : "bottom", (long)runMS);

    _shPos = up ? 0.0f : 1.0f;
    if (_blind)
        _slPos = _shPos;
    _shPosKnown = true;

    if (runMS >= 1000)
    {
        const uint32_t old = _tmTime[idx];
        if (_tmPhase >= 2)
        {
            _tmTime[idx] = runMS;
            logInfoP("Travel time %s measured: %ld ms", up ? "up" : "down", (long)runMS);
        }
        else if (_tcValid && ParamSWA_ChShutterAutoCorrect && (old == 0 || (runMS > (int32_t)(old / 2) && runMS < (int32_t)(old * 2))))
        {
            _tmTime[idx] = runMS;
            logDebugP("Travel time %s corrected: %lu -> %ld ms", up ? "up" : "down", (unsigned long)old, (long)runMS);
        }
    }
}

bool SwitchActuatorChannel::isShutterMoving()
{
    SwitchActuatorChannel *up = shutterRelay(true);
    SwitchActuatorChannel *down = shutterRelay(false);
    if (up == nullptr || down == nullptr)
        return false;

    return up->_outputOn || down->_outputOn || up->_interlockPending || down->_interlockPending;
}

bool SwitchActuatorChannel::processShutterInput(GroupObject &ko)
{
    const bool locked = isLocked();
    switch (SWA_KoCalcIndex(ko.asap()))
    {
        case SWA_KoChSwitch:
            // not used by a roller shutter
            return true;
        case SWA_KoChScene:
            // scene: position and slat position, no learning
            if (locked)
                logDebugP("Roller shutter locked, scene ignored");
            else if ((bool)ko.value(Dpt(18, 1, 0)))
                logInfoP("Scene learning not supported");
            else
                processShutterScene((uint8_t)ko.value(Dpt(18, 1, 1)) + 1);
            return true;
        case SWA_KoChLock:
            processShutterLock(ko.value(DPT_Switch));
            return true;
        case SWA_KoChShutterUpDown:
            if (locked)
                logDebugP("Roller shutter locked, up/down ignored");
            else if (ParamSWA_ChShutterUpDownStop && isShutterMoving())
                // "Auf/Ab kann stoppen" (single object control)
                shutterStop();
            else if ((bool)ko.value(DPT_UpDown))
                shutterMove(SH_DOWN, 1.0f);
            else
                shutterMove(SH_UP, 0.0f);
            return true;
        case SWA_KoChShutterStop:
            // stop while moving; standing: blind one slat step, roller shutter with "Kurzzeitbetrieb" a short movement
            // (0 up/open, 1 down/close), otherwise nothing
            if (!locked)
            {
                if (isShutterMoving())
                    shutterStop();
                else if (_blind)
                    slatStep((bool)ko.value(DPT_Step));
                else if (ParamSWA_ChShutterShortActive)
                    shutterTimedStep((bool)ko.value(DPT_Step), ParamSWA_ChShutterShortTime);
            }
            return true;
        case SWA_KoChShutterPosition:
            if (!locked)
                shutterGoto((uint8_t)ko.value(DPT_Scaling) / 100.0f);
            return true;
        case SWA_KoChBlindSlat:
            if (!locked && _blind)
                slatGoto((uint8_t)ko.value(DPT_Scaling) / 100.0f);
            return true;
        case SWA_KoChShutterCurrentUp:
        case SWA_KoChShutterCurrentDown:
            // motor current of an external measurement (also while locked, the motor may move); one measurement for
            // both directions sends to both KOs over the same group address
            if (_shCurExternal)
            {
                const uint8_t idx = SWA_KoCalcIndex(ko.asap()) == SWA_KoChShutterCurrentUp ? 0 : 1;
                _shExtCurrent[idx] = fabsf((float)ko.value(DPT_Value_Electric_Current));
                _shExtValid[idx] = true;
            }
            return true;
        case SWA_KoChShutterMeasure:
            if (!locked && _shAuto && (bool)ko.value(DPT_Trigger))
                startTravelMeasure();
            return true;
        case SWA_KoChShutterReference:
            if (!locked && (bool)ko.value(DPT_Trigger))
            {
                // drive to the top end position, the position is known afterwards
                _shPosKnown = false;
                shutterMove(SH_UP, 0.0f);
            }
            return true;
    }
    return false;
}

void SwitchActuatorChannel::processShutterLock(bool lock)
{
    if (lock == isLocked())
        return;

    KoSWA_ChLockStatus.value(lock, DPT_Switch);
    shutterAction(lock ? ParamSWA_ChShutterLockAction : ParamSWA_ChShutterUnlockAction);
}

void SwitchActuatorChannel::shutterAction(uint8_t action)
{
    switch (action)
    {
        case SWA_SHUTTER_ACTION_UP:
            shutterMove(SH_UP, 0.0f);
            break;
        case SWA_SHUTTER_ACTION_DOWN:
            shutterMove(SH_DOWN, 1.0f);
            break;
        case SWA_SHUTTER_ACTION_STOP:
            shutterStop();
            break;
    }
}

void SwitchActuatorChannel::shutterButton(bool up)
{
    if (isLocked())
        return;

    // a press during a movement stops, otherwise drive into the end position of the button's direction
    if (isShutterMoving())
        shutterStop();
    else
        shutterMove(up ? SH_UP : SH_DOWN, up ? 0.0f : 1.0f);
}

void SwitchActuatorChannel::shutterClearTargets()
{
    _shTarget = -1.0f;
    _shAfterReference = -1.0f;
    _shOverrunMS = 0;
    _slTarget = -1.0f;
    _slRestore = -1.0f;
    _slAfterReference = -1.0f;
    _shStepMS = 0;
    // every new command ends a travel time measurement and the running correction of this movement
    _tmPhase = 0;
    _tcValid = false;
    _shEndSeen = false;
}

// start a movement, the caller sets the target afterwards
void SwitchActuatorChannel::shutterStart(ShutterDir dir)
{
    shutterClearTargets();
    SwitchActuatorChannel *relay = shutterRelay(dir == SH_UP);
    if (relay == nullptr)
        return;

    _shDir = dir;
    // switches the other relay off first and waits for the pause (interlock)
    if (!relay->_outputOn)
        relay->doSwitchInternal(true);
}

// unknown position: reference run to the top first, the caller sets what follows (only once if already running)
void SwitchActuatorChannel::shutterReference()
{
    if (_shDir == SH_UP && _shTarget == 0.0f)
        return;

    logDebugP("Roller shutter position unknown, reference run first");
    shutterMove(SH_UP, 0.0f);
}

void SwitchActuatorChannel::shutterGoto(float target)
{
    if (target < 0.0f)
        target = 0.0f;
    if (target > 1.0f)
        target = 1.0f;

    if (!_shPosKnown)
    {
        shutterReference();
        _shAfterReference = target;
        return;
    }

    // end positions always with the overrun, so they are reached exactly
    const float slat = _slPos;
    if (target <= 0.0f)
        shutterMove(SH_UP, 0.0f);
    else if (target >= 1.0f)
        shutterMove(SH_DOWN, 1.0f);
    else if (target < _shPos - 0.001f)
        shutterMove(SH_UP, target);
    else if (target > _shPos + 0.001f)
        shutterMove(SH_DOWN, target);
    else
    {
        shutterStop();
        sendShutterStatus(true);
        return;
    }

    // blind: turn the slats back after reaching a position between the end positions ("Lamellen nach Positionsfahrt")
    if (_blind && !ParamSWA_ChBlindSlatRestore && target > 0.0f && target < 1.0f)
        _slRestore = slat;
}

void SwitchActuatorChannel::shutterMove(ShutterDir dir, float target)
{
    // running correction ("Laufende Fahrzeitkorrektur"): a complete movement from one end position (slats included) to the
    // other one, the motor is off before
    SwitchActuatorChannel *relay = shutterRelay(dir == SH_UP);
    const bool fromEnd = _shPosKnown && relay != nullptr && !relay->_outputOn && (target <= 0.0f || target >= 1.0f) &&
                         (dir == SH_DOWN ? (_shPos <= 0.0f && (!_blind || _slPos <= 0.0f)) : (_shPos >= 1.0f && (!_blind || _slPos >= 1.0f)));

    logDebugP("Roller shutter %s to %u %%", dir == SH_UP ? "up" : "down", (uint8_t)(target * 100.0f + 0.5f));
    shutterStart(dir);
    _shTarget = target;
    _tcValid = fromEnd;

    // unknown position: run the whole travel time (and turn time) into the end position
    if (!_shPosKnown && (target <= 0.0f || target >= 1.0f))
    {
        _shPos = dir == SH_UP ? 1.0f : 0.0f;
        _slPos = dir == SH_UP ? 1.0f : 0.0f;
    }
}

void SwitchActuatorChannel::slatGoto(float target)
{
    if (target < 0.0f)
        target = 0.0f;
    if (target > 1.0f)
        target = 1.0f;

    if (!_shPosKnown)
    {
        shutterReference();
        _slAfterReference = target;
        return;
    }

    if (target > _slPos + 0.001f)
        shutterStart(SH_DOWN);
    else if (target < _slPos - 0.001f)
        shutterStart(SH_UP);
    else
    {
        shutterStop();
        sendShutterStatus(true);
        return;
    }

    logDebugP("Blind slats to %u %%", (uint8_t)(target * 100.0f + 0.5f));
    _slTarget = target;
}

void SwitchActuatorChannel::slatStep(bool close)
{
    // movement of one step, the relay time includes the start and stop delay of the motor
    const uint8_t steps = MAX(ParamSWA_ChBlindSteps, (uint8_t)1);
    const int32_t stepMS = (int32_t)ParamSWA_ChBlindTurnTime / steps + shutterStartDelayMS() - shutterStopDelayMS();
    shutterTimedStep(close, MAX(stepMS, (int32_t)SWA_BLIND_MIN_STEP_MS));
}

// relay on for a fixed time: slat step of a blind or short-time operation ("Kurzzeitbetrieb") of a roller shutter
void SwitchActuatorChannel::shutterTimedStep(bool down, int32_t relayMS)
{
    logDebugP("Roller shutter step %s, %ld ms", down ? "down" : "up", (long)relayMS);
    shutterStart(down ? SH_DOWN : SH_UP);
    _shStepMS = relayMS;
}

uint32_t SwitchActuatorChannel::shutterTravelMS(bool up)
{
    // "Automatische Fahrzeitmessung": the measured time, 45 s until the first measurement
    if (_shAuto)
    {
        const uint32_t measured = _tmTime[up ? 0 : 1];
        return measured >= 1000 ? measured : SWA_SHUTTER_DEFAULT_TRAVEL_MS;
    }
    // "Fahrzeit für Auf/Ab" gleich: the up time for both directions, in seconds
    const uint32_t seconds = (up || !ParamSWA_ChShutterTimeMode) ? ParamSWA_ChShutterUpTime : ParamSWA_ChShutterDownTime;
    return seconds >= 1 ? seconds * 1000 : SWA_SHUTTER_DEFAULT_TRAVEL_MS;
}

uint32_t SwitchActuatorChannel::shutterMeasuredMS(bool up) const
{
    return _shutter ? _tmTime[up ? 0 : 1] : 0;
}

void SwitchActuatorChannel::restoreShutterTimes(uint32_t upMS, uint32_t downMS)
{
    if (!_shutter)
        return;
    _tmTime[0] = upMS;
    _tmTime[1] = downMS;
    if (_shAuto && (upMS > 0 || downMS > 0))
        logDebugP("Measured travel times up %lu ms, down %lu ms restored", (unsigned long)upMS, (unsigned long)downMS);
}

int32_t SwitchActuatorChannel::shutterStartDelayMS()
{
    return (int32_t)ParamSWA_ChShutterStartDelay * 10;
}

int32_t SwitchActuatorChannel::shutterStopDelayMS()
{
    return (int32_t)ParamSWA_ChShutterStopDelay * 10;
}

// movement of the motor for ms into one direction, a blind turns the slats first
void SwitchActuatorChannel::shutterAdvance(float &pos, float &slat, bool up, float ms)
{
    float rest = ms;
    if (_blind)
    {
        // time still needed to turn the slats completely into the direction of the movement
        const float turnMS = (float)MAX((uint32_t)ParamSWA_ChBlindTurnTime, (uint32_t)100);
        const float turnLeft = (up ? slat : 1.0f - slat) * turnMS;
        const float turn = MIN(rest, turnLeft);
        slat += (up ? -turn : turn) / turnMS;
        rest -= turn;
        slat = constrain(slat, 0.0f, 1.0f);
    }
    pos += (up ? -rest : rest) / shutterTravelMS(up);
    pos = constrain(pos, 0.0f, 1.0f);
}

// status after a stop, delayed while the motor still runs on ("Ausschaltverzögerung Motor")
void SwitchActuatorChannel::shutterStoppedStatus()
{
    if (_mtCoastMS > 0)
        _shStatusPending = true;
    else
        sendShutterStatus(true);
}

void SwitchActuatorChannel::shutterStop()
{
    shutterClearTargets();
    const bool wasMoving = _shDir != SH_STOP || isShutterMoving();
    _shDir = SH_STOP;

    SwitchActuatorChannel *up = shutterRelay(true);
    SwitchActuatorChannel *down = shutterRelay(false);
    if (up != nullptr)
        up->doSwitchInternal(false);
    if (down != nullptr)
        down->doSwitchInternal(false);

    if (wasMoving)
    {
        logDebugP("Roller shutter stopped at %u %%, slats %u %% (known %u)", (uint8_t)(_shPos * 100.0f + 0.5f), (uint8_t)(_slPos * 100.0f + 0.5f), _shPosKnown);
        shutterStoppedStatus();
    }
}

// end of a movement: target, end position or end of the step reached
void SwitchActuatorChannel::shutterFinished()
{
    const float afterReference = _shAfterReference;
    const float slatAfterReference = _slAfterReference;
    const float slatRestore = _slRestore;
    shutterStop();

    if (afterReference >= 0.0f)
    {
        shutterGoto(afterReference);
        // a slat command during the reference run: slats to this position after the position drive
        if (slatAfterReference >= 0.0f)
        {
            if (_shDir != SH_STOP)
                _slRestore = slatAfterReference;
            else
                slatGoto(slatAfterReference);
        }
    }
    else if (slatAfterReference >= 0.0f)
        slatGoto(slatAfterReference);
    else if (slatRestore >= 0.0f)
        slatGoto(slatRestore);
}

void SwitchActuatorChannel::loopShutter()
{
    if (!_shutter)
        return;

    const uint32_t now = millis();
    const uint32_t dt = now - _shLastLoop;
    _shLastLoop = now;

    SwitchActuatorChannel *up = shutterRelay(true);
    SwitchActuatorChannel *down = shutterRelay(false);
    if (up == nullptr || down == nullptr)
        return;

    // position from the relay outputs: the motor moves "Einschaltverzögerung Motor" after switching on and runs on for
    // "Ausschaltverzögerung Motor" after switching off
    const uint32_t startDelay = shutterStartDelayMS();
    const uint32_t stopDelay = shutterStopDelayMS();
    float moveMS = 0.0f;
    bool moveUp = _mtUp;
    if (up->_outputOn || down->_outputOn)
    {
        const bool dirUp = up->_outputOn;
        if (!_mtOn || dirUp != _mtUp)
        {
            // start of a movement: no start delay if the motor still runs on into the same direction
            _mtOnMS = (_mtCoastMS > 0 && dirUp == _mtUp) ? startDelay : 0;
            if (openknx.afterStartupDelay())
                KoSWA_ChShutterDirectionStatus.value(!dirUp, DPT_UpDown);
            else
                KoSWA_ChShutterDirectionStatus.valueNoSend(!dirUp, DPT_UpDown);
        }
        _mtOn = true;
        _mtUp = dirUp;
        moveUp = dirUp;
        const uint32_t before = _mtOnMS;
        _mtOnMS += dt;
        moveMS = (float)((_mtOnMS > startDelay ? _mtOnMS - startDelay : 0) - (before > startDelay ? before - startDelay : 0));
        _mtCoastMS = _mtOnMS > startDelay ? stopDelay : 0;
    }
    else
    {
        _mtOn = false;
        if (_mtCoastMS > 0)
        {
            const uint32_t coast = MIN(dt, _mtCoastMS);
            _mtCoastMS -= coast;
            moveMS = (float)coast;
        }
    }
    if (moveMS > 0.0f)
        shutterAdvance(_shPos, _slPos, moveUp, moveMS);
    // status of a stop after the motor has run on
    if (_shStatusPending && _mtCoastMS == 0 && !_mtOn)
    {
        _shStatusPending = false;
        sendShutterStatus(true);
    }
    // once after the startup delay: the known position (restored after a deliberate restart or reached in the meantime),
    // including the end positions. Unknown: nothing, the status follows the reference run. A movement in progress sends its
    // status at the end anyway.
    if (_shStartupStatus && openknx.afterStartupDelay())
    {
        _shStartupStatus = false;
        if (!_shStatusPending && isShutterAtRest())
        {
            _shTopSent = _shBottomSent = -1;
            sendShutterStatus(true);
        }
    }

    if (_shDir == SH_STOP)
    {
        _shRunMS = 0;
        _shLowMS = 0;
    }
    else
    {
        SwitchActuatorChannel *relay = _shDir == SH_UP ? up : down;
        if (shutterEndDetected(relay, _shDir == SH_UP, dt))
        {
            // the motor has switched off in the end position: the position is known exactly, measured travel time
            const bool upDir = _shDir == SH_UP;
            const uint8_t phase = _tmPhase;
            shutterEndReached(upDir);
            _shEndSeen = true;
            const bool endTarget = _shStepMS <= 0 && _slTarget < 0.0f && (_shTarget <= 0.0f || _shTarget >= 1.0f);
            if (phase > 0)
            {
                // travel time measurement: top reached -> down, bottom reached -> up, top reached again -> done
                shutterStop();
                if (phase == 1)
                {
                    shutterMove(SH_DOWN, 1.0f);
                    _tmPhase = 2;
                }
                else if (phase == 2)
                {
                    shutterMove(SH_UP, 0.0f);
                    _tmPhase = 3;
                }
                else
                    logInfoP("Travel time measurement finished: up %lu ms, down %lu ms", (unsigned long)_tmTime[0], (unsigned long)_tmTime[1]);
            }
            else if (_shSwitchOffCurrent || !endTarget)
                shutterFinished();
            // otherwise ("nach Fahrzeitverlängerung") the relay stays on for the extension, see below
        }
        else if (!relay->_outputOn && !relay->_interlockPending)
        {
            // switched off by something else (e.g. protection at overtemperature), the target is not reached
            logDebugP("Roller shutter movement ended without reaching the target");
            _shDir = SH_STOP;
            shutterClearTargets();
            shutterStoppedStatus();
        }
        else if (relay->_outputOn)
        {
            // position and slats after the motor has run on, a movement to a target stops that much earlier
            float endPos = _shPos;
            float endSlat = _slPos;
            if (stopDelay > 0)
                shutterAdvance(endPos, endSlat, _shDir == SH_UP, (float)stopDelay);

            if (_shStepMS > 0)
            {
                // step: only the time the relay is on counts
                _shStepMS -= (int32_t)dt;
                if (_shStepMS <= 0)
                    shutterFinished();
            }
            else if (_slTarget >= 0.0f)
            {
                if (_shDir == SH_UP ? endSlat <= _slTarget : endSlat >= _slTarget)
                    shutterFinished();
            }
            else if ((_shTarget <= 0.0f || _shTarget >= 1.0f) && (_tmPhase > 0 || (_shSwitchOffCurrent && !_shEndSeen)))
            {
                // end position by the motor current (measurement or "Relais ausschalten: über Motorstrom"): wait for the drop
                // of the current, the relay switches off at the latest after twice the travel time (measurement: 5 minutes)
                const uint32_t limitMS = _tmPhase > 0 ? SWA_SHUTTER_MEASURE_MAX_MS : 2 * shutterTravelMS(_shDir == SH_UP) + shutterStartDelayMS() + (_blind ? ParamSWA_ChBlindTurnTime : 0);
                if (_shRunMS >= limitMS)
                {
                    logInfoP("Roller shutter: no drop of the current within %lu ms, switched off", (unsigned long)limitMS);
                    _shPos = _shDir == SH_UP ? 0.0f : 1.0f;
                    if (_blind)
                        _slPos = _shPos;
                    _shPosKnown = true;
                    shutterFinished();
                }
            }
            else if (_shTarget <= 0.0f || _shTarget >= 1.0f)
            {
                // end position: run on for the extension ("Fahrzeitverlängerung"), then the position is known exactly
                const bool atEnd = _shDir == SH_UP ? _shPos <= 0.0f : _shPos >= 1.0f;
                if (atEnd)
                {
                    _shOverrunMS += dt;
                    const uint32_t overrunMS = (uint32_t)ParamSWA_ChShutterOverrun * shutterTravelMS(_shDir == SH_UP) / 100;
                    if (_shOverrunMS >= overrunMS)
                    {
                        _shPosKnown = true;
                        shutterFinished();
                    }
                }
            }
            else if (_shDir == SH_UP ? endPos <= _shTarget : endPos >= _shTarget)
                shutterFinished();
        }
    }

    // before the startup delay nothing is sent, a movement in the meantime is sent afterwards
    const bool moving = up->_outputOn || down->_outputOn;
    if (moving != _shMovingSent && openknx.afterStartupDelay())
    {
        _shMovingSent = moving;
        KoSWA_ChShutterMoving.value(moving, DPT_State);
    }
}

void SwitchActuatorChannel::sendShutterStatus(bool send)
{
    if (!_shPosKnown)
        return;

    const uint8_t percent = (uint8_t)(_shPos * 100.0f + 0.5f);
    const uint8_t slat = (uint8_t)(_slPos * 100.0f + 0.5f);
    const bool top = percent == 0;
    const bool bottom = percent == 100;
    // before the startup delay only the KO values, the status is sent once afterwards (loopShutter)
    if (send && !openknx.afterStartupDelay())
        send = false;
    if (send)
    {
        KoSWA_ChShutterPositionStatus.value(percent, DPT_Scaling);
        if (_blind)
            KoSWA_ChBlindSlatStatus.value(slat, DPT_Scaling);
        if (_shTopSent != (int8_t)top)
            KoSWA_ChShutterTopStatus.value(top, DPT_Bool);
        if (_shBottomSent != (int8_t)bottom)
            KoSWA_ChShutterBottomStatus.value(bottom, DPT_Bool);
    }
    else
    {
        KoSWA_ChShutterPositionStatus.valueNoSend(percent, DPT_Scaling);
        if (_blind)
            KoSWA_ChBlindSlatStatus.valueNoSend(slat, DPT_Scaling);
        KoSWA_ChShutterTopStatus.valueNoSend(top, DPT_Bool);
        KoSWA_ChShutterBottomStatus.valueNoSend(bottom, DPT_Bool);
    }
    _shTopSent = top;
    _shBottomSent = bottom;
}

uint8_t SwitchActuatorChannel::shutterPositionByte() const
{
    if (!_shutter || !_shPosKnown)
        return SWA_SHUTTER_FLASH_UNKNOWN;
    return (uint8_t)(_shPos * SWA_SHUTTER_FLASH_STEPS + 0.5f);
}

uint8_t SwitchActuatorChannel::shutterSlatByte() const
{
    if (!_shutter || !_shPosKnown)
        return SWA_SHUTTER_FLASH_UNKNOWN;
    return (uint8_t)(_slPos * SWA_SHUTTER_FLASH_STEPS + 0.5f);
}

bool SwitchActuatorChannel::isShutterAtRest()
{
    if (!_shutter)
        return true;
    return _shDir == SH_STOP && !isShutterMoving() && !_mtOn && _mtCoastMS == 0;
}

// slat: unknown (255) counts as open
void SwitchActuatorChannel::restoreShutterPosition(uint8_t value, uint8_t slat)
{
    if (!_shutter || value > SWA_SHUTTER_FLASH_STEPS)
        return;

    _shPos = (float)value / SWA_SHUTTER_FLASH_STEPS;
    _slPos = slat <= SWA_SHUTTER_FLASH_STEPS ? (float)slat / SWA_SHUTTER_FLASH_STEPS : 0.0f;
    _shPosKnown = true;
    logDebugP("Roller shutter position %u %%, slats %u %% restored", (uint8_t)(_shPos * 100.0f + 0.5f), (uint8_t)(_slPos * 100.0f + 0.5f));
    sendShutterStatus(false);
}
