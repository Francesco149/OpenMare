/* lzss.c: the entry and the raw form; the other four are parts of lzss_compress (retail's take registers, nobody else calls them) */
PORT_ROW_C(0x6381e0, lzss_compress, 0, PR_VOID)
PORT_ROW_C(0x638274, lzss_emit_stored, 0, PR_VOID)
