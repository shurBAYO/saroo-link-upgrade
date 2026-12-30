# Compilar / Building

Linux, `git`, `python3`, `xxd`, binutils `sh-elf` y / and `sh-elf-gcc` 13.2 (cómo hacerlo / how to build it: `menu/Dockerfile`).

    cd codigo/menu
    make                  # build/ssfirm.bin
    python3 idiomas.py    # build/idiomas/*.bin

`make` baja el código del SAROO de / fetches the SAROO's code from [tpunix/SAROO](https://github.com/tpunix/SAROO).

`menu/` y / and `ss-agent/` salen de / come from [SAROO Link](https://github.com/hudsonbrendon/saroo-link), de / by Hudson Brendon (rev. fa90b8a, 22/12/2026), modificados por / modified by shurBAYO en / in 12/2026.
