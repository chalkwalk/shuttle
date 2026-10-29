/* A loadable module built with GCC (make gmods): sdk/module.cmd's layout for GNU ld, linked
 * whole at MOD_BASE (--defsym). Compiled -msdata=none, so nothing is DP-relative; the
 * section names are the ones tools/mkmod.py accepts. */
ENTRY(module_desc)
SECTIONS {
    . = MOD_BASE;
    .text    : { *(.text .text.*) }
    .const   : { *(.rodata .rodata.* .const .const.*) }
    .fardata : { *(.data .data.* .neardata .neardata.* .fardata .fardata.*) }
    .far     : { *(.bss .bss.* .far .far.* COMMON) }
    .init_array : { *(.init_array .init_array.* .ctors .ctors.*) }  /* mkmod.py refuses it: nothing runs them */
    /DISCARD/ : { *(.comment) *(.c6xabi.*) }
}
