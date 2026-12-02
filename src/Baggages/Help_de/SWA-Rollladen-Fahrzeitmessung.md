### Automatische Fahrzeitmessung

Das Gerät misst die Fahrzeiten für Auf und Ab selbst am Strom des Motors. Die meisten Rollladen- und Jalousiemotoren schalten in der Endlage über ihren eingebauten Endschalter ab, der Strom fällt dann fast auf 0. Die Felder für die manuelle Eingabe der Fahrzeiten entfallen.

Den Strom misst der Schaltaktor nicht selbst. Er liest ihn aus einem Kommunikationsobjekt, siehe *Bestehendes KO verwenden*: aus einem bestehenden Objekt im Gerät (zum Beispiel *Strom* der Leistungsmessung) oder aus den eigenen Objekten *Motorstrom Auf* und *Motorstrom Ab*, die per Gruppenadresse den Strom einer externen Messung empfangen. Kommt kein Strom, wird keine Endlage erkannt, der Behang fährt dann nach der Zeit (bis zur ersten Messung 45 Sekunden).

**Bei der Erstinbetriebnahme oder nach einem Motortausch muss die Fahrzeitmessung über das Kommunikationsobjekt *Fahrzeitmessung starten* gestartet werden.** Der Behang fährt dann ganz nach oben, misst ganz nach unten die Fahrzeit Ab und ganz nach oben die Fahrzeit Auf. Die gemessenen Zeiten werden im Gerät gesichert (im Abstand von *Zyklisches speichern* im Kanal *OpenKNX*, Seite *Erweitert*, und vor jedem Neustart über Programmierung, Webinterface oder Konsole) und gelten danach auch nach einem Neustart. Bis zur ersten Messung rechnet das Gerät mit 45 Sekunden.

Eine Endlage gilt als erreicht, wenn der Strom länger als 0,5 Sekunden unter der *Stromschwelle* liegt. Die erste Sekunde nach dem Einschalten wird nicht ausgewertet (Anlaufen des Motors, der Messwert kommt verzögert), bei einer externen Messung zusätzlich die *Verzögerung der Strommessung*. Danach ist auch die Position genau bekannt. Bei einer Jalousie wird die Wendezeit der Lamellen von der gemessenen Zeit abgezogen.

Standard: Nein
