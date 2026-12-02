### Sperre bis Unterschreiten von

Nach dem Abschalten lassen sich die Relais erst wieder einschalten, wenn die Temperatur unter diesen Wert gefallen ist. Bis dahin werden Einschaltbefehle (KO *Schalten*, Szenen, Bedienung am Gerät) ignoriert. Bei *Kanäle reaktivieren* werden die Kanäle beim Unterschreiten automatisch wieder eingeschaltet.

Der Wert muss unter dem Wert für die Temperaturüberwachung liegen, die ETS lässt keinen gleichen oder höheren Wert zu. Wird der Wert für die Temperaturüberwachung geändert, während *Kanäle abschalten* auf *keine Aktion* steht, und liegt die Sperre dann nicht mehr darunter, setzt die ETS sie automatisch 10 K unter den Wert für die Temperaturüberwachung (mindestens 20 °C). So ist die Sperre beim Aktivieren von *Kanäle abschalten* immer gültig.

Steigt die Temperatur nach dem Ende der Sperre wieder länger als die Verzögerung auf den Wert für die Temperaturüberwachung, werden die Relais erneut abgeschaltet.

Nur sichtbar, wenn *Kanäle abschalten* gewählt ist.

Standard: 65 °C
