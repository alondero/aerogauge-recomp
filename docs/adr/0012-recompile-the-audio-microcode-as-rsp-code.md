# Recompile aspMain as RSP microcode at its boot-loaded address

Status: accepted

The audio task's text at ROM 0x7F330, length 0xE1C, is treated as genuine RSP microcode and translated by RSPRecomp, not as a CPU helper. Static derivation from the ROM showed the text is byte-identical to the validated libultra audio-SDK mixer: 42% of its words are COP2, LWC2, or SWC2 vector operations, the mixer's command-fetch jump to 0x04001118 appears twenty times, and the sixteen-entry command dispatch table at the start of the ucode data (ROM 0xC8610, offset 0x10) matches the validated table exactly. An earlier judgement that the blob was scalar CPU code had sampled only its DMA-setup prologue. Because rspboot loads the main microcode at IMEM 0x04001080, that is the text address, and the sixteen dispatch-table handlers are listed as extra indirect branch targets.

The cost is a hand-maintained RSPRecomp input whose addresses must be re-derived if the ROM changes. The benefit is native audio mixing that reuses a known-good translation. The [ROM reference](../reference/rom.md#audio-microcode) holds the address table.
