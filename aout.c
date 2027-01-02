#include "aout.h"
#include "hash/hash.h"
#include <assert.h>
#include <string.h>
#include <ctype.h>

// === Dynamic Array Implementations ===

// Byte array functions
static byte_array_t* byte_array_create(void)
{
	byte_array_t *arr = (byte_array_t*)malloc(sizeof(byte_array_t));
	if (!arr) return NULL;
	
	arr->data = NULL;
	arr->size = 0;
	arr->capacity = 0;
	return arr;
}

static void byte_array_free(byte_array_t *arr)
{
	if (!arr) return;
	free(arr->data);
	free(arr);
}

static int byte_array_push(byte_array_t *arr, uint8_t item)
{
	if (arr->size >= arr->capacity)
	{
		size_t new_capacity = arr->capacity == 0 ? 16 : arr->capacity * 2;
		uint8_t *new_data = (uint8_t*)realloc(arr->data, new_capacity);
		if (!new_data) return AOUT_ERROR_MEMORY;
		
		arr->data = new_data;
		arr->capacity = new_capacity;
	}
	
	arr->data[arr->size++] = item;
	return AOUT_OK;
}

static void byte_array_clear(byte_array_t *arr)
{
	arr->size = 0;
}

static void byte_array_insert_range(byte_array_t *arr, const uint8_t *items, size_t count)
{
	size_t i;
	for (i = 0; i < count; i++)
		byte_array_push(arr, items[i]);
}

// Relocation array functions
static reloc_array_t* reloc_array_create(void)
{
	reloc_array_t *arr = (reloc_array_t*)malloc(sizeof(reloc_array_t));
	if (!arr) return NULL;
	
	arr->data = NULL;
	arr->size = 0;
	arr->capacity = 0;
	return arr;
}

static void reloc_array_free(reloc_array_t *arr)
{
	if (!arr) return;
	free(arr->data);
	free(arr);
}

static int reloc_array_push(reloc_array_t *arr, const aout_relocation_entry_t *item)
{
	if (arr->size >= arr->capacity)
	{
		size_t new_capacity = arr->capacity == 0 ? 8 : arr->capacity * 2;
		aout_relocation_entry_t *new_data = (aout_relocation_entry_t*)realloc(
			arr->data, new_capacity * sizeof(aout_relocation_entry_t));
		if (!new_data) return AOUT_ERROR_MEMORY;
		
		arr->data = new_data;
		arr->capacity = new_capacity;
	}
	
	arr->data[arr->size++] = *item;
	return AOUT_OK;
}

static void reloc_array_clear(reloc_array_t *arr)
{
	arr->size = 0;
}

// Symbol table functions
static symbol_table_t* symbol_table_create(void)
{
	symbol_table_t *tbl = (symbol_table_t*)malloc(sizeof(symbol_table_t));
	if (!tbl) return NULL;
	
	tbl->data = NULL;
	tbl->size = 0;
	tbl->capacity = 0;
	return tbl;
}

static void symbol_table_free(symbol_table_t *tbl)
{
	size_t i;
	if (!tbl) return;
	
	for (i = 0; i < tbl->size; i++)
		free(tbl->data[i].name);
	
	free(tbl->data);
	free(tbl);
}

static int symbol_table_push(symbol_table_t *tbl, const char *name, const aout_symbol_t *sym)
{
	if (tbl->size >= tbl->capacity)
	{
		size_t new_capacity = tbl->capacity == 0 ? 16 : tbl->capacity * 2;
		symbol_entry_t *new_data = (symbol_entry_t*)realloc(
			tbl->data, new_capacity * sizeof(symbol_entry_t));
		if (!new_data) return AOUT_ERROR_MEMORY;
		
		tbl->data = new_data;
		tbl->capacity = new_capacity;
	}
	
	tbl->data[tbl->size].name = strdup(name);
	if (!tbl->data[tbl->size].name) return AOUT_ERROR_MEMORY;
	
	tbl->data[tbl->size].symbol = *sym;
	tbl->size++;
	return AOUT_OK;
}

static void symbol_table_clear(symbol_table_t *tbl)
{
	size_t i;
	for (i = 0; i < tbl->size; i++)
		free(tbl->data[i].name);
	tbl->size = 0;
}

// Address-name array functions
static addr_name_array_t* addr_name_array_create(void)
{
	addr_name_array_t *arr = (addr_name_array_t*)malloc(sizeof(addr_name_array_t));
	if (!arr) return NULL;
	
	arr->data = NULL;
	arr->size = 0;
	arr->capacity = 0;
	return arr;
}

static void addr_name_array_free(addr_name_array_t *arr)
{
	if (!arr) return;
	free(arr->data);
	free(arr);
}

static int addr_name_pair_compare(const void *a, const void *b)
{
	const addr_name_pair_t *pa = (const addr_name_pair_t*)a;
	const addr_name_pair_t *pb = (const addr_name_pair_t*)b;
	
	if (pa->address < pb->address) return -1;
	if (pa->address > pb->address) return 1;
	return 0;
}

static int addr_name_array_insert(addr_name_array_t *arr, uint32_t address, const char *name)
{
	if (arr->size >= arr->capacity)
	{
		size_t new_capacity = arr->capacity == 0 ? 8 : arr->capacity * 2;
		addr_name_pair_t *new_data = (addr_name_pair_t*)realloc(
			arr->data, new_capacity * sizeof(addr_name_pair_t));
		if (!new_data) return AOUT_ERROR_MEMORY;
		
		arr->data = new_data;
		arr->capacity = new_capacity;
	}
	
	arr->data[arr->size].address = address;
	arr->data[arr->size].name = (char*)name;
	arr->size++;
	
	// Keep sorted
	qsort(arr->data, arr->size, sizeof(addr_name_pair_t), addr_name_pair_compare);
	return AOUT_OK;
}

static int addr_name_array_find(addr_name_array_t *arr, uint32_t address, char **name)
{
	addr_name_pair_t key;
	addr_name_pair_t *result;
	
	key.address = address;
	result = (addr_name_pair_t*)bsearch(&key, arr->data, arr->size, 
		sizeof(addr_name_pair_t), addr_name_pair_compare);
	
	if (result)
	{
		*name = result->name;
		return 1;
	}
	
	return 0;
}

static int addr_name_array_find_nearest(addr_name_array_t *arr, uint32_t address, 
	char **name, uint32_t *sym_addr)
{
	size_t i;
	if (arr->size == 0) return 0;
	
	// Find the first entry >= address
	for (i = 0; i < arr->size; i++)
	{
		if (arr->data[i].address >= address)
		{
			// If exact match or first entry, use it
			if (arr->data[i].address == address || i == 0)
			{
				*name = arr->data[i].name;
				*sym_addr = (uint32_t)arr->data[i].address;
				return 1;
			}
			// Otherwise use previous entry
			*name = arr->data[i-1].name;
			*sym_addr = (uint32_t)arr->data[i-1].address;
			return 1;
		}
	}
	
	// All entries are < address, use last one
	*name = arr->data[arr->size-1].name;
	*sym_addr = (uint32_t)arr->data[arr->size-1].address;
	return 1;
}

static void addr_name_array_clear(addr_name_array_t *arr)
{
	arr->size = 0;
}

// === Hash table helper functions ===

static int string_compare(ht_key_t a, ht_key_t b)
{
	return strcmp((const char*)a, (const char*)b) == 0;
}

// === Object File Implementation ===

aout_object_file_t* aout_create(void)
{
	aout_object_file_t *obj = (aout_object_file_t*)malloc(sizeof(aout_object_file_t));
	if (!obj) return NULL;
	
	memset(&obj->header, 0, sizeof(obj->header));
	obj->header.a_magic = AOUT_MAGIC;
	
	obj->filename = NULL;
	
	obj->text_segment = byte_array_create();
	obj->data_segment = byte_array_create();
	obj->text_relocs = reloc_array_create();
	obj->data_relocs = reloc_array_create();
	obj->symbol_table = symbol_table_create();
	obj->string_table = byte_array_create();
	
	obj->code_symbol_rlookup = addr_name_array_create();
	obj->data_symbol_rlookup = addr_name_array_create();
	obj->bss_symbol_rlookup = addr_name_array_create();
	
	obj->symbol_lookup = ht_create();
	ht_set_hash_func((HashTable*)obj->symbol_lookup, HT_HASH_STRING);
	ht_set_compare_func((HashTable*)obj->symbol_lookup, string_compare);
	
	obj->text_base = 0;
	obj->data_base = 0;
	obj->bss_base = 0;
	
	return obj;
}

void aout_free(aout_object_file_t *obj)
{
	if (!obj) return;
	
	free(obj->filename);
	byte_array_free(obj->text_segment);
	byte_array_free(obj->data_segment);
	reloc_array_free(obj->text_relocs);
	reloc_array_free(obj->data_relocs);
	symbol_table_free(obj->symbol_table);
	byte_array_free(obj->string_table);
	
	addr_name_array_free(obj->code_symbol_rlookup);
	addr_name_array_free(obj->data_symbol_rlookup);
	addr_name_array_free(obj->bss_symbol_rlookup);
	
	ht_free((HashTable*)obj->symbol_lookup);
	
	free(obj);
}

void aout_clear(aout_object_file_t *obj)
{
	if (!obj) return;
	
	memset(&obj->header, 0, sizeof(obj->header));
	obj->header.a_magic = AOUT_MAGIC;
	
	byte_array_clear(obj->text_segment);
	byte_array_clear(obj->data_segment);
	reloc_array_clear(obj->text_relocs);
	reloc_array_clear(obj->data_relocs);
	symbol_table_clear(obj->symbol_table);
	byte_array_clear(obj->string_table);
	
	addr_name_array_clear(obj->code_symbol_rlookup);
	addr_name_array_clear(obj->data_symbol_rlookup);
	addr_name_array_clear(obj->bss_symbol_rlookup);
	
	/* Clear symbol lookup by recreating it */
	ht_free((HashTable*)obj->symbol_lookup);
	obj->symbol_lookup = ht_create();
	ht_set_hash_func((HashTable*)obj->symbol_lookup, HT_HASH_STRING);
	ht_set_compare_func((HashTable*)obj->symbol_lookup, string_compare);
	
	obj->text_base = 0;
	obj->data_base = 0;
	obj->bss_base = 0;
}

static int is_known_magic(int32_t a_magic)
{
	return (a_magic & 0xFFFF) == AOUT_MAGIC || (a_magic & 0xFFFF) == AOUT_MAGIC_EXEC;
}

int aout_is_valid(const aout_object_file_t *obj)
{
	return obj && is_known_magic(obj->header.a_magic) && obj->text_segment->size > 0;
}

int aout_is_executable(const aout_object_file_t *obj)
{
	return (obj->header.a_magic & 0xFFFF) == AOUT_MAGIC_EXEC;
}

void aout_set_machine(aout_object_file_t *obj, int machine)
{
	obj->header.a_magic = (obj->header.a_magic & 0xFFFF) | (machine << 16);
}

int aout_get_machine(const aout_object_file_t *obj)
{
	return (obj->header.a_magic >> 16) & 0xFFFF;
}

// === Segment operations ===

uint32_t aout_add_text(aout_object_file_t *obj, uint8_t item)
{
	uint32_t addr = obj->text_segment->size;
	byte_array_push(obj->text_segment, item);
	return addr;
}

uint32_t aout_add_data(aout_object_file_t *obj, uint8_t item)
{
	uint32_t addr = obj->data_segment->size;
	byte_array_push(obj->data_segment, item);
	return addr;
}

uint32_t aout_alloc_bss(aout_object_file_t *obj, size_t size)
{
	uint32_t addr = obj->header.a_bss;
	obj->header.a_bss += size;
	return addr;
}

uint32_t aout_get_text_size(const aout_object_file_t *obj)
{
	return obj->text_segment->size;
}

uint32_t aout_get_data_size(const aout_object_file_t *obj)
{
	return obj->data_segment->size;
}

uint32_t aout_get_bss_size(const aout_object_file_t *obj)
{
	return obj->header.a_bss;
}

uint32_t aout_get_entry_point(const aout_object_file_t *obj)
{
	return obj->header.a_entry;
}

void aout_set_text_base(aout_object_file_t *obj, uint32_t base)
{
	obj->text_base = base;
}

void aout_set_data_base(aout_object_file_t *obj, uint32_t base)
{
	obj->data_base = base;
}

void aout_set_bss_base(aout_object_file_t *obj, uint32_t base)
{
	obj->bss_base = base;
}

uint32_t aout_get_text_base(const aout_object_file_t *obj)
{
	return obj->text_base;
}

uint32_t aout_get_data_base(const aout_object_file_t *obj)
{
	return obj->data_base;
}

uint32_t aout_get_bss_base(const aout_object_file_t *obj)
{
	return obj->bss_base;
}

uint8_t* aout_text_ptr(aout_object_file_t *obj)
{
	return obj->text_segment->data;
}

uint8_t* aout_data_ptr(aout_object_file_t *obj)
{
	return obj->data_segment->data;
}

void aout_set_entry_point(aout_object_file_t *obj, uint32_t val)
{
	obj->header.a_entry = val;
}

// === Symbol operations ===

uint32_t aout_add_string(aout_object_file_t *obj, const char *name)
{
	uint32_t offset = obj->string_table->size;
	size_t len = strlen(name);
	size_t i;
	
	for (i = 0; i < len; i++)
		byte_array_push(obj->string_table, (uint8_t)name[i]);
	
	// null terminator
	byte_array_push(obj->string_table, 0);
	
	return offset;
}

void aout_add_symbol(aout_object_file_t *obj, const char *name, aout_symbol_t *sym)
{
	size_t *index_ptr;
	size_t index;
	
	// Check if symbol already exists
	index_ptr = (size_t*)ht_find((HashTable*)obj->symbol_lookup, name);
	
	if (index_ptr)
	{
		// Symbol exists - update it (for EXTERN resolution)
		index = *index_ptr;
		obj->symbol_table->data[index].symbol.type = sym->type;
		obj->symbol_table->data[index].symbol.value = sym->value;
		return;
	}
	
	// Add new symbol
	sym->name_offset = aout_add_string(obj, name);
	index = obj->symbol_table->size;
	
	symbol_table_push(obj->symbol_table, name, sym);
	
	// Add to lookup hash table
	index_ptr = (size_t*)malloc(sizeof(size_t));
	*index_ptr = index;
	ht_insert((HashTable*)obj->symbol_lookup, obj->symbol_table->data[index].name, index_ptr);
	
	// Add to reverse lookup
	if (sym->type & AOUT_SET_TEXT)
		addr_name_array_insert(obj->code_symbol_rlookup, sym->value, obj->symbol_table->data[index].name);
	else if (sym->type & AOUT_SET_DATA)
		addr_name_array_insert(obj->data_symbol_rlookup, sym->value, obj->symbol_table->data[index].name);
	else if (sym->type & AOUT_SET_BSS)
		addr_name_array_insert(obj->bss_symbol_rlookup, sym->value, obj->symbol_table->data[index].name);
}

size_t aout_index_of_symbol(aout_object_file_t *obj, const char *name)
{
	size_t *index_ptr = (size_t*)ht_find((HashTable*)obj->symbol_lookup, name);
	return index_ptr ? *index_ptr : AOUT_INVALID_INDEX;
}

aout_symbol_t aout_symbol_at(aout_object_file_t *obj, size_t index)
{
	return obj->symbol_table->data[index].symbol;
}

int aout_find_symbol(aout_object_file_t *obj, const char *name, aout_symbol_t *sym)
{
	size_t index = aout_index_of_symbol(obj, name);
	if (index != AOUT_INVALID_INDEX)
	{
		*sym = aout_symbol_at(obj, index);
		return 1;
	}
	return 0;
}

int aout_find_code_symbol_by_addr(aout_object_file_t *obj, uint32_t addr, char **name)
{
	*name = "<none>";
	return addr_name_array_find(obj->code_symbol_rlookup, addr, name);
}

int aout_find_data_symbol_by_addr(aout_object_file_t *obj, uint32_t addr, char **name)
{
	*name = "<none>";
	
	if (addr_name_array_find(obj->data_symbol_rlookup, addr, name))
		return 1;
	
	if (addr_name_array_find(obj->bss_symbol_rlookup, addr, name))
		return 1;
	
	return 0;
}

int aout_find_nearest_code_symbol_to_addr(aout_object_file_t *obj, uint32_t addr, 
	char **name, uint32_t *sym_addr)
{
	return addr_name_array_find_nearest(obj->code_symbol_rlookup, addr, name, sym_addr);
}

void aout_update_bss_symbols(aout_object_file_t *obj)
{
	size_t i;
	for (i = 0; i < obj->symbol_table->size; i++)
	{
		if (obj->symbol_table->data[i].symbol.type & AOUT_SET_BSS)
			obj->symbol_table->data[i].symbol.value += aout_get_bss_base(obj);
	}
}

// === Relocation operations ===

void aout_add_text_relocation(aout_object_file_t *obj, aout_relocation_entry_t *r)
{
	reloc_array_push(obj->text_relocs, r);
}

void aout_add_data_relocation(aout_object_file_t *obj, aout_relocation_entry_t *r)
{
	reloc_array_push(obj->data_relocs, r);
}

uint32_t aout_get_text_reloc_size(const aout_object_file_t *obj)
{
	return obj->header.a_trsize;
}

uint32_t aout_get_data_reloc_size(const aout_object_file_t *obj)
{
	return obj->header.a_drsize;
}

void aout_strip_symbols(aout_object_file_t *obj)
{
	symbol_table_clear(obj->symbol_table);
	byte_array_clear(obj->string_table);
}

void aout_strip_relocations(aout_object_file_t *obj)
{
	reloc_array_clear(obj->text_relocs);
	reloc_array_clear(obj->data_relocs);
}

// === Linking ===

typedef struct machine_info_t
{
	int machine;
	int big_endian;
	int address_bits;
} machine_info_t;

static const machine_info_t machines[] =
{
	{ AOUT_MACH_6809,		1, 16 },
	{ AOUT_MACH_Z80,		0, 16 },
	{ AOUT_MACH_RISCV32,	0, 32 },
};

static const machine_info_t* find_machine(int machine)
{
	size_t i;
	for (i = 0; i < sizeof(machines) / sizeof(machines[0]); i++)
	{
		if (machines[i].machine == machine)
			return &machines[i];
	}
	return NULL;
}

// Where a module's segments start within the output segments
typedef struct module_layout_t
{
	uint32_t text;
	uint32_t data;
	uint32_t bss;
} module_layout_t;

typedef struct link_state_t
{
	aout_object_file_t *out;
	aout_object_file_t **modules;
	module_layout_t *layout;
	const machine_info_t *machine;
	int result;		// first error, or AOUT_OK
} link_state_t;

static const char* module_name(const link_state_t *ls, size_t m)
{
	return ls->modules[m]->filename ? ls->modules[m]->filename : "<unnamed>";
}

static void link_error(link_state_t *ls, int code)
{
	if (ls->result == AOUT_OK)
		ls->result = code;
}

// Sign extend the low bits of v
static int64_t sign_extend(uint64_t v, int bits)
{
	uint64_t sign = (uint64_t)1 << (bits - 1);
	v &= (sign << 1) - 1;
	return (int64_t)(v ^ sign) - (int64_t)sign;
}

static uint32_t read_field(const uint8_t *p, int size, int big_endian)
{
	uint32_t v = 0;
	int i;
	for (i = 0; i < size; i++)
		v = (v << 8) | p[big_endian ? i : size - 1 - i];
	return v;
}

static void write_field(uint8_t *p, int size, int big_endian, uint32_t v)
{
	int i;
	for (i = 0; i < size; i++)
	{
		p[big_endian ? size - 1 - i : i] = (uint8_t)v;
		v >>= 8;
	}
}

// Address of an output symbol, whose value is relative to its segment
static uint32_t output_address(const aout_object_file_t *out, const aout_symbol_t *sym)
{
	if (sym->type & AOUT_SET_TEXT) return out->text_base + sym->value;
	if (sym->type & AOUT_SET_DATA) return out->data_base + sym->value;
	if (sym->type & AOUT_SET_BSS) return out->bss_base + sym->value;
	return sym->value;
}

// Convert a module's defined symbol to an output symbol
static aout_symbol_t to_output_symbol(const link_state_t *ls, size_t m, aout_symbol_t sym)
{
	if (sym.type & AOUT_SET_TEXT) sym.value += ls->layout[m].text;
	else if (sym.type & AOUT_SET_DATA) sym.value += ls->layout[m].data;
	else if (sym.type & AOUT_SET_BSS) sym.value += ls->layout[m].bss;
	return sym;
}

// Merge segment contents, recording where each module's parts go
static int merge_segments(link_state_t *ls, size_t module_count)
{
	aout_object_file_t *out = ls->out;
	size_t m;

	for (m = 0; m < module_count; m++)
	{
		const aout_object_file_t *mod = ls->modules[m];
		ls->layout[m].text = out->text_segment->size;
		ls->layout[m].data = out->data_segment->size;
		ls->layout[m].bss = out->header.a_bss;

		byte_array_insert_range(out->text_segment, mod->text_segment->data, mod->text_segment->size);
		byte_array_insert_range(out->data_segment, mod->data_segment->data, mod->data_segment->size);

		if (out->text_segment->size != ls->layout[m].text + mod->text_segment->size ||
			out->data_segment->size != ls->layout[m].data + mod->data_segment->size)
			return AOUT_ERROR_MEMORY;

		if (mod->header.a_bss < 0 || mod->header.a_bss > INT32_MAX - out->header.a_bss)
			return AOUT_ERROR_LAYOUT;
		out->header.a_bss += mod->header.a_bss;
	}
	return AOUT_OK;
}

// Assign segment addresses and check that they fit without overlapping
static int place_segments(link_state_t *ls, const aout_link_options_t *options)
{
	static const char *names[] = { "text", "data", "bss" };
	aout_object_file_t *out = ls->out;
	uint64_t limit = (uint64_t)1 << ls->machine->address_bits;
	uint64_t start[3], end[3];
	int i, j;

	start[0] = options->text_base;
	end[0] = start[0] + out->text_segment->size;
	start[1] = options->has_data_base ? options->data_base : end[0];
	end[1] = start[1] + out->data_segment->size;
	start[2] = options->has_bss_base ? options->bss_base : end[1];
	end[2] = start[2] + (uint32_t)out->header.a_bss;

	for (i = 0; i < 3; i++)
	{
		if (end[i] > limit)
		{
			fprintf(stderr, "Error: %s segment does not fit in the address space!\n", names[i]);
			return AOUT_ERROR_LAYOUT;
		}
		for (j = 0; j < i; j++)
		{
			if (start[i] < end[i] && start[j] < end[j] && start[i] < end[j] && start[j] < end[i])
			{
				fprintf(stderr, "Error: %s and %s segments overlap!\n", names[j], names[i]);
				return AOUT_ERROR_LAYOUT;
			}
		}
	}

	out->text_base = (uint32_t)start[0];
	out->data_base = (uint32_t)start[1];
	out->bss_base = (uint32_t)start[2];
	return AOUT_OK;
}

// Collect the global definitions of all modules
static void merge_globals(link_state_t *ls, size_t module_count)
{
	size_t m, i;

	for (m = 0; m < module_count; m++)
	{
		const symbol_table_t *tbl = ls->modules[m]->symbol_table;
		for (i = 0; i < tbl->size; i++)
		{
			aout_symbol_t sym = tbl->data[i].symbol;
			if (!(sym.type & AOUT_SET_EXTERN) || (sym.type & AOUT_SET_UNDEFINED))
				continue;

			if (aout_index_of_symbol(ls->out, tbl->data[i].name) != AOUT_INVALID_INDEX)
			{
				fprintf(stderr, "Error: %s: symbol '%s' multiply defined!\n",
					module_name(ls, m), tbl->data[i].name);
				link_error(ls, AOUT_ERROR_SYMBOL_MULTIPLY_DEFINED);
				continue;
			}

			sym = to_output_symbol(ls, m, sym);
			aout_add_symbol(ls->out, tbl->data[i].name, &sym);
		}
	}
}

// Define the symbols that the linker provides, if a module needs them and
// none defines them
static void add_linker_symbols(link_state_t *ls, size_t module_count)
{
	static const char *names[] = { "BSS_START", "BSS_END" };
	size_t i, m;

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
	{
		aout_symbol_t sym;
		int needed = 0;

		if (aout_index_of_symbol(ls->out, names[i]) != AOUT_INVALID_INDEX)
			continue;

		for (m = 0; m < module_count && !needed; m++)
			needed = aout_find_symbol(ls->modules[m], names[i], &sym) && (sym.type & AOUT_SET_UNDEFINED);
		if (!needed)
			continue;

		memset(&sym, 0, sizeof(sym));
		sym.type = AOUT_SET_BSS | AOUT_SET_EXTERN;
		sym.value = i == 0 ? 0 : (uint32_t)ls->out->header.a_bss;
		aout_add_symbol(ls->out, names[i], &sym);
	}
}

// Find the address a relocation refers to, without its addend
static int relocation_target(link_state_t *ls, size_t m, const aout_relocation_entry_t *r, uint32_t *address)
{
	const symbol_table_t *tbl = ls->modules[m]->symbol_table;
	aout_symbol_t sym;

	if (!r->external)
	{
		switch (r->index)
		{
		case AOUT_SEG_TEXT:	*address = ls->out->text_base + ls->layout[m].text; return AOUT_OK;
		case AOUT_SEG_DATA:	*address = ls->out->data_base + ls->layout[m].data; return AOUT_OK;
		case AOUT_SEG_BSS:	*address = ls->out->bss_base + ls->layout[m].bss; return AOUT_OK;
		}
		return AOUT_ERROR_BAD_RELOCATION;
	}

	if (r->index >= tbl->size)
		return AOUT_ERROR_BAD_RELOCATION;

	sym = tbl->data[r->index].symbol;
	if (!(sym.type & AOUT_SET_UNDEFINED))
		sym = to_output_symbol(ls, m, sym);
	else if (!aout_find_symbol(ls->out, tbl->data[r->index].name, &sym))
	{
		fprintf(stderr, "Error: %s: symbol '%s' not found!\n", module_name(ls, m), tbl->data[r->index].name);
		return AOUT_ERROR_SYMBOL_NOT_FOUND;
	}

	*address = output_address(ls->out, &sym);
	return AOUT_OK;
}

// Relocate one module's part of an output segment
static void relocate_segment(link_state_t *ls, size_t m, const char *segment, const reloc_array_t *relocs,
	size_t module_size, uint8_t *bytes, uint32_t base)
{
	int address_bits = ls->machine->address_bits;
	int big_endian = ls->machine->big_endian;
	size_t i;

	for (i = 0; i < relocs->size; i++)
	{
		const aout_relocation_entry_t *r = &relocs->data[i];
		int size = 1 << r->length;
		int bits = size * 8;
		uint32_t target = 0;
		int64_t value;
		int err;

		if (size > 4 || r->kind > AOUT_RELOC_HIGH || (r->kind == AOUT_RELOC_HIGH && bits >= address_bits) ||
			r->address > module_size || module_size - r->address < (size_t)size)
			err = AOUT_ERROR_BAD_RELOCATION;
		else
			err = relocation_target(ls, m, r, &target);

		if (err != AOUT_OK)
		{
			if (err == AOUT_ERROR_BAD_RELOCATION)
				fprintf(stderr, "Error: %s: bad relocation at %s+" HEX_PREFIX "%X!\n",
					module_name(ls, m), segment, (unsigned)r->address);
			link_error(ls, err);
			continue;
		}

		value = (int64_t)target + sign_extend(read_field(bytes + r->address, size, big_endian), bits);
		if (r->pcrel)
			value -= (int64_t)base + r->address;

		// Addresses wrap, so only a field narrower than an address can overflow
		value = sign_extend((uint64_t)value, address_bits);
		if (r->kind == AOUT_RELOC_HIGH)
			value = (int64_t)(((uint64_t)value & (((uint64_t)1 << address_bits) - 1)) >> bits);
		else if (r->kind == AOUT_RELOC_VALUE && bits < address_bits)
		{
			int64_t min = -((int64_t)1 << (bits - 1));
			int64_t max = ((int64_t)1 << (r->pcrel ? bits - 1 : bits)) - 1;
			if (value < min || value > max)
			{
				fprintf(stderr, "Error: %s: value out of range for %d-bit field at %s+" HEX_PREFIX "%X!\n",
					module_name(ls, m), bits, segment, (unsigned)r->address);
				link_error(ls, AOUT_ERROR_OVERFLOW);
				continue;
			}
		}
		else if (!r->pcrel)
			value &= ((int64_t)1 << address_bits) - 1;

		write_field(bytes + r->address, size, big_endian, (uint32_t)value);
	}
}

static int set_link_entry(link_state_t *ls, const char *entry)
{
	uint32_t address;

	if (entry)
	{
		aout_symbol_t sym;
		if (!aout_find_symbol(ls->out, entry, &sym))
		{
			fprintf(stderr, "Error: entry symbol '%s' not found!\n", entry);
			return AOUT_ERROR_SYMBOL_NOT_FOUND;
		}
		address = output_address(ls->out, &sym);
	}
	else
		address = ls->out->text_base + ls->modules[0]->header.a_entry;

	aout_set_entry_point(ls->out, address);
	return AOUT_OK;
}

int aout_link(aout_object_file_t *out, aout_object_file_t **modules, size_t module_count,
	const aout_link_options_t *options)
{
	static const aout_link_options_t defaults;
	link_state_t ls;
	size_t m;

	if (!options) options = &defaults;
	if (!out || !modules || module_count == 0) return AOUT_ERROR;

	for (m = 0; m < module_count; m++)
		if (modules[m] == out) return AOUT_ERROR;

	aout_clear(out);
	ls.out = out;
	ls.modules = modules;
	ls.result = AOUT_OK;

	ls.machine = find_machine(aout_get_machine(modules[0]));
	for (m = 0; m < module_count; m++)
	{
		if (!ls.machine || aout_get_machine(modules[m]) != ls.machine->machine)
		{
			fprintf(stderr, "Error: %s: unknown or mismatched target machine!\n", module_name(&ls, m));
			return AOUT_ERROR_MACHINE;
		}
		if (aout_is_executable(modules[m]))
		{
			fprintf(stderr, "Error: %s: already linked!\n", module_name(&ls, m));
			return AOUT_ERROR_FORMAT;
		}
	}
	out->header.a_magic = AOUT_MAGIC_EXEC;
	aout_set_machine(out, ls.machine->machine);

	ls.layout = (module_layout_t*)malloc(module_count * sizeof(module_layout_t));
	if (!ls.layout) return AOUT_ERROR_MEMORY;

	ls.result = merge_segments(&ls, module_count);
	if (ls.result == AOUT_OK)
		ls.result = place_segments(&ls, options);

	if (ls.result == AOUT_OK)
	{
		merge_globals(&ls, module_count);
		add_linker_symbols(&ls, module_count);

		for (m = 0; m < module_count; m++)
		{
			const aout_object_file_t *mod = modules[m];

			// An empty segment may have no buffer to offset into
			uint8_t *text = mod->text_segment->size ? out->text_segment->data + ls.layout[m].text : NULL;
			uint8_t *data = mod->data_segment->size ? out->data_segment->data + ls.layout[m].data : NULL;

			relocate_segment(&ls, m, "text", mod->text_relocs, mod->text_segment->size,
				text, out->text_base + ls.layout[m].text);
			relocate_segment(&ls, m, "data", mod->data_relocs, mod->data_segment->size,
				data, out->data_base + ls.layout[m].data);
		}

		link_error(&ls, set_link_entry(&ls, options->entry));
	}

	free(ls.layout);

	if (ls.result != AOUT_OK)
		aout_clear(out);
	return ls.result;
}

typedef struct map_symbol_t
{
	uint32_t address;
	uint32_t type;
	const char *name;
	const char *module;
} map_symbol_t;

// By address, global symbols first, then by name
static int compare_map_symbols(const void *a, const void *b)
{
	const map_symbol_t *x = (const map_symbol_t*)a;
	const map_symbol_t *y = (const map_symbol_t*)b;

	if (x->address != y->address)
		return x->address < y->address ? -1 : 1;
	if ((x->type ^ y->type) & AOUT_SET_EXTERN)
		return (x->type & AOUT_SET_EXTERN) ? -1 : 1;
	return strcmp(x->name, y->name);
}

static void write_map_range(FILE *f, const char *segment, int digits, uint32_t start, uint32_t size, const char *module)
{
	if (size)
		fprintf(f, "%-8s $%0*X  $%0*X  %8u", segment, digits, (unsigned)start,
			digits, (unsigned)(start + (size - 1)), (unsigned)size);
	else
		fprintf(f, "%-8s $%0*X  %*s  %8u", segment, digits, (unsigned)start, digits + 1, "-", 0u);
	if (module)
		fprintf(f, "  %s", module);
	fputc('\n', f);
}

int aout_write_map(const aout_object_file_t *image, aout_object_file_t **modules, size_t module_count, FILE *f)
{
	static const char *names[] = { "TEXT", "DATA", "BSS" };
	const machine_info_t *machine;
	link_state_t ls;
	map_symbol_t *symbols;
	uint32_t end[3] = { 0, 0, 0 };
	size_t m, i, count = 0, capacity;
	int digits, width, s;

	if (!image || !modules || !f || !aout_is_executable(image)) return AOUT_ERROR;
	machine = find_machine(aout_get_machine(image));
	if (!machine) return AOUT_ERROR_MACHINE;
	digits = machine->address_bits / 4;
	width = digits + 1;

	capacity = image->symbol_table->size;
	for (m = 0; m < module_count; m++)
		capacity += modules[m]->symbol_table->size;

	memset(&ls, 0, sizeof(ls));
	ls.layout = (module_layout_t*)malloc((module_count + 1) * sizeof(module_layout_t));
	symbols = (map_symbol_t*)malloc((capacity + 1) * sizeof(map_symbol_t));
	if (!ls.layout || !symbols)
	{
		free(ls.layout);
		free(symbols);
		return AOUT_ERROR_MEMORY;
	}

	// The same layout as merge_segments()
	for (m = 0; m < module_count; m++)
	{
		ls.layout[m].text = end[0];
		ls.layout[m].data = end[1];
		ls.layout[m].bss = end[2];
		end[0] += (uint32_t)modules[m]->text_segment->size;
		end[1] += (uint32_t)modules[m]->data_segment->size;
		end[2] += (uint32_t)modules[m]->header.a_bss;
	}

	fprintf(f, "%-8s %-*s  %-*s  %8s\n", "Segment", width, "Start", width, "End", "Size");
	write_map_range(f, names[0], digits, image->text_base, end[0], NULL);
	write_map_range(f, names[1], digits, image->data_base, end[1], NULL);
	write_map_range(f, names[2], digits, image->bss_base, end[2], NULL);
	fprintf(f, "\nEntry point: $%0*X\n", digits, (unsigned)image->header.a_entry);

	// Where each module is, without its empty segments
	fprintf(f, "\n%-8s %-*s  %-*s  %8s  Module\n", "Segment", width, "Start", width, "End", "Size");
	for (s = 0; s < 3; s++)
	{
		for (m = 0; m < module_count; m++)
		{
			const aout_object_file_t *mod = modules[m];
			const char *name = mod->filename ? mod->filename : "<unnamed>";
			uint32_t size = s == 0 ? (uint32_t)mod->text_segment->size :
				s == 1 ? (uint32_t)mod->data_segment->size : (uint32_t)mod->header.a_bss;
			uint32_t start = s == 0 ? image->text_base + ls.layout[m].text :
				s == 1 ? image->data_base + ls.layout[m].data : image->bss_base + ls.layout[m].bss;

			if (size)
				write_map_range(f, names[s], digits, start, size, name);
		}
	}

	// Symbols of the modules, except the ones assemblers generate
	for (m = 0; m < module_count; m++)
	{
		const symbol_table_t *tbl = modules[m]->symbol_table;
		for (i = 0; i < tbl->size; i++)
		{
			aout_symbol_t sym = tbl->data[i].symbol;
			if ((sym.type & AOUT_SET_UNDEFINED) || tbl->data[i].name[0] == '.')
				continue;

			sym = to_output_symbol(&ls, m, sym);
			symbols[count].address = output_address(image, &sym);
			symbols[count].type = sym.type;
			symbols[count].name = tbl->data[i].name;
			symbols[count].module = modules[m]->filename ? modules[m]->filename : "<unnamed>";
			count++;
		}
	}

	// and those defined by the linker
	for (i = 0; i < image->symbol_table->size; i++)
	{
		const symbol_entry_t *entry = &image->symbol_table->data[i];
		int found = 0;

		for (m = 0; m < module_count && !found; m++)
		{
			aout_symbol_t sym;
			found = aout_find_symbol(modules[m], entry->name, &sym) &&
				(sym.type & AOUT_SET_EXTERN) && !(sym.type & AOUT_SET_UNDEFINED);
		}
		if (found)
			continue;

		symbols[count].address = output_address(image, &entry->symbol);
		symbols[count].type = entry->symbol.type;
		symbols[count].name = entry->name;
		symbols[count].module = "(linker)";
		count++;
	}

	qsort(symbols, count, sizeof(symbols[0]), compare_map_symbols);

	fprintf(f, "\n%-*s  %-7s  %-6s  %-24s  Module\n", width > 7 ? width : 7, "Address", "Segment", "Scope", "Symbol");
	for (i = 0; i < count; i++)
	{
		uint32_t type = symbols[i].type;
		fprintf(f, "$%0*X%*s  %-7s  %-6s  %-24s  %s\n", digits, (unsigned)symbols[i].address,
			width < 7 ? 7 - width : 0, "",
			(type & AOUT_SET_TEXT) ? names[0] : (type & AOUT_SET_DATA) ? names[1] : (type & AOUT_SET_BSS) ? names[2] : "ABS",
			(type & AOUT_SET_EXTERN) ? "global" : "local", symbols[i].name, symbols[i].module);
	}

	free(ls.layout);
	free(symbols);
	return ferror(f) ? AOUT_ERROR_FILE : AOUT_OK;
}

// === File I/O ===

int aout_write_file_named(aout_object_file_t *obj, const char *name)
{
	FILE *f = fopen(name, "wb");
	int result;
	
	if (!f) return AOUT_ERROR_FILE;
	
	result = aout_write_file(obj, f);
	if (fclose(f) != 0) result = AOUT_ERROR_FILE;
	
	if (result == AOUT_OK)
	{
		free(obj->filename);
		obj->filename = strdup(name);
	}
	
	return result;
}

int aout_write_file(aout_object_file_t *obj, FILE *fptr)
{
	size_t i;
	
	assert(fptr != NULL);
	if (!fptr) return AOUT_ERROR_FILE;
	
	// Update header sizes
	obj->header.a_text = obj->text_segment->size;
	obj->header.a_data = obj->data_segment->size;
	obj->header.a_trsize = obj->text_relocs->size;
	obj->header.a_drsize = obj->data_relocs->size;
	obj->header.a_syms = obj->symbol_table->size;
	
	// Write header
	fwrite(&obj->header, sizeof(obj->header), 1, fptr);
	
	if (aout_is_executable(obj))
	{
		aout_bases_t bases;
		bases.text = obj->text_base;
		bases.data = obj->data_base;
		bases.bss = obj->bss_base;
		fwrite(&bases, sizeof(bases), 1, fptr);
	}
	
	// Write text segment
	fwrite(obj->text_segment->data, obj->text_segment->size, 1, fptr);
	
	// Write data segment
	fwrite(obj->data_segment->data, obj->data_segment->size, 1, fptr);
	
	// Write text relocations
	for (i = 0; i < obj->text_relocs->size; i++)
		fwrite(&obj->text_relocs->data[i], sizeof(aout_relocation_entry_t), 1, fptr);
	
	// Write data relocations
	for (i = 0; i < obj->data_relocs->size; i++)
		fwrite(&obj->data_relocs->data[i], sizeof(aout_relocation_entry_t), 1, fptr);
	
	// Write symbol table
	for (i = 0; i < obj->symbol_table->size; i++)
		fwrite(&obj->symbol_table->data[i].symbol, sizeof(aout_symbol_t), 1, fptr);
	
	// Write string table
	for (i = 0; i < obj->string_table->size; i++)
		fputc(obj->string_table->data[i], fptr);
	
	return ferror(fptr) ? AOUT_ERROR_FILE : AOUT_OK;
}

int aout_read_file_named(aout_object_file_t *obj, const char *name)
{
	FILE *f = fopen(name, "rb");
	int result;
	
	if (!f) return AOUT_ERROR_FILE;
	
	result = aout_read_file(obj, f);
	fclose(f);
	
	if (result == AOUT_OK)
	{
		free(obj->filename);
		obj->filename = strdup(name);
	}
	
	return result;
}

// Object file data that has not been read yet
typedef struct reader_t
{
	const uint8_t *data;
	size_t left;
} reader_t;

// Take the next size bytes, returns NULL if there are not enough
static const uint8_t* take(reader_t *r, size_t size)
{
	const uint8_t *p = r->data;
	if (size > r->left) return NULL;
	r->data += size;
	r->left -= size;
	return p;
}

static int read_bytes(byte_array_t *arr, size_t size, reader_t *r)
{
	const uint8_t *p = take(r, size);
	if (!p) return AOUT_ERROR_FORMAT;
	byte_array_insert_range(arr, p, size);
	return arr->size == size ? AOUT_OK : AOUT_ERROR_MEMORY;
}

static int read_relocs(reloc_array_t *arr, int32_t count, reader_t *r)
{
	int32_t i;
	for (i = 0; i < count; i++)
	{
		aout_relocation_entry_t re;
		const uint8_t *p = take(r, sizeof(re));
		if (!p) return AOUT_ERROR_FORMAT;
		memcpy(&re, p, sizeof(re));
		if (reloc_array_push(arr, &re) != AOUT_OK) return AOUT_ERROR_MEMORY;
	}
	return AOUT_OK;
}

static int read_contents(aout_object_file_t *obj, reader_t *r)
{
	const aout_header_t *h = &obj->header;
	const uint8_t *p, *syms;
	int32_t i;
	int err;

	if (!(p = take(r, sizeof(obj->header))))
		return AOUT_ERROR_FORMAT;
	memcpy(&obj->header, p, sizeof(obj->header));

	if (!is_known_magic(h->a_magic) || h->a_text < 0 || h->a_data < 0 || h->a_bss < 0 ||
		h->a_trsize < 0 || h->a_drsize < 0 ||
		h->a_syms < 0 || h->a_syms > INT32_MAX / (int32_t)sizeof(aout_symbol_t))
		return AOUT_ERROR_FORMAT;

	if (aout_is_executable(obj))
	{
		aout_bases_t bases;
		if (!(p = take(r, sizeof(bases))))
			return AOUT_ERROR_FORMAT;
		memcpy(&bases, p, sizeof(bases));
		obj->text_base = bases.text;
		obj->data_base = bases.data;
		obj->bss_base = bases.bss;
	}

	if ((err = read_bytes(obj->text_segment, h->a_text, r)) != AOUT_OK ||
		(err = read_bytes(obj->data_segment, h->a_data, r)) != AOUT_OK ||
		(err = read_relocs(obj->text_relocs, h->a_trsize, r)) != AOUT_OK ||
		(err = read_relocs(obj->data_relocs, h->a_drsize, r)) != AOUT_OK)
		return err;

	if (!(syms = take(r, (size_t)h->a_syms * sizeof(aout_symbol_t))))
		return AOUT_ERROR_FORMAT;

	// The string table is the rest of the file
	if ((err = read_bytes(obj->string_table, r->left, r)) != AOUT_OK)
		return err;

	// Every name must be terminated
	if (obj->string_table->size > 0 && obj->string_table->data[obj->string_table->size - 1] != 0)
		return AOUT_ERROR_FORMAT;

	// Build symbol table with names from string table
	for (i = 0; i < h->a_syms; i++)
	{
		aout_symbol_t sym;
		const char *name;
		size_t *index_ptr;

		memcpy(&sym, syms + (size_t)i * sizeof(sym), sizeof(sym));
		if (sym.name_offset >= obj->string_table->size)
			return AOUT_ERROR_FORMAT;

		if (symbol_table_push(obj->symbol_table, (const char*)obj->string_table->data + sym.name_offset, &sym) != AOUT_OK)
			return AOUT_ERROR_MEMORY;
		name = obj->symbol_table->data[i].name;

		// Add to lookup
		index_ptr = (size_t*)malloc(sizeof(size_t));
		if (!index_ptr) return AOUT_ERROR_MEMORY;
		*index_ptr = i;
		ht_insert((HashTable*)obj->symbol_lookup, name, index_ptr);

		// Add to reverse lookups
		if (sym.type & AOUT_SET_TEXT)
			addr_name_array_insert(obj->code_symbol_rlookup, sym.value, name);
		else if (sym.type & AOUT_SET_DATA)
			addr_name_array_insert(obj->data_symbol_rlookup, sym.value, name);
		else if (sym.type & AOUT_SET_BSS)
			addr_name_array_insert(obj->bss_symbol_rlookup, sym.value, name);
	}

	return AOUT_OK;
}

int aout_read_memory(aout_object_file_t *obj, const uint8_t *data, size_t size)
{
	reader_t r;
	int result;

	aout_clear(obj);

	r.data = data;
	r.left = size;
	result = read_contents(obj, &r);

	if (result != AOUT_OK)
		aout_clear(obj);
	return result;
}

// Read the rest of a file into memory, returns NULL on error
static byte_array_t* read_all(FILE *fptr)
{
	byte_array_t *arr = byte_array_create();
	int c, err = AOUT_OK;

	if (!arr) return NULL;
	while (err == AOUT_OK && (c = fgetc(fptr)) != EOF)
		err = byte_array_push(arr, (uint8_t)c);

	if (err != AOUT_OK || ferror(fptr))
	{
		byte_array_free(arr);
		return NULL;
	}
	return arr;
}

int aout_read_file(aout_object_file_t *obj, FILE *fptr)
{
	byte_array_t *contents;
	int result;

	assert(fptr != NULL);
	if (!fptr) return AOUT_ERROR_FILE;

	aout_clear(obj);

	contents = read_all(fptr);
	if (!contents) return AOUT_ERROR_FILE;

	result = aout_read_memory(obj, contents->data, contents->size);
	byte_array_free(contents);
	return result;
}

// === Libraries ===

#define AR_MAGIC "!<arch>\n"
#define AR_MAGIC_SIZE 8

// Archive member header, all fields are text padded with spaces
typedef struct ar_header_t
{
	char name[16];
	char date[12];
	char uid[6];
	char gid[6];
	char mode[8];
	char size[10];
	char end[2];
} ar_header_t;

typedef char ar_header_size_check[(sizeof(ar_header_t) == 60) ? 1 : -1];

static int object_list_push(aout_object_list_t *list, aout_object_file_t *obj)
{
	if (list->size >= list->capacity)
	{
		size_t new_capacity = list->capacity == 0 ? 16 : list->capacity * 2;
		aout_object_file_t **new_data = (aout_object_file_t**)realloc(
			list->data, new_capacity * sizeof(aout_object_file_t*));
		if (!new_data) return AOUT_ERROR_MEMORY;

		list->data = new_data;
		list->capacity = new_capacity;
	}

	list->data[list->size++] = obj;
	return AOUT_OK;
}

static void object_list_free(aout_object_list_t *list)
{
	size_t i;
	for (i = 0; i < list->size; i++)
		aout_free(list->data[i]);
	free(list->data);
	memset(list, 0, sizeof(*list));
}

// Read an object file from memory and add it to a list
static int object_list_read(aout_object_list_t *list, const uint8_t *data, size_t size, const char *name)
{
	aout_object_file_t *obj = aout_create();
	int result;

	if (!obj) return AOUT_ERROR_MEMORY;

	result = aout_read_memory(obj, data, size);
	if (result != AOUT_OK)
		fprintf(stderr, "Error: %s: not a valid object file!\n", name);
	else
	{
		obj->filename = strdup(name);
		result = object_list_push(list, obj);
	}

	if (result != AOUT_OK)
		aout_free(obj);
	return result;
}

// Parse a decimal field, returns 0 if it is malformed
static int parse_ar_size(const char *field, size_t len, size_t *value)
{
	size_t i;
	*value = 0;
	for (i = 0; i < len && isdigit((unsigned char)field[i]); i++)
		*value = *value * 10 + (size_t)(field[i] - '0');
	return i > 0;
}

static int read_archive(aout_object_list_t *list, reader_t *r, const char *archive)
{
	while (r->left > 0)
	{
		const ar_header_t *h = (const ar_header_t*)take(r, sizeof(ar_header_t));
		const uint8_t *data;
		size_t size, len;
		char *name;
		int result;

		if (!h || h->end[0] != '`' || h->end[1] != '\n' ||
			!parse_ar_size(h->size, sizeof(h->size), &size) || !(data = take(r, size)))
		{
			fprintf(stderr, "Error: %s: damaged archive!\n", archive);
			return AOUT_ERROR_FORMAT;
		}

		if (strncmp(h->name, "#1/", 3) == 0)
		{
			fprintf(stderr, "Error: %s: BSD and macOS archives are not supported, use the ar tool from aout!\n", archive);
			return AOUT_ERROR_FORMAT;
		}

		// Members start at even offsets, the last one may not be padded
		if (size & 1)
			take(r, 1);

		// Skip the symbol index and long name table that some tools add
		if (h->name[0] == '/' && !isdigit((unsigned char)h->name[1]))
			continue;
		if (strncmp(h->name, "__.SYMDEF", 9) == 0)
			continue;

		// The name ends with a slash or spaces
		for (len = 0; len < sizeof(h->name) && h->name[len] && (len == 0 || h->name[len] != '/'); len++)
			;
		while (len > 0 && h->name[len - 1] == ' ')
			len--;

		name = (char*)malloc(strlen(archive) + len + 3);
		if (!name) return AOUT_ERROR_MEMORY;
		sprintf(name, "%s(%.*s)", archive, (int)len, h->name);

		result = object_list_read(list, data, size, name);
		free(name);
		if (result != AOUT_OK) return result;
	}
	return AOUT_OK;
}

int aout_link_set_add_file(aout_link_set_t *set, const char *name)
{
	FILE *f = fopen(name, "rb");
	byte_array_t *contents;
	int result;

	if (!f)
	{
		fprintf(stderr, "Error: cannot open '%s'!\n", name);
		return AOUT_ERROR_FILE;
	}
	contents = read_all(f);
	fclose(f);
	if (!contents) return AOUT_ERROR_FILE;

	if (contents->size >= AR_MAGIC_SIZE && memcmp(contents->data, AR_MAGIC, AR_MAGIC_SIZE) == 0)
	{
		reader_t r;
		r.data = contents->data + AR_MAGIC_SIZE;
		r.left = contents->size - AR_MAGIC_SIZE;
		result = read_archive(&set->library, &r, name);
	}
	else
		result = object_list_read(&set->modules, contents->data, contents->size, name);

	byte_array_free(contents);
	return result;
}

// Find the first object that defines a global symbol, returns list->size if none
static size_t find_definition(const aout_object_list_t *list, const char *name)
{
	size_t i;
	for (i = 0; i < list->size; i++)
	{
		aout_symbol_t sym;
		if (aout_find_symbol(list->data[i], name, &sym) &&
			(sym.type & AOUT_SET_EXTERN) && !(sym.type & AOUT_SET_UNDEFINED))
			break;
	}
	return i;
}

// Make sure a symbol is defined by the modules if the library has it
static int resolve_symbol(aout_link_set_t *set, const char *name)
{
	aout_object_list_t *library = &set->library;
	size_t i;
	int result;

	if (find_definition(&set->modules, name) < set->modules.size)
		return AOUT_OK;

	i = find_definition(library, name);
	if (i == library->size)
		return AOUT_OK;

	result = object_list_push(&set->modules, library->data[i]);
	if (result != AOUT_OK) return result;

	library->size--;
	memmove(&library->data[i], &library->data[i + 1], (library->size - i) * sizeof(library->data[0]));
	return AOUT_OK;
}

int aout_link_set_resolve(aout_link_set_t *set, const char *entry)
{
	size_t m, i;
	int result;

	if (entry && (result = resolve_symbol(set, entry)) != AOUT_OK)
		return result;

	// The list grows as members are added, so their symbols are resolved too
	for (m = 0; m < set->modules.size; m++)
	{
		const symbol_table_t *tbl = set->modules.data[m]->symbol_table;
		for (i = 0; i < tbl->size; i++)
		{
			if ((tbl->data[i].symbol.type & AOUT_SET_UNDEFINED) &&
				(result = resolve_symbol(set, tbl->data[i].name)) != AOUT_OK)
				return result;
		}
	}
	return AOUT_OK;
}

void aout_link_set_free(aout_link_set_t *set)
{
	object_list_free(&set->modules);
	object_list_free(&set->library);
}

// === Debug/Dump functions ===

static const char* get_segment_name(uint32_t seg)
{
	if (seg == AOUT_SEG_TEXT) return ".text";
	if (seg == AOUT_SEG_DATA) return ".data";
	if (seg == AOUT_SEG_BSS) return ".bss";
	
	assert(0);
	return "unknown!";
}

void aout_dump_header(aout_object_file_t *obj, FILE *f)
{
	assert(f != NULL);
	if (!f) return;
	
	fprintf(f, "A.out File Header\n");
	fprintf(f, "-----------------\n\n");
	
	fprintf(f, "     Magic Number: " HEX_PREFIX "%X\n", obj->header.a_magic);
	fprintf(f, "Text Segment size: " HEX_PREFIX "%04X (%d) bytes\n", obj->header.a_text, obj->header.a_text);
	fprintf(f, "Data Segment size: " HEX_PREFIX "%04X (%d) bytes\n", obj->header.a_data, obj->header.a_data);
	fprintf(f, " BSS Segment size: " HEX_PREFIX "%04X (%d) bytes\n", obj->header.a_bss, obj->header.a_bss);
	fprintf(f, "Symbol Table size: " HEX_PREFIX "%04X (%d) bytes\n", obj->header.a_syms, obj->header.a_syms);
	fprintf(f, " Text reloc count: " HEX_PREFIX "%04X (%d) entries\n", obj->header.a_trsize, obj->header.a_trsize);
	fprintf(f, " Data reloc count: " HEX_PREFIX "%04X (%d) entries\n", obj->header.a_drsize, obj->header.a_drsize);
	if (aout_is_executable(obj))
	{
		fprintf(f, "Text Segment base: " HEX_PREFIX "%04X\n", obj->text_base);
		fprintf(f, "Data Segment base: " HEX_PREFIX "%04X\n", obj->data_base);
		fprintf(f, " BSS Segment base: " HEX_PREFIX "%04X\n", obj->bss_base);
	}
	fprintf(f, " Main Entry Point: " HEX_PREFIX "%04X\n\n", obj->header.a_entry);
}

void aout_hex_dump_group(FILE *f, uint8_t *buf)
{
	int i;
	for (i = 0; i < 4; i++)
		fprintf(f, "%02X ", buf[i]);
}

void aout_hex_dump_line(FILE *f, uint32_t offset, uint8_t *buf)
{
	int i;
	fprintf(f, "%04X: ", offset);
	
	aout_hex_dump_group(f, buf);
	fputc(' ', f);
	aout_hex_dump_group(f, buf+4);
	
	fputs("- ", f);
	
	aout_hex_dump_group(f, buf+8);
	fputc(' ', f);
	aout_hex_dump_group(f, buf+12);
	
	fputc('[', f);
	
	for (i = 0; i < 16; i++)
	{
		if (isprint(buf[i]))
			fputc(buf[i], f);
		else
			fputc('.', f);
	}
	
	fprintf(f, "]\n");
}

void aout_hex_dump_segment(FILE *f, uint8_t *seg, size_t size)
{
	uint32_t offset = 0;
	size_t i;
	uint8_t last_line[16];
	
	for (i = 0; i < size / 16; i++)
	{
		aout_hex_dump_line(f, offset, &seg[offset]);
		offset += 16;
	}
	
	if (0 == (size % 16))
		return;
	
	memset(last_line, 0, 16);
	memcpy(last_line, &seg[offset], size % 16);
	aout_hex_dump_line(f, offset, last_line);
}

void aout_dump_text(aout_object_file_t *obj, FILE *f)
{
	assert(f != NULL);
	if (!f) return;
	
	fprintf(f, ".text segment (hex)\n");
	fprintf(f, "-------------------\n\n");
	
	aout_hex_dump_segment(f, obj->text_segment->data, obj->text_segment->size);
	fputc('\n', f);
}

void aout_dump_data(aout_object_file_t *obj, FILE *f)
{
	assert(f != NULL);
	if (!f) return;
	
	fprintf(f, ".data segment (hex)\n");
	fprintf(f, "-------------------\n\n");
	
	aout_hex_dump_segment(f, obj->data_segment->data, obj->data_segment->size);
	fputc('\n', f);
}

static void dump_relocs(const aout_object_file_t *obj, const reloc_array_t *relocs, const char *segment, FILE *f)
{
	static const char *kinds[] = { "", "\tlow part", "\thigh part" };
	size_t i;

	assert(f != NULL);
	if (!f || relocs->size == 0) return;

	fprintf(f, "%s segment relocations\n", segment);
	fprintf(f, "-------------------------\n\n");

	for (i = 0; i < relocs->size; i++)
	{
		aout_relocation_entry_t re = relocs->data[i];

		fprintf(f, "%04X\tsize: %d (bytes)\t", re.address, 1 << re.length);
		if (!re.external)
			fprintf(f, "Segment: %s", re.index <= AOUT_SEG_BSS ? get_segment_name(re.index) : "unknown!");
		else if (re.index < obj->symbol_table->size)
			fprintf(f, "External\t%s", obj->symbol_table->data[re.index].name);
		else
			fprintf(f, "External\t[index %u]", re.index);

		fprintf(f, "%s%s\n", re.pcrel ? "\tPC relative" : "", re.kind <= AOUT_RELOC_HIGH ? kinds[re.kind] : "\tunknown kind");
	}

	fputc('\n', f);
}

void aout_dump_text_relocs(aout_object_file_t *obj, FILE *f)
{
	dump_relocs(obj, obj->text_relocs, ".text", f);
}

void aout_dump_data_relocs(aout_object_file_t *obj, FILE *f)
{
	dump_relocs(obj, obj->data_relocs, ".data", f);
}

void aout_dump_symbols(aout_object_file_t *obj, FILE *f)
{
	size_t i;
	
	assert(f != NULL);
	if (!f) return;
	
	if (obj->symbol_table->size == 0)
		return;
	
	fprintf(f, "Symbols\n");
	fprintf(f, "-------\n\n");
	
	for (i = 0; i < obj->symbol_table->size; i++)
	{
		aout_symbol_t sym = obj->symbol_table->data[i].symbol;
		const char *name = obj->symbol_table->data[i].name;
		char type_str[128] = "";
		
		if (sym.type & AOUT_SET_EXTERN)
			strcat(type_str, " public");
		if (sym.type & AOUT_SET_TEXT)
			strcat(type_str, " .text");
		if (sym.type & AOUT_SET_DATA)
			strcat(type_str, " .data");
		if (sym.type & AOUT_SET_BSS)
			strcat(type_str, " .bss");
		if (sym.type & AOUT_SET_UNDEFINED)
			strcat(type_str, " external");
		
		fprintf(f, "%15s\t%s segment\toffset: %d (" HEX_PREFIX "%04X)\n", 
			name, type_str, sym.value, sym.value);
	}
}
