### Rollladen/Jalousie

Steuert mit den beiden verriegelten Kanälen einen Rollladen- oder Jalousiemotor. Die Auswahl gibt es nur im Kanal, in dem der Haken für die Verriegelung gesetzt wurde, und nur, solange die Verriegelung gültig ist.

Mit *Rollladen/Jalousie aktivieren* übernimmt dieser Kanal beide Relais: eines fährt auf, das andere ab (siehe *Fahrtrichtung*). Die Seite des verriegelten Kanals wird ausgeblendet. Die Schaltfunktionen, Status, Verhalten und Treppenlicht dieses Kanals entfallen. Szenen fahren statt Ein/Aus eine Position an (bei Jalousie auch eine Lamellenposition). Die Kommunikationsobjekte *Sperren* und *Sperren Status* bleiben und sperren den Behang. Die Umschaltpause der Verriegelung gilt auch hier: Zwischen Auf und Ab wartet der Motor mindestens diese Zeit.

Die Position wird aus den Fahrzeiten berechnet: 0 % ist oben (offen), 100 % ist unten (geschlossen). Nach einem Neustart über Programmierung, Webinterface oder Konsole steht der Behang, die vor dem Neustart gesicherte Position gilt weiter. Nach einem Stromausfall oder Absturz ist die Position unbekannt, weil der Behang seit der letzten Sicherung gefahren sein kann (gesichert wird im Abstand von *Zyklisches speichern* im Kanal *OpenKNX*, Seite *Erweitert*). Ist keine Position bekannt, zum Beispiel nach der ersten Inbetriebnahme oder nach einem Stromausfall, fährt ein Positionsbefehl zuerst ganz nach oben (Referenzfahrt) und dann auf die Position. Fährt der Behang während eines Neustarts, ist die Position danach ebenfalls unbekannt. Die gemessenen Fahrzeiten bleiben in allen Fällen erhalten, sofern sie einmal gesichert wurden.

Kommunikationsobjekte (außer *Auf/Ab* und *Stopp* unter *Kommunikationsobjekte* auf dieser Seite einzeln einblendbar):

- *Auf/Ab*: 0 fährt nach oben, 1 nach unten, jeweils bis in die Endlage. Mit *Auf/Ab kann stoppen* hält es einen fahrenden Behang an.
- *Stopp* (Rollladen): hält einen fahrenden Rollladen an (beide Werte). Mit *Kurzzeitbetrieb* heißt es *Stopp/Kurzzeitbetrieb* und fährt einen stehenden Rollladen kurz, 0 auf, 1 ab.
- *Stopp/Lamellenverstellung* (Jalousie): hält eine fahrende Jalousie an. Steht sie, verstellt es die Lamellen um einen Schritt, 0 auf, 1 zu.
- *Position*: fährt auf die Position in %.
- *Lamellenposition* (Jalousie): stellt die Lamellen in %, 0 % offen, 100 % geschlossen.
- *Status Position* und *Status Lamellenposition*: aktuelle Werte in %, gesendet nach dem Anhalten, sobald die Position bekannt ist.
- *Status Fahrbewegung*: 1, solange der Motor fährt.
- *Status Richtung*: Richtung der aktuellen bzw. letzten Fahrt, 0 auf, 1 ab.
- *Status Endlage oben* und *Status Endlage unten*: 1 in der jeweiligen Endlage.
- *Referenzfahrt*: fährt ganz nach oben, danach ist die Position wieder genau bekannt.

Die Tasten am Gerät fahren in die Richtung ihres Relais, ein erneuter Druck während der Fahrt hält an.
