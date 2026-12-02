
// Synchronous switching and interlock, one central calculation for all channels (SWA_Relation in SwitchActuatorModule.share.xml).
// The checkboxes are the setting, SWA_Relation (LR only) never changes them, only SWA_RelationReset unchecks them:
//   L: Trigger (e.g. hardware selection), Visible (visible channels), Active<c> (copy ActiveCopy<c> from SWA_RelationReset),
//      Sync<c>_<k> (checkbox "channel k switches synchronously" in the main channel c, several can be checked),
//      Interlock<c>_<k> (checkbox "interlocked with channel k" in channel c, only one, the others are hidden then)
//   R: SyncOwner<c> (channel that has checked channel c for sync, also invalid, 0 = none), Target<c> (valid main channel,
//      0 = not synchronous, stored for the firmware), Mask<c> (bit j-1: channel j is synchronous to channel c),
//      First<c> (first channel with a sync box in channel c, 0 = none), InterlockChecked<c> (checked interlock box, 0 = none),
//      InterlockTarget<c> (valid interlocked channel, 0 = none, stored), InterlockOwner<c> (channel that has checked channel c,
//      0 = none), InterlockFirst<c> (first channel c could be interlocked with, 0 = none), State<c> (coupling of channel c, see
//      below), ShutterMode<c> (roller shutter: 1 owner, 2 interlocked channel, 0 none; L: Shutter<c> = "Rollladen aktivieren")
// Sync: the channel with the checked boxes is the main channel, the checked channels follow it. A channel follows only one main
// channel (the current one is kept while still checked, otherwise the lowest). A selection is valid if both channels are visible,
// the main channel is active ("without function": not valid) and follows no other channel, and the follower is no main channel and
// not interlocked. An invalid selection stays checked and becomes valid again (e.g. other hardware and back).
// Interlock: the channel with the checked box (owner) and the checked channel form a pair. Both must be visible and active,
// neither may be synchronous and the checked channel must not be part of another pair.
// A box of or for an inactive channel is ignored (SWA_RelationReset unchecks them, this is only a safeguard).
// State<c>: 0 free, 1 main channel (has checked a visible channel for sync), 2 checked by another channel for sync (follower),
//           3 interlock box checked, 4 checked by another channel for interlock, 5 not visible or not active. Synchronous
//           switching and interlock exclude each other, the user interface shows only the part that fits the state.
function SWA_RelationLR(input, output, context) {
    var count = context.Count;
    var visible = Number(input.Visible);
    if (!(visible >= 1 && visible <= count))
        visible = count;
    var lockChecked = SWA_RelationChecked(input, output, count, "Interlock", "InterlockChecked");

    // main channel of a sync follower: a visible channel that has checked it, the current one is kept while still checked
    var syncOwner = [0];
    for (var k = 1; k <= count; k++) {
        var o = 0;
        if (Number(input["Active" + k]) != 0) {
            var current = Number(output["SyncOwner" + k]);
            if (current > 0 && current <= visible && current != k && SWA_RelationBox(input, "Sync", current, k))
                o = current;
            for (var j = 1; j <= visible && o == 0; j++) {
                if (j != k && SWA_RelationBox(input, "Sync", j, k))
                    o = j;
            }
        }
        syncOwner.push(o);
    }
    var isMain = [false];
    for (var c = 1; c <= count; c++) {
        var main = false;
        for (var k = 1; k <= visible; k++) {
            if (k != c && syncOwner[k] == c)
                main = true;
        }
        isMain.push(main);
    }

    // owner of an interlocked channel: a visible channel that has checked it, the current one is kept while still checked
    var owner = [0];
    for (var k = 1; k <= count; k++) {
        var current = Number(output["InterlockOwner" + k]);
        var o = 0;
        if (current > 0 && current <= visible && current != k && lockChecked[current] == k)
            o = current;
        for (var j = 1; j <= visible && o == 0; j++) {
            if (j != k && lockChecked[j] == k)
                o = j;
        }
        owner.push(o);
    }

    var state = [5];
    for (var c = 1; c <= count; c++) {
        var s = 0;
        if (c > visible || Number(input["Active" + c]) != 1)
            s = 5;
        else if (isMain[c])
            s = 1;
        else if (syncOwner[c] > 0)
            s = 2;
        else if (lockChecked[c] > 0)
            s = 3;
        else if (owner[c] > 0)
            s = 4;
        state.push(s);
    }

    var targets = [0];
    for (var k = 1; k <= count; k++) {
        var m = syncOwner[k];
        var valid = m > 0 && k <= visible && state[m] == 1 && syncOwner[m] == 0 && !isMain[k] && lockChecked[k] == 0 && owner[k] == 0;
        targets.push(valid ? m : 0);
    }
    var shutter = [0];
    var info = [0];
    for (var m = 1; m <= count; m++) {
        shutter.push(0);
        info.push(0);
    }
    for (var m = 1; m <= count; m++) {
        var mask = 0;
        var first = 0;
        var lockFirst = 0;
        for (var j = 1; j <= visible; j++) {
            if (j == m)
                continue;
            if (targets[j] == m)
                mask += Math.pow(2, j - 1);
            // sync box shown in channel m: free channel or already checked by m
            if (first == 0 && (state[j] == 0 || syncOwner[j] == m))
                first = j;
            if (lockFirst == 0 && state[j] == 0)
                lockFirst = j;
        }
        var lockBox = lockChecked[m];
        var lockValid = state[m] == 3 && lockBox > 0 && lockBox <= visible && state[lockBox] == 4 && owner[lockBox] == m;
        SWA_RelationSet(output, "SyncOwner" + m, syncOwner[m]);
        SWA_RelationSet(output, "Target" + m, targets[m]);
        SWA_RelationSet(output, "Mask" + m, mask);
        SWA_RelationSet(output, "First" + m, first);
        SWA_RelationSet(output, "InterlockChecked" + m, lockBox);
        SWA_RelationSet(output, "InterlockTarget" + m, lockValid ? lockBox : 0);
        SWA_RelationSet(output, "InterlockOwner" + m, owner[m]);
        SWA_RelationSet(output, "InterlockFirst" + m, lockFirst);
        SWA_RelationSet(output, "State" + m, state[m]);
        // roller shutter: owner of a valid pair with "Rollladen aktivieren" (1), its interlocked channel (2)
        if (lockValid && Number(input["Shutter" + m]) == 1) {
            shutter[m] = 1;
            shutter[lockBox] = 2;
        }
        // overview on the page "Kanalauswahl" (PT-SWACouplingInfo): main channel, synchronous with k, interlocked or roller
        // shutter / blind with k (for both channels of the pair)
        if (lockValid) {
            var kind = 30;
            if (Number(input["Shutter" + m]) == 1)
                kind = Number(input["ShutterType" + m]) == 1 ? 70 : 50;
            info[m] = kind + lockBox;
            info[lockBox] = kind + m;
        }
        else if (targets[m] > 0)
            info[m] = 10 + targets[m];
        else if (mask > 0 && info[m] == 0)
            info[m] = 1;
    }
    for (var m = 1; m <= count; m++) {
        SWA_RelationSet(output, "ShutterMode" + m, shutter[m]);
        SWA_RelationSet(output, "Info" + m, m <= 16 ? info[m] : 0);
    }
}

// sync box in channel c for channel k checked, channel c not inactive
function SWA_RelationBox(input, boxName, c, k) {
    return Number(input[boxName + c + "_" + k]) == 1 && Number(input["Active" + c]) != 0;
}

// checked box per channel (index 0 unused); a box for an inactive channel (0) is ignored and hidden, the channel can choose
// another one (SWA_RelationReset unchecks them, this is only a safeguard). The current one (output <checkedName><c>) is kept
// while it is still checked
function SWA_RelationChecked(input, output, count, boxName, checkedName) {
    var checked = [0];
    for (var c = 1; c <= count; c++) {
        var box = 0;
        if (Number(input["Active" + c]) != 0) {
            var current = Number(output[checkedName + c]);
            if (current > 0 && current <= count && current != c && Number(input[boxName + c + "_" + current]) == 1 && Number(input["Active" + current]) != 0)
                box = current;
            for (var k = 1; k <= count && box == 0; k++) {
                if (k != c && Number(input[boxName + c + "_" + k]) == 1 && Number(input["Active" + k]) != 0)
                    box = k;
            }
        }
        checked.push(box);
    }
    return checked;
}

// channel activity and kind of coupling (SWA_RelationReset): copy of the activity for SWA_Relation.
// A channel that is inactive loses its couplings, all its own sync and interlock boxes and all boxes of other channels for it are
// unchecked (they do not come back when it is active again). "Art der Kopplung" (Type<c>: 0 none, 1 sync, 2 interlock) keeps
// only the own boxes of the chosen kind. The ETS then runs SWA_Relation (cascading)
//   L: Active<c>, Type<c>   R: ActiveCopy<c>, Sync<c>_<k>, Interlock<c>_<k>
function SWA_RelationResetLR(input, output, context) {
    var count = context.Count;
    for (var c = 1; c <= count; c++) {
        var active = Number(input["Active" + c]);
        var type = Number(input["Type" + c]);
        SWA_RelationSet(output, "ActiveCopy" + c, active);
        for (var k = 1; k <= count; k++) {
            if (active == 0 || type != 1)
                SWA_RelationSet(output, "Sync" + c + "_" + k, 0);
            if (active == 0 || type != 2)
                SWA_RelationSet(output, "Interlock" + c + "_" + k, 0);
            if (active == 0) {
                SWA_RelationSet(output, "Sync" + k + "_" + c, 0);
                SWA_RelationSet(output, "Interlock" + k + "_" + c, 0);
            }
        }
    }
}

// every write on its own, so a failing one does not stop the others
function SWA_RelationSet(output, name, value) {
    try {
        if (Number(output[name]) != value)
            output[name] = value;
    } catch (e) {
    }
}

// temperature monitoring: the lock ("Sperre bis Unterschreiten von") must be below the threshold.
// Reported only while "Kanäle abschalten" is active (the lock is visible then). Activating "Kanäle abschalten" itself
// is never rejected, SWA_TempLockLR has corrected the lock value then.
function SWA_checkTempLock(input, changed, prevValue, context) {
    if (Number(input.SwitchOff) != 1 || changed == "SwitchOff")
        return true;
    if (Number(input.Lock) >= Number(input.Threshold))
        return "Der Wert für die Sperre muss unter dem Wert für die Temperaturüberwachung liegen.";
    return true;
}

// lock value at or above the threshold: set it 10 K below the threshold (at least the minimum of 20 °C)
function SWA_TempLockLR(input, output, context) {
    var threshold = Number(input.Threshold);
    if (Number(output.Lock) >= threshold)
        output.Lock = Math.max(20, threshold - 10);
}

function SWA_loadLearnedScenes(device, online, progress, context) {
    var parPersonName = device.getParameterByName("FINACT_PersonName");
    var parPersonFinger = device.getParameterByName("FINACT_PersonFinger");
    var parFingerId = device.getParameterByName("FINACT_FingerId");
    var parNumberSearchResults = device.getParameterByName("FINACT_NumberSearchResults");
    var parNumberSearchResultsText = device.getParameterByName("FINACT_NumberSearchResultsText");
    var parNumberSearchResultsToDisplay = device.getParameterByName("FINACT_NumberSearchResultsToDisplay");

    parNumberSearchResults.value = 0;
    parNumberSearchResultsToDisplay.value = 0;

    progress.setText("Fingerprint: Finger ID zu Person " + parPersonName.value + " (" + parPersonFinger.value + ") suchen...");
    online.connect();

    var data = [12]; // internal function ID

    // person finger
    data = data.concat((parPersonFinger.value & 0x000000ff));

    // person name
    for (var i = 0; i < parPersonName.value.length; ++i) {
        var code = parPersonName.value.charCodeAt(i);
        data = data.concat([code]);
    }
    data = data.concat(0); // null-terminated string

    var resp = online.invokeFunctionProperty(160, 3, data);
    if (resp[0] != 0) {
        if (resp[0] == 1) {
            progress.setText("Fingerprint: Finger ID zu Person " + parPersonName.value + " (" + parPersonFinger.value + ") nicht gefunden.");
            online.disconnect();
            return;
        } else {
            throw new Error("Fingerprint: Es ist ein unbekannter Fehler aufgetreten!");
        }
    }

    online.disconnect();

    var numRes = (resp.length - 3) / 31;
    var totalMatches = resp[1] << 8 | resp[2];
    // info("totalMatches " + totalMatches);
    progress.setText("Fingerprint: " + totalMatches + " Finger ID(s) zu Person " + parPersonName.value + " (" + parPersonFinger.value + ") gefunden.");

    // var fingerId = resp[1] << 8 | resp[2];
    // var personFinger = resp[3];
    // var personName = "";
    // for (var i = 4; i < 32; ++i) {
    //     if (resp[i] == 0)
    //         break; // null-termination

    //     personName += String.fromCharCode(resp[i]);
    // }

    // parPersonName.value = personName;
    // parPersonFinger.value = personFinger;
    // parFingerId.value = fingerId;


    // following up to 10 results in total
    // always 2 bytes fingerId, 1 byte personFinger and 28 bytes personName
    // info("Bevor: " + parNumberSearchResults.value);
    parNumberSearchResultsText.value = totalMatches;
    parNumberSearchResultsToDisplay.value = numRes;
    if (totalMatches > numRes) {
        parNumberSearchResults.value = 1;
    }

    // info("Danach: " + parNumberSearchResults.value);
    for (var row = 1; row <= numRes; row++) {
        // info("FINACT_Person" + row + "Name");
        parPersonName = device.getParameterByName("FINACTSER_Person" + row + "Name");
        parPersonFinger = device.getParameterByName("FINACTSER_Person" + row + "Finger");
        parFingerId = device.getParameterByName("FINACTSER_Finger" + row + "Id");

        var res = (row - 1) * 31 + 3;
        // info("res " + row + ": " + res);
        var fingerId = resp[res + 0] << 8 | resp[res + 1];
        // info("fingerid: " + fingerId);
        var personFinger = resp[res + 2];
        // info("finger: " + personFinger);
        var personName = "";
        for (var i = res + 3; i < res + 31; ++i) {
            if (resp[i] == 0)
                break; // null-termination

            personName += String.fromCharCode(resp[i]);
        }
        // info("personName: " + personName);

        parPersonName.value = personName;
        parPersonFinger.value = personFinger;
        parFingerId.value = fingerId;
    }
}
