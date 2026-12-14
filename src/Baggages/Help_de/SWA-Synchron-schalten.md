### Synchronisation

Mit *Kopplung: Synchronisation* werden hier die Kanäle angehakt, die synchron mit diesem Kanal schalten sollen. Dieser Kanal wird damit zum Hauptkanal, es können mehrere Kanäle angehakt werden. Angeboten werden alle anderen Kanäle der Hardware, deren Kanalaktivität auf *Aktiviert* steht, die nicht selbst Hauptkanal sind, noch keinem anderen Hauptkanal folgen und nicht verriegelt sind. Ohne Haken schaltet der Kanal eigenständig.

Ein angehakter Kanal (Folgekanal) schaltet immer zusammen mit dem Hauptkanal. Schalten, Status, Verhalten, Treppenlicht und Szenen kommen vom Hauptkanal, deshalb blendet der Folgekanal diese Einstellungen und Kommunikationsobjekte aus. Er behält eine eigene Seite, auf der die Kopplung zum Hauptkanal angezeigt wird.

Auf der Seite des Folgekanals steht unter *Synchron mit* der Hauptkanal. Der Haken dort ist derselbe wie auf der Seite des Hauptkanals. Wird er entfernt, schaltet der Kanal wieder eigenständig. Ketten (ein Hauptkanal folgt einem anderen) sind so nicht möglich. Ein verriegelter Kanal kann nicht synchron schalten (siehe *Verriegelung*).

Eine Synchronisation gilt nur, solange beide Kanäle auf der Hardware vorhanden sind und der Hauptkanal aktiviert ist. Sonst schaltet der Folgekanal eigenständig, der Haken bleibt aber stehen und wird angezeigt, damit er entfernt werden kann. Ist der Hauptkanal wieder gültig, zum Beispiel nach dem Wechsel auf eine andere Hardware und zurück gilt die Synchronisation wieder. Ist der Hauptkanal suspendiert, tut die ganze Gruppe nichts; ein suspendierter Folgekanal schaltet nicht mit. Die Kopplung bleibt dabei eingestellt und gilt nach dem Aufheben der Suspendierung wieder.

Wird ein Kanal deaktiviert, werden seine eigenen Haken und die Haken der anderen Kanäle für ihn entfernt. Bei einem Hauptkanal schalten seine Kanäle dann eigenständig. Die Synchronisation kommt beim erneuten Aktivieren nicht zurück und muss bei Bedarf neu gesetzt werden.
