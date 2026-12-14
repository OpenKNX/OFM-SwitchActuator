### Verriegelung

Zwei verriegelte Kanäle sind nie gleichzeitig eingeschaltet. Das wird zum Beispiel für Motoren mit zwei Drehrichtungen gebraucht.

Mit *Kopplung: Verriegelung* wird hier der Kanal angehakt, mit dem dieser Kanal verriegelt werden soll. Angeboten werden alle anderen Kanäle der Hardware, die aktiviert sind, nicht synchron schalten und noch nicht verriegelt sind. Es kann nur ein Kanal gewählt werden: Sobald ein Haken gesetzt ist, werden die anderen Kanäle ausgeblendet. Um einen anderen Kanal zu wählen, zuerst den Haken entfernen.

Auf der Seite des gewählten Kanals steht unter *Verriegelt mit* derselbe Haken. Wird er dort entfernt, ist die Verriegelung ebenfalls aufgehoben. Die *Umschaltpause* steht über den Haken und kann schon vor dem Anhaken eingestellt werden. Beim gewählten Kanal steht sie unter *Verriegelt mit*, es ist derselbe Wert, er gilt für beide Kanäle.

Beide Kanäle behalten ihre eigenen Einstellungen und Kommunikationsobjekte. Beim Einschalten eines Kanals wird zuerst der andere ausgeschaltet. Erst nach der Umschaltpause wird der Kanal eingeschaltet, seinen Status sendet er erst dann. Kommen die Befehle für beide Kanäle kurz hintereinander, gilt der letzte. Eine laufende Einschaltverzögerung des anderen Kanals wird dabei abgebrochen.

Ist der andere Kanal gesperrt und eingeschaltet, wird dieser Kanal nicht eingeschaltet. Verriegelte Kanäle nehmen nicht an der *Zentralfunktion* teil, die Einstellung wird bei ihnen ausgeblendet.

Verriegelte Kanäle können nicht synchron schalten. Ein verriegelter Kanal wird in anderen Kanälen nicht zur Synchronisation angeboten, umgekehrt wird ein synchroner Kanal oder ein Hauptkanal nicht zur Verriegelung angeboten.

Wird einer der beiden Kanäle deaktiviert, wird der Haken entfernt und die Verriegelung aufgehoben. Sie kommt beim erneuten Aktivieren nicht zurück und muss bei Bedarf neu gesetzt werden.

Die Verriegelung gilt außerdem nur, solange beide Kanäle auf der Hardware vorhanden sind und aktiviert sind. Sonst schalten beide Kanäle unabhängig, der Haken bleibt aber stehen, damit er entfernt werden kann. Ist der Kanal wieder vorhanden bzw. aktiviert, gilt die Verriegelung wieder. Ist einer der beiden Kanäle suspendiert, gilt die Verriegelung nicht, der suspendierte Kanal schaltet aber auch nicht; bei einem Rollladen fährt dann nichts.
