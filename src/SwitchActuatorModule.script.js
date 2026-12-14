
// Synchronous switching and interlock, one central calculation for all channels (SWA_Relation in SwitchActuatorModule.share.xml).
// The choice in the channels is the setting, SWA_Relation (LR only) never changes it:
//   L: Trigger (e.g. hardware selection), Visible (visible channels), Active<c> (Ch<c>Active), Type<c> ("Kopplung": 0 none,
//      1 synchronous, 2 interlock), Channel<c> ("Kanal" of channel c, all channels of the module, 0 = none),
//      Shutter<c> ("Rollladen/Jalousie aktivieren"), ShutterType<c> (0 roller shutter, 1 blind)
//   R: Target<c> (valid main channel, 0 = not synchronous, stored for the firmware), Mask<c> (bit j-1: channel j is synchronous
//      to channel c), InterlockTarget<c> (valid interlocked channel of the owner c, 0 = none, stored), InterlockOwner<c> (owner of
//      the valid pair with channel c, 0 = none), State<c> (see below), ShutterMode<c> (roller shutter: 1 owner, 2 interlocked
//      channel, 0 none), Info<c> (overview, PT-SWACouplingInfo)
// Sync: the follower chooses its main channel, several channels can follow the same one. Interlock: the owner chooses the other
// channel of the pair. A choice is valid if both channels are visible and active, the chosen channel has no coupling of its own,
// no other channel has chosen the choosing channel, an interlocked channel is chosen by nobody else and a main channel is not
// interlocked. SWA_checkCoupling rejects an invalid choice, so it can only come from another hardware (fewer channels), it is
// ignored then.
// State<c>: 0 free (also an invalid choice), 1 main channel (valid followers), 2 follower, 3 owner of an interlock,
//           4 interlocked by another channel, 5 not visible or not active
function SWA_RelationLR(input, output, context) {
    var count = context.Count;
    var visible = Number(input.Visible);
    if (!(visible >= 1 && visible <= count))
        visible = count;

    var active = [false];
    var type = [0];
    var chosen = [0];
    for (var c = 1; c <= count; c++) {
        var a = c <= visible && Number(input["Active" + c]) == 1;
        var t = a && visible >= 2 ? Number(input["Type" + c]) : 0;
        if (t != 1 && t != 2)
            t = 0;
        var k = t > 0 ? Number(input["Channel" + c]) : 0;
        if (!(k >= 1 && k <= count))
            k = 0;
        if (k == 0)
            t = 0;
        active.push(a);
        type.push(t);
        chosen.push(k);
    }
    // how often a channel is chosen by others (synchronous / interlock)
    var syncBy = [0];
    var lockBy = [0];
    for (var c = 1; c <= count; c++) {
        syncBy.push(0);
        lockBy.push(0);
    }
    for (var c = 1; c <= count; c++) {
        var k = chosen[c];
        if (k > 0 && k != c) {
            if (type[c] == 1)
                syncBy[k]++;
            else
                lockBy[k]++;
        }
    }

    var target = [0];
    var lockTarget = [0];
    var owner = [0];
    var hint = [0];
    for (var c = 1; c <= count; c++) {
        target.push(0);
        lockTarget.push(0);
        owner.push(0);
        hint.push(0);
    }
    for (var c = 1; c <= count; c++) {
        var k = chosen[c];
        if (type[c] == 0)
            continue;
        if (k == c)
            hint[c] = 1;
        else if (!active[k])
            hint[c] = 2;
        else if (type[k] != 0)
            hint[c] = 3;
        else if (syncBy[c] + lockBy[c] > 0)
            hint[c] = 5;
        else if (type[c] == 2 && syncBy[k] + lockBy[k] > 1)
            hint[c] = 4;
        else if (type[c] == 1 && lockBy[k] > 0)
            hint[c] = 4;
        else if (type[c] == 1)
            target[c] = k;
        else {
            lockTarget[c] = k;
            owner[k] = c;
        }
    }

    var shutter = [0];
    var info = [0];
    var state = [5];
    for (var m = 1; m <= count; m++) {
        shutter.push(0);
        info.push(0);
    }
    for (var m = 1; m <= count; m++) {
        var mask = 0;
        for (var j = 1; j <= count; j++) {
            if (target[j] == m)
                mask += Math.pow(2, j - 1);
        }
        var s = 0;
        if (!active[m])
            s = 5;
        else if (mask > 0)
            s = 1;
        else if (target[m] > 0)
            s = 2;
        else if (lockTarget[m] > 0)
            s = 3;
        else if (owner[m] > 0)
            s = 4;
        state.push(s);
        SWA_RelationSet(output, "Target" + m, target[m]);
        SWA_RelationSet(output, "Mask" + m, mask);
        SWA_RelationSet(output, "InterlockTarget" + m, lockTarget[m]);
        SWA_RelationSet(output, "InterlockOwner" + m, owner[m]);
        SWA_RelationSet(output, "State" + m, s);
        var lockBox = lockTarget[m];
        // roller shutter: owner of a valid pair with "Rollladen aktivieren" (1), its interlocked channel (2)
        if (lockBox > 0 && Number(input["Shutter" + m]) == 1) {
            shutter[m] = 1;
            shutter[lockBox] = 2;
        }
        // overview on the page "Kanalauswahl" and on the page of a main channel or an interlocked channel (PT-SWACouplingInfo):
        // main channel, synchronous with k, interlocked or roller shutter / blind with k (for both channels of the pair)
        if (lockBox > 0) {
            var kind = 30;
            if (Number(input["Shutter" + m]) == 1)
                kind = Number(input["ShutterType" + m]) == 1 ? 70 : 50;
            info[m] = kind + lockBox;
            info[lockBox] = kind + m;
        }
        else if (target[m] > 0)
            info[m] = 10 + target[m];
        else if (mask > 0 && info[m] == 0)
            info[m] = 1;
    }
    for (var m = 1; m <= count; m++) {
        SWA_RelationSet(output, "ShutterMode" + m, shutter[m]);
        SWA_RelationSet(output, "Info" + m, m <= 16 ? info[m] : 0);
    }
}

// coupling ("Kopplung", "Kanal"): rejects an invalid choice like BLE_checkSlotType in OFM-BleObserver, the ETS keeps the previous
// value. Rejected: the own channel, a channel missing on the hardware, a deactivated channel, a channel coupled itself, a channel already interlocked with another one
// (or chosen by others for an interlock), coupling a channel that others have chosen, and deactivating a channel that others have
// chosen. Same rules as SWA_RelationLR.
//   Visible, Active<c>, Type<c> (0 none, 1 synchronous, 2 interlock), Channel<c> ("Kanal", 0 = none)
function SWA_checkCoupling(input, changed, prevValue, context) {
    var m = /^(Active|Type|Channel)(\d+)$/.exec(changed);
    if (!m)
        return true;
    var count = 0;
    while (input["Type" + (count + 1)] !== undefined)
        count++;
    var visible = Number(input.Visible);
    if (!(visible >= 1 && visible <= count))
        visible = count;
    var c = Number(m[2]);
    if (c > visible)
        return true;
    var active = [false];
    var type = [0];
    var chosen = [0];
    for (var i = 1; i <= count; i++) {
        var a = i <= visible && Number(input["Active" + i]) == 1;
        var t = a ? Number(input["Type" + i]) : 0;
        var k = t == 1 || t == 2 ? Number(input["Channel" + i]) : 0;
        active.push(a);
        type.push(k > 0 ? t : 0);
        chosen.push(t > 0 ? k : 0);
    }
    if (m[1] == "Active") {
        if (active[c])
            return true;
        for (var j = 1; j <= visible; j++) {
            if (j != c && chosen[j] == c)
                return "Kanal " + SWA_letter(j) + " ist mit diesem Kanal gekoppelt. Zuerst dort die Kopplung aufheben.";
        }
        return true;
    }
    var k = chosen[c];
    if (!active[c] || k == 0)
        return true;
    if (k == c)
        return "Der eigene Kanal kann nicht gewählt werden.";
    if (k > visible)
        return "Kanal " + SWA_letter(k) + " gibt es auf der gewählten Hardware nicht.";
    if (!active[k])
        return "Kanal " + SWA_letter(k) + " ist deaktiviert.";
    if (type[k] != 0)
        return "Kanal " + SWA_letter(k) + " ist selbst mit Kanal " + SWA_letter(chosen[k]) + " gekoppelt.";
    for (var j = 1; j <= visible; j++) {
        if (j == c)
            continue;
        if (chosen[j] == c)
            return "Kanal " + SWA_letter(j) + " ist mit diesem Kanal gekoppelt, dieser Kanal kann deshalb nicht selbst gekoppelt werden.";
        if (chosen[j] == k && (type[c] == 2 || type[j] == 2))
            return "Kanal " + SWA_letter(k) + " ist bereits mit Kanal " + SWA_letter(j) + (type[j] == 2 ? " verriegelt." : " gekoppelt.");
    }
    return true;
}

function SWA_letter(n) {
    return String.fromCharCode(64 + n);
}

// title of the channel page (SWA_ChannelTitle<c>): "Kanal A: <description>", "⛔" while suspended (like BASE_MarkInactiveChannel),
// "Kanal A/B" for the owner of a roller shutter / blind with channel B (its partner has no page). Name of the channel KOs
// ("<name>: Auf/Ab"): the description, without one "SA A" or "SA A/B"
//   L: Name, Suspended, ShutterMode (1 owner), InterlockTarget   R: Title, KoName   context: Channel
function SWA_ChannelTitleLR(input, output, context) {
    var channel = SWA_letter(Number(context.Channel));
    var partner = Number(input.InterlockTarget);
    if (Number(input.ShutterMode) == 1 && partner > 0)
        channel += "/" + SWA_letter(partner);
    var name = String(input.Name);
    var koName = name.length > 0 ? name : "SA " + channel;
    if (String(output.KoName) != koName)
        output.KoName = koName;
    var title = "Kanal " + channel + ": ";
    if (Number(input.Suspended) == 1)
        title += "\u26D4 ";
    title += name.length > 0 ? name : "...";
    if (String(output.Title) != title)
        output.Title = title;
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
