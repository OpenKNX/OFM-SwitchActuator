### Bestehendes KO verwenden

Woher die automatische Fahrzeitmessung den Strom des Motors bekommt.

- *Ja*: Der Schaltaktor liest je Fahrtrichtung ein bestehendes Kommunikationsobjekt im selben Gerät, zum Beispiel *Strom* eines Kanals der Leistungsmessung. Die Nummern stehen in *Bestehendes KO Auf* und *Bestehendes KO Ab*. Eine Gruppenadresse ist dafür nicht nötig. Das Objekt wird bei jedem neuen Messwert aktualisiert, auch wenn es nicht sendet, deshalb gibt es keine Verzögerung über den Bus. Beide Felder dürfen dieselbe Nummer haben, wenn eine Messung beide Richtungen erfasst. Der Rollladen nutzt zwei Relais, jedes kann eine eigene Messung haben.
- *Nein*: Der Strom kommt über die Objekte *Motorstrom Auf* und *Motorstrom Ab* (DPT 14.019, Ampere) von einer Messung in einem anderen Gerät. Hat die Messung je Fahrtrichtung einen eigenen Kanal, bekommt jedes Objekt seine eigene Gruppenadresse. Misst sie beide Richtungen gemeinsam, zum Beispiel in der Zuleitung, wird dieselbe Gruppenadresse mit beiden Objekten verbunden. Die Messung sollte bei Änderung schnell senden. Die Laufzeit über den Bus wird mit der *Verzögerung der Strommessung* ausgeglichen. Eine Messung über den Bus ist weniger genau als ein bestehendes KO.

Ein bestehendes KO muss den Datenpunkttyp 14.019 (elektrischer Strom in Ampere) haben und darf nicht ausgeblendet sein. Die Applikation kann das nicht prüfen. Ein Objekt mit anderer Größe ignoriert die Firmware, dann wird keine Endlage erkannt.

Standard: Nein, KO-Nummern 1
