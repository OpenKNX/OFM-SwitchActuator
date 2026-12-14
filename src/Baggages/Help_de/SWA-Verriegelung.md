### Verriegelung

Zwei verriegelte Kanäle sind nie gleichzeitig eingeschaltet. Das wird zum Beispiel für Motoren mit zwei Drehrichtungen gebraucht.

Mit *Kopplung: Verriegelung* wird unter *Kanal* der Kanal gewählt, mit dem dieser Kanal verriegelt wird. Darunter steht die *Umschaltpause*. Der gewählte Kanal zeigt unter *Kopplung* „Verriegelung mit Kanal X“ und dieselbe Umschaltpause, geändert wird die Verriegelung in diesem Kanal.

Beide Kanäle behalten ihre eigenen Einstellungen und Kommunikationsobjekte. Beim Einschalten eines Kanals wird zuerst der andere ausgeschaltet. Erst nach der Umschaltpause wird der Kanal eingeschaltet, seinen Status sendet er erst dann. Kommen die Befehle für beide Kanäle kurz hintereinander, gilt der letzte. Eine laufende Einschaltverzögerung des anderen Kanals wird dabei abgebrochen.

Ist der andere Kanal gesperrt und eingeschaltet, wird dieser Kanal nicht eingeschaltet. Verriegelte Kanäle nehmen nicht an der *Zentralfunktion* teil, die Einstellung wird bei ihnen ausgeblendet.

Verriegelte Kanäle können nicht synchron schalten, und jeder Kanal kann nur in einem Paar sein. Eine ungültige Auswahl lehnt die ETS mit einer Meldung ab (siehe *Kopplung*).

Ist einer der beiden Kanäle suspendiert, gilt die Verriegelung nicht, der suspendierte Kanal schaltet aber auch nicht; bei einem Rollladen fährt dann nichts.
