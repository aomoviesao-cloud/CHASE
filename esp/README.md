# DPLC.esp

Backup of the plugin made in the Creation Kit (`docs/CK_SETUP.md`).

While the CK work is in progress, the CK edits `Fallout 4\Data\DPLC.esp`
directly (a loose file, not managed by Vortex). After each CK session, copy it
here and commit. Masters: `Fallout4.esm` only; no vanilla records are edited.

| Part | Records |
|---|---|
| A | `QUST DPLC_Controller` (alias `SOSTarget`, objective 10, `DPLC:Controller`) |
| B | `MESG DPLC_ConvoyCrateMenu` (4 buttons), `CONT DPLC_ConvoyCrate` "Convoy Crate" (copy of FootLocker01, no respawn, empty, `DPLC:ConvoyCrate`), `COBJ DPLC_co_ConvoyCrate` (Furniture > Containers, steel 2, wood 4) |
