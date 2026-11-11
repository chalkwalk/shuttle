# tremolo -- the template

The smallest module: an amplitude LFO effect, two parameters (rate, depth), one C file, MIT.
It is the one [docs/MODULES.md](../../docs/MODULES.md) shows under "The smallest one", kept
here so that it is known to build and to pass the checks every module must pass. Copy this
folder to start a module of your own:

    cp -r modules/tremolo modules/NAME          # rename the file and the name in module_desc
    make work/mod/NAME.MOD                       # the module file for the unit
    make modcheck                                # every module through the checks (or work/host/modcheck NAME)

The rack shelves it (TYPE reaches it after the main list; docs/CURATION.md): it is a template,
not one of the instrument's effects.
