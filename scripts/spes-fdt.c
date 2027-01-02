// SPDX-License-Identifier: GPL-2.0-only
/* Read-only host frontend to the exact early arm64 selector. */
#include <stdlib.h>
#include "../kernel/arch/arm64/kernel/spes/handoff.c"

#define FDT_LIMIT (2 * 1024 * 1024)

static void *load_dt(const char *path)
{
	FILE *f = fopen(path, "rb");
	void *dt;
	size_t size;

	if (!f)
		return NULL;
	dt = malloc(FDT_LIMIT);
	if (!dt) {
		fclose(f);
		return NULL;
	}
	size = fread(dt, 1, FDT_LIMIT, f);
	if (size < sizeof(struct fdt_header) || fgetc(f) != EOF || ferror(f) ||
	    fdt_totalsize(dt) != size || fdt_check_header(dt)) {
		free(dt);
		dt = NULL;
	}
	fclose(f);
	return dt;
}

int main(int argc, char **argv)
{
	void *src, *board, *out;
	enum spes_id id;
	int ret = 1;

	if (argc != 2 && argc != 3)
		return 2;
	src = load_dt(argv[1]);
	if (!src)
		return 1;
	id = identify(src);
	if (argc == 2) {
		if (id) {
			printf("%x\n", id);
			ret = 0;
		}
	} else {
		/* Two paths are used only by the regression test. */
		board = load_dt(argv[2]);
		out = malloc(SPES_SPACE);
		if (board && out && !translate(src, board, out, SPES_SPACE) &&
		    identify(out) == id && fwrite(out, fdt_totalsize(out), 1, stdout) == 1)
			ret = 0;
		free(board);
		free(out);
	}
	free(src);
	return ret;
}
