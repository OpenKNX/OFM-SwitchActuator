### Umschaltpause

Zeit zwischen dem Ausschalten des einen und dem Einschalten des anderen verriegelten Kanals, in Millisekunden (0–5000, Standard 500 ms).

Bei Motoren mit zwei Drehrichtungen schützt die Pause den Motor und die Relais: Der Motor kommt zum Stillstand, bevor er in die andere Richtung anläuft. Die Pause gilt auch, wenn der andere Kanal kurz vorher von selbst ausgeschaltet wurde. Bei 0 wird der Kanal direkt nach dem Ausschalten des anderen eingeschaltet.

Die Pause wirkt erst, wenn ein Kanal zur Verriegelung angehakt ist. Sie gilt für beide Kanäle des Paars. Sie wird in beiden Kanälen angezeigt, es ist aber derselbe Wert: Eine Änderung in einem Kanal ändert ihn auch im anderen.

Für den Motor eines Rollladens oder einer Jalousie gibt der Hersteller meist eine Mindestpause an. Ohne Angabe sind 500 ms ein üblicher Wert.
