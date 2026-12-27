/*
 *  nautilus-image-resizer.c
 *
 *  Copyright (C) 2004-2008 Jürg Billeter
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU General Public
 *  License as published by the Free Software Foundation; either
 *  version 2 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Library General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 *
 *  Author: Jürg Billeter <j@bitron.ch>
 *
 */

#include <config.h> /* for GETTEXT_PACKAGE */

#include "nautilus-image-resizer.h"
#include "image-job.h"

#include <string.h>
#include <math.h>

#include <glib/gi18n-lib.h>
#include <glib/gstdio.h>
#include <gio/gio.h>
#include <gtk/gtk.h>

#include <nautilus-extension.h>

typedef struct _NautilusImageResizerPrivate NautilusImageResizerPrivate;

struct _NautilusImageResizerPrivate
{
	GList *files;

	gchar *suffix;

	gchar *size;

	GtkDialog *resize_dialog;
	GtkCheckButton *default_size_radiobutton;
	GtkDropDown *size_combobox;
	GtkCheckButton *custom_pct_radiobutton;
	GtkSpinButton *pct_spinbutton;
	GtkCheckButton *custom_size_radiobutton;
	GtkSpinButton *width_spinbutton;
	GtkSpinButton *height_spinbutton;
	GtkCheckButton *append_radiobutton;
	GtkEntry *name_entry;
	GtkCheckButton *inplace_radiobutton;

	GtkCheckButton *target_size_radiobutton;
	GtkSpinButton *target_size_spinbutton;
	GtkDropDown *target_size_unit_combobox;
	GtkCheckButton *pad_target_size_checkbutton;

	gint target_size_kb;
	gboolean use_target_size;
	gboolean pad_target_size;
};

#define NAUTILUS_IMAGE_RESIZER_GET_PRIVATE(o) (G_TYPE_INSTANCE_GET_PRIVATE((o), NAUTILUS_TYPE_IMAGE_RESIZER, NautilusImageResizerPrivate))

G_DEFINE_TYPE_WITH_PRIVATE(NautilusImageResizer, nautilus_image_resizer, G_TYPE_OBJECT)

enum
{
	PROP_FILES = 1,
};

typedef enum
{
	/* Place Signal Types Here */
	SIGNAL_TYPE_EXAMPLE,
	LAST_SIGNAL
} NautilusImageResizerSignalType;

static void
nautilus_image_resizer_finalize(GObject *object)
{
	NautilusImageResizer *dialog = NAUTILUS_IMAGE_RESIZER(object);
	NautilusImageResizerPrivate *priv = nautilus_image_resizer_get_instance_private(dialog);

	nautilus_file_info_list_free(priv->files);
	g_free(priv->suffix);
	g_free(priv->size);

	G_OBJECT_CLASS(nautilus_image_resizer_parent_class)->finalize(object);
}

static void
nautilus_image_resizer_set_property(GObject *object,
									guint property_id,
									const GValue *value,
									GParamSpec *pspec)
{
	NautilusImageResizer *dialog = NAUTILUS_IMAGE_RESIZER(object);
	NautilusImageResizerPrivate *priv = nautilus_image_resizer_get_instance_private(dialog);

	switch (property_id)
	{
	case PROP_FILES:
		priv->files = nautilus_file_info_list_copy(g_value_get_pointer(value));
		break;
	default:
		/* We don't have any other property... */
		G_OBJECT_WARN_INVALID_PROPERTY_ID(object, property_id, pspec);
		break;
	}
}

static void
nautilus_image_resizer_get_property(GObject *object,
									guint property_id,
									GValue *value,
									GParamSpec *pspec)
{
	NautilusImageResizer *self = NAUTILUS_IMAGE_RESIZER(object);
	NautilusImageResizerPrivate *priv = nautilus_image_resizer_get_instance_private(self);

	switch (property_id)
	{
	case PROP_FILES:
		g_value_set_pointer(value, priv->files);
		break;
	default:
		/* We don't have any other property... */
		G_OBJECT_WARN_INVALID_PROPERTY_ID(object, property_id, pspec);
		break;
	}
}

static void
nautilus_image_resizer_class_init(NautilusImageResizerClass *klass)
{
	GObjectClass *object_class = G_OBJECT_CLASS(klass);
	GParamSpec *files_param_spec;

	object_class->finalize = nautilus_image_resizer_finalize;
	object_class->set_property = nautilus_image_resizer_set_property;
	object_class->get_property = nautilus_image_resizer_get_property;

	files_param_spec = g_param_spec_pointer("files",
											"Files",
											"Set selected files",
											G_PARAM_CONSTRUCT_ONLY | G_PARAM_READWRITE);

	g_object_class_install_property(object_class,
									PROP_FILES,
									files_param_spec);
}

static char *
output_name(gpointer owner, const char *basename)
{
	NautilusImageResizerPrivate *priv = nautilus_image_resizer_get_instance_private(owner);
	g_autofree char *stem = image_job_strip_extension(basename);

	return g_strdup_printf("%s%s%s", stem, priv->suffix, basename + strlen(stem));
}

static void
pad_file_to_target_size(const gchar *filepath, gint target_size_kb)
{
	if (filepath == NULL || target_size_kb <= 0)
		return;

	GStatBuf st;
	if (g_stat(filepath, &st) == 0)
	{
		goffset target_bytes = (goffset)target_size_kb * 1000;
		if (st.st_size < target_bytes)
		{
			goffset pad_needed = target_bytes - st.st_size;
			FILE *f = g_fopen(filepath, "ab");
			if (f != NULL)
			{
				char buffer[4096] = {0};
				while (pad_needed > 0)
				{
					size_t to_write = (pad_needed > sizeof(buffer)) ? sizeof(buffer) : (size_t)pad_needed;
					size_t written = fwrite(buffer, 1, to_write, f);
					if (written == 0)
						break;
					pad_needed -= written;
				}
				fclose(f);
			}
		}
	}
}

static void
pad_result(gpointer owner, const char *out)
{
	NautilusImageResizerPrivate *priv = nautilus_image_resizer_get_instance_private(owner);

	if (priv->use_target_size && priv->pad_target_size)
		pad_file_to_target_size(out, priv->target_size_kb);
}

static GPtrArray *
shell_command(const char *script)
{
	GPtrArray *command = image_job_new_command("/bin/sh");
	image_job_add(command, "-c");
	image_job_add(command, script);
	return command;
}

static GPtrArray *
jpeg_target_size_command(NautilusImageResizerPrivate *priv, const char *in, const char *out)
{
	g_autofree char *jpegoptim = g_find_program_in_path("jpegoptim");
	GPtrArray *command;

	if (jpegoptim != NULL)
	{
		g_autofree char *in_q = g_shell_quote(in);
		g_autofree char *out_q = g_shell_quote(out);
		/* our KB are 1000 bytes, those of jpegoptim 1024 */
		int kib = MAX(1, (int)((gint64)priv->target_size_kb * 1000 / 1024));
		/* jpegoptim can end up slightly above the size it was given: aim a
		 * bit lower each time, from the original, until the file fits */
		g_autofree char *script = g_strdup_printf(
			"for kib in %d %d %d %d; do "
			"cat %s > %s || exit 1; "
			"jpegoptim --size=${kib}k %s; "
			"[ $(wc -c < %s) -le %" G_GINT64_FORMAT " ] && break; "
			"done; true",
			kib, MAX(1, kib * 97 / 100), MAX(1, kib * 93 / 100), MAX(1, kib * 88 / 100),
			in_q, out_q, out_q, out_q, (gint64)priv->target_size_kb * 1000);
		return shell_command(script);
	}

	command = image_job_new_command(image_job_convert_program());
	image_job_add(command, in);
	image_job_add(command, "-define");
	g_ptr_array_add(command, g_strdup_printf("jpeg:extent=%dkb", priv->target_size_kb));
	image_job_add(command, out);
	return command;
}

static GPtrArray *
png_target_size_command(NautilusImageResizerPrivate *priv, const char *in, const char *out)
{
	g_autofree char *pngquant = g_find_program_in_path("pngquant");
	gboolean pngquant_available = pngquant != NULL;
	g_autofree char *filename_q = g_shell_quote(in);
	g_autofree char *scratch_q = g_shell_quote(out);
	g_autofree char *command = NULL;
	GStatBuf st;
	gint orig_size_kb = g_stat(in, &st) == 0 ? (gint)(st.st_size / 1000) : 0;
	gint ratio = (gint)((gint64)priv->target_size_kb * 100 / MAX(orig_size_kb, 1));

	if (pngquant_available)
	{
		if (ratio >= 100)
		{
			/* Target size is larger than original: minimal/lossless touch */
			command = g_strdup_printf(
				"pngquant --quality=85-100 --strip --force --output %s %s || cp %s %s",
				scratch_q, filename_q, filename_q, scratch_q);
		}
		else if (ratio >= 65)
		{
			/* Light reduction: high quality palette quantization */
			command = g_strdup_printf(
				"pngquant --quality=60-90 --strip --force --output %s %s || cp %s %s",
				scratch_q, filename_q, filename_q, scratch_q);
		}
		else if (ratio >= 30)
		{
			/* Medium reduction: dynamic quality mapping */
			gint max_q = CLAMP(ratio + 10, 30, 75);
			gint min_q = CLAMP(max_q - 25, 15, 50);
			command = g_strdup_printf(
				"pngquant --quality=%d-%d --strip --force --output %s %s || cp %s %s",
				min_q, max_q, scratch_q, filename_q, filename_q, scratch_q);
		}
		else
		{
			/* Heavy reduction: maximum palette quantization without modifying resolution */
			command = g_strdup_printf(
				"pngquant --quality=10-35 --strip --force --output %s %s || cp %s %s",
				scratch_q, filename_q, filename_q, scratch_q);
		}
	}
	else
	{
		/* Fallback when pngquant is not installed: 8-bit palette conversion (preserves resolution) */
		command = g_strdup_printf(
			"%s %s -strip PNG8:%s || cp %s %s",
			image_job_convert_program(), filename_q, scratch_q, filename_q, scratch_q);
	}
	return shell_command(command);
}

static GPtrArray *
build_command(gpointer owner, GPtrArray *inputs, const char *out, GError **error)
{
	NautilusImageResizerPrivate *priv = nautilus_image_resizer_get_instance_private(owner);
	NautilusFileInfo *file = g_ptr_array_index(inputs, 0);
	g_autofree char *in = image_job_path(file);
	GPtrArray *command;

	if (priv->use_target_size)
	{
		g_autofree char *mime_type = nautilus_file_info_get_mime_type(file);

		if (g_strcmp0(mime_type, "image/jpeg") == 0 || g_strcmp0(mime_type, "image/pjpeg") == 0)
			return jpeg_target_size_command(priv, in, out);
		if (g_strcmp0(mime_type, "image/png") == 0)
			return png_target_size_command(priv, in, out);

		g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
							_("A target file size is only possible for JPEG and PNG images."));
		return NULL;
	}

	command = image_job_new_command(image_job_convert_program());
	image_job_add_input(command, file, out);
	image_job_add(command, "-resize");
	image_job_add(command, priv->size);
	image_job_add_output(command, out);
	return command;
}

static const ImageJobType resize_job = {
	.title = N_("Resizing…"),
	.progress_format = N_("Resizing image: %d of %d"),
	.label_format = N_("<i>Resizing \"%s\"</i>"),
	.error_format = N_("'%s' cannot be resized. Check whether you have permission to write to this folder."),
	.output_name = output_name,
	.command = build_command,
	.finish = pad_result,
};

static void
nautilus_image_resizer_response_cb(GtkDialog *dialog, gint response_id, gpointer user_data)
{
	NautilusImageResizer *resizer = NAUTILUS_IMAGE_RESIZER(user_data);
	NautilusImageResizerPrivate *priv =
		nautilus_image_resizer_get_instance_private(resizer);

	if (response_id == GTK_RESPONSE_OK)
	{
		/* Reset operation-specific state */
		priv->use_target_size = FALSE;
		priv->pad_target_size = FALSE;

		g_clear_pointer(&priv->suffix, g_free);
		g_clear_pointer(&priv->size, g_free);

		if (gtk_check_button_get_active(priv->append_radiobutton))
		{
			if (strlen(gtk_editable_get_text(GTK_EDITABLE(priv->name_entry))) == 0)
			{
				GtkWidget *msg_dialog =
					gtk_message_dialog_new(GTK_WINDOW(dialog),
										   GTK_DIALOG_MODAL,
										   GTK_MESSAGE_ERROR,
										   GTK_BUTTONS_OK,
										   _("Please enter a valid filename suffix!"));

				gtk_window_set_transient_for(GTK_WINDOW(msg_dialog),
											 GTK_WINDOW(priv->resize_dialog));

				g_signal_connect(msg_dialog,
								 "response",
								 G_CALLBACK(gtk_window_destroy),
								 NULL);

				gtk_widget_show(msg_dialog);
				return;
			}

			priv->suffix =
				g_strdup(gtk_editable_get_text(GTK_EDITABLE(priv->name_entry)));
		}

		if (gtk_check_button_get_active(priv->default_size_radiobutton))
		{
			GtkStringObject *item =
				GTK_STRING_OBJECT(gtk_drop_down_get_selected_item(priv->size_combobox));
			if (item != NULL)
			{
				priv->size = g_strdup(gtk_string_object_get_string(item));
			}
		}
		else if (gtk_check_button_get_active(priv->custom_pct_radiobutton))
		{
			priv->size =
				g_strdup_printf("%d%%",
								(int)gtk_spin_button_get_value(priv->pct_spinbutton));
		}
		else if (gtk_check_button_get_active(priv->custom_size_radiobutton))
		{
			priv->size =
				g_strdup_printf("%dx%d",
								(int)gtk_spin_button_get_value(priv->width_spinbutton),
								(int)gtk_spin_button_get_value(priv->height_spinbutton));
		}
		else if (gtk_check_button_get_active(priv->target_size_radiobutton))
		{
			gint size_val =
				gtk_spin_button_get_value_as_int(priv->target_size_spinbutton);

			guint active_unit =
				gtk_drop_down_get_selected(priv->target_size_unit_combobox);

			/* KB = index 0, MB = index 1 (using base 1000 to match GNOME/Nautilus SI formatting) */
			priv->target_size_kb =
				(active_unit == 1) ? size_val * 1000 : size_val;

			priv->pad_target_size =
				gtk_check_button_get_active(priv->pad_target_size_checkbutton);

			priv->use_target_size = TRUE;
		}

		image_job_start(&resize_job, priv->files,
						priv->suffix == NULL ? IMAGE_JOB_REPLACE : IMAGE_JOB_NEW_FILE,
						NULL, g_object_ref(G_OBJECT(resizer)));
	}

	gtk_window_destroy(GTK_WINDOW(dialog));
	g_object_unref(resizer);
}

static void
nautilus_image_resizer_init(NautilusImageResizer *resizer)
{
	NautilusImageResizerPrivate *priv = nautilus_image_resizer_get_instance_private(resizer);

	GtkBuilder *ui;
	gchar *path;
	guint result;
	GError *err = NULL;

	/* Let's create our gtkbuilder and load the xml file */
	ui = gtk_builder_new();
	gtk_builder_set_translation_domain(ui, GETTEXT_PACKAGE);
	path = g_build_filename(DATADIR, PACKAGE, "nautilus-image-resize.ui", NULL);
	result = gtk_builder_add_from_file(ui, path, &err);
	g_free(path);

	/* If we're unable to load the xml file */
	if (result == 0)
	{
		g_warning("%s", err->message);
		g_error_free(err);
		return;
	}

	/* Grab some widgets */
	priv->resize_dialog = GTK_DIALOG(gtk_builder_get_object(ui, "resize_dialog"));
	priv->default_size_radiobutton =
		GTK_CHECK_BUTTON(gtk_builder_get_object(ui, "default_size_radiobutton"));
	priv->size_combobox = GTK_DROP_DOWN(gtk_builder_get_object(ui, "comboboxtext_size"));
	priv->custom_pct_radiobutton =
		GTK_CHECK_BUTTON(gtk_builder_get_object(ui, "custom_pct_radiobutton"));
	priv->pct_spinbutton = GTK_SPIN_BUTTON(gtk_builder_get_object(ui, "pct_spinbutton"));
	priv->custom_size_radiobutton =
		GTK_CHECK_BUTTON(gtk_builder_get_object(ui, "custom_size_radiobutton"));
	priv->width_spinbutton = GTK_SPIN_BUTTON(gtk_builder_get_object(ui, "width_spinbutton"));
	priv->height_spinbutton = GTK_SPIN_BUTTON(gtk_builder_get_object(ui, "height_spinbutton"));
	priv->append_radiobutton = GTK_CHECK_BUTTON(gtk_builder_get_object(ui, "append_radiobutton"));
	priv->name_entry = GTK_ENTRY(gtk_builder_get_object(ui, "name_entry"));
	priv->inplace_radiobutton = GTK_CHECK_BUTTON(gtk_builder_get_object(ui, "inplace_radiobutton"));

	priv->target_size_radiobutton =
		GTK_CHECK_BUTTON(gtk_builder_get_object(ui, "target_size_radiobutton"));

	priv->target_size_spinbutton =
		GTK_SPIN_BUTTON(gtk_builder_get_object(ui, "target_size_spinbutton"));

	priv->target_size_unit_combobox =
		GTK_DROP_DOWN(gtk_builder_get_object(ui, "target_size_unit_combobox"));
	gtk_drop_down_set_selected(priv->target_size_unit_combobox, 0);

	priv->pad_target_size_checkbutton =
		GTK_CHECK_BUTTON(gtk_builder_get_object(ui, "pad_target_size_checkbutton"));

	/* Bind input sensitivity to their respective radio buttons */
	g_object_bind_property(priv->default_size_radiobutton, "active",
						   priv->size_combobox, "sensitive",
						   G_BINDING_SYNC_CREATE);
	g_object_bind_property(priv->custom_pct_radiobutton, "active",
						   priv->pct_spinbutton, "sensitive",
						   G_BINDING_SYNC_CREATE);
	g_object_bind_property(priv->custom_size_radiobutton, "active",
						   priv->width_spinbutton, "sensitive",
						   G_BINDING_SYNC_CREATE);
	g_object_bind_property(priv->custom_size_radiobutton, "active",
						   priv->height_spinbutton, "sensitive",
						   G_BINDING_SYNC_CREATE);
	g_object_bind_property(priv->target_size_radiobutton, "active",
						   priv->target_size_spinbutton, "sensitive",
						   G_BINDING_SYNC_CREATE);
	g_object_bind_property(priv->target_size_radiobutton, "active",
						   priv->target_size_unit_combobox, "sensitive",
						   G_BINDING_SYNC_CREATE);
	g_object_bind_property(priv->target_size_radiobutton, "active",
						   priv->pad_target_size_checkbutton, "sensitive",
						   G_BINDING_SYNC_CREATE);
	g_object_bind_property(priv->append_radiobutton, "active",
						   priv->name_entry, "sensitive",
						   G_BINDING_SYNC_CREATE);

	priv->target_size_kb = 50;
	priv->use_target_size = FALSE;
	priv->pad_target_size = FALSE;
	/* Connect signal */
	g_signal_connect(G_OBJECT(priv->resize_dialog), "response",
					 (GCallback)nautilus_image_resizer_response_cb,
					 resizer);
	g_object_unref(ui);
}

NautilusImageResizer *
nautilus_image_resizer_new(GList *files)
{
	return g_object_new(NAUTILUS_TYPE_IMAGE_RESIZER, "files", files, NULL);
}

void nautilus_image_resizer_show_dialog(NautilusImageResizer *resizer)
{
	NautilusImageResizerPrivate *priv = nautilus_image_resizer_get_instance_private(resizer);

	gtk_widget_show(GTK_WIDGET(priv->resize_dialog));
}
