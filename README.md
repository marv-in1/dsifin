# DSiFin

**DSiFin** ist ein experimenteller Jellyfin-Client für den Nintendo DSi. Das
Projekt ist inspiriert von [WiiFin](https://github.com/fabienmillet/WiiFin),
dem Jellyfin-Client für die Wii. WiiFin steht wie DSiFin unter der GNU GPL v3;
es wurde als funktionale und strukturelle Referenz herangezogen, kein
WiiFin-Quellcode kopiert.

Der obere Bildschirm ist für Inhalte, Now Playing und Details vorgesehen. Der
untere Bildschirm enthält Navigation, Listen, Touch-Bedienung und die
Touch-Tastatur. Derzeit ist dies ein **erster lauffähiger Projekt- und
Netzwerk-Meilenstein**, noch kein vollständige Media-Player.

## Was in diesem Stand funktioniert

- DSi-fähiger `.nds`-Build mit devkitARM, libnds/calico, libdswifi und libfat.
- Zweibildschirm-Text-UI mit D-Pad und Touch-Menüs.
- Offline-/Demo-Modus mit drei lokalen Demo-Einträgen; er startet **ohne**
  WLAN-Initialisierung und ohne Server.
- Server-, Benutzername- und Passwort-Eingabe über eine einfache Touch-
  Tastatur.
- WLAN-Initialisierung über libdswifi und ein ausdrücklich auslösbarer
  WLAN/HTTP-Test.
- Jellyfin-Login-Funktion `POST /Users/AuthenticateByName`, begrenzter
  Antwortpuffer und Auswertung von `AccessToken` sowie dem `User`-Block.
- HTTP-Client mit HTTP-only-Validierung, bis zu fünf Redirects, relativen und
  absoluten Redirect-Zielen, Dot-Segment-Normalisierung, `Content-Length` und
  inkrementellem `Transfer-Encoding: chunked`. Redirects ändern POST bei 303
  bzw. üblichen 301/302-Fällen zu GET und geben Credentials nicht an einen
  anderen Host weiter. Unsichere Cross-origin-Redirects mit nicht-leeren
  Request-Bodies (insbesondere 307/308) werden abgelehnt. Header-Werte werden
  auf CRLF-/Quote-Injection und Überlänge geprüft.
- Kleiner JSON-Parser ohne DOM und ohne Heap-Allocationen; Root-Key-Suche,
  String-Escapes und Array-Iteration.
- URL-Builder für die vorgesehenen MJPEG-/MP3-/Bild-Endpunkte.
- Diagnose-Log: `sd:/jellyfin_log.txt` über libfat, mit Fallback auf den
  Standard-Volume-Namen und einer RAM-Ringpuffer-Anzeige in der UI. Passwörter
  und Access Tokens werden nicht absichtlich geloggt.
- Host-Tests für HTTP-Parser, JSON-Parser und Jellyfin-URL-Builder.

## Noch nicht implementiert / bewusst offen

Diese Punkte gehören zu den späteren Prioritäten aus der Projektbeschreibung
und sind in diesem Commit **nicht** als fertig behauptet:

- echte Mediathek-Liste und Cover-Darstellung aus Serverantworten,
- MP3- und MJPEG-Dekodierung, Ringbuffer für Media-Streams und ARM7-Audio,
- Play/Pause/Next/Seek und Jellyfin-Playback-Reporting/Fortsetzung,
- persistente Speicherung von Token und Serverkonfiguration,
- direkte Wiedergabe, Untertitel, Kapitel, Trickplay, Playlists, Profile,
  Remote Control, Lyrics/Visualizer, Suche/Filter und Mehrsprachigkeit.

Gegenüber WiiFin fehlen damit besonders die aufwendige Player- und
Profilfunktionalität. Gründe sind der sehr knappe ARM9-Speicher, die langsame
WLAN-b-Verbindung und der aktuelle Entwicklungsstand. Die DSi-Hardware bietet
zwar erweiterten RAM, aber dieser ist in diesem Stand noch nicht für Media-
Puffer reserviert oder belegt. Eine vollständige 64-MB-Nutzung wird daher
noch nicht behauptet.

## Build

Getestet mit der auf diesem System vorhandenen Installation:

- devkitARM **16.1.0** (`arm-none-eabi-gcc`)
- libnds **2.0.0** mit calico-Linker-Skripten
- ndstool **2.3.1**
- libdswifi und libfat aus derselben devkitPro-Installation

Andere devkitPro-Versionen sind **UNGEPRÜFT**. Das Makefile erwartet das
calico-Layout (`libnds`, `calico`, `tools/bin/ndstool`) und das ARM7-Bild
`calico/bin/ds7_maine.elf`.

```bash
# Pfad an die eigene Installation anpassen:
export DEVKITPRO=/home/marv/dkp/img/opt/devkitpro
export DEVKITARM="$DEVKITPRO/devkitARM"

make clean
make
```

Das Ergebnis ist `dsifin.nds`. Das Makefile setzt für das ROM ausdrücklich:

- Headergröße `0x4000`
- DSi-High-Title-ID `00030004`
- ARM9- und ARM7-Bilder

Mit `ndstool -i dsifin.nds` wurden Unit-Code `0x03`, DSi9-/DSi7-Felder und
  Header-CRC geprüft. Ob melonDS und echte Hardware den erweiterten Modus in
  jedem Detail verarbeiten, bleibt **UNGEPRÜFT**.

### Host-Tests

Die Parser-Tests benötigen keinen ARM-Compiler:

```bash
make test
```

Sie testen URL- und Header-Parsing, chunked Decoding über einzelne Bytes,
relative/absolute Redirects inklusive Dot-Segmente und Fragmenten, JSON-Escapes,
escaped Keys, Item-Arrays sowie die erzeugten Jellyfin-Stream-URLs.

## Emulator-Test

melonDS ist als Flatpak installiert. Nach einem Build:

```bash
flatpak run net.kuribo64.melonDS "/home/marv/Downloads/jellyfin dsi/dsifin.nds"
```

oder über das Makefile:

```bash
make run
```

Start steht standardmäßig im Demo-Modus. **Netzwerk-Test** und **Anmelden**
starten WLAN/HTTP erst auf ausdrückliche Bedienung. Im Emulator sind WLAN und
HTTP-Zugriff eingeschränkt bis nicht möglich; ein Fehler dort ist kein
Nachweis für einen Defekt auf echter Hardware. UI, Touch-Eingabe, Demo-Logik
und die Host-Tests sind davon unabhängig testbar. Echte Server-Tests müssen
auf DSi-Hardware im lokalen HTTP-Netz erfolgen.

## Konfiguration und API

Die Serveradresse wird in der UI als `http://IP:Port` eingegeben. Falls kein
Schema angegeben wird, ergänzt die Anwendung `http://`. HTTPS/TLS wird
absichtlich nicht unterstützt. Standard ist `http://192.168.1.10`; das ist
nur ein Platzhalter und muss an das eigene Netz angepasst werden.

Verwendete bzw. vorbereitete Endpunkte:

```text
POST /Users/AuthenticateByName
GET  /Items?parentId=...&SortBy=SortName
GET  /Videos/{id}/master?videoCodec=mjpeg&audioCodec=mp3&maxWidth=256&maxHeight=192&maxFps=15&videoBitRate=1200000
GET  /Audio/{id}/universal?codec=mp3&maxStreamingBitrate=128000
GET  /Items/{id}/Images/Primary
```

Für Streams wird zusätzlich `ApiKey` angehängt. Die genauen akzeptierten
Parameter und Antwortformen hängen von der Jellyfin-Version ab und sind bis
zum Test gegen den eigenen Server **UNGEPRÜFT**. Insbesondere ist der in der
Projektbeschreibung genannte `/Items`-Weg nicht mit jedem Jellyfin-Setup
identisch; bei Bedarf ist der benutzerspezifische `/Users/{id}/Items`-Weg
später zu ergänzen. Die Bildparameter `maxWidth`, `maxHeight` und `quality`
sind ebenfalls noch gegen den Server zu verifizieren.

Der Client verlangt serverseitiges Transcoding auf MJPEG bis 256x192 und 15
fps sowie MP3 bis 128 kbit/s. Diese Formate und die Software-Dekoder sind in
diesem Stand noch nicht implementiert.

## Projektstruktur

```text
Makefile                 ARM-Build, DSi-Header und Host-Tests
COPYING / LICENSE        vollständige GNU GPL v3
include/                 modulare öffentliche Schnittstellen
source/http_parser.c     hardwareunabhängiger HTTP-Parser
source/http_client.c     dswifi-Socket-Client und Body-Sinks
source/json.c            kleiner JSON-Parser
source/jellyfin.c        Jellyfin-Endpunkte und Login
source/network.c         WLAN-Initialisierung
source/dsifin_log.c      SD- und RAM-Log
source/ui.c, main.c      Zweibildschirm-UI, Demo und Eingaben
tests/                   PC-seitige Parser-Tests
```

Netzwerk-, UI- und später Decoder-Module sind bewusst getrennt. Media-Daten
sollen später über einen Body-Sink/Ringbuffer verarbeitet werden und niemals
als komplette Datei in den RAM geladen werden.

## Lizenz und Referenz

DSiFin wird unter der **GNU General Public License v3** veröffentlicht. Der
vollständige Lizenztext steht in `COPYING` (und `LICENSE`). Jede Quelldatei
trägt einen entsprechenden GPL-Hinweis. Es werden keine nicht GPL-v3-
kompatiblen Bibliotheken hinzugefügt; libnds, libdswifi und libfat stammen aus
der devkitPro-Umgebung und unterliegen ihren eigenen mitgelieferten
Lizenzhinweisen.

Referenz: <https://github.com/fabienmillet/WiiFin> (GPL v3, abrufbar und
lokal geprüft). WiiFin wird als Inspiration für Menüstruktur, Modultrennung
und Now-Playing-/Listen-Konzept genannt.

## Bekannte, ausdrücklich ungeprüfte Hardwarepunkte

- DSi-TWL-Start und Extended-RAM-Verhalten in melonDS sowie auf Hardware,
- libdswifi-WLAN-b-Funktionalität im DSi-Modus,
- Touch-Kalibrierung und die festen Touch-Zonen der Tastatur,
- SD-Mount und der genau akzeptierte Pfad `sd:/jellyfin_log.txt`,
- Socket-Timeout-Verhalten der jeweiligen dswifi-Version.

Diese Punkte werden bei den nächsten Meilensteinen mit Tests und Logs
verifiziert, nicht durch unbelegte Annahmen ersetzt.
