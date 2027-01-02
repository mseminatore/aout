#ifndef __AOUT_H
#define __AOUT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

// we are not secure CRT compliant at this time
#define _CRT_SECURE_NO_WARNINGS

// byte-level access macros
#ifndef LOBYTE
#	define LOBYTE(val) ((val) & 0xFF)
#endif

#ifndef HIBYTE
#	define HIBYTE(val) (((val) & 0xFF00) >> 8)
#endif

#define HEX_PREFIX "$"

// Return codes
#define AOUT_OK 0
#define AOUT_ERROR -1
#define AOUT_ERROR_FILE -2
#define AOUT_ERROR_MEMORY -3
#define AOUT_ERROR_SYMBOL_NOT_FOUND -4
#define AOUT_ERROR_SYMBOL_MULTIPLY_DEFINED -5
#define AOUT_ERROR_FORMAT -6		// malformed or truncated object file
#define AOUT_ERROR_MACHINE -7		// unknown or mismatched target machine
#define AOUT_ERROR_BAD_RELOCATION -8	// malformed or unsupported relocation
#define AOUT_ERROR_OVERFLOW -9		// relocated value does not fit its field
#define AOUT_ERROR_LAYOUT -10		// segments overlap or exceed the address space

// The low 16 bits of a_magic hold the magic number, the high 16 the machine
#define AOUT_MAGIC 263		// object file
#define AOUT_MAGIC_EXEC 267	// linked program, the header is followed by an aout_bases_t

// Target machines. Stored in object files, so never renumber these.
enum
{
	AOUT_MACH_NONE = 0,		// unspecified, cannot be linked
	AOUT_MACH_6809 = 1,		// big-endian, 16-bit addresses
	AOUT_MACH_Z80 = 2,		// little-endian, 16-bit addresses
	AOUT_MACH_RISCV32 = 3	// little-endian, 32-bit addresses
};

// Invalid symbol index
#define AOUT_INVALID_INDEX ((size_t)-1)

// Define the a.out header
typedef struct aout_header_t
{
	int32_t a_magic;	// magic number
	int32_t a_text;		// text segment size
	int32_t a_data;		// initialized data size
	int32_t a_bss;		// uninitialized data size
	int32_t a_syms;		// symbol table size
	int32_t a_entry;	// entry point
	int32_t a_trsize;	// text relocation size
	int32_t a_drsize;	// data relocation size
} aout_header_t;

// Validate the size of the a.out struct (C89/C90 compatible assertion)
typedef char aout_header_size_check[(sizeof(aout_header_t) == 32) ? 1 : -1];

// Segment addresses, only present in the file of a linked program
typedef struct aout_bases_t
{
	uint32_t text;
	uint32_t data;
	uint32_t bss;
} aout_bases_t;

typedef char aout_bases_size_check[(sizeof(aout_bases_t) == 12) ? 1 : -1];

// Segment types for relocation entries
enum
{
	AOUT_SEG_TEXT,		// code segment
	AOUT_SEG_DATA,		// data segment
	AOUT_SEG_BSS		// uninitialized data segment
};

// Symbol Entity types
enum
{
	AOUT_SET_EXTERN = 1,		// globally visible symbol
	AOUT_SET_TEXT = 2,			// TEXT segment symbol
	AOUT_SET_DATA = 4,			// DATA segment symbol
	AOUT_SET_BSS = 8,			// BSS segment symbol
	AOUT_SET_ABS = 16,			// absolute non-relocatable item. Usually debugging symbol
	AOUT_SET_UNDEFINED = 32		// symbol not defined in this module
};

// Define the RelocationEntry type
//
// The field being relocated holds a signed addend A, in target byte order:
//   absolute:	field = S + A
//   pcrel:		field = S + A - P
// S is the address of the symbol if external, or else the start of this
// module's part of the segment given by index. P is the address of the field
// itself, so a CPU that branches relative to the end of the instruction needs
// an addend of minus the field size (when the field is last).
//
// That is for AOUT_RELOC_VALUE, which must fit in the field. The other kinds
// store part of it: AOUT_RELOC_LOW the low bits, as many as the field has, and
// AOUT_RELOC_HIGH the bits above those. For a large addend to AOUT_RELOC_HIGH,
// refer to a local symbol that includes it.
enum
{
	AOUT_RELOC_VALUE = 0,
	AOUT_RELOC_LOW = 1,
	AOUT_RELOC_HIGH = 2
};

typedef struct aout_relocation_entry_t
{
	uint32_t	address;		// offset within the segment (data or text) of the relocation item
	uint32_t	index : 24,		// if extern is true, index number into the symbol table of this item, otherwise it identifies which segment text/data/bss
				pcrel : 1,		// is the address relative to PC
				length : 2,		// byte size of the entry 0,1,2,3 = 1,2,4,8
				external : 1,	// is the symbol external to this segment
				kind : 4;		// one of AOUT_RELOC_xxx
} aout_relocation_entry_t;

// Validate the size of the relocation entry struct
typedef char aout_relocation_entry_size_check[(sizeof(aout_relocation_entry_t) == 8) ? 1 : -1];

// Define the symbol entity struct
typedef struct aout_symbol_t
{
	uint32_t name_offset;	// offset in the string table of the null-terminated name of the symbol
	uint32_t type;			// one of the Symbol Entity Type (AOUT_SET_xxx) enumerations
	uint32_t value;			// address offset in the current segment
} aout_symbol_t;

// Validate the size of the symbol entity struct
typedef char aout_symbol_size_check[(sizeof(aout_symbol_t) == 12) ? 1 : -1];

// Forward declarations for dynamic array types
typedef struct byte_array_t byte_array_t;
typedef struct reloc_array_t reloc_array_t;
typedef struct symbol_table_t symbol_table_t;
typedef struct addr_name_array_t addr_name_array_t;

// Address-to-name pair for reverse lookup
typedef struct addr_name_pair_t
{
	uint32_t address;
	char *name;
} addr_name_pair_t;

// Define the object file structure
typedef struct aout_object_file_t
{
	aout_header_t header;
	char *filename;
	
	byte_array_t *text_segment;
	byte_array_t *data_segment;
	
	reloc_array_t *text_relocs;
	reloc_array_t *data_relocs;
	
	symbol_table_t *symbol_table;
	void *symbol_lookup;		// HashTable* - maps symbol name to index
	
	addr_name_array_t *code_symbol_rlookup;
	addr_name_array_t *data_symbol_rlookup;
	addr_name_array_t *bss_symbol_rlookup;
	
	byte_array_t *string_table;
	
	uint32_t text_base;
	uint32_t data_base;
	uint32_t bss_base;
} aout_object_file_t;

// Dynamic array structures
struct byte_array_t
{
	uint8_t *data;
	size_t size;
	size_t capacity;
};

struct reloc_array_t
{
	aout_relocation_entry_t *data;
	size_t size;
	size_t capacity;
};

// Symbol table entry (name + symbol entity)
typedef struct symbol_entry_t
{
	char *name;
	aout_symbol_t symbol;
} symbol_entry_t;

struct symbol_table_t
{
	symbol_entry_t *data;
	size_t size;
	size_t capacity;
};

struct addr_name_array_t
{
	addr_name_pair_t *data;
	size_t size;
	size_t capacity;
};

// === Object File API ===

// Create and destroy object file
aout_object_file_t* aout_create(void);
void aout_free(aout_object_file_t *obj);
void aout_clear(aout_object_file_t *obj);

// Validation
int aout_is_valid(const aout_object_file_t *obj);
int aout_is_executable(const aout_object_file_t *obj);	// is it a linked program?

// Target machine, one of AOUT_MACH_xxx
void aout_set_machine(aout_object_file_t *obj, int machine);
int aout_get_machine(const aout_object_file_t *obj);

// File I/O
int aout_write_file(aout_object_file_t *obj, FILE *fptr);
int aout_write_file_named(aout_object_file_t *obj, const char *name);
int aout_read_file(aout_object_file_t *obj, FILE *fptr);
int aout_read_file_named(aout_object_file_t *obj, const char *name);
int aout_read_memory(aout_object_file_t *obj, const uint8_t *data, size_t size);

// Stripping options
void aout_strip_symbols(aout_object_file_t *obj);
void aout_strip_relocations(aout_object_file_t *obj);

// Code/data segments
uint32_t aout_add_text(aout_object_file_t *obj, uint8_t item);
uint32_t aout_add_data(aout_object_file_t *obj, uint8_t item);
uint32_t aout_alloc_bss(aout_object_file_t *obj, size_t size);

uint32_t aout_get_text_size(const aout_object_file_t *obj);
uint32_t aout_get_data_size(const aout_object_file_t *obj);
uint32_t aout_get_bss_size(const aout_object_file_t *obj);
uint32_t aout_get_entry_point(const aout_object_file_t *obj);

void aout_set_text_base(aout_object_file_t *obj, uint32_t base);
void aout_set_data_base(aout_object_file_t *obj, uint32_t base);
void aout_set_bss_base(aout_object_file_t *obj, uint32_t base);
void aout_update_bss_symbols(aout_object_file_t *obj);

uint32_t aout_get_text_base(const aout_object_file_t *obj);
uint32_t aout_get_data_base(const aout_object_file_t *obj);
uint32_t aout_get_bss_base(const aout_object_file_t *obj);

uint8_t* aout_text_ptr(aout_object_file_t *obj);
uint8_t* aout_data_ptr(aout_object_file_t *obj);

void aout_set_entry_point(aout_object_file_t *obj, uint32_t val);

// Symbols
void aout_add_symbol(aout_object_file_t *obj, const char *name, aout_symbol_t *sym);
uint32_t aout_add_string(aout_object_file_t *obj, const char *name);
size_t aout_index_of_symbol(aout_object_file_t *obj, const char *name);
aout_symbol_t aout_symbol_at(aout_object_file_t *obj, size_t index);
int aout_find_symbol(aout_object_file_t *obj, const char *name, aout_symbol_t *sym);
int aout_find_code_symbol_by_addr(aout_object_file_t *obj, uint32_t addr, char **name);
int aout_find_data_symbol_by_addr(aout_object_file_t *obj, uint32_t addr, char **name);
int aout_find_nearest_code_symbol_to_addr(aout_object_file_t *obj, uint32_t addr, char **name, uint32_t *sym_addr);

// Relocations
void aout_add_text_relocation(aout_object_file_t *obj, aout_relocation_entry_t *r);
void aout_add_data_relocation(aout_object_file_t *obj, aout_relocation_entry_t *r);

uint32_t aout_get_text_reloc_size(const aout_object_file_t *obj);
uint32_t aout_get_data_reloc_size(const aout_object_file_t *obj);

// === Linking ===

typedef struct aout_link_options_t
{
	uint32_t text_base;		// address of the text segment
	uint32_t data_base;		// used if has_data_base, else data follows text
	uint32_t bss_base;		// used if has_bss_base, else bss follows data
	int has_data_base;
	int has_bss_base;
	const char *entry;		// entry symbol, or NULL for the first module's entry point
} aout_link_options_t;

// Link modules, in order, into out as a fully relocated image. The modules are
// not changed and out must not be one of them. All symbol and relocation errors
// are reported to stderr; the first error code is returned and out is cleared.
//
// If modules refer to BSS_START or BSS_END and none defines them, they are the
// address of the bss segment and of the first byte after it.
//
// Modules must be object files, not already linked programs.
//
// On success out is an executable with its segment bases set, an absolute entry point, and the
// global symbols, with values relative to the segment bases. options may be NULL.
int aout_link(aout_object_file_t *out, aout_object_file_t **modules, size_t module_count,
	const aout_link_options_t *options);

// Write a map: the addresses of the segments, of each module and of all symbols.
// Use the result of aout_link() and the same modules, in the same order.
int aout_write_map(const aout_object_file_t *image, aout_object_file_t **modules, size_t module_count, FILE *f);

// A growable list of object files, which owns them
typedef struct aout_object_list_t
{
	aout_object_file_t **data;
	size_t size;
	size_t capacity;
} aout_object_list_t;

// What to link: modules are always included, library members only if needed.
// Initialize to zero.
typedef struct aout_link_set_t
{
	aout_object_list_t modules;
	aout_object_list_t library;
} aout_link_set_t;

// Add an object file to the modules, or the members of an ar archive to the library
int aout_link_set_add_file(aout_link_set_t *set, const char *name);

// Move library members that define a symbol needed by entry (may be NULL) or by
// the modules, including those just moved, to the end of the modules. If several
// members define a symbol the first is used. Symbols that are still undefined are
// left for aout_link() to report.
int aout_link_set_resolve(aout_link_set_t *set, const char *entry);

void aout_link_set_free(aout_link_set_t *set);

// Debug output
void aout_dump_header(aout_object_file_t *obj, FILE *f);
void aout_dump_text(aout_object_file_t *obj, FILE *f);
void aout_dump_data(aout_object_file_t *obj, FILE *f);
void aout_dump_text_relocs(aout_object_file_t *obj, FILE *f);
void aout_dump_data_relocs(aout_object_file_t *obj, FILE *f);
void aout_dump_symbols(aout_object_file_t *obj, FILE *f);

// Helper functions
void aout_hex_dump_group(FILE *f, uint8_t *buf);
void aout_hex_dump_line(FILE *f, uint32_t offset, uint8_t *buf);
void aout_hex_dump_segment(FILE *f, uint8_t *seg, size_t size);

#ifdef __cplusplus
}
#endif

#endif // __AOUT_H
