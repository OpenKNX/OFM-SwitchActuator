### Verzögerung der Strommessung

Zeit in ms, die ein Messwert der Messung über den Bus (*Motorstrom Auf/Ab*) bis zum Schaltaktor braucht: Messung und Mittelung im Messgerät, Senden und Laufzeit über den Bus.

Um diese Zeit wird die Auswertung nach dem Einschalten länger ausgesetzt (zusätzlich zur ersten Sekunde), und sie wird von der gemessenen Fahrzeit abgezogen. Ist der Wert zu klein, kann die Endlage direkt nach dem Start fälschlich erkannt werden, weil noch der Strom von vor dem Einschalten anliegt. Ist er zu groß, werden die Fahrzeiten zu kurz gemessen.

Sendet die Messung nur zyklisch oder erst ab einer Mindeständerung, schwankt die Verzögerung. Das lässt sich nicht ausgleichen und macht die Positionen ungenauer.

Bereich: 0 bis 5000 ms, Standard: 1000 ms
