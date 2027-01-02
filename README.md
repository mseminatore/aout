# aout library

[![CMake](https://github.com/mseminatore/aout/actions/workflows/cmake.yml/badge.svg)](https://github.com/mseminatore/aout/actions/workflows/cmake.yml)

A C library for reading, writing, and manipulating Unix a.out object files, along
with a suite of command-line binary utility tools.

## Features

- Read and write a.out format object files
- Manipulate text, data, and BSS segments
- Symbol table management with fast O(1) hash-based lookup
- Relocation entry handling (absolute and PC-relative, 1/2/4-byte fields)
- Linking for 6809, Z80 and 32-bit RISC-V targets, extensible to others
- Archive (`.a`) file creation, listing, extraction, and member deletion
- Debug output and hex dumps
- CLI tools: `dump`, `strip`, `ld`, `ar`

## Building

### Using Make

```bash
make
make test
```

### Using CMake

```bash
mkdir build
cd build
cmake ..
make
ctest
```

## CLI Tools

### `dump` — display object file contents

```
Usage: dump [options] filename

  -h    dump header (default)
  -t    dump text segment (hex)
  -d    dump data segment (hex)
  -r    dump relocation entries
  -s    dump symbol table
  -a    dump all sections
```

### `strip` — remove symbols and/or relocations

```
Usage: strip [options] input [output]

  -r         also strip relocation entries
  -a         strip everything (symbols + relocations)
  -o file    write output to file (default: a.out)
```

With no flags, `strip` removes the symbol table only (standard Unix behavior).

### `ld` — link object files

```
Usage: ld [options] file1.o [file2.o ...] [library.a ...]

  -o outfile    output filename (default: a.out)
  -b addr       base address for text segment (default: 0)
  -d addr       base address for data segment (default: after text)
  -u addr       base address for bss segment (default: after data)
  -e symbol     entry point (default: that of the first file)
  -m mapfile    write the addresses of modules and symbols to a file
```

Links object files left-to-right using `aout_link`. Data follows text and bss follows
data. All files must be for the same target machine, which sets the byte order.

Files made by `ar` are libraries. Only members that define a symbol the program needs
are linked, so unused ones take no space. The order of libraries on the command line
does not matter, except that the first one to define a symbol is used.

The linker defines `BSS_START` and `BSS_END`, the address of the bss segment and of the
first byte after it, if a file needs them and none defines them. Startup code can use
them to clear the segment, as its contents are not in the output file.

The map file lists the address and size of each segment and module, then all symbols by
address, including the local ones in the object files.

The output is an executable: it records its segment addresses, and cannot be linked again.

### `ar` — create and manage static libraries

```
Usage: ar {r|t|x|d}[v] archive [file ...]

  r    add or replace members in archive
  t    list members in archive
  x    extract members from archive
  d    delete members from archive
  v    verbose output (combine with any operation)
```

Examples:

```bash
ar rv libfoo.a foo.o bar.o   # create library (verbose)
ar t  libfoo.a               # list members
ar tv libfoo.a               # list with mode, size, date
ar x  libfoo.a               # extract all members
ar x  libfoo.a foo.o         # extract one member
ar d  libfoo.a bar.o         # delete a member
```

Uses the System V ar format, compatible with `ar(1)` and linkers that
consume `.a` static libraries. Member names can have up to 15 characters.
Archives made by the `ar` that comes with macOS are not supported.

## C API Example

```c
#include "aout.h"

int main(void)
{
    // Create a new object file
    aout_object_file_t *obj = aout_create();

    // Add code to text segment
    aout_add_text(obj, 0x90);  // NOP instruction
    aout_add_text(obj, 0xA9);  // LDA immediate
    aout_add_text(obj, 0x42);  // value

    // Add a public symbol at the start of text
    aout_symbol_t sym = { .type = AOUT_SET_TEXT | AOUT_SET_EXTERN, .value = 0 };
    aout_add_symbol(obj, "main", &sym);

    // Write to file
    aout_write_file_named(obj, "output.o");

    aout_free(obj);
    return 0;
}
```

### Linking

Each object file records its target machine, which determines byte order and
address size. Set it when creating the file:

```c
aout_set_machine(obj, AOUT_MACH_6809);
```

`aout_link()` combines modules into a fully relocated image:

```c
aout_link_options_t options = {0};
options.text_base = 0x1000;     // data follows text, bss follows data
options.entry = "main";

if (aout_link(image, modules, module_count, &options) == AOUT_OK)
{
    // use aout_text_ptr(), aout_get_text_base(), aout_get_entry_point() etc.
}
```

Symbols with `AOUT_SET_EXTERN` are visible to other modules. To add a target,
add an `AOUT_MACH_xxx` value and a row in the `machines` table in `aout.c`. Only
whole 8, 16 and 32-bit fields can be relocated so far, with either an address or
its low or high part, so RISC-V instruction
immediates will need new relocation kinds. See `aout.h` for how relocations and
addends are defined.

See `aout.h` for the full API and `test_aout.c` for comprehensive usage examples.

## Project Structure

- `aout.h`, `aout.c` — C library implementation
- `test_aout.c` — test suite
- `dump/` — `dump` CLI tool
- `strip/` — `strip` CLI tool
- `ld/` — `ld` linker CLI tool
- `ar/` — `ar` librarian CLI tool
- `hash/` — hash table submodule (used for symbol lookup)
- `testy/` — lightweight C test framework submodule
- `ref/` — C++ reference implementation

## License

See LICENSE file for details.
