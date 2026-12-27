/*
 *  nautilus-image-rotator.c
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


#include "nautilus-image-rotator.h"
#include "image-job.h"

#include <string.h>

#include <glib/gi18n-lib.h>
#include <gio/gio.h>
#include <gtk/gtk.h>

#include <nautilus-extension.h>
 
typedef struct _NautilusImageRotatorPrivate NautilusImageRotatorPrivate;

struct _NautilusImageRotatorPrivate {
	GList *files;
	
	gchar *suffix;
	
	gchar *angle;

	GtkDialog *rotate_dialog;
	GtkCheckButton *default_angle_radiobutton;
	GtkDropDown *angle_combobox;
	GtkCheckButton *custom_angle_radiobutton;
	GtkSpinButton *angle_spinbutton;
	GtkCheckButton *append_radiobutton;
	GtkEntry *name_entry;
	GtkCheckButton *inplace_radiobutton;
};

#define NAUTILUS_IMAGE_ROTATOR_GET_PRIVATE(o) (G_TYPE_INSTANCE_GET_PRIVATE ((o), NAUTILUS_TYPE_IMAGE_ROTATOR, NautilusImageRotatorPrivate))

G_DEFINE_TYPE_WITH_PRIVATE (NautilusImageRotator, nautilus_image_rotator, G_TYPE_OBJECT)

enum {
	PROP_FILES = 1,
};

typedef enum {
	/* Place Signal Types Here */
	SIGNAL_TYPE_EXAMPLE,
	LAST_SIGNAL
} NautilusImageRotatorSignalType;

static void
nautilus_image_rotator_finalize(GObject *object)
{
	NautilusImageRotator *dialog = NAUTILUS_IMAGE_ROTATOR (object);
	NautilusImageRotatorPrivate *priv = nautilus_image_rotator_get_instance_private (dialog);
	
	nautilus_file_info_list_free (priv->files);
	g_free (priv->suffix);
	g_free (priv->angle);
		
	G_OBJECT_CLASS(nautilus_image_rotator_parent_class)->finalize(object);
}

static void
nautilus_image_rotator_set_property (GObject      *object,
                        guint         property_id,
                        const GValue *value,
                        GParamSpec   *pspec)
{
	NautilusImageRotator *dialog = NAUTILUS_IMAGE_ROTATOR (object);
	NautilusImageRotatorPrivate *priv = nautilus_image_rotator_get_instance_private (dialog);

	switch (property_id) {
	case PROP_FILES:
		priv->files = nautilus_file_info_list_copy (g_value_get_pointer (value));
		break;
	default:
		/* We don't have any other property... */
		G_OBJECT_WARN_INVALID_PROPERTY_ID(object,property_id,pspec);
		break;
	}
}

static void
nautilus_image_rotator_get_property (GObject      *object,
                        guint         property_id,
                        GValue       *value,
                        GParamSpec   *pspec)
{
	NautilusImageRotator *self = NAUTILUS_IMAGE_ROTATOR (object);
	NautilusImageRotatorPrivate *priv = nautilus_image_rotator_get_instance_private (self);

	switch (property_id) {
	case PROP_FILES:
		g_value_set_pointer (value, priv->files);
		break;
	default:
		/* We don't have any other property... */
		G_OBJECT_WARN_INVALID_PROPERTY_ID(object,property_id,pspec);
		break;
	}
}

static void
nautilus_image_rotator_class_init(NautilusImageRotatorClass *klass)
{
	GObjectClass *object_class = G_OBJECT_CLASS(klass);
	GParamSpec *files_param_spec;

	object_class->finalize = nautilus_image_rotator_finalize;
	object_class->set_property = nautilus_image_rotator_set_property;
	object_class->get_property = nautilus_image_rotator_get_property;

	files_param_spec = g_param_spec_pointer ("files",
	"Files",
	"Set selected files",
	G_PARAM_CONSTRUCT_ONLY | G_PARAM_READWRITE);

	g_object_class_install_property (object_class,
	PROP_FILES,
	files_param_spec);
}

static char *
output_name (gpointer owner, const char *basename)
{
	NautilusImageRotatorPrivate *priv = nautilus_image_rotator_get_instance_private (owner);
	g_autofree char *stem = image_job_strip_extension (basename);

	return g_strdup_printf ("%s%s%s", stem, priv->suffix, basename + strlen (stem));
}

static GPtrArray *
build_command (gpointer owner, GPtrArray *inputs, const char *out, GError **error)
{
	NautilusImageRotatorPrivate *priv = nautilus_image_rotator_get_instance_private (owner);
	GPtrArray *command = image_job_new_command (image_job_convert_program ());

	image_job_add_input (command, g_ptr_array_index (inputs, 0), out);
	/* Phones store "turn this photo by 90 degrees" next to the image. Apply
	 * that first, so that the photo is rotated from how it is displayed. */
	image_job_add (command, "-auto-orient");
	image_job_add (command, "-rotate");
	image_job_add (command, priv->angle);
	/* animations store the size of the canvas: adapt it to the rotated frames */
	image_job_add (command, "+repage");
	image_job_add_output (command, out);
	return command;
}

static const ImageJobType rotate_job = {
	.title = N_("Rotating…"),
	.progress_format = N_("Rotating image: %d of %d"),
	.label_format = N_("<i>Rotating \"%s\"</i>"),
	.error_format = N_("'%s' cannot be rotated. Check whether you have permission to write to this folder."),
	.output_name = output_name,
	.command = build_command,
};

static void
nautilus_image_rotator_response_cb (GtkDialog *dialog, gint response_id, gpointer user_data)
{
	NautilusImageRotator *rotator = NAUTILUS_IMAGE_ROTATOR (user_data);
	NautilusImageRotatorPrivate *priv = nautilus_image_rotator_get_instance_private (rotator);

	if (response_id == GTK_RESPONSE_OK) {
		if (gtk_check_button_get_active (priv->append_radiobutton)) {
			if (strlen (gtk_editable_get_text (GTK_EDITABLE (priv->name_entry))) == 0) {
				GtkWidget *msg_dialog = gtk_message_dialog_new (GTK_WINDOW (dialog),
					GTK_DIALOG_MODAL, GTK_MESSAGE_ERROR,
					GTK_BUTTONS_OK, _("Please enter a valid filename suffix!"));
        gtk_window_set_transient_for (GTK_WINDOW (msg_dialog), GTK_WINDOW (priv->rotate_dialog));
        g_signal_connect (msg_dialog, "response", G_CALLBACK (gtk_window_destroy), NULL);
				gtk_widget_show (GTK_WIDGET (msg_dialog));
				return;
			}
			priv->suffix = g_strdup (gtk_editable_get_text (GTK_EDITABLE (priv->name_entry)));
		}
		if (gtk_check_button_get_active (priv->default_angle_radiobutton)) {
			switch (gtk_drop_down_get_selected (priv->angle_combobox)) {
			case 0:
				priv->angle = g_strdup_printf ("90");
				break;
			case 1:
				priv->angle = g_strdup_printf ("-90");
				break;
			case 2:
				priv->angle = g_strdup_printf ("180");
				break;
			default:
				g_assert_not_reached ();
			}
		} else if (gtk_check_button_get_active (priv->custom_angle_radiobutton)) {
			priv->angle = g_strdup_printf ("%d", (int) gtk_spin_button_get_value (priv->angle_spinbutton));
		} else {
			g_assert_not_reached ();
		}
		
		image_job_start (&rotate_job, priv->files,
		                 priv->suffix == NULL ? IMAGE_JOB_REPLACE : IMAGE_JOB_NEW_FILE,
		                 NULL, g_object_ref (G_OBJECT (rotator)));
	}

	gtk_window_destroy (GTK_WINDOW (dialog));
	g_object_unref (rotator);
}

static void
nautilus_image_rotator_init(NautilusImageRotator *rotator)
{
	NautilusImageRotatorPrivate *priv = nautilus_image_rotator_get_instance_private (rotator);

	GtkBuilder *ui;
	gchar      *path;
	guint       result;
	GError     *err = NULL;

	/* Let's create our gtkbuilder and load the xml file */
	ui = gtk_builder_new ();
	gtk_builder_set_translation_domain (ui, GETTEXT_PACKAGE);
	path = g_build_filename (DATADIR, PACKAGE, "nautilus-image-rotate.ui", NULL);
	result = gtk_builder_add_from_file (ui, path, &err);
	g_free (path);

	/* If we're unable to load the xml file */
	if (result == 0) {
		g_warning ("%s", err->message);
		g_error_free (err);
		return;
	}

	/* Grab some widgets */
	priv->rotate_dialog = GTK_DIALOG (gtk_builder_get_object (ui, "rotate_dialog"));
	priv->default_angle_radiobutton =
		GTK_CHECK_BUTTON (gtk_builder_get_object (ui, "default_angle_radiobutton"));
	priv->angle_combobox = GTK_DROP_DOWN (gtk_builder_get_object (ui, "angle_combobox"));
	priv->custom_angle_radiobutton =
		GTK_CHECK_BUTTON (gtk_builder_get_object (ui, "custom_angle_radiobutton"));
	priv->angle_spinbutton =
		GTK_SPIN_BUTTON (gtk_builder_get_object (ui, "angle_spinbutton"));
	priv->append_radiobutton =
		GTK_CHECK_BUTTON (gtk_builder_get_object (ui, "append_radiobutton"));
	priv->name_entry = GTK_ENTRY (gtk_builder_get_object (ui, "name_entry"));
	priv->inplace_radiobutton =
		GTK_CHECK_BUTTON (gtk_builder_get_object (ui, "inplace_radiobutton"));

	/* Set default value for dropdown */
	gtk_drop_down_set_selected (priv->angle_combobox, 0); /* 90° clockwise */

	/* Bind input sensitivity to their respective radio buttons */
	g_object_bind_property (priv->default_angle_radiobutton, "active",
	                        priv->angle_combobox, "sensitive",
	                        G_BINDING_SYNC_CREATE);
	g_object_bind_property (priv->custom_angle_radiobutton, "active",
	                        priv->angle_spinbutton, "sensitive",
	                        G_BINDING_SYNC_CREATE);
	g_object_bind_property (priv->append_radiobutton, "active",
	                        priv->name_entry, "sensitive",
	                        G_BINDING_SYNC_CREATE);

	/* Connect the signal */
	g_signal_connect (G_OBJECT (priv->rotate_dialog), "response",
			  (GCallback) nautilus_image_rotator_response_cb,
			  rotator);
	g_object_unref (ui);
}

NautilusImageRotator *
nautilus_image_rotator_new (GList *files)
{
	return g_object_new (NAUTILUS_TYPE_IMAGE_ROTATOR, "files", files, NULL);
}

void
nautilus_image_rotator_show_dialog (NautilusImageRotator *rotator)
{
	NautilusImageRotatorPrivate *priv = nautilus_image_rotator_get_instance_private (rotator);

	gtk_widget_show (GTK_WIDGET (priv->rotate_dialog));
}
