RETRODREAM AND DREAMSHELL BIOSES
================================

The DreamShell bioses (and boot discs) always start this file:
  DS/DS_CORE.BIN

Here, DS_CORE.BIN is RetroDream: it's a copy of RD/retrodream.bin.
DreamShell itself is not included.


You have a DreamShell bios, and you don't use DreamShell
--------------------------------------------------------
Copy this DS folder to the root of your drive. RetroDream starts
with the console.


You also want to keep DreamShell
--------------------------------
Do this BEFORE you copy the files of RetroDream, or your DreamShell
DS_CORE.BIN will be replaced:

1. On your drive, rename DS/DS_CORE.BIN (DreamShell) to DS/DS.BIN
   If there is already a DS.BIN from an older version of RetroDream,
   it is DreamShell: keep it, and skip this step.
2. Copy the DS_CORE.BIN of this folder (RetroDream) to DS/

RetroDream now starts with the console. To start DreamShell, open the
DS folder in RetroDream, and press A on DS.BIN.


Updates
-------
When you update RetroDream, replace both files:
  RD/retrodream.bin
  DS/DS_CORE.BIN


You have DreamBoot
------------------
DreamBoot starts RD/retrodream.bin: you don't need this DS folder.
