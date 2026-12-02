### Alarm senden

Bei **Ja** gibt es das KO *Übertemperatur* (DPT 1.005). Es wird auf 1 gesetzt, wenn die Überwachung auslöst, und geht wieder auf 0, wenn die Temperatur um die *Hysterese zum Entwarnen* unter den Wert gefallen ist. Ein Alarm, der schon vor Ablauf der Startverzögerung (OpenKNX → Allgemein) auslöst, wird danach gesendet.

Bei **Nein** gibt es kein Alarm-KO, die Überwachung kann die Kanäle aber trotzdem abschalten.

Standard: Nein
