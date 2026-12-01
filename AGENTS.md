# Retrode3-Kernel: verbindliche Arbeitsregeln

- Retrode3-Treiber, DTS/DTSI und Kernelconfig hier pflegen. Letux ist
  gepinnte Upstream-Referenz, keine unkontrollierten Upstream-Merges.
- develop ist der gemeinsame Entwicklungs- und Hardwaretestbranch.
  Normale Treiberaenderungen direkt dort, keine Feature-Branches.
  master nur nach ausdruecklicher Freigabe des exakt getesteten Stands.
- Nur das Modul bauen, wenn nur drivers/misc/retrode3 geaendert wird:
  make ARCH=mips CROSS_COMPILE=<passendes Praefix> M=drivers/misc/retrode3 modules.
  Podman/Arch, Kernelbaum und ABI-Vorgaben siehe aktuellen Handoff.
  Test-.ko separat uebertragen; installierte Originaldatei nicht
  ohne Backup ueberschreiben.
- Alle Cartridge-Operationen muessen Controller-Polling ueber den
  gesamten Vorgang unterbinden, auch bei Probe, Konfiguration, Pausen
  zwischen Blöcken/FDs, Verify und Cleanup. Keine parallelen Buszugriffe
  oder Spannungswechsel; Hotplug-Sicherheit und Abbruch beachten.
- Keine unkontrollierten Schreibstrobes oder ungeprueften Save/Flash-
  Freigaben. Hardwaretests mit entbehrlichen Daten; Mock/Quellcode-Checks
  sind kein Nachweis elektrischer Signalqualitaet.
- Nach jeder relevanten Entwicklung den aktuellen Handoff mit Commit,
  tatsaechlich bestandenem Test, offenen Risiken und naechstem Test
  pflegen; keine ungetesteten Features als freigegeben markieren.
- Einstieg fuer neue Chats: [aktueller Hardware-Handoff](docs/RETRODE3-HARDWARE-HANDOFF.md),
  [Branch-Workflow](docs/KERNEL-BRANCH-WORKFLOW.md) und
  [historische Build-Provenienz](docs/RETRODE3-KERNEL-SOURCE.md).
  Quellcode und aktuelle Git-Revision gegen Dokumentation pruefen.
