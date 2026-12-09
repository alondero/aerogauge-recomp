# Generated code changes through inputs

Status: accepted

Recompiled CPU output, Japanese CPU output, and generated RSP output are build products. We never repair them by hand. A defect is traced back to the ROM identity, symbol input, hook or stub input, recompiler input, or generator behavior; the input is changed and the output is regenerated and reviewed.

Hand-editing generated code would make every regeneration a merge problem and would hide the evidence that caused the change. The trade-off is slower iteration when the recompiler or symbol generator needs work, but the generated boundary stays reproducible from the supported ROMs.
