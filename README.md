# OFM-SwitchActuator

OpenKNX-Modul Schaltaktor (Präfix `SWA`): Schaltkanäle mit Relais, Synchronschaltung, Verriegelung, Rollladen/Jalousie, Treppenlicht, Szenen und Überwachung der Gerätetemperatur. Die Beschreibung der ETS-Applikation steht in [doc/Applikationbeschreibung-Schaltaktor.md](doc/Applikationbeschreibung-Schaltaktor.md) und in der Kontexthilfe (`src/Baggages/Help_de`).

## Hardware

Die Treiber wählt `src/Drivers/SwaDrivers.h` über die Defines der Hardware (`hardware.h`):

- Relais: `OPENKNX_SWA_CHANNEL_COUNT`, `OPENKNX_SWA_SET_PINS`, `OPENKNX_SWA_SET_ACTIVE_ON`, monostabil mit `OPENKNX_SWA_MONOSTABLE`, sonst bistabil mit `OPENKNX_SWA_RESET_PINS`, `OPENKNX_SWA_RESET_ACTIVE_ON`, `OPENKNX_SWA_BISTABLE_IMPULSE_LENGTH`.
- Frontbedienung: `OPENKNX_SWA_SWITCH_PINS`/`_ACTIVE_ON`, `OPENKNX_SWA_STATUS_PINS`/`_ACTIVE_ON`.
- Gerätetemperatur (NTC): `OPENKNX_SWA_NTC_PIN`, `_SERIES_RESISTOR`, `_NOMINAL_RESISTANCE`, `_NOMINAL_TEMP`, `_BETA`.

## Leistungsmessung

Der Schaltaktor misst nicht selbst. Wirkleistung, Strom, Spannung, Gesamtwerte und die Lastüberwachung stellt das Modul **OFM-PowerSensor** (Präfix `PWR`) bereit, auch die Treiber der Messchips.

Die früheren Mess-Parameter und -KOs des Schaltaktors sind entfernt, ihre Ids werden nicht neu vergeben.

### Überlastschutz

Ohne ETS-Einstellung, nur mit `OPENKNX_SWA_OVERLOAD_CURRENT` im Board-Header (höchster Strom der Relais in mA, z. B.
16000). Die Applikation übergibt jeden gemessenen Strom eines Relais an `SwitchActuatorModule::processCurrent(channelIndex,
ampere)`, z. B. aus dem Messwert-Callback von OFM-PowerSensor (Messkanal n gehört zu Relais n); der Schaltaktor kennt das
Messmodul nicht. Liegt der Strom über dem Grenzwert, wird das Relais sofort ausgeschaltet wie bei der Schutzabschaltung
(auch bei Sperre und Treppenlicht, Status aus), ein Rollladen dieses Relais wird gestoppt. Ausgelöst wird einmal je
Überschreitung: Der Kanal lässt sich wieder einschalten, liegt der Strom dann weiter darüber, schaltet er erneut ab. Ohne
Konfiguration (Testmodus) und bei ausgeblendeten Kanälen wird nur das Relais ausgeschaltet. Es gibt kein KO, gemeldet wird
nur im Log; einen Alarm auf dem Bus liefert ein Lastzustand von OFM-PowerSensor.

### Motorstrom des Rollladens

Die automatische Fahrzeitmessung (Endlagenerkennung, laufende Fahrzeitkorrektur, „Relais ausschalten über Motorstrom“) nutzt den Strom der eigenen Relais, den die Applikation über `processCurrent()` übergibt (siehe Überlastschutz): Strom Auf ist der Strom des Relais für Auf, Strom Ab der des Relais für Ab. Es gibt dafür keine ETS-Einstellung und keine KOs. Ein Wert älter als 5 s gilt nicht; ohne Strom wird keine Endlage erkannt, der Behang fährt nach der Zeit (bis zur ersten Messung 45 s).

Die ETS bietet die Fahrzeitmessung nur mit `HardwareVariantCanMeasure` an (Modulparameter `P-%TT%00004`, ohne Speicher, Standard `%SWA_CanMeasure%` = 0). Die Applikation setzt ihn auf 1, wenn jedes Relais eine eigene Messung hat: per `op:config` oder, mit einer Hardware-Auswahl, per `Assign`. Genauso schaltet `%SWA_HasTemperature%` (`HardwareVariantHasTemperature`) die Gerätetemperatur frei. Ohne den Parameter gibt es nur die manuellen Fahrzeiten. Der Standard der Fahrzeitmessung kommt aus `%SWA_ShutterAutoMeasureDefault%` (Modul 0, eine Applikation kann ihn per `op:config` ändern). Bis 2026-12-12 las die Fahrzeitmessung den Strom aus einem KO („Bestehendes KO verwenden“, „Motorstrom Auf/Ab“).

Die Lastüberwachung (Lastzustände mit Alarm-KOs) liegt nur in PWR und schaltet den Kanal nicht selbst ab. Soll ein Alarm abschalten, wird sein KO per Gruppenadresse mit dem Sperr-KO des Kanals verbunden („Bei Sperre aus“). Das funktioniert genauso mit einer Messung in einem anderen Gerät.

## Senden nach dem Start

Vor Ablauf der Startverzögerung (`openknx.afterStartupDelay()`, OpenKNX → Allgemein) sendet das Modul nichts, es setzt nur die KO-Werte (`valueNoSend`). Bei IP-Geräten ist das Netzwerk vorher meist noch nicht verbunden, ein gesendetes Telegramm ginge verloren. Danach wird einmal gesendet:

- der Status jedes Kanals, der vorher gesetzt wurde (z. B. die Relaiszustände aus dem Flash), Status und invertierter Status;
- die Gerätetemperatur (bei „Temperatur senden“ mit Mindeständerung oder zyklisch), ein aktiver Übertemperatur-Alarm (bei „Alarm senden“);
- bei Rollladen/Jalousie mit bekannter Position Position, Lamellenposition und Endlagen (bei unbekannter Position nichts, der Status folgt nach der Referenzfahrt). Läuft vor Ablauf der Startverzögerung eine Fahrt (z. B. über die Tasten), wird „Status Fahrbewegung“ danach gesendet, „Status Richtung“ nur gesetzt.

## Relaiszustand nach dem Start

Die Relaiszustände (Flash, ein Bit je Kanal) werden aus der letzten Sicherung wiederhergestellt:

- **Nach einem gewollten Neustart** (Merker „sauber gesichert“ aus `processBeforeRestart()`) immer der gesicherte Zustand.
- **Mit Erkennung des Spannungsverlusts** (`SAVE_INTERRUPT_PIN`, TP-Geräte) folgt jeder andere Start auf einen Spannungsverlust: `savePower()` hat „bei Busspannungsverlust“ ausgeführt und gesichert. Beim Start gilt „bei Busspannungswiederkehr“: Aus/Ein schaltet den Kanal (Treppenlicht mit seiner Zeit), „keine Änderung“ stellt den gesicherten Zustand her (den nach der Verlust-Aktion, bei bistabilen Relais der tatsächliche Kontakt). Ein Rollladen bleibt stehen, ein Folgekanal folgt seinem Hauptkanal. Kommt die Spannung ohne Neustart zurück, wirkt es über `restorePower()`. Bisher wurde beim Start immer der gesicherte Zustand hergestellt, „bei Busspannungswiederkehr“ wirkte nur ohne Neustart.
- **Ohne Erkennung** (z. B. KNX-IP-Geräte) nur nach einem gewollten Neustart (Merker „sauber gesichert“ aus `processBeforeRestart()`). Nach einem Stromausfall, Absturz oder Watchdog bleiben die Relais aus (Status 0), ein Stand der zyklischen Sicherung wäre veraltet. Die Applikation blendet dann „bei Busspannungsverlust/-wiederkehr“ aus (`%SWA_HasPowerLossDetection%` = 0, Parameter `HardwareVariantHasPowerLossDetection`), sie hätten ohne Erkennung keine Wirkung.

Der Pad Hold (unten) hält über einen gewollten Neustart nur den Pegel am Pin. Den Zustand des Kanals (Status-KO, Treppenlicht) und Relais ohne Pad Hold (andere Plattformen, Port-Expander) stellt weiterhin der Flash her.

## Relais über einen gewollten Neustart halten (ESP32)

Bei einem gewollten Neustart (ETS-Download, Neustart über ETS oder Konsole, alles über `processBeforeRestart()`) fallen die Relais nicht ab. Vorbild ist die Shelly-Firmware, die ihre Relais mit `gpio_hold_en()` einfriert.

- `processBeforeRestart()` hält den Pegel der monostabilen Relais-Pins der sichtbaren Kanäle mit `gpio_hold_en()` fest und merkt ihn sich in RTC-Speicher (`RTC_NOINIT_ATTR`, Magic, nur nach einem Software-Reset gültig, nicht nach Einschalten oder Brownout). Relais eines Rollladens werden nicht gehalten, der Motor bleibt beim Neustart stehen.
- `init()` des Treibers schreibt nach dem Neustart zuerst den gemerkten Pegel und löst dann den Hold, das Relais bleibt ohne Lücke im alten Zustand (`kept()`).
- Das Wiederherstellen aus dem Flash schaltet ein gehaltenes Relais ohne Ein-/Ausschaltverzögerung (es ist nie abgefallen). Ein gehaltenes Relais, das danach nicht neu gesetzt wurde (Rollladen, inaktiver oder nicht sichtbarer Kanal, ohne Konfiguration), geht in der ersten Schleife bzw. ohne Konfiguration im Setup in den sicheren Zustand (Spule aus).
- Folgt dem Hold kein Neustart, löst der Treiber ihn nach 10 s, Holds von Pins ohne Treiber löst das Modul im Setup.
- Bei einem Stromausfall gibt es keinen Hold. Bistabile Relais brauchen keinen. Startet nach dem Neustart der OpenKNX-Firmware-Loader (Konsolenbefehl `loader`, Notausgang), löst er alle Holds und das Relais fällt ab.
