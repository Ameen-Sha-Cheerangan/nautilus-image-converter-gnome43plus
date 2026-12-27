/*
 *  image-job.h - runs one command per image and saves the results safely
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#ifndef IMAGE_JOB_H
#define IMAGE_JOB_H

#include <gtk/gtk.h>
#include <nautilus-extension.h>

G_BEGIN_DECLS

typedef enum
{
	IMAGE_JOB_NEW_FILE,		  /* keep the original */
	IMAGE_JOB_REPLACE,		  /* put the result in place of the original */
	IMAGE_JOB_TRASH_ORIGINAL, /* new file, then move the original to the trash */
} ImageJobMode;

/* What differs between resizing, rotating and converting. `owner` is the
 * object that was passed to image_job_start(). */
typedef struct
{
	const char *title;			 /* window title */
	const char *progress_format; /* "Resizing image: %d of %d" */
	const char *label_format;	 /* markup with one %s: the file name */
	const char *error_format;	 /* one %s: the file name */

	/* Name of the result for an image called `basename` */
	char *(*output_name)(gpointer owner, const char *basename);

	/* Command that reads `inputs` (NautilusFileInfo) and writes `out` */
	GPtrArray *(*command)(gpointer owner, GPtrArray *inputs, const char *out, GError **error);

	/* Optional: last changes to the finished file, before it gets its name */
	void (*finish)(gpointer owner, const char *out);
} ImageJobType;

/* Takes over the caller's reference to `owner`. If `combined_name` is set, all
 * the files are inputs of one command, which writes a file of that name. */
void image_job_start(const ImageJobType *type,
					 GList *files,
					 ImageJobMode mode,
					 const char *combined_name,
					 GObject *owner);

/* Helpers to build commands */
GPtrArray *image_job_new_command(const char *program);
void image_job_add(GPtrArray *command, const char *arg);
const char *image_job_convert_program(void);
/* Adds the input image, with the frames or pages that `out` can hold */
void image_job_add_input(GPtrArray *command, NautilusFileInfo *file, const char *out);
/* Adds the output file: call this last */
void image_job_add_output(GPtrArray *command, const char *out);
char *image_job_path(NautilusFileInfo *file);
char *image_job_strip_extension(const char *basename);

G_END_DECLS

#endif /* IMAGE_JOB_H */
