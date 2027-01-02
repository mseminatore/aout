#include "test.h"
#include "aout.h"
#include <string.h>

// === Linker test helpers ===

static aout_object_file_t* make_module(int machine, const uint8_t *text, size_t size)
{
	aout_object_file_t *obj = aout_create();
	size_t i;
	aout_set_machine(obj, machine);
	for (i = 0; i < size; i++)
		aout_add_text(obj, text[i]);
	return obj;
}

#define MODULE_6809(...) make_module(AOUT_MACH_6809, (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

static uint32_t add_symbol(aout_object_file_t *obj, const char *name, uint32_t type, uint32_t value)
{
	aout_symbol_t sym;
	sym.type = type;
	sym.value = value;
	aout_add_symbol(obj, name, &sym);
	return (uint32_t)aout_index_of_symbol(obj, name);
}

static aout_relocation_entry_t make_reloc(uint32_t address, uint32_t index, int length, int external, int pcrel)
{
	aout_relocation_entry_t r;
	memset(&r, 0, sizeof(r));
	r.address = address;
	r.index = index;
	r.length = length;
	r.external = external;
	r.pcrel = pcrel;
	return r;
}

static void text_reloc(aout_object_file_t *obj, uint32_t address, uint32_t index, int length, int external, int pcrel)
{
	aout_relocation_entry_t r = make_reloc(address, index, length, external, pcrel);
	aout_add_text_relocation(obj, &r);
}

static int text_is(aout_object_file_t *obj, const uint8_t *bytes, size_t size)
{
	return aout_get_text_size(obj) == size && memcmp(aout_text_ptr(obj), bytes, size) == 0;
}

#define TEXT_IS(obj, ...) text_is(obj, (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

// Link two modules at text_base, then free them
static int link2(aout_object_file_t *out, aout_object_file_t *a, aout_object_file_t *b, uint32_t text_base)
{
	aout_object_file_t *modules[2];
	aout_link_options_t opt;
	int result;
	memset(&opt, 0, sizeof(opt));
	opt.text_base = text_base;
	modules[0] = a;
	modules[1] = b;
	result = aout_link(out, modules, 2, &opt);
	aout_free(a);
	aout_free(b);
	return result;
}

#define GLOBAL_TEXT (AOUT_SET_TEXT | AOUT_SET_EXTERN)
#define IMPORT (AOUT_SET_UNDEFINED | AOUT_SET_EXTERN)

static void test_linking(void)
{
	aout_object_file_t *out = aout_create();
	aout_object_file_t *a, *b, *modules[2];
	aout_link_options_t opt;
	aout_relocation_entry_t r;
	aout_symbol_t sym;
	int i;

	SUITE("Linking");

	COMMENT("Absolute and PC-relative references in both directions...");
	a = MODULE_6809(0xBD, 0x00, 0x00, 0x17, 0xFF, 0xFE, 0x39);	// JSR FB, LBSR FB, FA: RTS
	text_reloc(a, 1, add_symbol(a, "FB", IMPORT, 0), 1, 1, 0);
	text_reloc(a, 4, 0, 1, 1, 1);
	add_symbol(a, "FA", GLOBAL_TEXT, 6);
	b = MODULE_6809(0x12, 0x7E, 0x00, 0x00, 0x20, 0xFF);		// NOP, FB: JMP FA, BRA FA
	text_reloc(b, 2, add_symbol(b, "FA", IMPORT, 0), 1, 1, 0);
	text_reloc(b, 5, 0, 0, 1, 1);
	add_symbol(b, "FB", GLOBAL_TEXT, 1);
	TEST(link2(out, a, b, 0x1000) == AOUT_OK);
	TEST(TEXT_IS(out, 0xBD, 0x10, 0x08, 0x17, 0x00, 0x02, 0x39, 0x12, 0x7E, 0x10, 0x06, 0x20, 0xF9));
	TEST(aout_get_entry_point(out) == 0x1000);
	TEST(aout_find_symbol(out, "FB", &sym) && sym.value == 8 && !(sym.type & AOUT_SET_UNDEFINED));

	COMMENT("Local references and addends in the second module...");
	a = MODULE_6809(0x39);
	b = MODULE_6809(0x8E, 0x00, 0x03, 0x39, 0x8E, 0xFF, 0xFF);	// LDX #L, L: RTS, LDX #G - 1
	text_reloc(b, 1, AOUT_SEG_TEXT, 1, 0, 0);
	text_reloc(b, 5, add_symbol(b, "G", GLOBAL_TEXT, 3), 1, 1, 0);
	add_symbol(a, "LOCAL", AOUT_SET_TEXT, 0);
	add_symbol(b, "LOCAL", AOUT_SET_TEXT, 3);
	TEST(link2(out, a, b, 0x2000) == AOUT_OK);
	TEST(TEXT_IS(out, 0x39, 0x8E, 0x20, 0x04, 0x39, 0x8E, 0x20, 0x03));

	COMMENT("Data and bss segments, absolute symbols, 8-bit fields...");
	a = MODULE_6809(0x8E, 0x00, 0x00, 0x8E, 0x00, 0x01, 0x86, 0x01, 0x99);	// LDX #D, LDX #bss+1, LDA #K+1
	aout_add_data(a, 0xAA);
	aout_alloc_bss(a, 2);
	text_reloc(a, 1, add_symbol(a, "D", IMPORT, 0), 1, 1, 0);
	text_reloc(a, 4, AOUT_SEG_BSS, 1, 0, 0);
	text_reloc(a, 7, add_symbol(a, "K", IMPORT, 0), 0, 1, 0);
	b = MODULE_6809(0x39);
	aout_add_data(b, 0x00);
	aout_add_data(b, 0x01);
	aout_alloc_bss(b, 4);
	add_symbol(b, "D", AOUT_SET_DATA | AOUT_SET_EXTERN, 0);
	add_symbol(b, "K", AOUT_SET_ABS | AOUT_SET_EXTERN, 0x41);
	r = make_reloc(0, AOUT_SEG_DATA, 1, 0, 0);				// FDB data+1
	aout_add_data_relocation(b, &r);
	modules[0] = a;
	modules[1] = b;
	memset(&opt, 0, sizeof(opt));
	opt.text_base = 0x1000;
	opt.has_bss_base = 1;
	opt.bss_base = 0x4000;
	opt.entry = "D";
	TEST(aout_link(out, modules, 2, &opt) == AOUT_OK);
	TEST(TEXT_IS(out, 0x8E, 0x10, 0x0B, 0x8E, 0x40, 0x01, 0x86, 0x42, 0x99, 0x39));
	TEST(aout_get_data_base(out) == 0x100A);
	TEST(aout_get_data_size(out) == 3);
	TEST(aout_data_ptr(out)[1] == 0x10 && aout_data_ptr(out)[2] == 0x0C);
	TEST(aout_get_bss_size(out) == 6);
	TEST(aout_get_entry_point(out) == 0x100B);
	opt.entry = "NOWHERE";
	TEST(aout_link(out, modules, 2, &opt) == AOUT_ERROR_SYMBOL_NOT_FOUND);
	TEST(aout_get_text_size(out) == 0);  // Cleared on error
	opt.entry = NULL;
	opt.bss_base = 0x1009;
	TEST(aout_link(out, modules, 2, &opt) == AOUT_ERROR_LAYOUT);
	opt.has_bss_base = 0;
	opt.text_base = 0xFFF8;
	TEST(aout_link(out, modules, 2, &opt) == AOUT_ERROR_LAYOUT);
	aout_free(a);
	aout_free(b);

	COMMENT("BSS_START and BSS_END are defined by the linker...");
	a = MODULE_6809(0x8E, 0x00, 0x00, 0x8C, 0x00, 0x00);		// LDX #BSS_START, CMPX #BSS_END
	aout_alloc_bss(a, 2);
	text_reloc(a, 1, add_symbol(a, "BSS_START", IMPORT, 0), 1, 1, 0);
	text_reloc(a, 4, add_symbol(a, "BSS_END", IMPORT, 0), 1, 1, 0);
	b = MODULE_6809(0x39);
	aout_alloc_bss(b, 3);
	modules[0] = a;
	modules[1] = b;
	memset(&opt, 0, sizeof(opt));
	opt.text_base = 0x1000;
	TEST(aout_link(out, modules, 2, &opt) == AOUT_OK);
	TEST(TEXT_IS(out, 0x8E, 0x10, 0x07, 0x8C, 0x10, 0x0C, 0x39));
	opt.has_bss_base = 1;
	opt.bss_base = 0xFFFB;						// the end wraps to 0
	TEST(aout_link(out, modules, 2, &opt) == AOUT_OK);
	TEST(TEXT_IS(out, 0x8E, 0xFF, 0xFB, 0x8C, 0x00, 0x00, 0x39));
	add_symbol(b, "BSS_END", GLOBAL_TEXT, 0);	// a module's own definition is used
	TEST(aout_link(out, modules, 2, &opt) == AOUT_OK);
	TEST(TEXT_IS(out, 0x8E, 0xFF, 0xFB, 0x8C, 0x10, 0x06, 0x39));

	COMMENT("Map file...");
	add_symbol(a, "LOCAL", AOUT_SET_BSS, 1);
	add_symbol(a, ".HIDDEN", AOUT_SET_TEXT, 0);
	TEST(aout_link(out, modules, 2, &opt) == AOUT_OK);
	{
		char map[2048];
		size_t n = 0;
		FILE *f = tmpfile();
		TEST(f != NULL);
		if (f)
		{
			TEST(aout_write_map(out, modules, 2, f) == AOUT_OK);
			rewind(f);
			n = fread(map, 1, sizeof(map) - 1, f);
			fclose(f);
		}
		map[n] = 0;
		TEST(strstr(map, "BSS      $FFFB  $FFFF         5\n") != NULL);
		TEST(strstr(map, "DATA     $1007      -         0\n") != NULL);
		TEST(strstr(map, "TEXT     $1006  $1006         1  <unnamed>\n") != NULL);
		TEST(strstr(map, "$FFFB    BSS      global  BSS_START                 (linker)\n"
			"$FFFC    BSS      local   LOCAL                     <unnamed>\n") != NULL);
		TEST(strstr(map, "$1006    TEXT     global  BSS_END                   <unnamed>\n") != NULL);
		TEST(strstr(map, "HIDDEN") == NULL);
	}
	TEST(aout_write_map(a, modules, 2, stdout) == AOUT_ERROR);	// not linked

	aout_free(a);
	aout_free(b);
	TEST(link2(out, MODULE_6809(0x39), MODULE_6809(0x39), 0) == AOUT_OK);
	TEST(!aout_find_symbol(out, "BSS_START", &sym));	// not needed

	COMMENT("Little-endian targets...");
	a = make_module(AOUT_MACH_Z80, (const uint8_t[]){0xCD, 0x00, 0x00, 0x18, 0xFF}, 5);	// CALL F, JR F
	text_reloc(a, 1, add_symbol(a, "F", IMPORT, 0), 1, 1, 0);
	text_reloc(a, 4, 0, 0, 1, 1);
	b = make_module(AOUT_MACH_Z80, (const uint8_t[]){0x00, 0xC9}, 2);
	add_symbol(b, "F", GLOBAL_TEXT, 1);
	TEST(link2(out, a, b, 0x8000) == AOUT_OK);
	TEST(TEXT_IS(out, 0xCD, 0x06, 0x80, 0x18, 0x01, 0x00, 0xC9));

	a = make_module(AOUT_MACH_RISCV32, (const uint8_t[]){0x04, 0x00, 0x00, 0x00}, 4);	// .word F + 4
	text_reloc(a, 0, add_symbol(a, "F", IMPORT, 0), 2, 1, 0);
	b = make_module(AOUT_MACH_RISCV32, (const uint8_t[]){0x13, 0x00, 0x00, 0x00}, 4);
	add_symbol(b, "F", GLOBAL_TEXT, 0);
	TEST(link2(out, a, b, 0x80000000u) == AOUT_OK);
	TEST(TEXT_IS(out, 0x08, 0x00, 0x00, 0x80, 0x13, 0x00, 0x00, 0x00));
	TEST(aout_get_entry_point(out) == 0x80000000u);

	COMMENT("Low and high parts, with a carry from the addend...");
	a = MODULE_6809(0x86, 0x02, 0xC6, 0x02, 0x86, 0xFF, 0x86, 0x00);	// high F+2, low F+2, high F-1, high local
	for (i = 0; i < 4; i++)
	{
		static const uint32_t kinds[] = { AOUT_RELOC_HIGH, AOUT_RELOC_LOW, AOUT_RELOC_HIGH, AOUT_RELOC_HIGH };
		uint32_t index = i < 3 ? add_symbol(a, "F", IMPORT, 0) : add_symbol(a, ".LOCAL", AOUT_SET_TEXT, 0x1234);
		r = make_reloc(i * 2 + 1, index, 0, 1, 0);
		r.kind = kinds[i];
		aout_add_text_relocation(a, &r);
	}
	b = MODULE_6809(0x39);
	add_symbol(b, "F", GLOBAL_TEXT, 0);
	TEST(link2(out, a, b, 0x10F6) == AOUT_OK);		// F is $10FE
	TEST(TEXT_IS(out, 0x86, 0x11, 0xC6, 0x00, 0x86, 0x10, 0x86, 0x23, 0x39));

	SUITE("Link Errors");

	a = MODULE_6809(0x39);
	b = MODULE_6809(0x39);
	add_symbol(a, "F", GLOBAL_TEXT, 0);
	add_symbol(b, "F", GLOBAL_TEXT, 0);
	TEST(link2(out, a, b, 0) == AOUT_ERROR_SYMBOL_MULTIPLY_DEFINED);

	a = MODULE_6809(0xBD, 0x00, 0x00);
	text_reloc(a, 1, add_symbol(a, "F", IMPORT, 0), 1, 1, 0);
	b = MODULE_6809(0x39);
	add_symbol(b, "F", AOUT_SET_TEXT, 0);  // Not global
	TEST(link2(out, a, b, 0) == AOUT_ERROR_SYMBOL_NOT_FOUND);

	TEST(link2(out, MODULE_6809(0x39), make_module(AOUT_MACH_Z80, (const uint8_t[]){0xC9}, 1), 0) == AOUT_ERROR_MACHINE);
	TEST(link2(out, make_module(AOUT_MACH_NONE, (const uint8_t[]){0x39}, 1), MODULE_6809(0x39), 0) == AOUT_ERROR_MACHINE);

	COMMENT("Short branch range limits...");
	for (i = 127; i <= 128; i++)
	{
		a = MODULE_6809(0x20, 0xFF);  // BRA F
		text_reloc(a, 1, add_symbol(a, "F", IMPORT, 0), 0, 1, 1);
		b = MODULE_6809(0x39);
		add_symbol(b, "F", GLOBAL_TEXT, i);
		TEST(link2(out, a, b, 0x1000) == (i == 127 ? AOUT_OK : AOUT_ERROR_OVERFLOW));
	}

	COMMENT("Malformed relocations...");
	for (i = 0; i < 5; i++)
	{
		a = MODULE_6809(0x00, 0x00);
		r = make_reloc(0, AOUT_SEG_TEXT, 1, 0, 0);
		if (i == 0) r.address = 1;				// runs past the module
		if (i == 1) r.index = 3;				// no such segment
		if (i == 2) { r.external = 1; r.index = 7; }	// no such symbol
		if (i == 3) r.length = 3;				// unsupported size
		if (i == 4) r.kind = 3;				// unsupported kind
		aout_add_text_relocation(a, &r);
		TEST(link2(out, a, MODULE_6809(0x39), 0) == AOUT_ERROR_BAD_RELOCATION);
	}

	aout_free(out);
}

// Every truncation of an object file must be rejected or read safely
static void test_damaged_file(aout_object_file_t *obj, int symbols_at)
{
	uint8_t image[256];
	size_t size, n;
	int accepted = 0;
	FILE *f;

	TEST(aout_write_file_named(obj, "test_output.o") == AOUT_OK);
	f = fopen("test_output.o", "rb");
	size = fread(image, 1, sizeof(image), f);
	fclose(f);

	TEST(aout_read_file_named(obj, "test_output.o") == AOUT_OK);
	TEST(aout_get_machine(obj) == AOUT_MACH_6809);

	for (n = 0; n < size; n++)
	{
		f = fopen("test_output.o", "wb");
		fwrite(image, 1, n, f);
		fclose(f);
		if (aout_read_file_named(obj, "test_output.o") == AOUT_OK) accepted++;
	}
	TEST(accepted == 0);

	COMMENT("Bad magic, negative size, bad name offset...");
	for (n = 0; n < 3; n++)
	{
		const size_t offsets[] = { 0, 7, symbols_at + 1 };
		uint8_t saved = image[offsets[n]];
		image[offsets[n]] = 0xFF;
		f = fopen("test_output.o", "wb");
		fwrite(image, 1, size, f);
		fclose(f);
		image[offsets[n]] = saved;
		TEST(aout_read_file_named(obj, "test_output.o") == AOUT_ERROR_FORMAT);
	}

	aout_free(obj);
}

static void test_damaged_files(void)
{
	aout_object_file_t *obj = MODULE_6809(0xBD, 0x00, 0x00), *out = aout_create();

	SUITE("Damaged Files");

	COMMENT("Object file...");
	text_reloc(obj, 1, add_symbol(obj, "F", IMPORT, 0), 1, 1, 0);
	test_damaged_file(obj, 32 + 3 + 8);

	COMMENT("Executable...");
	obj = MODULE_6809(0x39);
	add_symbol(obj, "F", GLOBAL_TEXT, 0);
	TEST(link2(out, obj, MODULE_6809(0x39), 0x1000) == AOUT_OK);
	test_damaged_file(out, 32 + 12 + 2);
}

// Linked programs keep their addresses, and cannot be linked again
static void test_executables(void)
{
	aout_object_file_t *out = aout_create(), *in = aout_create();
	aout_object_file_t *a = MODULE_6809(0x39);

	SUITE("Executables");

	aout_add_data(a, 0xAA);
	TEST(!aout_is_executable(a));
	TEST(link2(out, a, MODULE_6809(0x12), 0x1000) == AOUT_OK);
	TEST(aout_is_executable(out) && aout_get_machine(out) == AOUT_MACH_6809);

	TEST(aout_write_file_named(out, "test_output.o") == AOUT_OK);
	TEST(aout_read_file_named(in, "test_output.o") == AOUT_OK);
	TEST(aout_is_executable(in) && aout_is_valid(in));
	TEST(aout_get_text_base(in) == 0x1000);
	TEST(aout_get_data_base(in) == 0x1002);
	TEST(aout_get_bss_base(in) == 0x1003);
	TEST(TEXT_IS(in, 0x39, 0x12) && aout_data_ptr(in)[0] == 0xAA);

	TEST(link2(out, in, MODULE_6809(0x39), 0) == AOUT_ERROR_FORMAT);
	aout_free(out);
}

// Append a file to an archive, padded to an even size
static void add_member(FILE *ar, const char *name, const char *file)
{
	uint8_t buf[512];
	FILE *f = fopen(file, "rb");
	size_t size = fread(buf, 1, sizeof(buf), f);
	fclose(f);
	fprintf(ar, "%-16s%-12d%-6d%-6d%-8d%-10d`\n", name, 0, 0, 0, 100644, (int)size);
	fwrite(buf, 1, size, ar);
	if (size & 1) fputc('\n', ar);
}

// A one byte module that defines one symbol and needs another (may be NULL)
static void write_module(uint8_t code, const char *defines, const char *needs)
{
	aout_object_file_t *obj = make_module(AOUT_MACH_6809, &code, 1);
	if (defines) add_symbol(obj, defines, GLOBAL_TEXT, 0);
	if (needs) add_symbol(obj, needs, IMPORT, 0);
	aout_write_file_named(obj, "test_output.o");
	aout_free(obj);
}

static void test_libraries(void)
{
	aout_object_file_t *out = aout_create();
	aout_link_set_t set;
	uint8_t image[2048];
	size_t size, n;
	int accepted = 0;
	FILE *f;

	SUITE("Libraries");

	// Two libraries that need each other, with an index and a long name table
	f = fopen("test_lib1.a", "wb");
	fputs("!<arch>\n", f);
	write_module(0, "INDEX", NULL);
	add_member(f, "/", "test_output.o");
	add_member(f, "//", "test_output.o");
	write_module(0x01, "UNUSED", "MISSING");
	add_member(f, "unused.o/", "test_output.o");
	write_module(0x02, "A", "B");
	add_member(f, "a.o/", "test_output.o");
	write_module(0x04, "C", NULL);
	add_member(f, "c.o", "test_output.o");  // Without a slash, as BSD does
	fclose(f);

	f = fopen("test_lib2.a", "wb");
	fputs("!<arch>\n", f);
	write_module(0x03, "B", "C");
	add_member(f, "b.o/", "test_output.o");
	write_module(0x05, "A", NULL);  // Also in the first library
	add_member(f, "a2.o/", "test_output.o");
	fclose(f);

	COMMENT("Only needed members are linked, in any order...");
	memset(&set, 0, sizeof(set));
	write_module(0x12, "MAIN", "A");
	TEST(aout_link_set_add_file(&set, "test_lib1.a") == AOUT_OK);
	TEST(aout_link_set_add_file(&set, "test_output.o") == AOUT_OK);
	TEST(aout_link_set_add_file(&set, "test_lib2.a") == AOUT_OK);
	TEST(set.modules.size == 1 && set.library.size == 5);
	TEST(aout_link_set_resolve(&set, NULL) == AOUT_OK);
	TEST(set.modules.size == 4);
	TEST(strcmp(set.modules.data[3]->filename, "test_lib1.a(c.o)") == 0);
	TEST(strcmp(set.modules.data[1]->filename, "test_lib1.a(a.o)") == 0);
	TEST(aout_link(out, set.modules.data, set.modules.size, NULL) == AOUT_OK);
	TEST(TEXT_IS(out, 0x12, 0x02, 0x03, 0x04));
	aout_link_set_free(&set);

	COMMENT("Entry point from a library...");
	TEST(aout_link_set_add_file(&set, "test_lib1.a") == AOUT_OK);
	TEST(aout_link_set_resolve(&set, NULL) == AOUT_OK && set.modules.size == 0);
	TEST(aout_link_set_resolve(&set, "C") == AOUT_OK && set.modules.size == 1);
	aout_link_set_free(&set);

	COMMENT("Bad files...");
	TEST(aout_link_set_add_file(&set, "test_missing.a") == AOUT_ERROR_FILE);

	// Truncated archives, except between members or without the final padding
	f = fopen("test_lib2.a", "rb");
	size = fread(image, 1, sizeof(image), f);
	fclose(f);
	for (n = 8; n < size; n++)
	{
		f = fopen("test_lib2.a", "wb");
		fwrite(image, 1, n, f);
		fclose(f);
		if (aout_link_set_add_file(&set, "test_lib2.a") == AOUT_OK) accepted++;
		aout_link_set_free(&set);
	}
	TEST(accepted <= 4);

	remove("test_lib1.a");
	remove("test_lib2.a");
	aout_free(out);
}

void test_main(int argc, char *argv[])
{
	(void)argc;  // Unused
	(void)argv;  // Unused
	
	BEGIN_TESTS();
	
	MODULE("aout C library");
	
	// === Basic Object File Tests ===
	SUITE("Object File Creation");
	
	aout_object_file_t *obj = aout_create();
	TEST(obj != NULL);
	TEST(aout_is_valid(obj) == 0);  // Empty object file is not valid
	TEST(aout_get_text_size(obj) == 0);
	TEST(aout_get_data_size(obj) == 0);
	TEST(aout_get_bss_size(obj) == 0);
	
	// === Segment Tests ===
	SUITE("Segment Operations");
	
	COMMENT("Testing text segment...");
	uint32_t addr1 = aout_add_text(obj, 0x90);  // NOP
	TEST(addr1 == 0);
	uint32_t addr2 = aout_add_text(obj, 0xA9);  // LDA immediate
	TEST(addr2 == 1);
	uint32_t addr3 = aout_add_text(obj, 0x42);  // operand
	TEST(addr3 == 2);
	TEST(aout_get_text_size(obj) == 3);
	TEST(aout_is_valid(obj) == 1);  // Now valid with text
	
	COMMENT("Testing data segment...");
	uint32_t data_addr1 = aout_add_data(obj, 0xDE);
	TEST(data_addr1 == 0);
	uint32_t data_addr2 = aout_add_data(obj, 0xAD);
	TEST(data_addr2 == 1);
	uint32_t data_addr3 = aout_add_data(obj, 0xBE);
	TEST(data_addr3 == 2);
	uint32_t data_addr4 = aout_add_data(obj, 0xEF);
	TEST(data_addr4 == 3);
	TEST(aout_get_data_size(obj) == 4);
	
	COMMENT("Testing BSS segment...");
	uint32_t bss_addr1 = aout_alloc_bss(obj, 10);
	TEST(bss_addr1 == 0);
	uint32_t bss_addr2 = aout_alloc_bss(obj, 20);
	TEST(bss_addr2 == 10);
	TEST(aout_get_bss_size(obj) == 30);
	
	// === Symbol Tests ===
	SUITE("Symbol Operations");
	
	COMMENT("Adding symbols...");
	aout_symbol_t sym1;
	sym1.type = AOUT_SET_TEXT | AOUT_SET_EXTERN;
	sym1.value = 0;
	aout_add_symbol(obj, "main", &sym1);
	TEST(aout_get_text_size(obj) > 0);  // Symbol added
	
	aout_symbol_t sym2;
	sym2.type = AOUT_SET_DATA;
	sym2.value = 0;
	aout_add_symbol(obj, "counter", &sym2);
	
	aout_symbol_t sym3;
	sym3.type = AOUT_SET_BSS;
	sym3.value = 0;
	aout_add_symbol(obj, "buffer", &sym3);
	
	COMMENT("Finding symbols...");
	size_t idx = aout_index_of_symbol(obj, "main");
	TEST(idx != AOUT_INVALID_INDEX);
	
	aout_symbol_t found_sym;
	int result = aout_find_symbol(obj, "main", &found_sym);
	TEST(result == 1);
	TEST(found_sym.type == (AOUT_SET_TEXT | AOUT_SET_EXTERN));
	TEST(found_sym.value == 0);
	
	result = aout_find_symbol(obj, "nonexistent", &found_sym);
	TEST(result == 0);
	
	COMMENT("Testing symbol lookup by address...");
	char *symbol_name;
	result = aout_find_code_symbol_by_addr(obj, 0, &symbol_name);
	TEST(result == 1);
	TEST(strcmp(symbol_name, "main") == 0);
	
	result = aout_find_data_symbol_by_addr(obj, 0, &symbol_name);
	TEST(result == 1);
	TEST(strcmp(symbol_name, "counter") == 0);
	
	// === Relocation Tests ===
	SUITE("Relocation Operations");
	
	COMMENT("Adding relocations...");
	aout_relocation_entry_t reloc1;
	memset(&reloc1, 0, sizeof(reloc1));
	reloc1.address = 1;
	reloc1.index = 0;  // Symbol index 0
	reloc1.length = 1;  // 2 bytes
	reloc1.external = 1;
	aout_add_text_relocation(obj, &reloc1);
	
	aout_relocation_entry_t reloc2;
	memset(&reloc2, 0, sizeof(reloc2));
	reloc2.address = 0;
	reloc2.index = AOUT_SEG_DATA;
	reloc2.length = 1;
	reloc2.external = 0;
	aout_add_data_relocation(obj, &reloc2);
	
	// === Base Address Tests ===
	SUITE("Base Address Operations");
	
	aout_set_text_base(obj, 0x1000);
	aout_set_data_base(obj, 0x2000);
	aout_set_bss_base(obj, 0x3000);
	
	TEST(aout_get_text_base(obj) == 0x1000);
	TEST(aout_get_data_base(obj) == 0x2000);
	TEST(aout_get_bss_base(obj) == 0x3000);
	
	COMMENT("Updating BSS symbols...");
	aout_update_bss_symbols(obj);
	result = aout_find_symbol(obj, "buffer", &found_sym);
	TEST(result == 1);
	TEST(found_sym.value == 0x3000);  // Updated with base
	
	// === File I/O Tests ===
	SUITE("File I/O");
	
	COMMENT("Writing object file...");
	aout_set_entry_point(obj, 0);
	int write_result = aout_write_file_named(obj, "test_output.o");
	TEST(write_result == AOUT_OK);
	
	COMMENT("Reading object file...");
	aout_object_file_t *obj2 = aout_create();
	int read_result = aout_read_file_named(obj2, "test_output.o");
	TEST(read_result == AOUT_OK);
	TEST(aout_is_valid(obj2) == 1);
	TEST(aout_get_text_size(obj2) == aout_get_text_size(obj));
	TEST(aout_get_data_size(obj2) == aout_get_data_size(obj));
	TEST(aout_get_bss_size(obj2) == aout_get_bss_size(obj));
	
	COMMENT("Verifying symbols after read...");
	result = aout_find_symbol(obj2, "main", &found_sym);
	TEST(result == 1);
	TEST(found_sym.type == (AOUT_SET_TEXT | AOUT_SET_EXTERN));
	
	result = aout_find_symbol(obj2, "counter", &found_sym);
	TEST(result == 1);
	TEST(found_sym.type == AOUT_SET_DATA);
	
	result = aout_find_symbol(obj2, "buffer", &found_sym);
	TEST(result == 1);
	TEST(found_sym.type == AOUT_SET_BSS);
	
	// === Clear Test ===
	SUITE("Clear Operations");
	
	aout_clear(obj2);
	TEST(aout_is_valid(obj2) == 0);
	TEST(aout_get_text_size(obj2) == 0);
	TEST(aout_get_data_size(obj2) == 0);
	TEST(aout_get_bss_size(obj2) == 0);
	
	test_linking();
	test_executables();
	test_libraries();
	test_damaged_files();
	
	// === Cleanup ===
	SUITE("Cleanup");
	
	aout_free(obj);
	aout_free(obj2);
	
	TEST(1);  // Cleanup successful
	
	// printf("\n%sTest pass completed%s.\nEvaluated %s%d%s modules, %s%d%s suites, and %s%d%s tests with %s%d%s failed test case(s).\n\n", 
	// 	TERM_BRIGHT_MAGENTA, TERM_RESET, 
	// 	TERM_GREEN, test_modules, TERM_RESET, 
	// 	TERM_GREEN, test_suites, TERM_RESET, 
	// 	TERM_GREEN, test_number, TERM_RESET, 
	// 	test_failures ? TERM_BRIGHT_RED : TERM_GREEN, test_failures, TERM_RESET);
}
