/*
 *  image-job.c - runs one command per image and saves the results safely
 *
 *  Shared by the resize, rotate and convert dialogs. Each command writes to a
 *  temporary file, which only gets its final name once the command succeeded.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 */

#include <config.h> /* for GETTEXT_PACKAGE */

#include "image-job.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include <glib/gi18n-lib.h>
#include <glib/gstdio.h>

#define MAX_KEPT_NAMES 10

typedef struct
{
	const ImageJobType *type;
	GObject *owner;
	GPtrArray *files; /* NautilusFileInfo */
	ImageJobMode mode;
	char *combined_name;
	guint index;

	GCancellable *cancellable;
	GSubprocess *process;
	char *tmp_path;
	char *final_path;
	gboolean overwrite; /* final_path is the original, to be replaced */
	char *trash_path;	/* original to move to the trash, or NULL */

	GPtrArray *kept; /* originals that could not be moved to the trash */
	char *kept_reason;

	GtkWidget *window;
	GtkWidget *bar;
	GtkWidget *label;
} ImageJob;

static void process_next(ImageJob *job);

/* ---- Helpers to build commands ---- */

GPtrArray *
image_job_new_command(const char *program)
{
	GPtrArray *command = g_ptr_array_new_with_free_func(g_free);
	image_job_add(command, program);
	return command;
}

void
image_job_add(GPtrArray *command, const char *arg)
{
	g_ptr_array_add(command, g_strdup(arg));
}

/* ImageMagick 7 is called "magick", version 6 "convert" */
const char *
image_job_convert_program(void)
{
	g_autofree char *magick = g_find_program_in_path("magick");
	return magick != NULL ? "magick" : "convert";
}

char *
image_job_path(NautilusFileInfo *file)
{
	g_autoptr(GFile) location = nautilus_file_info_get_location(file);
	return g_file_get_path(location);
}

char *
image_job_strip_extension(const char *basename)
{
	const char *dot = strrchr(basename, '.');
	if (dot == NULL || dot == basename)
		return g_strdup(basename);
	return g_strndup(basename, dot - basename);
}

static char *
lower_extension(const char *path)
{
	g_autofree char *base = g_path_get_basename(path);
	const char *dot = strrchr(base, '.');
	if (dot == NULL || dot == base)
		return g_strdup("");
	return g_ascii_strdown(dot + 1, -1);
}

static gboolean
is_one_of(const char *ext, const char *const *list)
{
	return g_strv_contains(list, ext);
}

void
image_job_add_input(GPtrArray *command, NautilusFileInfo *file, const char *out)
{
	static const char *const animations[] = {"gif", "webp", NULL};
	static const char *const tiffs[] = {"tif", "tiff", NULL};
	static const char *const tiff_targets[] = {"tif", "tiff", "pdf", NULL};
	static const char *const can_hold_many[] = {
		"gif", "webp", "tif", "tiff", "ico", "avif", "heic", "heif", "psd", NULL};
	g_autofree char *path = image_job_path(file);
	g_autofree char *in_ext = lower_extension(path);
	g_autofree char *out_ext = lower_extension(out);
	gboolean keep_all;

	if (is_one_of(in_ext, animations))
		keep_all = is_one_of(out_ext, animations);
	else if (is_one_of(in_ext, tiffs))
		keep_all = is_one_of(out_ext, tiff_targets);
	else
		keep_all = strcmp(in_ext, out_ext) == 0;

	/* "[0]" selects the first image. Only add it where it is needed: with it,
	 * ImageMagick reads "a%03d.jpg" as a pattern and looks for a000.jpg. */
	if (!keep_all && is_one_of(in_ext, can_hold_many))
		g_ptr_array_add(command, g_strconcat(path, "[0]", NULL));
	else
		image_job_add(command, path);

	/* Animations may store only what changes between frames: rebuild full
	 * frames, so that each one can be resized and rotated */
	if (keep_all && is_one_of(in_ext, animations))
		image_job_add(command, "-coalesce");
}

void
image_job_add_output(GPtrArray *command, const char *out)
{
	g_autofree char *out_ext = lower_extension(out);

	/* the reverse of -coalesce, to make the file smaller; WebP does its own */
	if (strcmp(out_ext, "gif") == 0)
	{
		image_job_add(command, "-layers");
		image_job_add(command, "optimize");
	}
	image_job_add(command, out);
}

/* ---- Lifetime ---- */

static void
image_job_free(ImageJob *job)
{
	gtk_window_destroy(GTK_WINDOW(job->window));
	g_ptr_array_unref(job->files);
	g_clear_pointer(&job->kept, g_ptr_array_unref);
	g_free(job->kept_reason);
	g_free(job->combined_name);
	g_free(job->tmp_path);
	g_free(job->final_path);
	g_free(job->trash_path);
	g_clear_object(&job->process);
	g_object_unref(job->cancellable);
	g_object_unref(job->owner);
	g_free(job);
}

static void
kept_dialog_cb(GtkDialog *dialog, gint response_id, gpointer user_data)
{
	gtk_window_destroy(GTK_WINDOW(dialog));
	image_job_free(user_data);
}

/* Ends the job. Lists the originals that could not be moved to the trash. */
static void
finish_job(ImageJob *job)
{
	g_autoptr(GString) names = NULL;
	GtkWidget *dialog;

	if (job->kept == NULL)
	{
		image_job_free(job);
		return;
	}

	names = g_string_new(job->kept_reason);
	g_string_append_c(names, '\n');
	for (guint i = 0; i < job->kept->len && i < MAX_KEPT_NAMES; i++)
		g_string_append_printf(names, "\n%s", (const char *)g_ptr_array_index(job->kept, i));
	if (job->kept->len > MAX_KEPT_NAMES)
		g_string_append(names, "\n…");

	dialog = gtk_message_dialog_new(GTK_WINDOW(job->window),
									GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING, GTK_BUTTONS_CLOSE,
									"%s",
									_("The new images were saved, but these originals could not be moved to the trash, so they were kept."));
	gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", names->str);
	g_signal_connect(dialog, "response", G_CALLBACK(kept_dialog_cb), job);
	gtk_window_present(GTK_WINDOW(dialog));
}

/* ---- Errors ---- */

enum
{
	RESPONSE_RETRY,
	RESPONSE_SKIP,
};

static void
error_dialog_cb(GtkDialog *dialog, gint response_id, gpointer user_data)
{
	ImageJob *job = user_data;

	gtk_window_destroy(GTK_WINDOW(dialog));

	if (response_id == RESPONSE_SKIP)
		job->index++;
	else if (response_id != RESPONSE_RETRY)
	{
		finish_job(job);
		return;
	}
	process_next(job);
}

static char *
current_name(ImageJob *job)
{
	g_autofree char *path = NULL;

	if (job->combined_name != NULL)
		return g_strdup(job->combined_name);
	path = image_job_path(g_ptr_array_index(job->files, job->index));
	return g_path_get_basename(path);
}

static void
show_error(ImageJob *job, const char *details)
{
	g_autofree char *name = current_name(job);
	GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(job->window),
											   GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR, GTK_BUTTONS_NONE,
											   _(job->type->error_format), name);

	if (details != NULL && *details != '\0')
		gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", details);

	if (job->combined_name == NULL)
		gtk_dialog_add_button(GTK_DIALOG(dialog), _("_Skip"), RESPONSE_SKIP);
	gtk_dialog_add_button(GTK_DIALOG(dialog), _("_Cancel"), GTK_RESPONSE_CANCEL);
	gtk_dialog_add_button(GTK_DIALOG(dialog), _("_Retry"), RESPONSE_RETRY);
	gtk_dialog_set_default_response(GTK_DIALOG(dialog), RESPONSE_RETRY);

	g_signal_connect(dialog, "response", G_CALLBACK(error_dialog_cb), job);
	gtk_window_present(GTK_WINDOW(dialog));
}

/* ---- Saving the result ---- */

/* Creates an empty file with a unique name for the command to write to. The
 * name never contains the user's file name, which could hold characters that
 * ImageMagick treats specially (such as "%03d"). */
static char *
make_temp_file(const char *final_path, GError **error)
{
	g_autofree char *dir = g_path_get_dirname(final_path);
	g_autofree char *base = g_path_get_basename(final_path);
	g_autofree char *stem = image_job_strip_extension(base);
	g_autofree char *name = g_strconcat(".converting-XXXXXX", base + strlen(stem), NULL);
	char *path = g_build_filename(dir, name, NULL);
	int fd = g_mkstemp_full(path, O_RDWR, 0666);

	if (fd < 0)
	{
		int saved_errno = errno;
		g_set_error_literal(error, G_IO_ERROR, g_io_error_from_errno(saved_errno),
							g_strerror(saved_errno));
		g_free(path);
		return NULL;
	}
	close(fd);
	return path;
}

/* Gives the temporary file its final name. Only the original itself may be
 * overwritten (job->overwrite). If any other file has the name already, tries
 * "photo (1).webp", "photo (2).webp"... */
static gboolean
save_result(ImageJob *job, GError **error)
{
	g_autoptr(GFile) tmp = g_file_new_for_path(job->tmp_path);
	g_autofree char *dir = g_path_get_dirname(job->final_path);
	g_autofree char *base = g_path_get_basename(job->final_path);
	g_autofree char *stem = image_job_strip_extension(base);
	const char *dot_ext = base + strlen(stem);
	GStatBuf st;

	/* never put an empty file in place of an image */
	if (g_stat(job->tmp_path, &st) != 0 || st.st_size == 0)
	{
		g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_FAILED, _("No image was produced."));
		return FALSE;
	}

	if (job->type->finish != NULL)
		job->type->finish(job->owner, job->tmp_path);

	if (job->overwrite)
	{
		g_autoptr(GFile) final = g_file_new_for_path(job->final_path);
		return g_file_move(tmp, final, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, error);
	}

	for (guint n = 0;; n++)
	{
		g_autofree char *name = n == 0 ? g_strdup(base)
									   : g_strdup_printf("%s (%u)%s", stem, n, dot_ext);
		g_autofree char *path = g_build_filename(dir, name, NULL);
		g_autoptr(GFile) final = g_file_new_for_path(path);
		g_autoptr(GError) move_error = NULL;

		/* without G_FILE_COPY_OVERWRITE, this fails if the name is taken */
		if (g_file_move(tmp, final, G_FILE_COPY_NONE, NULL, NULL, NULL, &move_error))
			return TRUE;
		if (!g_error_matches(move_error, G_IO_ERROR, G_IO_ERROR_EXISTS))
		{
			g_propagate_error(error, g_steal_pointer(&move_error));
			return FALSE;
		}
	}
}

/* If the original cannot be moved to the trash, it stays where it is and is
 * listed at the end of the job: it is never deleted. */
static void
trash_original(ImageJob *job)
{
	g_autoptr(GFile) original = g_file_new_for_path(job->trash_path);
	g_autoptr(GError) error = NULL;

	if (g_file_trash(original, NULL, &error))
		return;

	if (job->kept == NULL)
		job->kept = g_ptr_array_new_with_free_func(g_free);
	g_ptr_array_add(job->kept, g_path_get_basename(job->trash_path));
	g_free(job->kept_reason);
	job->kept_reason = g_strdup(error->message);
}

/* ---- Running ---- */

static void
command_done(GObject *source, GAsyncResult *result, gpointer user_data)
{
	ImageJob *job = user_data;
	g_autofree char *messages = NULL;
	g_autoptr(GError) error = NULL;

	g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source), result, NULL, &messages, &error);
	g_clear_object(&job->process);

	if (g_cancellable_is_cancelled(job->cancellable))
	{
		g_unlink(job->tmp_path);
		finish_job(job);
		return;
	}
	if (error != NULL || !g_subprocess_get_successful(G_SUBPROCESS(source)))
	{
		g_unlink(job->tmp_path);
		show_error(job, error != NULL ? error->message : messages);
		return;
	}
	if (!save_result(job, &error))
	{
		g_unlink(job->tmp_path);
		show_error(job, error->message);
		return;
	}

	if (job->trash_path != NULL)
		trash_original(job);
	if (job->overwrite)
		nautilus_file_info_invalidate_extension_info(g_ptr_array_index(job->files, job->index));

	job->index++;
	process_next(job);
}

static void
update_progress(ImageJob *job, guint total)
{
	g_autofree char *name = current_name(job);
	g_autofree char *text = g_strdup_printf(_(job->type->progress_format), (int)job->index + 1, (int)total);
	g_autofree char *markup = g_markup_printf_escaped(_(job->type->label_format), name);

	gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(job->bar), (double)job->index / total);
	gtk_progress_bar_set_text(GTK_PROGRESS_BAR(job->bar), text);
	gtk_label_set_markup(GTK_LABEL(job->label), markup);
}

static void
process_next(ImageJob *job)
{
	guint total = job->combined_name != NULL ? 1 : job->files->len;
	g_autoptr(GPtrArray) inputs = NULL;
	g_autoptr(GPtrArray) command = NULL;
	g_autoptr(GError) error = NULL;
	g_autofree char *path = NULL, *dir = NULL, *base = NULL, *name = NULL;

	if (job->index >= total)
	{
		finish_job(job);
		return;
	}
	update_progress(job, total);

	path = image_job_path(g_ptr_array_index(job->files, job->index));
	dir = g_path_get_dirname(path);
	base = g_path_get_basename(path);
	if (job->combined_name != NULL)
		name = g_strdup(job->combined_name);
	else if (job->mode == IMAGE_JOB_REPLACE)
		name = g_strdup(base);
	else
		name = job->type->output_name(job->owner, base);

	g_free(job->final_path);
	job->final_path = g_build_filename(dir, name, NULL);
	g_clear_pointer(&job->trash_path, g_free);
	job->overwrite = job->mode != IMAGE_JOB_NEW_FILE && strcmp(job->final_path, path) == 0;
	if (job->mode == IMAGE_JOB_TRASH_ORIGINAL && !job->overwrite)
		job->trash_path = g_strdup(path);

	g_free(job->tmp_path);
	job->tmp_path = make_temp_file(job->final_path, &error);
	if (job->tmp_path == NULL)
	{
		show_error(job, error->message);
		return;
	}

	if (job->combined_name != NULL)
		inputs = g_ptr_array_ref(job->files);
	else
	{
		inputs = g_ptr_array_new();
		g_ptr_array_add(inputs, g_ptr_array_index(job->files, job->index));
	}

	command = job->type->command(job->owner, inputs, job->tmp_path, &error);
	if (command != NULL)
	{
		g_ptr_array_add(command, NULL);
		job->process = g_subprocess_newv((const char *const *)command->pdata,
										 G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_PIPE,
										 &error);
	}
	if (job->process == NULL)
	{
		g_unlink(job->tmp_path);
		show_error(job, error->message);
		return;
	}
	g_subprocess_communicate_utf8_async(job->process, NULL, job->cancellable, command_done, job);
}

static gboolean
ignore_close_cb(GtkWindow *window, gpointer user_data)
{
	return TRUE;
}

static void
cancel_cb(GtkButton *button, gpointer user_data)
{
	ImageJob *job = user_data;

	/* command_done() then removes the temporary file and ends the job */
	g_cancellable_cancel(job->cancellable);
	if (job->process != NULL)
		g_subprocess_force_exit(job->process);
}

void
image_job_start(const ImageJobType *type,
				GList *files,
				ImageJobMode mode,
				const char *combined_name,
				GObject *owner)
{
	ImageJob *job = g_new0(ImageJob, 1);
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	GtkWidget *cancel = gtk_button_new_with_mnemonic(_("_Cancel"));

	job->type = type;
	job->owner = owner;
	job->mode = mode;
	job->combined_name = g_strdup(combined_name);
	job->cancellable = g_cancellable_new();
	job->files = g_ptr_array_new_with_free_func(g_object_unref);
	for (GList *l = files; l != NULL; l = l->next)
		g_ptr_array_add(job->files, g_object_ref(l->data));

	/* no close button: closing is only possible with Cancel, which stops the
	 * command first */
	job->window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(job->window), _(type->title));
	gtk_window_set_default_size(GTK_WINDOW(job->window), 400, -1);
	gtk_window_set_deletable(GTK_WINDOW(job->window), FALSE);
	g_signal_connect(job->window, "close-request", G_CALLBACK(ignore_close_cb), NULL);

	job->bar = gtk_progress_bar_new();
	gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(job->bar), TRUE);
	job->label = gtk_label_new("");
	gtk_label_set_ellipsize(GTK_LABEL(job->label), PANGO_ELLIPSIZE_MIDDLE);
	gtk_widget_set_halign(cancel, GTK_ALIGN_END);
	g_signal_connect(cancel, "clicked", G_CALLBACK(cancel_cb), job);

	gtk_widget_set_margin_top(box, 12);
	gtk_widget_set_margin_bottom(box, 12);
	gtk_widget_set_margin_start(box, 12);
	gtk_widget_set_margin_end(box, 12);
	gtk_box_append(GTK_BOX(box), job->bar);
	gtk_box_append(GTK_BOX(box), job->label);
	gtk_box_append(GTK_BOX(box), cancel);
	gtk_window_set_child(GTK_WINDOW(job->window), box);
	gtk_window_present(GTK_WINDOW(job->window));

	process_next(job);
}
