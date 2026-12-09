# Select the ROM region before game threads start

Status: accepted

One executable supports the USA and Japan Rev A programs, but region selection happens from the normalized ROM identity before any game thread starts. Only the selected region's overlay table is registered, native hooks use verified regional addresses, and save-state identity remains region-separated.

Runtime relocation by a single delta is not valid because the regional layouts differ in record sizes, hook registers, ticker behavior, and data addresses. Supporting runtime switching would also make thread, save, and hook ownership ambiguous. The cost is duplicated regional evidence and generated input; the benefit is that game threads never observe a mixed regional program.
