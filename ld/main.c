#include "../aout.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *g_output  = "a.out";
static const char *g_map     = NULL;
static aout_link_options_t g_options;

static void usage(void)
{
	puts("\nusage: ld [options] file1.o [file2.o ...] [library.a ...]\n");
	puts("-o outfile\tset output filename (default: a.out)");
	puts("-b addr\t\tset text segment base address (default: 0)");
	puts("-d addr\t\tset data segment base address (default: after text)");
	puts("-u addr\t\tset bss (uninitialized data) base address (default: after data)");
	puts("-e symbol\tset entry point (default: that of the first file)");
	puts("-m mapfile\twrite the addresses of modules and symbols to a file\n");
	exit(0);
}

/* Returns the argument of an option, which must be present */
static const char *option_arg(int argc, char *argv[], int *i, const char *what)
{
	if (*i + 1 >= argc)
	{
		fprintf(stderr, "error: %s requires %s\n", argv[*i], what);
		exit(1);
	}
	return argv[++*i];
}

static uint32_t address_arg(int argc, char *argv[], int *i)
{
	const char *arg = option_arg(argc, argv, i, "an address");
	char *end;
	unsigned long address = strtoul(arg, &end, 0);
	if (end == arg || *end)
	{
		fprintf(stderr, "error: bad address '%s'\n", arg);
		exit(1);
	}
	return (uint32_t)address;
}

/* Write the map file, returns 0 if that fails */
static int write_map(const aout_object_file_t *image, const aout_link_set_t *set)
{
	FILE *f = fopen(g_map, "w");
	int ok;

	if (!f) return 0;
	ok = aout_write_map(image, set->modules.data, set->modules.size, f) == AOUT_OK;
	return fclose(f) == 0 && ok;
}

/* Returns index of first non-option argument */
static int parse_opts(int argc, char *argv[])
{
	int i;
	for (i = 1; i < argc && argv[i][0] == '-'; i++)
	{
		switch (argv[i][1])
		{
		case 'o':
			g_output = option_arg(argc, argv, &i, "a filename");
			break;
		case 'e':
			g_options.entry = option_arg(argc, argv, &i, "a symbol");
			break;
		case 'm':
			g_map = option_arg(argc, argv, &i, "a filename");
			break;
		case 'b':
			g_options.text_base = address_arg(argc, argv, &i);
			break;
		case 'd':
			g_options.data_base = address_arg(argc, argv, &i);
			g_options.has_data_base = 1;
			break;
		case 'u':
			g_options.bss_base = address_arg(argc, argv, &i);
			g_options.has_bss_base = 1;
			break;
		default:
			fprintf(stderr, "Unknown option: %s\n", argv[i]);
			usage();
		}
	}
	return i;
}

int main(int argc, char *argv[])
{
	if (argc < 2)
		usage();

	int first_file = parse_opts(argc, argv);

	if (first_file >= argc)
	{
		fputs("error: no input files specified\n", stderr);
		return 1;
	}

	puts("Linking...");

	aout_link_set_t set = {0};
	aout_object_file_t *result = aout_create();
	int status = 1;
	int i, rc;
	size_t m;

	if (!result)
	{
		fputs("error: out of memory\n", stderr);
		goto done;
	}

	for (i = first_file; i < argc; i++)
	{
		if (aout_link_set_add_file(&set, argv[i]) != AOUT_OK)
		{
			fprintf(stderr, "error: cannot read '%s'\n", argv[i]);
			goto done;
		}
	}

	rc = aout_link_set_resolve(&set, g_options.entry);
	if (rc == AOUT_OK && set.modules.size == 0)
	{
		fputs("error: nothing to link, only libraries given\n", stderr);
		goto done;
	}

	for (m = 0; m < set.modules.size; m++)
		printf("  %s\n", set.modules.data[m]->filename);

	if (rc == AOUT_OK)
		rc = aout_link(result, set.modules.data, set.modules.size, &g_options);
	if (rc != AOUT_OK)
	{
		fprintf(stderr, "error: link failed (%d)\n", rc);
		goto done;
	}

	if (aout_write_file_named(result, g_output) != AOUT_OK)
	{
		fprintf(stderr, "error: cannot write '%s'\n", g_output);
		goto done;
	}

	if (g_map && !write_map(result, &set))
	{
		fprintf(stderr, "error: cannot write '%s'\n", g_map);
		goto done;
	}

	printf("\nLinking complete -> %s\n\n", g_output);
	status = 0;

done:
	aout_link_set_free(&set);
	aout_free(result);
	return status;
}
