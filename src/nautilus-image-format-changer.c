/*
 *  nautilus-image-format-changer.c
 *
 *  Copyright (C) 2004-2008 Jürg Billeter
 *  Copyright (C) 2026 Ameen Sha Cheerangan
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
 */

#include <config.h> /* for GETTEXT_PACKAGE */

#include "nautilus-image-format-changer.h"
#include "image-job.h"

#include <string.h>

#include <glib/gi18n-lib.h>
#include <gio/gio.h>
#include <gtk/gtk.h>

#include <nautilus-extension.h>

typedef struct _NautilusImageFormatChangerPrivate NautilusImageFormatChangerPrivate;

struct _NautilusImageFormatChangerPrivate
{
	GList *files;

	gchar *suffix;
	gchar *target_ext;

	GtkDialog *format_dialog;
	GtkDropDown *format_combobox;
	GtkCheckButton *append_radiobutton;
	GtkEntry *name_entry;
	GtkCheckButton *delete_orig_radiobutton;
	GtkCheckButton *combine_pdf_checkbutton;
};

#define NAUTILUS_IMAGE_FORMAT_CHANGER_GET_PRIVATE(o) (G_TYPE_INSTANCE_GET_PRIVATE((o), NAUTILUS_TYPE_IMAGE_FORMAT_CHANGER, NautilusImageFormatChangerPrivate))

G_DEFINE_TYPE_WITH_PRIVATE(NautilusImageFormatChanger, nautilus_image_format_changer, G_TYPE_OBJECT)

enum
{
	PROP_FILES = 1,
};

static void
nautilus_image_format_changer_finalize(GObject *object)
{
	NautilusImageFormatChanger *dialog = NAUTILUS_IMAGE_FORMAT_CHANGER(object);
	NautilusImageFormatChangerPrivate *priv = nautilus_image_format_changer_get_instance_private(dialog);

	nautilus_file_info_list_free(priv->files);
	g_free(priv->suffix);
	g_free(priv->target_ext);

	G_OBJECT_CLASS(nautilus_image_format_changer_parent_class)->finalize(object);
}

static void
nautilus_image_format_changer_set_property(GObject *object,
										  guint property_id,
										  const GValue *value,
										  GParamSpec *pspec)
{
	NautilusImageFormatChanger *dialog = NAUTILUS_IMAGE_FORMAT_CHANGER(object);
	NautilusImageFormatChangerPrivate *priv = nautilus_image_format_changer_get_instance_private(dialog);

	switch (property_id)
	{
	case PROP_FILES:
		priv->files = nautilus_file_info_list_copy(g_value_get_pointer(value));
		break;
	default:
		G_OBJECT_WARN_INVALID_PROPERTY_ID(object, property_id, pspec);
		break;
	}
}

static void
nautilus_image_format_changer_get_property(GObject *object,
										  guint property_id,
										  GValue *value,
										  GParamSpec *pspec)
{
	NautilusImageFormatChanger *self = NAUTILUS_IMAGE_FORMAT_CHANGER(object);
	NautilusImageFormatChangerPrivate *priv = nautilus_image_format_changer_get_instance_private(self);

	switch (property_id)
	{
	case PROP_FILES:
		g_value_set_pointer(value, priv->files);
		break;
	default:
		G_OBJECT_WARN_INVALID_PROPERTY_ID(object, property_id, pspec);
		break;
	}
}

static void
nautilus_image_format_changer_class_init(NautilusImageFormatChangerClass *klass)
{
	GObjectClass *object_class = G_OBJECT_CLASS(klass);
	GParamSpec *files_param_spec;

	object_class->finalize = nautilus_image_format_changer_finalize;
	object_class->set_property = nautilus_image_format_changer_set_property;
	object_class->get_property = nautilus_image_format_changer_get_property;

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
	NautilusImageFormatChangerPrivate *priv = nautilus_image_format_changer_get_instance_private(owner);
	g_autofree char *stem = image_job_strip_extension(basename);

	return g_strdup_printf("%s%s.%s", stem, priv->suffix == NULL ? "" : priv->suffix, priv->target_ext);
}

/* Name for a combined PDF, such as "first_to_last.pdf" */
static char *
combined_name(GList *files)
{
	g_autofree char *first = nautilus_file_info_get_name(NAUTILUS_FILE_INFO(files->data));
	g_autofree char *last = nautilus_file_info_get_name(NAUTILUS_FILE_INFO(g_list_last(files)->data));
	g_autofree char *first_stem = image_job_strip_extension(first);
	g_autofree char *last_stem = image_job_strip_extension(last);

	return g_strdup_printf("%s_to_%s.pdf", first_stem, last_stem);
}

static GPtrArray *
build_command(gpointer owner, GPtrArray *inputs, const char *out, GError **error)
{
	NautilusImageFormatChangerPrivate *priv = nautilus_image_format_changer_get_instance_private(owner);
	GPtrArray *command = image_job_new_command(image_job_convert_program());

	for (guint i = 0; i < inputs->len; i++)
	{
		image_job_add(command, "(");
		image_job_add_input(command, g_ptr_array_index(inputs, i), out);
		image_job_add(command, ")");
	}

	/* not every format can store "turn this photo by 90 degrees" */
	image_job_add(command, "-auto-orient");

	/* these have no transparency: use white rather than black */
	if (g_strcmp0(priv->target_ext, "jpg") == 0 || g_strcmp0(priv->target_ext, "pdf") == 0)
	{
		image_job_add(command, "-background");
		image_job_add(command, "white");
		image_job_add(command, "-alpha");
		image_job_add(command, "remove");
	}
	image_job_add_output(command, out);
	return command;
}

static const ImageJobType convert_job = {
	.title = N_("Converting…"),
	.progress_format = N_("Converting image: %d of %d"),
	.label_format = N_("<i>Converting \"%s\"</i>"),
	.error_format = N_("'%s' cannot be converted. Check whether you have permission to write to this folder."),
	.output_name = output_name,
	.command = build_command,
};

static void
nautilus_image_format_changer_response_cb(GtkDialog *dialog, gint response_id, gpointer user_data)
{
	NautilusImageFormatChanger *changer = NAUTILUS_IMAGE_FORMAT_CHANGER(user_data);
	NautilusImageFormatChangerPrivate *priv =
		nautilus_image_format_changer_get_instance_private(changer);

	if (response_id == GTK_RESPONSE_OK)
	{
		g_clear_pointer(&priv->suffix, g_free);
		g_clear_pointer(&priv->target_ext, g_free);

		guint selected_idx = gtk_drop_down_get_selected(priv->format_combobox);
		const gchar *exts[] = {"webp", "png", "jpg", "avif", "gif", "pdf"};
		if (selected_idx < G_N_ELEMENTS(exts))
		{
			priv->target_ext = g_strdup(exts[selected_idx]);
		}
		else
		{
			priv->target_ext = g_strdup("webp");
		}

		if (gtk_check_button_get_active(priv->append_radiobutton))
		{
			const gchar *text = gtk_editable_get_text(GTK_EDITABLE(priv->name_entry));
			if (text != NULL && strlen(text) > 0)
			{
				priv->suffix = g_strdup(text);
			}
		}

		if (gtk_check_button_get_active(priv->combine_pdf_checkbutton))
		{
			g_autofree char *name = combined_name(priv->files);
			image_job_start(&convert_job, priv->files, IMAGE_JOB_NEW_FILE, name, g_object_ref(G_OBJECT(changer)));
		}
		else
		{
			gboolean trash = gtk_check_button_get_active(priv->delete_orig_radiobutton);
			image_job_start(&convert_job, priv->files,
							trash ? IMAGE_JOB_TRASH_ORIGINAL : IMAGE_JOB_NEW_FILE,
							NULL, g_object_ref(G_OBJECT(changer)));
		}
	}

	gtk_window_destroy(GTK_WINDOW(dialog));
	g_object_unref(changer);
}

static void
format_combobox_selected_changed_cb(GObject *gobject, GParamSpec *pspec, gpointer user_data)
{
	NautilusImageFormatChanger *changer = NAUTILUS_IMAGE_FORMAT_CHANGER(user_data);
	NautilusImageFormatChangerPrivate *priv = nautilus_image_format_changer_get_instance_private(changer);

	guint selected_idx = gtk_drop_down_get_selected(priv->format_combobox);
	if (selected_idx == 5 && g_list_length(priv->files) > 1)
	{
		gtk_widget_set_sensitive(GTK_WIDGET(priv->combine_pdf_checkbutton), TRUE);
	}
	else
	{
		gtk_widget_set_sensitive(GTK_WIDGET(priv->combine_pdf_checkbutton), FALSE);
		gtk_check_button_set_active(priv->combine_pdf_checkbutton, FALSE);
	}
}

static void
nautilus_image_format_changer_init(NautilusImageFormatChanger *changer)
{
	NautilusImageFormatChangerPrivate *priv = nautilus_image_format_changer_get_instance_private(changer);

	GtkBuilder *ui;
	gchar *path;
	guint result;
	GError *err = NULL;

	ui = gtk_builder_new();
	gtk_builder_set_translation_domain(ui, GETTEXT_PACKAGE);
	path = g_build_filename(DATADIR, PACKAGE, "nautilus-image-format-change.ui", NULL);
	result = gtk_builder_add_from_file(ui, path, &err);
	g_free(path);

	if (result == 0)
	{
		g_warning("%s", err->message);
		g_error_free(err);
		return;
	}

	priv->format_dialog = GTK_DIALOG(gtk_builder_get_object(ui, "format_dialog"));
	priv->format_combobox = GTK_DROP_DOWN(gtk_builder_get_object(ui, "format_combobox"));
	gtk_drop_down_set_selected(priv->format_combobox, 0);
	priv->append_radiobutton = GTK_CHECK_BUTTON(gtk_builder_get_object(ui, "append_radiobutton"));
	priv->name_entry = GTK_ENTRY(gtk_builder_get_object(ui, "name_entry"));
	priv->delete_orig_radiobutton = GTK_CHECK_BUTTON(gtk_builder_get_object(ui, "delete_orig_radiobutton"));
	priv->combine_pdf_checkbutton = GTK_CHECK_BUTTON(gtk_builder_get_object(ui, "combine_pdf_checkbutton"));

	g_signal_connect_object(priv->format_combobox, "notify::selected", G_CALLBACK(format_combobox_selected_changed_cb), changer, 0);

	g_object_bind_property(priv->append_radiobutton, "active",
	                       priv->name_entry, "sensitive",
	                       G_BINDING_SYNC_CREATE);

	priv->target_ext = g_strdup("webp");
	priv->suffix = NULL;

	g_signal_connect(G_OBJECT(priv->format_dialog), "response",
					 (GCallback)nautilus_image_format_changer_response_cb,
					 changer);
	g_object_unref(ui);
}

NautilusImageFormatChanger *
nautilus_image_format_changer_new(GList *files)
{
	return g_object_new(NAUTILUS_TYPE_IMAGE_FORMAT_CHANGER, "files", files, NULL);
}

void
nautilus_image_format_changer_show_dialog(NautilusImageFormatChanger *changer)
{
	NautilusImageFormatChangerPrivate *priv = nautilus_image_format_changer_get_instance_private(changer);

	format_combobox_selected_changed_cb(NULL, NULL, changer);

	gtk_widget_show(GTK_WIDGET(priv->format_dialog));
}
