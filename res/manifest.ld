/* Recent MinGW-w64 specs may inject an additional RT_MANIFEST with ID 1.
   Keep only the application's manifest embedded by windres. */
SECTIONS { /DISCARD/ : { *default-manifest.o(.rsrc) } }
INSERT BEFORE .rsrc;
