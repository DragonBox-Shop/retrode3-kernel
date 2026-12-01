# Aktueller Hardware-Handoff: Bus-Sperre, SRAM und Hotplug

Stand 2026-12-01, nur develop. Dieser Bericht ergaenzt die historischen
Kernel-Build-Berichte; keine Freigabe fuer master oder Kundenimages.

## Bisherige Hardwarebeobachtungen

- Terranigma (Germany) (Rev 1), HiROM, 8 KiB SRAM: Erkennung allein
  zerstoerte den Spielstand nicht. Beim SRAM-Auslesen mit fruehem Treiber
  verschwand er reproduzierbar auf dem echten SNES. Vier Minuten ohne
  Versorgung durch die Konsole waren zuvor ohne Datenverlust moeglich.
- Kernel 16bbbe00 (vorher b6025bc5 / d13362a1): Controller-Polling bei
  eingelegtem SNES gesperrt, sichere GPIO-Initialisierung, Schreibstrobes
  inaktiv, HiROM CS high, Adressbus nach Transfer auf 0x008000 geparkt,
  GPIO-Pegelchecks um jeden SRAM-RD-Puls. User bestaetigte: Dump in
  Snes9x ladbar, Originalsave auf echter Konsole erhalten, keine
  GPIO-Fehlermeldungen im dmesg.
- 52e71806 entfernte ausschliesslich die SNES-Polling-Sperre:
  Save-Verlust trat erneut auf. Das ist ein belastbarer A/B-Hinweis
  auf Controller-Busverkehr, kein Beweis der exakten elektrischen Ursache.
  GPIO-Sampling beweist weder Pegel hinter Wandlern noch kurze Glitches.
- 9bf654b3 stellte den sicheren Default wieder her und fuehrte den
  expliziten Diagnoseparameter snes_controller_poll_test ein. Bei 1
  ist Polling nur ausserhalb der Legacy-Hardwareprofile und mit
  definiertem Adressbus (A15 high, A13/A14 low) und inaktiven Schreibsignalen
  erlaubt; noch nicht als sicher fuer SRAM hardwarebestaetigt.
- 99b08091 fuehrt eine systemuebergreifende Quiet-Reservation ein.
  User meldet am 01.12.2026: /dev/retrode3-bus-session existiert
  (crw------- root root, major 10, minor 256) und der Parameter laesst
  sich auf 1 setzen. Das belegt Laden des neuen Moduls, nicht
  Funktionsabnahme der neuen Reservation oder SRAM-Erhaltung.

## Busvertrag fuer alle Cores

- Kernel: /dev/retrode3-bus-session, misc device. Offene Deskriptoren
  unterbinden Controller-Polling, ebenso offene Cartridge-FDs, aktive
  GBx-/Legacy-/SMS-Profile und einzelne Buszugriffe. Der FD wird auch
  bei Prozessende geschlossen. Keine exklusive Cartridge-Ownership
  durch das misc device allein.
- OSCR c9d36a9b: gemeinsamer CLI BusLock nimmt zuerst flock auf
  /run/lock/retrode3/bus.lock, oeffnet dann den Kernel-Session-FD
  und haelt beides ueber Probe, Konfiguration, ROM/Save/Flash,
  Verifikation und Scope-Aufraeumen. Fehler beim Oeffnen des Session-FD
  bricht ab (kein unsicherer Fallback). Tests mit RETRODE3_TESTING
  benutzen den Session-FD nicht. CLI und Kernel gemeinsam aktualisieren.
- OS fb5b8aa2: udev-Regel fuer SUBSYSTEM=misc, KERNEL=retrode3-bus-session,
  GROUP=retrode3-reader, MODE=0660. Default Kernel-Device ist root:root
  0600. Web-CLI braucht die aktualisierten Regeln und Gruppenmitgliedschaft.
- Ziel: Controller-Polling fuer alle Cartridge-Operationen inklusive
  inter-block und inter-FD gaps aus; ausserhalb bei Spielen aktiv.
  Keine permanenten manuellen Testschalter nach Hardwareabnahme.
  Aktuell bleibt SNES-Polling mit eingelegtem Modul standardmaessig aus,
  bis die Diagnosevariante bestanden hat.

## Hotplug

99b08091 serialisiert CD-Worker/MD-Spannungswechsel mit dem Profile-Lock,
vermeidet Polling bei unbestaetigtem CD-Wechsel und pausiert Controller
150 ms nach erkanntem Wechsel. Uevent-Strings werden auf dem Stack
statt mittels unbegrenzter kasprintf-Allokationen gehalten; vorher
wurden diese nicht freigegeben. Dies adressiert zwei moegliche Ursachen
der gelegentlichen Abstuerze beim Ein-/Ausstecken, nicht nachgewiesen
als deren Ursache. Kontaktprellen und kurze elektrische Stoerungen
sind nicht ausgeschlossen; physische Tests ausstehend.

## Naechster Test (nur entbehrlicher Save)

1. Kernelmodul, CLI und udev-Paket gemeinsam aktualisieren.
   Udev-Regeln neu laden und fuer das neue misc device anwenden.
   ls -l /dev/retrode3-bus-session und id www-data kontrollieren;
   erwartet root:retrode3-reader 0660, Web-CLI in der passenden Gruppe.
   Falls Web-CLI noch alte Supplementaergruppen hat, Dienst neu starten.
2. echo 1 > /sys/module/retrode3/parameters/snes_controller_poll_test
   (User hat das bereits getan). Kein wertvoller Spielstand.
3. Terranigma auf echtem SNES speichern; auf Retrode3 nur erkennen,
   im Leerlauf warten, dann Save lesen. Dump in Snes9x laden und
   Originalsave auf echter Konsole pruefen. Leerlauf und Transfer
   getrennt testen, dmesg sichern. Bei Verlust Parameter auf 0,
   keine SNES-Schreibfreigabe. Controller auch mit Modul im Leerlauf testen.
4. Controller mit/ohne Modul, waehrend/nach Probe, ROM/Save/Flash-Job,
   nach Abbruch und Prozessende pruefen; MD/NES/SNES ROM-CRC Regression.
   Hotplug im Leerlauf und Abbruch bei Entfernung mit entbehrlichen
   Modulen beobachten. Niemals wertvolle Saves fuer Experimente benutzen.
5. Erst nach bestaetigter Save-Erhaltung die Diagnoseoption entfernen
   und SNES-SRAM-Restore mit Sannis Original-Sequenz entwickeln.
   Standard-SNES SRAM read-only, Modes 30/31, Restore noch nicht implementiert.
   MD normaler SRAM Read/Write bereits hardwarebestaetigt (Cave Story MD);
   Sonic 3 FRAM-Test steht aus.

## Build und Branch-Regeln

Alle normalen Treiberexperimente direkt auf develop, master nur exakt
hardwaregetesteter Stand nach Freigabe. Kein neuer Feature-Branch.
Arch-Host, Podman localhost/retrode3-mips-builder:latest,
vorbereiteter Kernelbaum /home/michi/retrode3-timing/letux-7.3-rc5,
ARCH=mips, MIPS32 R2 Little Endian, CONFIG_MODVERSIONS, passende
.config/Module.symvers und Toolchain. Bei reinem Treiberwechsel nur
make ARCH=mips CROSS_COMPILE=<passendes Praefix> M=drivers/misc/retrode3 modules.
Kernelbaum als Volume einbinden; separater .ko-Test per SCP, Original
nicht ohne Backup ueberschreiben. Zielrelease 7.3.0-rc5-letux-mips-retrode3+.
Keine Aenderung an Image-Build oder master fuer diese Tests.
