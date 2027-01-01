#include "../aout.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *g_output  = "a.out";
static uint32_t    g_base    = 0;
static const char *g_entry   = NULL;

static void usage(void)
{
	puts("\nusage: ld [options] file1.o [file2.o ...]\n");
	puts("-o outfile\tset output filename (default: a.out)");
	puts("-b addr\t\tset text segment base address (default: 0)");
	puts("-e symbol\tset entry point (default: that of the first file)\n");
	exit(0);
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
			if (i + 1 >= argc)
			{
				fputs("error: -o requires a filename\n", stderr);
				exit(1);
			}
			g_output = argv[++i];
			break;
		case 'b':
			if (i + 1 >= argc)
			{
				fputs("error: -b requires an address\n", stderr);
				exit(1);
			}
			g_base = (uint32_t)strtoul(argv[++i], NULL, 0);
			break;
		case 'e':
			if (i + 1 >= argc)
			{
				fputs("error: -e requires a symbol\n", stderr);
				exit(1);
			}
			g_entry = argv[++i];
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

	size_t count = (size_t)(argc - first_file);
	aout_object_file_t **modules = calloc(count, sizeof(*modules));
	aout_object_file_t *result = aout_create();
	aout_link_options_t options = {0};
	int status = 1;
	size_t i;

	if (!modules || !result)
	{
		fputs("error: out of memory\n", stderr);
		goto done;
	}

	for (i = 0; i < count; i++)
	{
		const char *name = argv[first_file + (int)i];

		modules[i] = aout_create();
		if (!modules[i])
		{
			fputs("error: out of memory\n", stderr);
			goto done;
		}

		printf("  %s\n", name);
		if (aout_read_file_named(modules[i], name) != AOUT_OK)
		{
			fprintf(stderr, "error: cannot read '%s'\n", name);
			goto done;
		}
	}

	options.text_base = g_base;
	options.entry = g_entry;

	int rc = aout_link(result, modules, count, &options);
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

	printf("\nLinking complete -> %s\n\n", g_output);
	status = 0;

done:
	for (i = 0; modules && i < count; i++)
		aout_free(modules[i]);
	free(modules);
	aout_free(result);
	return status;
}
