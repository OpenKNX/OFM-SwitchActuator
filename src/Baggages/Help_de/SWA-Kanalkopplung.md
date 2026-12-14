### Kopplung

Legt fest, ob dieser Kanal mit einem anderen Kanal gekoppelt wird. Der andere Kanal wird darunter unter *Kanal* gewählt.

- *keine*: Der Kanal schaltet eigenständig.
- *Synchronisation*: Dieser Kanal folgt dem gewählten Kanal (Hauptkanal) und schaltet immer zusammen mit ihm (siehe *Synchronisation*). Mehrere Kanäle können demselben Hauptkanal folgen.
- *Verriegelung*: Dieser Kanal wird mit dem gewählten Kanal verriegelt, die beiden Kanäle sind nie gleichzeitig eingeschaltet (siehe *Verriegelung*). Darunter steht die *Umschaltpause*. Ein verriegeltes Paar kann zusätzlich als Rollladen oder Jalousie arbeiten.

Die Liste *Kanal* enthält immer alle Kanäle des Schaltaktors, unabhängig von der gewählten Hardware. Eine Auswahl, die nicht möglich ist, lehnt die ETS mit einer Meldung ab und behält den bisherigen Wert:

- der eigene Kanal,
- ein Kanal, den es auf der gewählten Hardware nicht gibt,
- ein deaktivierter Kanal,
- ein Kanal, der selbst einem Kanal folgt oder verriegelt ist (Ketten sind nicht möglich),
- ein Kanal, der schon mit einem anderen Kanal verriegelt ist, oder zur Verriegelung ein Kanal, dem andere Kanäle folgen,
- jede Kopplung in einem Kanal, den andere Kanäle schon gewählt haben (Hauptkanal oder verriegelter Kanal).

Ein Kanal, den andere Kanäle gewählt haben, kann erst deaktiviert werden, wenn die Kopplung dort aufgehoben ist.

Ein Hauptkanal oder ein Kanal, den ein anderer Kanal zur Verriegelung gewählt hat, zeigt statt dieses Felds nur die Kopplung, zum Beispiel *Hauptkanal* mit den Kanälen, die ihm folgen, oder *Verriegelung mit Kanal X* mit der Umschaltpause. Geändert wird die Kopplung im anderen Kanal.

Eine Übersicht aller Kopplungen steht auf der Seite *Kanalauswahl* in der Spalte *Kopplung*.

Standard: keine
